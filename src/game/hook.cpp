#include "game/hook.h"
#include <windows.h>
#include <cstring>
#include <initializer_list>
#include "core/log.h"
#include "game/memory.h"

namespace ms::hook {
namespace {
constexpr size_t kPage = 64, kTrampoline = 16;
struct Placed { uintptr_t target; const uint8_t* island; uint8_t before[8]; const void* original; };
Placed g_placed[16];
int g_count;

// A little executable memory within a 32-bit jump of `target`.
uint8_t* allocateNear(uintptr_t target) {
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    const uintptr_t step = system.dwAllocationGranularity;
    const uintptr_t start = target & ~(step - 1);
    for (uintptr_t away = step; away < 0x70000000; away += step)
        for (const uintptr_t at : {start + away, start - away}) {
            if (at > start + 0x70000000 && at > start) continue;   // below zero
            if (void* got = VirtualAlloc(reinterpret_cast<void*>(at), kPage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
                return static_cast<uint8_t*>(got);
        }
    return nullptr;
}

void jumpFar(uint8_t* at, uintptr_t to) {   // jmp [rip+0], then the address
    static const uint8_t jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(at, jump, 6);
    memcpy(at + 6, &to, 8);
}

bool isFarJump(const uint8_t* b) { return b[0] == 0xFF && b[1] == 0x25 && !b[2] && !b[3] && !b[4] && !b[5]; }

// Where a jump that another mod wrote at `at` leads, 0 when `head` is no jump. A relay close to the game is followed once.
uintptr_t jumpTarget(uintptr_t at, const uint8_t* head) {
    uintptr_t to = 0;
    if (head[0] == 0xE9) {
        int32_t away;
        memcpy(&away, head + 1, 4);
        to = at + 5 + away;
    } else if (isFarJump(head)) {
        memcpy(&to, head + 6, 8);
    } else {
        return 0;
    }
    uint8_t relay[14];
    if (memory::copy(relay, to, sizeof relay) && isFarJump(relay)) memcpy(&to, relay + 6, 8);
    return to;
}

// The jump goes in with one 8-byte write, and only over the bytes in `seen`. Mods start together: a plain write could
// erase a hook that another one placed a moment ago.
bool writeJump(uintptr_t target, const uint8_t* island, const uint8_t* seen) {
    const int64_t away = reinterpret_cast<intptr_t>(island) - static_cast<int64_t>(target + 5);
    if (away > INT32_MAX || away < INT32_MIN) return false;
    uint8_t patch[8];
    memcpy(patch, seen, 8);
    patch[0] = 0xE9;
    const int32_t near32 = static_cast<int32_t>(away);
    memcpy(patch + 1, &near32, 4);
    LONG64 before, after;
    memcpy(&before, seen, 8);
    memcpy(&after, patch, 8);

    void* code = reinterpret_cast<void*>(target);
    DWORD old;
    if (!VirtualProtect(code, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool written = false;
    __try {
        written = InterlockedCompareExchange64(static_cast<volatile LONG64*>(code), after, before) == before;
    } __except (EXCEPTION_EXECUTE_HANDLER) {   // another mod put the page's protection back in between
    }
    VirtualProtect(code, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 8);
    return written;
}
}  // namespace

Result install(uintptr_t target, const uint8_t* code, size_t whole, void* detour, void** original) {
    if (whole < 5 || whole > 16) return Result::Failed;
    for (int attempt = 0; attempt < 20; attempt++) {
        uint8_t seen[16];
        if (!memory::copy(seen, target, sizeof seen)) return Result::Unexpected;
        const bool stock = memcmp(seen, code, 8) == 0;
        const uintptr_t other = stock ? 0 : jumpTarget(target, seen);
        if (!stock && !other) return Result::Unexpected;

        uint8_t* page = allocateNear(target);
        if (!page) return Result::Failed;
        jumpFar(page, reinterpret_cast<uintptr_t>(detour));
        if (stock) {
            memcpy(page + kTrampoline, seen, whole);
            jumpFar(page + kTrampoline + whole, target + whole);
            *original = page + kTrampoline;
        } else {
            *original = reinterpret_cast<void*>(other);
        }
        FlushInstructionCache(GetCurrentProcess(), page, kPage);
        if (writeJump(target, page, seen)) {
            if (g_count < 16) {
                Placed& p = g_placed[g_count++];
                p = {target, page, {}, *original};
                memcpy(p.before, seen, 8);
            }
            if (other) log("hook: %p was already hooked by another mod; it is called after ours", reinterpret_cast<void*>(target));
            return Result::Installed;
        }
        VirtualFree(page, 0, MEM_RELEASE);   // nothing points here
        Sleep(1);
    }
    return Result::Failed;
}

bool inPlugin(const void* code) {
    HMODULE m = nullptr;
    wchar_t path[1024];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(code), &m)) return false;
    const DWORD n = GetModuleFileNameW(m, path, 1024);
    return n > 4 && n < 1024 && _wcsicmp(path + n - 4, L".asi") == 0;
}
bool onPlugin() {
    for (int i = 0; i < g_count; i++)
        if (inPlugin(g_placed[i].original)) return true;
    return false;
}
void repair() {
    for (int i = 0; i < g_count; i++) {
        uint8_t is[8];
        const Placed& p = g_placed[i];
        // The bytes from before ours: a mod that had hooked after us put back what it thought was there.
        if (!memory::copy(is, p.target, 8) || memcmp(is, p.before, 8) != 0) continue;
        log("hook: %p had been taken out; %s", reinterpret_cast<void*>(p.target), writeJump(p.target, p.island, is) ? "it is back" : "it can't be put back");
    }
}
}  // namespace ms::hook
