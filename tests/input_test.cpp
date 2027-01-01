#include <windows.h>
#include <string>
#include "core/strings.h"
#include "core/text.h"
#include "game/input_block.h"
#include "test.h"
#include "ui/ui.h"

using namespace ms;

namespace {
// The shape of Vodka's table, with functions of our own behind it. It has to stand in the program's read-only data.
void* nothing(void*) { return nullptr; }
template <int N> uint32_t used(void*) { return N + 100; }   // all different, or the linker makes them one
bool g_keyDown;
input_block::Pad g_pad;
uint32_t count(void*) { return g_keyDown ? 1 : 0; }
uint32_t state(void*, uint32_t, void*) { return g_keyDown ? 2 : 0; }
bool pad(void*, input_block::Pad* out) { *out = g_pad; return true; }
#define F(x) reinterpret_cast<const void*>(&x)
extern const void* const kTable[25] = {
    F(used<0>), F(used<1>), F(used<2>), F(used<3>), F(used<4>), F(used<5>), F(used<6>), F(nothing), F(nothing), F(nothing), F(nothing), F(nothing), F(nothing),
    F(nothing), F(count), F(state), F(nothing), F(nothing), F(nothing), F(nothing), F(nothing), F(nothing), F(pad), F(nothing), F(nothing)};
struct Reading { const void* const volatile* table; } g_reading = {kTable};
uint32_t keysNow() { return reinterpret_cast<uint32_t (*)(void*)>(const_cast<const void*>(g_reading.table[14]))(&g_reading); }
input_block::Pad padNow() {
    input_block::Pad p{};
    reinterpret_cast<bool (*)(void*, input_block::Pad*)>(const_cast<const void*>(g_reading.table[22]))(&g_reading, &p);
    return p;
}
}  // namespace

namespace ms::fake {
void padSays(const input_block::Pad& pad) {
    input_block::install();
    g_pad = pad;
    input_block::set(true);
    padNow();
    input_block::set(false);
}
}

TEST("the game gets no input while the store is open, and the store still sees the controller") {
    CHECK(input_block::tablesIn(GetModuleHandleW(nullptr)) == 1);
    CHECK(input_block::install() == 1);
    g_keyDown = true;
    g_pad = {input_block::A, 0, 0, 0.5f, 0, 0, 0};
    CHECK(keysNow() == 1 && padNow().buttons == input_block::A);
    input_block::set(true);
    CHECK(keysNow() == 0 && padNow().buttons == 0 && padNow().leftX == 0);
    input_block::Pad seen{};
    CHECK(input_block::lastPad(seen) && seen.buttons == input_block::A && seen.leftX == 0.5f);
    input_block::set(false);
    CHECK(padNow().buttons == 0);          // the button that closed the store is still held
    CHECK(keysNow() == 0);
    g_pad.buttons = 0;
    padNow();
    g_pad.buttons = input_block::A;
    CHECK(padNow().buttons == input_block::A);
    Sleep(260);
    CHECK(keysNow() == 1);
}

namespace {
// A port that gives the game its controllers itself, and asks for a reading only when `g_create` isn't its own any more.
long createInput(void** out) { *out = &g_reading; return 0; }
uintptr_t g_create = reinterpret_cast<uintptr_t>(&createInput);
input_block::Pad portGives() {
    if (g_create == reinterpret_cast<uintptr_t>(&createInput)) return g_pad;
    void* object = nullptr;
    return reinterpret_cast<long (*)(void**)>(g_create)(&object) == 0 && object == &g_reading ? padNow() : input_block::Pad{~0u};
}
}  // namespace

