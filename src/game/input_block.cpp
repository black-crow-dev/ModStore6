#include "game/input_block.h"
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <initializer_list>
#include <cstring>
#include <string>
#include <vector>
#include "core/log.h"
#include "core/paths.h"
#include "core/port.h"
#include "game/game.h"
#include "game/hook.h"
#include "game/memory.h"
#include "game/pad_step.h"

// The way in comes from Vice Patch (HexAbyss, MIT); see THIRD-PARTY.md.
//
// The game asks for input through GameInput, and the ports answer with an object of their own: a table of 25 functions in the
// order of Microsoft's public header, most of them one shared "nothing here". That shape is what is looked for. A mod can
// carry a copy of Vodka's input code and answer in its place (Native Input does), so every module beside the game or in
// a folder for mods is searched, not only the port itself.
//
// When nothing has that shape, the game's own object is followed instead: the readings it gives out have the same functions
// in the same places, whoever made them, because the game calls them there. The same when that object is not of a module that
// has the shape: a mod can carry it and still not be asked, on a port it doesn't know (Native Controls on CNF).
//
// A port can also have no GameInput at all, and give the game its controllers and keys directly (Darner's native version).
// Then the controllers are looked at where the game has just read them, and the port is told that no window is in front.
namespace ms::input_block {
namespace {
constexpr int kEntries = 25, kKeyCount = 14, kKeyState = 15, kPadState = 22, kMaxTables = 4;
constexpr ULONGLONG kStall = 2000, kQuiet = 200;

using KeyCountFn = uint32_t (*)(void*);
using KeyStateFn = uint32_t (*)(void*, uint32_t, void*);
using PadStateFn = bool (*)(void*, Pad*);
using AsyncKeyFn = SHORT(WINAPI*)(int);

struct Table { uintptr_t* at; KeyCountFn keyCount; KeyStateFn keyState; PadStateFn padState; };
Table g_tables[kMaxTables];
std::atomic<int> g_count;
AsyncKeyFn g_asyncKey;
using FrontFn = HWND(WINAPI*)();
FrontFn g_front;
bool g_stepped;

std::atomic<bool> g_on;
std::atomic<ULONGLONG> g_beat, g_keysUntil;   // keysUntil: the keyboard stays hidden a moment longer
std::atomic<uint32_t> g_heldBack;             // pad buttons pressed in the store, hidden until they are let go
SRWLOCK g_lock = SRWLOCK_INIT;
Pad g_seen;
ULONGLONG g_seenAt;

bool on() { return g_on && GetTickCount64() - g_beat < kStall; }
bool keysHidden() { return on() || GetTickCount64() < g_keysUntil; }

const Table* tableOf(void* reading) {
    auto* const table = *static_cast<uintptr_t**>(reading);
    for (int i = 0, n = g_count; i < n; i++)
        if (g_tables[i].at == table) return &g_tables[i];
    return &g_tables[0];
}

uint32_t keyCount(void* reading) { return keysHidden() ? 0 : tableOf(reading)->keyCount(reading); }
uint32_t keyState(void* reading, uint32_t room, void* keys) { return keysHidden() ? 0 : tableOf(reading)->keyState(reading, room, keys); }
// Keeps what the controllers do for the store, and takes from it what the game must not see. True when that is everything.
bool pass(Pad& pad) {
    AcquireSRWLockExclusive(&g_lock);
    g_seen = pad;
    g_seenAt = GetTickCount64();
    ReleaseSRWLockExclusive(&g_lock);
    if (on()) {
        g_heldBack = pad.buttons;
        pad = {};
        return true;
    }
    if (g_heldBack) {
        g_heldBack &= pad.buttons;
        pad.buttons &= ~g_heldBack;
    }
    return false;
}
bool padState(void* reading, Pad* pad) {
    if (!tableOf(reading)->padState(reading, pad)) return false;
    if (pad) pass(*pad);
    return true;
}
SHORT WINAPI asyncKey(int key) { return keysHidden() ? 0 : g_asyncKey(key); }
HWND WINAPI front() { return keysHidden() ? nullptr : g_front(); }

// The game's object: which of its functions give a reading, and the originals.
using ReadingFn = HRESULT (*)(void* self, uint32_t kind, void* device, void** reading);
using NextFn = HRESULT (*)(void* self, void* from, uint32_t kind, void* device, void** reading);
constexpr int kCurrent = 4, kNext = 5, kPrevious = 6;
uintptr_t g_giver[3];
SRWLOCK g_learning = SRWLOCK_INIT;
void learn(void* reading);

HRESULT currentReading(void* self, uint32_t kind, void* device, void** reading) {
    const HRESULT r = reinterpret_cast<ReadingFn>(g_giver[0])(self, kind, device, reading);
    if (r >= 0 && reading && *reading) learn(*reading);
    return r;
}
template <int N> HRESULT besideReading(void* self, void* from, uint32_t kind, void* device, void** reading) {
    const HRESULT r = reinterpret_cast<NextFn>(g_giver[N])(self, from, kind, device, reading);
    if (r >= 0 && reading && *reading) learn(*reading);
    return r;
}

// The place of GameInputCreate, and what stood there.
using CreateFn = HRESULT (*)(void** out);
uintptr_t* g_create;
CreateFn g_realCreate;
HRESULT create(void** out) { return g_realCreate(out); }

struct Range { uintptr_t from, to; bool has(uintptr_t a) const { return a >= from && a < to; } };

const IMAGE_NT_HEADERS64* headers(uintptr_t base) {
    return reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
}

bool isTable(const uintptr_t* t, const Range& code) {
    const uintptr_t nothing = t[7];
    if (!code.has(nothing)) return false;
    for (int i = 0; i < kEntries; i++) {
        const bool used = i < 7 || i == kKeyCount || i == kKeyState || i == kPadState;
        if (used ? t[i] == nothing || t[i] < 0x10000 || (t[i] >> 47) : t[i] != nothing) return false;
    }
    return code.has(t[0]) && t[kKeyCount] != t[kKeyState] && t[kKeyState] != t[kPadState];
}

int findTables(uintptr_t base, uintptr_t** found, int room) {
    const auto* nt = headers(base);
    const auto* section = IMAGE_FIRST_SECTION(nt);
    Range code{};
    for (int i = 0; i < nt->FileHeader.NumberOfSections && !code.to; i++)
        if (section[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)
            code = {base + section[i].VirtualAddress, base + section[i].VirtualAddress + section[i].Misc.VirtualSize};
    int n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if ((section[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) || !(section[i].Characteristics & IMAGE_SCN_MEM_READ)) continue;
        const uintptr_t from = base + section[i].VirtualAddress, to = from + section[i].Misc.VirtualSize;
        for (uintptr_t a = from; a + kEntries * 8 <= to; a += 8)
            if (isTable(reinterpret_cast<uintptr_t*>(a), code)) {
                if (n < room) found[n] = reinterpret_cast<uintptr_t*>(a);
                n++;
            }
    }
    return n;
}
int findTablesGuarded(uintptr_t base, uintptr_t** found, int room) {
    __try { return findTables(base, found, room); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

bool put(uintptr_t* slot, uintptr_t value) {
    DWORD old;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return false;
    *slot = value;
    VirtualProtect(slot, sizeof *slot, old, &old);
    return true;
}

// Only when `from` stands there: another mod may have put its own there since.
bool exchange(uintptr_t* slot, uintptr_t from, uintptr_t to) {
    DWORD old;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return false;
    const bool done = InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(slot), static_cast<LONG64>(to), static_cast<LONG64>(from)) == static_cast<LONG64>(from);
    VirtualProtect(slot, sizeof *slot, old, &old);
    return done;
}

// The module's own calls of a function of Windows go to ours.
bool divert(uintptr_t base, uintptr_t real, uintptr_t ours) {
    const IMAGE_DATA_DIRECTORY& imports = headers(base)->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    bool done = false;
    if (!imports.VirtualAddress) return false;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + imports.VirtualAddress); d->Name; d++)
        for (auto* slot = reinterpret_cast<uintptr_t*>(base + d->FirstThunk); *slot; slot++)
            if (*slot == real) done = put(slot, ours) || done;
    return done;
}
// Mouse buttons and hotkeys are asked for with GetAsyncKeyState: it says that nothing is pressed.
bool hideAsyncKeys(uintptr_t base) { return divert(base, reinterpret_cast<uintptr_t>(g_asyncKey), reinterpret_cast<uintptr_t>(&asyncKey)); }
// A port takes the store's window for the game's, as both are of one program. Behind another window it reads no keys and no mouse.
bool hideFront(uintptr_t base) { return divert(base, reinterpret_cast<uintptr_t>(g_front), reinterpret_cast<uintptr_t>(&front)); }

// Where a port keeps the parts of its native version when the program itself runs from somewhere else, as Vodka Continued's does.
std::filesystem::path nativeParts() {
    const std::filesystem::path own = paths::port(), in = port::program().parent_path();
    std::error_code e;
    if (own.empty() || std::filesystem::equivalent(own, in, e) || std::filesystem::equivalent(own, in.parent_path(), e)) return {};
    return own / L"native";
}
// The program's folder, and the folders for mods: Larp also has one beside the program's folder, and one for the Windows user.
std::vector<std::wstring> placesToLook() {
    std::vector<std::wstring> out{paths::mods().wstring() + L"\\"};
    if (const std::filesystem::path folder = port::program().parent_path(); !folder.empty()) {
        out.push_back(folder.wstring() + L"\\");
        out.push_back((folder.parent_path() / L"mods").wstring() + L"\\");
    }
    if (const std::filesystem::path own = nativeParts(); !own.empty()) out.push_back(own.wstring() + L"\\");
    return out;
}
bool isCode(uintptr_t at) {
    MEMORY_BASIC_INFORMATION info;
    constexpr DWORD runs = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return VirtualQuery(reinterpret_cast<void*>(at), &info, sizeof info) && info.State == MEM_COMMIT && (info.Protect & runs);
}
uintptr_t moduleOf(uintptr_t code) {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(code), &m);
    return reinterpret_cast<uintptr_t>(m);
}
bool hold(uintptr_t* t) {
    Table& mine = g_tables[g_count];
    mine = {t, reinterpret_cast<KeyCountFn>(t[kKeyCount]), reinterpret_cast<KeyStateFn>(t[kKeyState]), reinterpret_cast<PadStateFn>(t[kPadState])};
    g_count++;   // the originals are in place before the first call can arrive
    return put(&t[kKeyCount], reinterpret_cast<uintptr_t>(&keyCount)) && put(&t[kKeyState], reinterpret_cast<uintptr_t>(&keyState)) &&
           put(&t[kPadState], reinterpret_cast<uintptr_t>(&padState));
}
// On a thread of the game, at every reading: after the first of a kind there is nothing left to do.
void learn(void* reading) {
    auto* const t = *static_cast<uintptr_t**>(reading);
    const auto known = [&] { return std::any_of(g_tables, g_tables + g_count, [&](const Table& one) { return one.at == t; }); };
    if (known() || g_count == kMaxTables || !TryAcquireSRWLockExclusive(&g_learning)) return;
    if (!known() && g_count < kMaxTables) {
        const uintptr_t code = t[kPadState];
        const bool fits = isCode(t[kKeyCount]) && isCode(t[kKeyState]) && isCode(code) && t[kKeyCount] != t[kKeyState] && t[kKeyState] != code;
        if (fits) {
            const bool ok = hold(t), keys = moduleOf(code) && hideAsyncKeys(moduleOf(code));
            log("input: the game's own readings are %s%s", ok ? "held back while the store is open" : "not changeable", keys ? ", with the mouse buttons and hotkeys" : "");
        }
    }
    ReleaseSRWLockExclusive(&g_learning);
}
}  // namespace

