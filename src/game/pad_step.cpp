#include "game/pad_step.h"
#include <windows.h>
#include <cmath>
#include <cstring>
#include "core/log.h"
#include "game/hook.h"

namespace ms::pad_step {
namespace {
// The game (Xbox Series 1.0.2.1): the only call to the step, and what it does for one controller.
constexpr uintptr_t kStep = 0x7A40F0, kStepCall = 0xA1C281, kReadOne = 0x7A4150;
constexpr uintptr_t kPads[] = {0x9AB1CE0, 0x9AB2190, 0x9AB2640, 0x9AB2AF0};
// A controller, as the step leaves it. A button is a bit and a pressure of its own; the first two pressures are the triggers.
struct State { uint32_t buttons, before; float leftX, leftDown, rightX, rightDown, pressure[16]; };
constexpr size_t kState = 0x30;
constexpr struct { int bit; uint32_t button; } kButtons[] = {
    {2, input_block::LB}, {3, input_block::RB}, {4, input_block::Y}, {5, input_block::B}, {6, input_block::A}, {7, input_block::X}, {8, input_block::View},
    {9, 0x1000}, {10, 0x2000}, {11, input_block::Menu}, {12, input_block::Up}, {13, input_block::Right}, {14, input_block::Down}, {15, input_block::Left}};

uintptr_t g_base;
void (*g_step)();
bool (*g_pass)(input_block::Pad&);
bool g_off;

State& state(uintptr_t pad) { return *reinterpret_cast<State*>(g_base + pad + kState); }
void further(float& of, float value) { if (std::fabs(value) > std::fabs(of)) of = value; }

void look() {
    input_block::Pad all{};
    for (const uintptr_t pad : kPads) {
        const State& s = state(pad);
        for (const auto& b : kButtons)
            if (s.buttons & (1u << b.bit)) all.buttons |= b.button;
        further(all.leftTrigger, s.pressure[0]);
        further(all.rightTrigger, s.pressure[1]);
        further(all.leftX, s.leftX);
        further(all.leftY, -s.leftDown);
        further(all.rightX, s.rightX);
        further(all.rightY, -s.rightDown);
    }
    const uint32_t were = all.buttons;
    const bool everything = g_pass(all);
    for (const uintptr_t pad : kPads) {
        State& s = state(pad);
        if (everything) {
            const uint32_t before = s.before;
            s = {};
            s.before = before;
            continue;
        }
        for (const auto& b : kButtons)
            if (were & ~all.buttons & b.button) {
                s.buttons &= ~(1u << b.bit);
                s.pressure[b.bit] = 0;
            }
    }
}
void step() {
    g_step();
    if (g_off) return;
    __try { look(); }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        g_off = true;
        log("input: a fault while looking at the controllers; they are left alone until the game restarts");
    }
}
}  // namespace

bool install(uintptr_t gameBase, bool (*pass)(input_block::Pad&)) {
    if (g_step) return true;
    if (!gameBase) return false;
    g_base = gameBase;
    g_pass = pass;
    return hook::call(gameBase + kStepCall, gameBase + kStep, reinterpret_cast<void*>(&step), reinterpret_cast<void**>(&g_step)) == hook::Result::Installed;
}

uintptr_t giver(uintptr_t gameBase) { return gameBase ? hook::leadsTo(gameBase + kReadOne) : 0; }
}  // namespace ms::pad_step
