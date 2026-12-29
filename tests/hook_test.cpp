#include <windows.h>
#include <cstring>
#include <string>
#include <vector>
#include "game/game.h"
#include "game/hook.h"
#include "game/icon.h"
#include "game/input_block.h"
#include "game/pause_row.h"
#include "game/text.h"
#include "test.h"

using namespace ms;

namespace {
// int outer(int x) { return inner(x); }, and inner: mov eax, ecx; add eax, 1; ret
constexpr uint8_t kOuter[] = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3};
constexpr uint8_t kInner[] = {0x89, 0xC8, 0x83, 0xC0, 0x01, 0xC3};
constexpr size_t kCallAt = 4, kInnerAt = 0x20;
// push rdi; sub rsp, 20h; mov rdi, rcx; [lea rax, [rcx+rdx]; add rax, r8; nop]; add rax, r9; add rsp, 20h; pop rdi; ret
constexpr uint8_t kLong[] = {0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCF, 0x48, 0x8D, 0x04, 0x11, 0x4C, 0x01, 0xC0, 0x90,
                             0x4C, 0x01, 0xC8, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xC3};
constexpr uint8_t kMiddle[8] = {0x48, 0x8D, 0x04, 0x11, 0x4C, 0x01, 0xC0, 0x90};
constexpr size_t kMiddleAt = 8;
uint8_t* memory() { return static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)); }

using Fn = int (*)(int);
using LongFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
Fn g_first, g_second;
int first(int x) { return g_first(x) * 10; }
int second(int x) { return g_second(x) + 1000; }
uint64_t g_saw[2];
// Writes over the registers a function may change, as any real one does.
__declspec(noinline) void spoil(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { static volatile uint64_t sink; sink = a * b + c * d; }
void sawFirst(void* rdi) { spoil(1, 2, 3, 4); g_saw[0] = reinterpret_cast<uint64_t>(rdi); }
void sawSecond(void* rdi) { spoil(5, 6, 7, 8); g_saw[1] = reinterpret_cast<uint64_t>(rdi); }
}

TEST("a call is taken over, twice, and the function itself stays as it was") {
    uint8_t* code = memory();
    memcpy(code, kOuter, sizeof kOuter);
    memcpy(code + kInnerAt, kInner, sizeof kInner);
    const uintptr_t at = reinterpret_cast<uintptr_t>(code);
    const Fn outer = reinterpret_cast<Fn>(code);
    CHECK(outer(4) == 5);
    CHECK(hook::call(at + kCallAt, at + kInnerAt, reinterpret_cast<void*>(&first), reinterpret_cast<void**>(&g_first)) == hook::Result::Installed);
    CHECK(outer(4) == 50);
    CHECK(hook::call(at + kCallAt, at + kInnerAt, reinterpret_cast<void*>(&second), reinterpret_cast<void**>(&g_second)) == hook::Result::Installed);
    CHECK(outer(4) == 1050);   // both run
    CHECK(memcmp(code + kInnerAt, kInner, sizeof kInner) == 0);
    CHECK(hook::callable(at + kInnerAt, kInner, sizeof kInner));
    // A mod that comes later and changes the start of the function is called too.
    const uint8_t theirs[] = {0xB8, 7, 0, 0, 0, 0xC3};   // mov eax, 7; ret
    memcpy(code + kInnerAt, theirs, sizeof theirs);
    CHECK(outer(4) == 1070);
    CHECK(!hook::callable(at + kInnerAt, kInner, sizeof kInner));
}

TEST("the jump that a function ends with is taken over") {
    uint8_t* code = memory();
    const uint8_t passes[] = {0x90, 0xE9, 0x1A, 0, 0, 0};   // nop; jmp inner
    memcpy(code, passes, sizeof passes);
    memcpy(code + kInnerAt, kInner, sizeof kInner);
    const uintptr_t at = reinterpret_cast<uintptr_t>(code);
    const Fn outer = reinterpret_cast<Fn>(code);
    void* original = nullptr;
    CHECK(outer(4) == 5);
    CHECK(hook::call(at + 1, at + kInnerAt, reinterpret_cast<void*>(&first), &original) == hook::Result::Unexpected);   // a jump is no call
    CHECK(hook::lastJump(at + 1, at + kInnerAt, reinterpret_cast<void*>(&first), reinterpret_cast<void**>(&g_first)) == hook::Result::Installed);
    CHECK(outer(4) == 50 && code[0] == 0x90 && memcmp(code + kInnerAt, kInner, sizeof kInner) == 0);
}