bool follow(void* input) {
    uint64_t table = 0, calls[7]{};
    if (g_giver[0] || !input || !memory::read(reinterpret_cast<uintptr_t>(input), table) || !memory::plausible(table) || !memory::read(table, calls)) return false;
    if (!isCode(calls[kCurrent]) || !isCode(calls[kNext]) || !isCode(calls[kPrevious])) return false;
    for (int i = 0; i < 3; i++) g_giver[i] = calls[kCurrent + i];
    auto* const t = reinterpret_cast<uintptr_t*>(table);
    return put(&t[kCurrent], reinterpret_cast<uintptr_t>(&currentReading)) && put(&t[kNext], reinterpret_cast<uintptr_t>(&besideReading<1>)) &&
           put(&t[kPrevious], reinterpret_cast<uintptr_t>(&besideReading<2>));
}

bool elsewhere(void* input) {
    uint64_t table = 0, calls[7]{};
    if (!input || !memory::read(reinterpret_cast<uintptr_t>(input), table) || !memory::plausible(table) || !memory::read(table, calls)) return false;
    const uintptr_t of[] = {moduleOf(table), moduleOf(calls[kCurrent])};
    return std::none_of(g_tables, g_tables + g_count, [&](const Table& one) {
        const uintptr_t held = moduleOf(reinterpret_cast<uintptr_t>(one.at));
        return held && (held == of[0] || held == of[1]);
    });
}

