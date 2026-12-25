#include <windows.h>
#include "game/input_block.h"
#include "game/pad.h"
#include "screens/store.h"
#include "store/list.h"
#include "test.h"
#include "ui/ui.h"

using namespace ms;

namespace ms::fake { void padSays(const input_block::Pad& pad); }   // input_test.cpp: as Vodka tells the game

TEST("keys that Vodka turns into controller buttons don't press them in the store") {
    const auto poll = [](uint32_t buttons, bool keys, float y = 0) {
        fake::padSays({buttons, 0, 0, 0, y, 0, 0});
        ui::Input in;
        pad::poll(in, keys);
        return in;
    };
    pad::reset();
    poll(0, false);
    CHECK(poll(input_block::B, false).back);          // a real controller
    poll(0, false);
    CHECK(!poll(input_block::B, true).back);          // Backspace
    CHECK(!poll(input_block::B, false).back);         // let go, but the game hasn't noticed yet
    CHECK(poll(0, true, 1).move == ui::Move::None);   // W
    Sleep(270);
    CHECK(!poll(input_block::B, false).back);         // what is down when it ends was down already
    poll(0, false);
    CHECK(poll(input_block::B, false).back);          // the controller again
    poll(0, false);
}