TEST("a port that gives the game its controllers itself asks us while the store is open, and only then") {
    const uintptr_t own = g_create;
    input_block::install();
    CHECK(!input_block::stepIn(nullptr));
    uintptr_t wrong = 0x10;
    CHECK(!input_block::stepIn(&wrong));
    uintptr_t windows = reinterpret_cast<uintptr_t>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount64"));
    CHECK(!input_block::stepIn(&windows));       // not the port's: a mod answers there
    CHECK(input_block::stepIn(&g_create) && !input_block::stepIn(&g_create));
    CHECK(g_create == own);
    g_pad = {input_block::B, 0, 0, 0, 0.75f, 0, 0};
    CHECK(portGives().buttons == input_block::B);
    input_block::set(true);
    CHECK(g_create != own);
    const input_block::Pad given = portGives();
    input_block::Pad seen{};
    CHECK(given.buttons == 0 && given.leftY == 0 && input_block::lastPad(seen) && seen.buttons == input_block::B && seen.leftY == 0.75f);
    input_block::set(false);
    Sleep(260);
    CHECK(portGives().buttons == 0);             // B closed the store and is still held
    input_block::settle();
    CHECK(g_create != own);
    g_pad.buttons = 0;
    portGives();
    input_block::settle();
    CHECK(g_create == own);
    g_pad.buttons = input_block::B;
    CHECK(portGives().buttons == input_block::B);
    // A controller that is taken away while a button is held: no reading comes any more.
    input_block::set(true);
    portGives();
    input_block::set(false);
    Sleep(600);
    input_block::settle();
    CHECK(g_create == own);
    // Somebody else's answer stays.
    input_block::set(true);
    const uintptr_t ours = g_create;
    g_create = windows;
    input_block::set(false);
    Sleep(260);
    input_block::settle();
    CHECK(ours != own && g_create == windows);
    g_create = own;
    g_pad.buttons = 0;
    padNow();
}

namespace {
// A port whose readings don't have the known shape: every function is one of its own.
bool g_otherDown;
template <int N> uint32_t other(void*) { return N + 500; }
uint32_t otherCount(void*) { return g_otherDown ? 1 : 0; }
uint32_t otherState(void*, uint32_t, void*) { return g_otherDown ? 3 : 0; }
bool otherPad(void*, input_block::Pad* out) { *out = {input_block::B, 0, 0, 0, 0, 0, 0}; return true; }
extern const void* const kOther[25] = {
    F(other<0>), F(other<1>), F(other<2>), F(other<3>), F(other<4>), F(other<5>), F(other<6>), F(other<7>), F(other<8>), F(other<9>), F(other<10>), F(other<11>), F(other<12>),
    F(other<13>), F(otherCount), F(otherState), F(other<16>), F(other<17>), F(other<18>), F(other<19>), F(other<20>), F(other<21>), F(otherPad), F(other<23>), F(other<24>)};
Reading g_other = {kOther};
long give(void*, uint32_t kind, void*, void** out) { if (!kind) return static_cast<long>(0x838A0003); *out = &g_other; return 0; }
long beside(void*, void*, uint32_t, void*, void** out) { *out = nullptr; return static_cast<long>(0x838A0003); }
long before(void*, void*, uint32_t, void*, void** out) { *out = &g_other; return 1; }
extern const void* const kInput[7] = {F(other<30>), F(other<31>), F(other<32>), F(other<33>), F(give), F(beside), F(before)};
struct Input { const void* const volatile* table; } g_input = {kInput};
}  // namespace

TEST("a source that was found is not taken for the one the game asks when that is somebody else's") {
    input_block::install();   // a table of this program is held
    CHECK(!input_block::elsewhere(nullptr) && !input_block::elsewhere(&g_input));
    const void* theirs[7];
    for (const void*& f : theirs) f = reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount64"));
    const void* const* port = theirs;
    CHECK(input_block::elsewhere(&port));
    theirs[4] = F(give);      // the object is somebody else's, but one that is held answers
    CHECK(!input_block::elsewhere(&port));
}

