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
    CHECK(!ms::game::inputCreate());
}

namespace {
// As much of the game as it is recognised by: the header, and the places that hold one of its functions.
struct Copy {
    static constexpr size_t kSize = 0x6200000;
    uint8_t* at;
    explicit Copy(size_t before = 0) : at(static_cast<uint8_t*>(VirtualAlloc(nullptr, before + kSize, MEM_RESERVE, PAGE_READWRITE)) + before), m_before(before) {
        VirtualAlloc(at - before, before + 0x20000, MEM_COMMIT, PAGE_READWRITE);
        VirtualAlloc(at + 0x61B0000, 0x10000, MEM_COMMIT, PAGE_READWRITE);
        IMAGE_DOS_HEADER dos{};
        dos.e_magic = IMAGE_DOS_SIGNATURE;
        dos.e_lfanew = 0x100;
        IMAGE_NT_HEADERS64 nt{};
        nt.Signature = IMAGE_NT_SIGNATURE;
        nt.FileHeader.TimeDateStamp = 1794606036;
        nt.OptionalHeader.SizeOfImage = 0xB06D000;
        memcpy(at, &dos, sizeof dos);
        memcpy(at + 0x100, &nt, sizeof nt);
    }
    ~Copy() { VirtualFree(at - m_before, 0, MEM_RELEASE); }
    void runsAt(uintptr_t where, int right = 3) {
        for (const size_t place : {0x61B0278, 0x61BC478, 0x61BC978}) {
            const uint64_t value = right-- > 0 ? where + 0x4DF8430 : 1;
            memcpy(at + place, &value, sizeof value);
        }
    }
    void sized(uint32_t size) { reinterpret_cast<IMAGE_NT_HEADERS64*>(at + 0x100)->OptionalHeader.SizeOfImage = size; }
    uintptr_t address() const { return reinterpret_cast<uintptr_t>(at); }
private:
    size_t m_before;
};
}  // namespace

TEST("the game is found behind code that a port puts before it") {
    for (const DWORD protect : {PAGE_READWRITE, PAGE_READONLY}) {   // one region with that code, or a part of its own
        Copy game(0x10000);
        game.runsAt(game.address());
        DWORD old;
        VirtualProtect(game.at, 0x1000, protect, &old);
        CHECK(ms::game::find() == game.address());
    }
    CHECK(ms::game::find() == 0 && !ms::game::input());
}

TEST("a copy of the game's file is not taken for the game") {
    Copy file, other, unset;
    file.runsAt(0x140000000);          // as on the disk
    other.runsAt(file.address());      // of a game that runs elsewhere
    CHECK(ms::game::find() == 0);
    Copy game;
    game.runsAt(game.address(), 2);    // a mod changed one of the places
    CHECK(ms::game::find() == game.address());
    game.runsAt(game.address(), 1);
    CHECK(ms::game::find() == 0);
}

TEST("the game is found when a port has added to its end") {
    Copy game;
    game.runsAt(game.address());
    game.sized(0xB06D000 + 0x9000);
    CHECK(ms::game::find() == game.address());
    game.sized(0xB06C000);
    CHECK(ms::game::find() == 0);
}

TEST("the player's game file is recognised") {
    if (test::gamePath.empty()) return;
    Copy file;                         // found first, because it is at a lower address
    file.runsAt(0x140000000);
    // Mapped as an image and nothing else: no code of it runs.
    HMODULE image = LoadLibraryExW(test::gamePath.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(image != nullptr);
    CHECK(ms::game::attach());
    CHECK(ms::game::base() == reinterpret_cast<uintptr_t>(image));
    CHECK(!ms::game::inputCreate());   // it isn't the program here
    // Where the store expects the import of GameInputCreate, which is number 1 of its library. Nothing has filled it in.
    const auto* at = reinterpret_cast<const uint8_t*>(image);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(at + reinterpret_cast<const IMAGE_DOS_HEADER*>(at)->e_lfanew);
    int found = 0;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(at + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress); d->Name; d++)
        if (_stricmp(reinterpret_cast<const char*>(at + d->Name), "gameinput.dll") == 0)
            found += d->FirstThunk == 0x6793F10 && *reinterpret_cast<const uint64_t*>(at + d->FirstThunk) == (IMAGE_ORDINAL_FLAG64 | 1);
    CHECK(found == 1);
    CHECK(!ms::game::pauseMenuOpen());
}
