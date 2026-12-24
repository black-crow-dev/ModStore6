#include <windows.h>
#include <cstring>
#include <string>
#include "game/game.h"
#include "game/hook.h"
#include "game/input_block.h"
#include "game/pause_row.h"
#include "game/text.h"
#include "test.h"

using namespace ms;

namespace {
// mov eax, ecx; add eax, 1; nop; nop; nop; ret
constexpr uint8_t kCode[] = {0x89, 0xC8, 0x83, 0xC0, 0x01, 0x90, 0x90, 0x90, 0xC3};
using Fn = int (*)(int);
uint8_t* function() {
    auto* p = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    memcpy(p, kCode, sizeof kCode);
    return p;
}
Fn g_first, g_second;
int first(int x) { return g_first(x) * 10; }
int second(int x) { return g_second(x) + 1000; }
}

TEST("a function is hooked, and hooked again on top of the first") {
    uint8_t* code = function();
    const uintptr_t at = reinterpret_cast<uintptr_t>(code);
    const Fn call = reinterpret_cast<Fn>(code);
    CHECK(call(4) == 5);
    CHECK(hook::install(at, kCode, 5, reinterpret_cast<void*>(&first), reinterpret_cast<void**>(&g_first)) == hook::Result::Installed);
    CHECK(call(4) == 50);
    CHECK(hook::install(at, kCode, 5, reinterpret_cast<void*>(&second), reinterpret_cast<void**>(&g_second)) == hook::Result::Installed);
    CHECK(call(4) == 1050);   // both run
}

TEST("unknown code is not touched") {
    uint8_t* code = function();
    code[0] = 0x31;
    void* original = nullptr;
    CHECK(hook::install(reinterpret_cast<uintptr_t>(code), kCode, 5, reinterpret_cast<void*>(&first), &original) == hook::Result::Unexpected);
    CHECK(code[0] == 0x31 && !original);
}

TEST("every hook fits the player's game file, alone and after another mod") {
    if (test::gamePath.empty()) return;
    // Nothing in it runs. Only this process sees the patched code; the file stays as it is.
    HMODULE image = LoadLibraryExW(test::gamePath.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(image != nullptr);
    if (!image) return;
    const auto base = reinterpret_cast<uintptr_t>(image);
    const uint8_t route[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48};
    void* theirs = nullptr;
    CHECK(hook::install(base + 0x22BEE30, route, 7, reinterpret_cast<void*>(&first), &theirs) == hook::Result::Installed);
    CHECK(pause_row::install(base, [] {}) == pause_row::State::Ready);
    for (const uintptr_t rva : {0x37580D0, 0x57E5AB0, 0x22BEE30, 0x4062610}) CHECK(*reinterpret_cast<uint8_t*>(base + rva) == 0xE9);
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
