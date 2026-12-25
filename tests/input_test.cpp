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