bool stepIn(uintptr_t* slot) {
    uintptr_t now = 0;
    if (g_create || !slot || !memory::read(reinterpret_cast<uintptr_t>(slot), now) || !isCode(now)) return false;
    // A mod that answers already is asked by the port anyway.
    const uintptr_t module = moduleOf(now);
    wchar_t path[1024];
    const DWORD length = module ? GetModuleFileNameW(reinterpret_cast<HMODULE>(module), path, 1024) : 0;
    std::error_code e;
    if (!length || length >= 1024) return false;
    const std::filesystem::path from = std::filesystem::path(path).parent_path(), parts = nativeParts();
    if (!std::filesystem::equivalent(from, port::program().parent_path(), e) && (parts.empty() || !std::filesystem::equivalent(from, parts, e))) return false;
    g_realCreate = reinterpret_cast<CreateFn>(now);
    g_create = slot;
    return true;
}

void settle() {
    if (!g_create || *g_create != reinterpret_cast<uintptr_t>(&create) || keysHidden()) return;
    Pad unused;
    if (g_heldBack && lastPad(unused)) return;   // still held; without new readings there is nothing to wait for
    exchange(g_create, reinterpret_cast<uintptr_t>(&create), reinterpret_cast<uintptr_t>(g_realCreate));
}

