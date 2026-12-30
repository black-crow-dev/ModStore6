#include "game/hook.h"
#include <windows.h>
#include <cstring>
#include <initializer_list>
#include "core/log.h"
#include "game/memory.h"

namespace ms::hook {
namespace {
constexpr size_t kPage = 128;
struct Placed { uintptr_t at; size_t size; uint8_t before[8], after[8]; const void* original; };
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

// Writes 4 or 8 bytes in one go, and only over `before`. Mods start together: a plain write could erase a hook that another
// one placed a moment ago. None of the places we change crosses a cache line, so the game never sees half of it.
bool swap(uintptr_t at, size_t size, const uint8_t* before, const uint8_t* after) {
    void* code = reinterpret_cast<void*>(at);
    DWORD old;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool written = false;
    __try {
        if (size == 4) {
            LONG from, to;
            memcpy(&from, before, 4);
            memcpy(&to, after, 4);
            written = InterlockedCompareExchange(static_cast<volatile LONG*>(code), to, from) == from;
        } else {
            LONG64 from, to;
            memcpy(&from, before, 8);
            memcpy(&to, after, 8);
            written = InterlockedCompareExchange64(static_cast<volatile LONG64*>(code), to, from) == from;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {   // another mod put the page's protection back in between
    }
    VirtualProtect(code, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, size);
    return written;
}

// The distance of a jump or call that ends at `next`; false when it is too far for 32 bits.
bool distance(uintptr_t next, const void* to, uint8_t* out) {
    const int64_t away = reinterpret_cast<intptr_t>(to) - static_cast<int64_t>(next);
    if (away > INT32_MAX || away < INT32_MIN) return false;
    const int32_t near32 = static_cast<int32_t>(away);
    memcpy(out, &near32, 4);
    return true;
}

bool sameModule(uintptr_t a, uintptr_t b) {
    MEMORY_BASIC_INFORMATION x, y;
    return VirtualQuery(reinterpret_cast<void*>(a), &x, sizeof x) && VirtualQuery(reinterpret_cast<void*>(b), &y, sizeof y) && x.AllocationBase == y.AllocationBase;
}

bool place(uintptr_t at, size_t size, const uint8_t* before, const uint8_t* after, const void* original) {
    if (!swap(at, size, before, after)) return false;
    if (g_count < 16) {
        Placed& p = g_placed[g_count++];
        p = {at, size, {}, {}, original};
        memcpy(p.before, before, size);
        memcpy(p.after, after, size);
    }
    return true;
}

Result branch(uint8_t opcode, uintptr_t at, uintptr_t usual, void* detour, void** original) {
    for (int attempt = 0; attempt < 20; attempt++) {
        uint8_t seen[5];
        int32_t away;
        if (!memory::copy(seen, at, sizeof seen) || seen[0] != opcode) return Result::Unexpected;
        memcpy(&away, seen + 1, 4);
        const uintptr_t to = at + 5 + away;
        if (to != usual && sameModule(at, to)) return Result::Unexpected;   // another build of the game

        uint8_t* page = allocateNear(at);
        if (!page) return Result::Failed;
        jumpFar(page, reinterpret_cast<uintptr_t>(detour));
        FlushInstructionCache(GetCurrentProcess(), page, kPage);
        *original = reinterpret_cast<void*>(to);
        uint8_t after[4];
        if (distance(at + 5, page, after) && place(at + 1, 4, seen + 1, after, *original)) {
            if (to != usual) log("hook: the call at %p was already another mod's; it is made after ours", reinterpret_cast<void*>(at));
            return Result::Installed;
        }
        VirtualFree(page, 0, MEM_RELEASE);   // nothing points here
        Sleep(1);
    }
    return Result::Failed;
}
}  // namespace

Result call(uintptr_t at, uintptr_t usual, void* detour, void** original) { return branch(0xE8, at, usual, detour, original); }
Result lastJump(uintptr_t at, uintptr_t usual, void* detour, void** original) { return branch(0xE9, at, usual, detour, original); }

Result inside(uintptr_t at, const uint8_t (&code)[8], void (*visit)(void*)) {
    // Keeps every register that a function may change, calls `visit`, and goes on.
    static const uint8_t save[] = {0x48, 0x83, 0xEC, 0x60,           // sub rsp, 60h
                                   0x48, 0x89, 0x44, 0x24, 0x20,     // mov [rsp+20h], rax
                                   0x48, 0x89, 0x4C, 0x24, 0x28,     // rcx
                                   0x48, 0x89, 0x54, 0x24, 0x30,     // rdx
                                   0x4C, 0x89, 0x44, 0x24, 0x38,     // r8
                                   0x4C, 0x89, 0x4C, 0x24, 0x40,     // r9
                                   0x4C, 0x89, 0x54, 0x24, 0x48,     // r10
                                   0x4C, 0x89, 0x5C, 0x24, 0x50,     // r11
                                   0x48, 0x89, 0xF9, 0x48, 0xB8};    // mov rcx, rdi; mov rax, the address that follows
    static const uint8_t restore[] = {0xFF, 0xD0,                    // call rax
                                      0x48, 0x8B, 0x44, 0x24, 0x20, 0x48, 0x8B, 0x4C, 0x24, 0x28, 0x48, 0x8B, 0x54, 0x24, 0x30,
                                      0x4C, 0x8B, 0x44, 0x24, 0x38, 0x4C, 0x8B, 0x4C, 0x24, 0x40, 0x4C, 0x8B, 0x54, 0x24, 0x48,
                                      0x4C, 0x8B, 0x5C, 0x24, 0x50, 0x48, 0x83, 0xC4, 0x60};
    static_assert(sizeof save + 8 + sizeof restore + 8 + 14 <= kPage);
    for (int attempt = 0; attempt < 20; attempt++) {
        uint8_t seen[14];
        if (!memory::copy(seen, at, sizeof seen)) return Result::Unexpected;
        const bool stock = memcmp(seen, code, 8) == 0;
        const uintptr_t other = stock ? 0 : jumpTarget(at, seen);
        if (!stock && !other) return Result::Unexpected;

        uint8_t* page = allocateNear(at);
        if (!page) return Result::Failed;
        uint8_t* p = page;
        const auto add = [&p](const void* bytes, size_t n) { memcpy(p, bytes, n); p += n; };
        add(save, sizeof save);
        add(&visit, 8);
        add(restore, sizeof restore);
        if (stock) {
            add(seen, 8);
            jumpFar(p, at + 8);
        } else {
            jumpFar(p, other);
        }
        FlushInstructionCache(GetCurrentProcess(), page, kPage);
        uint8_t after[8];
        memcpy(after, seen, 8);
        after[0] = 0xE9;
        if (distance(at + 5, page, after + 1) && place(at, 8, seen, after, reinterpret_cast<void*>(other))) {
            if (other) log("hook: %p was already hooked by another mod; it goes on after ours", reinterpret_cast<void*>(at));
            return Result::Installed;
        }
        VirtualFree(page, 0, MEM_RELEASE);
        Sleep(1);
    }
    return Result::Failed;
}

bool callable(uintptr_t at, const uint8_t* code, size_t size) {
    uint8_t seen[16];
    return size <= sizeof seen && memory::copy(seen, at, sizeof seen) && (memcmp(seen, code, size) == 0 || jumpTarget(at, seen));
}

uintptr_t leadsTo(uintptr_t at) {
    uint8_t seen[14];
    return memory::copy(seen, at, sizeof seen) ? jumpTarget(at, seen) : 0;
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
        if (!memory::copy(is, p.at, p.size) || memcmp(is, p.before, p.size) != 0) continue;
        log("hook: %p had been taken out; %s", reinterpret_cast<void*>(p.at), swap(p.at, p.size, p.before, p.after) ? "it is back" : "it can't be put back");
    }
}
}  // namespace ms::hook