TEST("a port that answers in another shape is reached through the game's own object") {
    input_block::install();   // the first test did, unless this one runs without it
    CHECK(!input_block::follow(nullptr));
    uint64_t nowhere = 0x10;
    CHECK(!input_block::follow(&nowhere));
    CHECK(input_block::follow(&g_input) && !input_block::follow(&g_input));
    void* reading = nullptr;
    const auto ask = [&](uint32_t kind) { return reinterpret_cast<long (*)(void*, uint32_t, void*, void**)>(const_cast<const void*>(g_input.table[4]))(&g_input, kind, nullptr, &reading); };
    const auto count = [&] { return reinterpret_cast<uint32_t (*)(void*)>(const_cast<const void*>(g_other.table[14]))(&g_other); };
    g_keyDown = g_otherDown = true;
    CHECK(ask(0) < 0 && !reading);
    CHECK(ask(0x10) == 0 && reading == &g_other && count() == 1);
    const void* const ours = const_cast<const void*>(g_other.table[14]);
    CHECK(ours != F(otherCount) && ask(0x10) == 0 && g_other.table[14] == ours);   // once is enough
    input_block::set(true);
    CHECK(count() == 0 && keysNow() == 0);
    input_block::Pad pad{}, seen{};
    reinterpret_cast<bool (*)(void*, input_block::Pad*)>(const_cast<const void*>(g_other.table[22]))(&g_other, &pad);
    CHECK(pad.buttons == 0 && input_block::lastPad(seen) && seen.buttons == input_block::B);
    input_block::set(false);
    Sleep(260);
    CHECK(count() == 1 && keysNow() == 1);
    CHECK(reinterpret_cast<long (*)(void*, void*, uint32_t, void*, void**)>(const_cast<const void*>(g_input.table[6]))(&g_input, nullptr, 1, nullptr, &reading) == 1);
    g_otherDown = false;
}

