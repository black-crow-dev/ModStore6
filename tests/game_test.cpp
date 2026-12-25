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

TEST("the game is found behind code that a port puts before it") {
    for (const DWORD protect : {PAGE_READWRITE, PAGE_READONLY}) {   // one region with that code, or a part of its own
        auto* at = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x30000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        IMAGE_DOS_HEADER dos{};
        dos.e_magic = IMAGE_DOS_SIGNATURE;
        dos.e_lfanew = 0x100;
        IMAGE_NT_HEADERS64 nt{};
        nt.Signature = IMAGE_NT_SIGNATURE;
        nt.FileHeader.TimeDateStamp = 1794606036;
        nt.OptionalHeader.SizeOfImage = 0xB06D000;
        memcpy(at + 0x10000, &dos, sizeof dos);
        memcpy(at + 0x10100, &nt, sizeof nt);
        DWORD old;
        VirtualProtect(at + 0x10000, 0x1000, protect, &old);
        CHECK(ms::game::find() == reinterpret_cast<uintptr_t>(at) + 0x10000);
        VirtualFree(at, 0, MEM_RELEASE);
    }
    CHECK(ms::game::find() == 0 && !ms::game::input());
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
