#include "game/icon.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "core/log.h"
#include "game/hook.h"
#include "game/memory.h"

// How a texture is made and put where the game looks for it comes from VISE (MIT); see THIRD-PARTY.md.
namespace ms::icon {
namespace {
// ---- the drawing: a shopping bag with an arrow into it, on a field of 32 x 32 ----
struct P { float x, y; };
constexpr float kLine = 1.0f;   // half the width of a line
constexpr P kBag[4] = {{6.8f, 10.4f}, {25.2f, 10.4f}, {26.6f, 25.6f}, {5.4f, 25.6f}};   // its corners are rounded by kRound
constexpr float kRound = 1.4f;
constexpr P kHandle = {16.0f, 8.9f};
constexpr float kHandleRadius = 5.0f;
constexpr P kArrow[3][2] = {{{16, 13.4f}, {16, 22.6f}}, {{11.8f, 18.8f}, {16, 23}}, {{20.2f, 18.8f}, {16, 23}}};

float toLine(P p, P a, P b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}
float toBag(P p) {   // negative inside
    float away = 1e9f;
    bool inside = true;
    for (int i = 0; i < 4; i++) {
        const P a = kBag[i], b = kBag[(i + 1) % 4];
        away = std::min(away, toLine(p, a, b));
        inside = inside && (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) >= 0;
    }
    return (inside ? -away : away) - kRound;
}
float toHandle(P p) {   // half a circle, and straight down to the bag from its ends
    if (p.y < kHandle.y) return std::fabs(std::hypot(p.x - kHandle.x, p.y - kHandle.y) - kHandleRadius);
    const float left = kHandle.x - kHandleRadius, right = kHandle.x + kHandleRadius, end = kBag[0].y - kRound;
    return std::min(toLine(p, {left, kHandle.y}, {left, end}), toLine(p, {right, kHandle.y}, {right, end}));
}
float toArrow(P p) {
    float away = 1e9f;
    for (const auto& line : kArrow) away = std::min(away, toLine(p, line[0], line[1]));
    return away;
}

// ---- the game (Xbox Series 1.0.2.1) ----
constexpr uintptr_t kStore = 0xAB42E88, kStoreKind = 0x61CF7C0;   // where all sets of textures are, by name
constexpr uintptr_t kCreate = 0x34BEB0, kNewSet = 0x1D5A370, kAdd = 0x5C061F0, kRegister = 0x1D5A3E0, kExists = 0x1D5A310,
                    kAllocate = 0x4F97130, kSizeOf = 0x76C770;
constexpr uint8_t kCreateCode[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68};
constexpr uint8_t kNewSetCode[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0xE8};
constexpr uint8_t kAddCode[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x89, 0xCF, 0x89, 0x54, 0x24, 0x24};
constexpr uint8_t kRegisterCode[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCF};
constexpr uint8_t kExistsCode[] = {0x44, 0x8B, 0x91, 0x98, 0x00, 0x00, 0x00, 0x49, 0x89, 0xD0};
constexpr uint8_t kAllocateCode[] = {0xBA, 0x10, 0x00, 0x00, 0x00, 0xE9};
constexpr uint8_t kSizeOfCode[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8B, 0xBC, 0x24};
constexpr uint64_t kGameSet = 0xF12C8D5E71C5119B;   // the menu's icons, and one of them
constexpr uint32_t kGameIcon = 0xEEEF2841, kNoPlace = 0x3FFFFF;
constexpr size_t kSetBytes = 0x40;

// What the game is told about a texture. It reads up to flags13, and refuses these pixels when that has a bit set.
struct About {
    uint16_t width, height, levels = 1;
    uint8_t kind = 1, format = 0x1C;   // R8G8B8A8_UNORM
    uint8_t any8 = 0xFF, any9 = 0, any10 = 1, any11 = 0, flags12 = 0, flags13 = 0, rest[2] = {};
};
static_assert(sizeof(About) == 16);
struct Pixels { const void* at; uint64_t bytes, rest[3] = {}; };

using CreateFn = void* (*)(uint64_t, const About*, uint32_t, uint32_t, const Pixels*, uint32_t, uint8_t, void*, uint64_t, void*);
using NewSetFn = void* (*)(void*);
using AddFn = bool (*)(void*, uint32_t, void*);
using RegisterFn = void (*)(void**, uint32_t*, uint64_t, void*);
using ExistsFn = bool (*)(void*, uint64_t);
using AllocateFn = void* (*)(uint64_t);
using SizeOfFn = void* (*)(float*, uint64_t, uint32_t, uint8_t*, uint8_t*);

struct Game {
    void* store;
    uint64_t storeKind;
    CreateFn create;
    NewSetFn newSet;
    AddFn add;
    RegisterFn put;
    ExistsFn exists;
    AllocateFn allocate;
    SizeOfFn sizeOf;
} g_game;
bool g_on;
int g_made;

// As large as the game's own icon, so the menu lays ours out the same way.
int bestSize() {
    float size[2] = {};
    uint8_t found = 0, loaded = 0;
    g_game.sizeOf(size, kGameSet, kGameIcon, &found, &loaded);
    const int n = static_cast<int>(std::max(size[0], size[1]));
    log("pause row: the game's icon is %d x %d", static_cast<int>(size[0]), static_cast<int>(size[1]));
    return n >= 16 && n <= 256 ? n : 64;
}

const char* make() {   // what went wrong, or null. It runs once, so what was made before a refusal is left to the game
    const int size = bestSize();
    const size_t bytes = size_t(size) * size * 4;
    void* set = g_game.allocate(kSetBytes);
    if (!set) return "no memory";
    g_game.newSet(set);
    for (int i = 0; i < 2; i++) {
        auto* pixels = static_cast<uint8_t*>(malloc(bytes));   // never freed: the game may read it later
        if (!pixels) return "no memory";
        draw(pixels, size, i == 1);
        About about{static_cast<uint16_t>(size), static_cast<uint16_t>(size)};
        Pixels from{pixels, bytes};
        uint8_t extra[0x30] = {};
        void* texture = g_game.create(0, &about, 0, 2, &from, 8, 0, extra, 0, nullptr);
        if (!texture) return "no texture";
        if (!g_game.add(set, kTextures[i], texture)) return "the texture was refused";
    }
    void* store = g_game.store;
    uint32_t place = kNoPlace;
    g_game.put(&store, &place, kSet, set);
    return place == kNoPlace ? "no place for it" : nullptr;
}

bool readyGuarded() {
    __try {
        uint64_t kind;
        if (!memory::read(reinterpret_cast<uintptr_t>(g_game.store), kind) || kind != g_game.storeKind) return false;
        if (g_game.exists(g_game.store, kSet)) return true;
        if (g_made++ == 3) {   // something takes them out each time
            g_on = false;
            return false;
        }
        const char* wrong = make();
        if (!wrong) return true;
        log("pause row: our icon could not be made (%s), the game's is used", wrong);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        log("pause row: our icon could not be made (error %08lX), the game's is used", GetExceptionCode());
    }
    g_on = false;
    return false;
}
}  // namespace

void draw(uint8_t* pixels, int size, bool selected) {
    const float unit = 32.0f / size;
    // The game shows it at half this size or less when the screen isn't 4K, and has no smaller versions of it to choose from.
    const float soft = unit * std::max(1.0f, size / 48.0f);
    const uint8_t colour[2][3] = {{232, 232, 238}, {32, 32, 42}};
    const auto cover = [soft](float away) { return std::clamp(0.5f - away / soft, 0.0f, 1.0f); };
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++, pixels += 4) {
            const P p = {(x + 0.5f) * unit, (y + 0.5f) * unit};
            const float bag = toBag(p), arrow = cover(toArrow(p) - kLine), handle = cover(toHandle(p) - kLine);
            const float shape = selected ? std::max(cover(bag - kLine) * (1 - arrow), handle * cover(-bag))
                                         : std::max({cover(std::fabs(bag) - kLine), arrow, handle});
            memcpy(pixels, colour[selected], 3);   // also where nothing shows, or the edges would get a rim
            pixels[3] = static_cast<uint8_t>(shape * 255 + 0.5f);
        }
}

bool install(uintptr_t base) {
    const auto there = [base](uintptr_t rva, const auto& code) { return hook::callable(base + rva, code, sizeof code); };
    g_on = there(kCreate, kCreateCode) && there(kNewSet, kNewSetCode) && there(kAdd, kAddCode) && there(kRegister, kRegisterCode) &&
           there(kExists, kExistsCode) && there(kAllocate, kAllocateCode) && there(kSizeOf, kSizeOfCode);
    if (g_on) g_game = {reinterpret_cast<void*>(base + kStore), base + kStoreKind,
              reinterpret_cast<CreateFn>(base + kCreate), reinterpret_cast<NewSetFn>(base + kNewSet), reinterpret_cast<AddFn>(base + kAdd),
              reinterpret_cast<RegisterFn>(base + kRegister), reinterpret_cast<ExistsFn>(base + kExists),
              reinterpret_cast<AllocateFn>(base + kAllocate), reinterpret_cast<SizeOfFn>(base + kSizeOf)};
    return g_on;
}

bool ready() { return g_on && readyGuarded(); }
}  // namespace ms::icon
