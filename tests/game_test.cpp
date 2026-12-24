#include <windows.h>
#include "game/game.h"
#include "game/memory.h"
#include "test.h"

TEST("a bad address is refused, not a crash") {
    int value = 0;
    CHECK(!ms::memory::read(0x10, value));
    CHECK(!ms::memory::read(0x00007FFFFFFF0000, value));
    void* page = VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD old;
    VirtualProtect(static_cast<char*>(page) + 4096, 4096, PAGE_NOACCESS, &old);
    char bytes[16];
    CHECK(ms::memory::copy(bytes, reinterpret_cast<uintptr_t>(page) + 4080, 16));
    CHECK(!ms::memory::copy(bytes, reinterpret_cast<uintptr_t>(page) + 4088, 16));   // runs into the closed page
    VirtualFree(page, 0, MEM_RELEASE);
}

TEST("nothing happens without the game") {
    CHECK(!ms::game::attach());
    CHECK(ms::game::base() == 0);
    CHECK(!ms::game::pauseMenuOpen());
}

TEST("the player's game file is recognised") {
    if (test::gamePath.empty()) return;
    // Mapped as an image and nothing else: no code of it runs.
    HMODULE image = LoadLibraryExW(test::gamePath.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(image != nullptr);
    CHECK(ms::game::attach());
    CHECK(ms::game::base() == reinterpret_cast<uintptr_t>(image));
    CHECK(!ms::game::pauseMenuOpen());
}