bool atStep(uintptr_t gameBase) {
    if (g_stepped || !pad_step::install(gameBase, pass)) return g_stepped;
    g_asyncKey = reinterpret_cast<AsyncKeyFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState"));
    g_front = reinterpret_cast<FrontFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetForegroundWindow"));
    const uintptr_t code = pad_step::giver(gameBase), port = code ? moduleOf(code) : 0;
    const uintptr_t module = port ? port : reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const bool keys = hideAsyncKeys(module), window = hideFront(module);
    log("input: the controllers are held back where the game reads them%s", keys && window ? ", the keys and the mouse in the port" : keys ? ", with the keys" : "; the keys are not");
    return g_stepped = true;
}

int tablesIn(void* module) { return findTablesGuarded(reinterpret_cast<uintptr_t>(module), nullptr, 0); }

int install() {
    if (g_giver[0] || g_stepped) return g_count;
    const auto alsoFollow = [] {
        if (!g_create && elsewhere(game::input()) && follow(game::input())) log("input: the game asks somebody else; followed through its own object too");
        return g_count.load();
    };
    if (g_count) return alsoFollow();   // the game may not have had its object the last time
    g_asyncKey = reinterpret_cast<AsyncKeyFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState"));
    const std::vector<std::wstring> places = placesToLook();
    HMODULE modules[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)) return 0;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE) && i < 1024 && g_count < kMaxTables; i++) {
        wchar_t path[1024];
        const DWORD length = GetModuleFileNameW(modules[i], path, 1024);
        const bool program = modules[i] == GetModuleHandleW(nullptr);   // its name isn't always true
        if (!length || length >= 1024 || (!program && std::none_of(places.begin(), places.end(), [&](const std::wstring& p) { return _wcsnicmp(path, p.c_str(), p.size()) == 0; }))) continue;
        uintptr_t* found[1];
        const auto base = reinterpret_cast<uintptr_t>(modules[i]);
        if (findTablesGuarded(base, found, 1) != 1) continue;   // none, or not sure which
        uintptr_t* const t = found[0];
        const bool ok = hold(t), keys = hideAsyncKeys(base);
        log("input: %ls: %s%s", std::filesystem::path(path).filename().c_str(), ok ? "held back while the store is open" : "could not be changed", keys ? ", with its mouse buttons and hotkeys" : "");
    }
    if (g_count && stepIn(game::inputCreate())) log("input: the game is the program itself; its controllers are held back by way of GameInput");
    if (g_count) return alsoFollow();
    if (follow(game::input())) log("input: found through the game's own object");
    else if (!atStep(game::base())) log("input: no source of the game's input was found; buttons will reach the game behind the store");
    return g_count;
}

bool onPlugin() {
    for (const uintptr_t f : g_giver)
        if (f && hook::inPlugin(reinterpret_cast<const void*>(f))) return true;
    for (int i = 0, n = g_count; i < n; i++)
        for (const void* f : {reinterpret_cast<const void*>(g_tables[i].keyCount), reinterpret_cast<const void*>(g_tables[i].keyState), reinterpret_cast<const void*>(g_tables[i].padState)})
            if (hook::inPlugin(f)) return true;
    return false;
}

void heartbeat() { g_beat = GetTickCount64(); }

void set(bool turnOn) {
    heartbeat();
    if (g_on && !turnOn) g_keysUntil = GetTickCount64() + kQuiet;
    g_on = turnOn;
    if (g_create && turnOn) exchange(g_create, reinterpret_cast<uintptr_t>(g_realCreate), reinterpret_cast<uintptr_t>(&create));
}

bool lastPad(Pad& out) {
    AcquireSRWLockShared(&g_lock);
    out = g_seen;
    const bool fresh = g_seenAt && GetTickCount64() - g_seenAt < 500;
    ReleaseSRWLockShared(&g_lock);
    return fresh;
}
}  // namespace ms::input_block