TEST("a place inside a function is taken over, twice, and every register is kept") {
    uint8_t* code = memory();
    memcpy(code, kLong, sizeof kLong);
    const uintptr_t at = reinterpret_cast<uintptr_t>(code);
    const LongFn sum = reinterpret_cast<LongFn>(code);
    CHECK(sum(1000, 200, 30, 4) == 1234);
    CHECK(hook::inside(at + kMiddleAt, kMiddle, &sawFirst) == hook::Result::Installed);
    CHECK(sum(1000, 200, 30, 4) == 1234 && g_saw[0] == 1000 && g_saw[1] == 0);
    CHECK(hook::inside(at + kMiddleAt, kMiddle, &sawSecond) == hook::Result::Installed);
    CHECK(sum(5000, 200, 30, 4) == 5234 && g_saw[0] == 5000 && g_saw[1] == 5000);
    CHECK(memcmp(code, kLong, kMiddleAt) == 0);
}

TEST("unknown code is not touched") {
    uint8_t* code = memory();
    memcpy(code, kOuter, sizeof kOuter);
    const uintptr_t at = reinterpret_cast<uintptr_t>(code);
    void* original = nullptr;
    CHECK(hook::call(at, at + kInnerAt, reinterpret_cast<void*>(&first), &original) == hook::Result::Unexpected);             // no call there
    CHECK(hook::call(at + kCallAt, at + 0x40, reinterpret_cast<void*>(&first), &original) == hook::Result::Unexpected);       // it goes elsewhere
    CHECK(hook::inside(at, kMiddle, &sawFirst) == hook::Result::Unexpected);
    CHECK(memcmp(code, kOuter, sizeof kOuter) == 0 && !original);
}

TEST("every hook fits the player's game file, and leaves what other mods look at") {
    if (test::gamePath.empty()) return;
    // Nothing in it runs. Only this process sees the patched code; the file stays as it is.
    HMODULE image = LoadLibraryExW(test::gamePath.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(image != nullptr);
    if (!image) return;
    const auto base = reinterpret_cast<uintptr_t>(image);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER& text = *IMAGE_FIRST_SECTION(nt);
    const auto* code = reinterpret_cast<const uint8_t*>(base + text.VirtualAddress);
    const std::vector<uint8_t> before(code, code + text.Misc.VirtualSize);
    CHECK(pause_row::install(base, [] {}) == pause_row::State::Ready);
    CHECK(icon::install(base));   // it finds the functions that make our icon, and changes nothing
    // The six places that changed, and nothing else in the game's code.
    std::vector<uintptr_t> places;
    for (size_t i = 0; i < before.size(); i++)
        if (code[i] != before[i]) {
            const uintptr_t rva = text.VirtualAddress + i;
            if (places.empty() || rva > places.back() + 8) places.push_back(rva);
        }
    CHECK(places.size() == 6);
    for (const uintptr_t start : {0x37580D0, 0x57E5AB0, 0x22BEE30, 0x4062610, 0x40786E0, 0x4FB59E0, 0x593240, 0x44FDF0, 0xC80C60, 0x22BF000})
        for (const uintptr_t changed : places) CHECK(changed < start || changed >= start + 48);
    // A call's distance and the 8 bytes inside the reader are each written in one go, which only works inside a cache line.
    for (const uintptr_t rva : places) CHECK(rva % 64 <= (rva == 0x4062643 ? 56u : 60u));
    // Where the controllers are read, for ports without GameInput: the call, and the four objects in the order they are read.
    const auto far32 = [&](uintptr_t rva) { int32_t v; memcpy(&v, reinterpret_cast<const void*>(base + rva), 4); return rva + 4 + v; };
    CHECK(*reinterpret_cast<const uint8_t*>(base + 0xA1C281) == 0xE8 && far32(0xA1C282) == 0x7A40F0 && 0xA1C282 % 64 <= 60);
    CHECK(far32(0x7A40FE) == 0x9AB1CE0 && far32(0x7A4111) == 0x9AB2190 && far32(0x7A4124) == 0x9AB2640 && far32(0x7A4137) == 0x9AB2AF0);
    CHECK(!hook::leadsTo(base + 0x7A4150));   // the game's own; a port that has its own puts a jump here
}

TEST("the source of the game's input is found in the player's own Vodka and mods") {
    if (test::gamePath.empty()) return;
    // Beside the game file there may be a vodka folder; every module of it that should have a source has exactly one.
    const std::wstring folder = test::gamePath.substr(0, test::gamePath.find_last_of(L"\\/") + 1) + L"vodka\\";
    for (const wchar_t* name : {L"vodka.exe", L"mods\\native_input.dll"})
        if (HMODULE m = LoadLibraryExW((folder + name).c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES)) {
            CHECK(input_block::tablesIn(m) == 1);
            printf("  looked at %ls\n", name);
        }
}
