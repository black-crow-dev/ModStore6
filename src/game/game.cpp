#include "game/game.h"
#include <windows.h>
#include "core/log.h"
#include "game/memory.h"

namespace ms::game {
namespace {
// The build is told by its PE header, not by code bytes: Vodka and other mods patch code while the game starts, and a check
// of a patched function would fail for the whole run (it happened to Vice Patch, HexAbyss/vice-patch issue 58).
// TEQUILA's native version adds two sections at the end and says so in the header, so the image may be bigger, never smaller.
constexpr uint32_t kTimeStamp = 1794606036, kImageSize = 0xB06D000;

// The HUD's screen manager: a table of components sorted by name hash, 16 bytes an entry.
constexpr uintptr_t kHudManager = 0x0999ABD8, kHudVisible = 0x04DF8430;
constexpr uint32_t kPauseMenu = 0x01C46AD2;

constexpr uintptr_t kGameInput = 0x09AB15E8;   // filled in by the game when it first asks for input
constexpr uintptr_t kInputCreate = 0x06793F10;   // its import of GameInputCreate, by number

uintptr_t g_base;

bool isGame(uintptr_t at) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    return memory::read(at, dos) && dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0 && dos.e_lfanew < 0x1000 &&
           memory::read(at + dos.e_lfanew, nt) && nt.Signature == IMAGE_NT_SIGNATURE &&
           nt.FileHeader.TimeDateStamp == kTimeStamp && nt.OptionalHeader.SizeOfImage >= kImageSize;
}

// The port can have copies of the game's file in memory too, with the same header. Only the one that runs has its addresses set
// to where it is, so a few places that hold one of its functions are compared. One of them may have been changed by a mod.
constexpr uintptr_t kHoldVisible[] = {0x061B0278, 0x061BC478, 0x061BC978};
bool runsAt(uintptr_t at) {
    int right = 0;
    for (const uintptr_t place : kHoldVisible) {
        uint64_t is;
        right += memory::read(at + place, is) && is == at + kHudVisible;
    }
    return right >= 2;
}

uintptr_t component(uint32_t hash) {
    uint64_t manager, entries;
    uint16_t count;
    if (!memory::read(g_base + kHudManager, manager) || !memory::plausible(manager) || !memory::read(manager + 0x20, entries) ||
        !memory::plausible(entries) || !memory::read(manager + 0x28, count) || count > 4096)
        return 0;
    for (size_t low = 0, high = count; low < high;) {
        const size_t middle = low + (high - low) / 2;
        uint32_t here;
        if (!memory::read(entries + middle * 16, here)) return 0;
        if (here == hash) {
            uint64_t found;
            return memory::read(entries + middle * 16 + 8, found) && memory::plausible(found) ? found : 0;
        }
        if (here < hash) low = middle + 1; else high = middle;
    }
    return 0;
}
}  // namespace

uintptr_t base() { return g_base; }

uintptr_t find() {
    // The ports map the game themselves, so it isn't in the list of modules: look at the start of every allocation. Some put
    // code of their own right before the game, in the same allocation, so also where a part of one starts, and 64 KB into it.
    constexpr uintptr_t kStep = 0x10000;   // Windows gives out addresses in such steps
    MEMORY_BASIC_INFORMATION info;
    for (uintptr_t at = 0x10000; at < 0x7FFFFFFE0000 && VirtualQuery(reinterpret_cast<void*>(at), &info, sizeof info);
         at = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize) {
        const auto start = reinterpret_cast<uintptr_t>(info.BaseAddress);
        if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || start % kStep) continue;
        const bool second = info.AllocationBase == info.BaseAddress && info.RegionSize > kStep;
        if (isGame(start) && runsAt(start)) return start;
        if (second && isGame(start + kStep) && runsAt(start + kStep)) return start + kStep;
    }
    return 0;
}
bool attach() {
    if (!g_base && (g_base = find()) != 0) log("game: Xbox Series 1.0.2.1 found at %p", reinterpret_cast<void*>(g_base));
    return g_base != 0;
}

void* input() {
    uint64_t object;
    return g_base && memory::read(g_base + kGameInput, object) && memory::plausible(object) ? reinterpret_cast<void*>(object) : nullptr;
}

uintptr_t* inputCreate() {
    const bool program = g_base && g_base == reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    return program ? reinterpret_cast<uintptr_t*>(g_base + kInputCreate) : nullptr;
}

bool pauseMenuOpen() {
    if (!g_base) return false;
    const uintptr_t menu = component(kPauseMenu);
    uint64_t table, visible;
    uint32_t bits;
    uint16_t hidden;
    uint8_t state;
    if (!menu || !memory::read(menu, table) || !memory::plausible(table) || !memory::read(table + 0x28, visible) ||
        visible != g_base + kHudVisible || !memory::read(menu + 0x34, bits) || !memory::read(menu + 0x38, hidden) ||
        !memory::read(menu + 0x3A, state))
        return false;
    return state == 2 && !hidden && ((bits & 2) || !(bits & 1));   // the game's own test
}
}  // namespace ms::game