namespace {
// As much of the game as reads its controllers: the call, the step it goes to, and the four objects the step fills.
constexpr uintptr_t kCall = 0xA1C281, kStep = 0x7A40F0, kReadOne = 0x7A4150, kPads[] = {0x9AB1CE0, 0x9AB2190, 0x9AB2640, 0x9AB2AF0};
uint8_t* g_game;
uint32_t g_bits[4];
float g_down;
uint32_t& bits(int i) { return *reinterpret_cast<uint32_t*>(g_game + kPads[i] + 0x30); }
float* levels(int i) { return reinterpret_cast<float*>(g_game + kPads[i] + 0x38); }   // two sticks, then a pressure for each button
void portReads() {   // a port without GameInput
    for (int i = 0; i < 4; i++) {
        *reinterpret_cast<uint32_t*>(g_game + kPads[i] + 0x34) = bits(i);
        bits(i) = g_bits[i];
        levels(i)[1] = i == 2 ? g_down : 0;
        for (int b = 0; b < 16; b++) levels(i)[4 + b] = g_bits[i] >> b & 1 ? 1.f : 0.f;
    }
}
void jump(uintptr_t at, const void* to) {
    const uint8_t code[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(g_game + at, code, 6);
    memcpy(g_game + at + 6, &to, 8);
}
void frame() { reinterpret_cast<void (*)()>(g_game + kCall - 4)(); }
}  // namespace

TEST("a port without GameInput: the controllers are held back where the game reads them") {
    input_block::install();   // as above
    g_game = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x9AC0000, MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    for (const uintptr_t page : {0x7A4000, 0xA1C000, 0x9AB1000, 0x9AB2000}) CHECK(VirtualAlloc(g_game + page, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    const uint8_t around[13] = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x6A, 0x7E, 0xD8, 0xFF, 0x48, 0x83, 0xC4, 0x28};   // the game's own bytes
    memcpy(g_game + kCall - 4, around, sizeof around);
    g_game[kCall - 4 + sizeof around] = 0xC3;
    jump(kStep, F(portReads));
    jump(kReadOne, F(portReads));
    frame();
    const HWND inFront = GetForegroundWindow();
    CHECK(!input_block::atStep(0) && input_block::atStep(reinterpret_cast<uintptr_t>(g_game)) && input_block::atStep(0));

    g_bits[1] = 1u << 6 | 1u << 12;   // A and Up, on the second controller
    g_down = 0.5f;
    frame();
    input_block::Pad seen{};
    CHECK(bits(1) == g_bits[1] && levels(1)[4 + 6] == 1.f && levels(2)[1] == 0.5f);
    CHECK(input_block::lastPad(seen) && seen.buttons == (input_block::A | input_block::Up) && seen.leftY == -0.5f);
    input_block::set(true);
    frame();
    CHECK(bits(1) == 0 && levels(1)[4 + 6] == 0 && levels(2)[1] == 0 && !GetForegroundWindow());
    CHECK(input_block::lastPad(seen) && seen.buttons == (input_block::A | input_block::Up) && seen.leftY == -0.5f);
    input_block::set(false);
    g_bits[1] |= 1u << 5;             // A is still held, B is new
    frame();
    CHECK(bits(1) == 1u << 5 && levels(1)[4 + 6] == 0 && levels(1)[4 + 5] == 1.f && levels(2)[1] == 0.5f);
    g_bits[1] = 0;
    frame();
    g_bits[1] = 1u << 6;
    frame();
    CHECK(bits(1) == 1u << 6 && levels(1)[4 + 6] == 1.f);
    Sleep(260);
    CHECK(!inFront || GetForegroundWindow());
    g_bits[1] = 0;
    g_down = 0;
    frame();
}

TEST("texts: accents, case and values") {
    CHECK(lower("Câmera AÇÃO É") == "camera acao e");
    CHECK(narrow(wide("ação 🎮")) == "ação 🎮");
    CHECK(lower("") == "");
    for (const Lang l : {Lang::English, Lang::Portuguese}) {
        setLang(l);
        for (int i = 0; i < static_cast<int>(S::Count); i++) CHECK(*tr(static_cast<S>(i)));
    }
    setLang(Lang::English);
}

TEST("the focus moves to the nearest item and scrolls it into view") {
    ui::Canvas canvas;
    CHECK(canvas.start() && canvas.resize(1920, 1080));
    ui::Ui ui(canvas);
    std::string chosen;
    const auto frame = [&](ui::Move move, bool accept = false) {
        ui::Input in;
        in.device = ui::Device::Pad;
        in.move = move;
        in.accept = accept;
        canvas.begin();
        ui.begin(in);
        if (ui.item(ui::id("top"), {100, 0, 200, 50})) chosen = "top";
        const float dy = ui.scroll(ui::id("list"), {0, 100, 1920, 500}, 3000);
        for (int row = 0; row < 10; row++)
            for (int col = 0; col < 3; col++)
                if (ui.item(ui::id("cell", row * 3 + col), {100.f + col * 300, 100.f + row * 300 + dy, 280, 280})) chosen = std::to_string(row * 3 + col);
        ui.endScroll();
        ui.end();
        canvas.end();
    };
    frame(ui::Move::None);
    CHECK(ui.focused() == ui::id("top"));
    frame(ui::Move::Down);
    CHECK(ui.focused() == ui::id("cell", 0));
    frame(ui::Move::Right);
    frame(ui::Move::Right);
    frame(ui::Move::Right);   // the row ends here
    CHECK(ui.focused() == ui::id("cell", 2));
    for (int i = 0; i < 9; i++) { frame(ui::Move::Down); for (int k = 0; k < 30; k++) frame(ui::Move::None); }
    CHECK(ui.focused() == ui::id("cell", 29));
    frame(ui::Move::None, true);
    CHECK(chosen == "29");
    for (int i = 0; i < 12; i++) frame(ui::Move::Up);
    CHECK(ui.focused() == ui::id("top"));
}

TEST("long texts scroll with the controller, and what stands beside a list can be reached") {
    ui::Canvas canvas;
    CHECK(canvas.start() && canvas.resize(1920, 1080));
    ui::Ui ui(canvas);
    float dy = 0;
    const auto frame = [&](ui::Move move) {
        for (int i = 0; i < 30; i++) {
            ui::Input in;
            in.device = ui::Device::Pad;
            in.move = i ? ui::Move::None : move;
            canvas.begin();
            ui.begin(in);
            dy = ui.scroll(ui::id("text"), {0, 100, 1000, 500}, 1500);
            ui.item(ui::id("picture"), {0, 100 + dy, 900, 300});
            ui.item(ui::id("next picture"), {0, 420 + dy, 100, 60});
            ui.endScroll();
            ui.item(ui::id("install"), {1100, 200, 200, 50});
            ui.end();
            canvas.end();
        }
    };
    frame(ui::Move::None);
    frame(ui::Move::Down);
    CHECK(ui.focused() == ui::id("next picture") && dy == 0);
    for (int i = 0; i < 6; i++) frame(ui::Move::Down);
    CHECK(ui.focused() == ui::id("next picture") && dy == -1000);
    for (int i = 0; i < 4; i++) frame(ui::Move::Up);
    CHECK(dy == 0);
    frame(ui::Move::Down);
    frame(ui::Move::Right);   // not beside this one, but the only thing there is
    CHECK(ui.focused() == ui::id("install"));
}
