#include "game/pad.h"
#include <windows.h>
#include <xinput.h>
#include "game/input_block.h"

namespace ms::pad {
namespace {
using GetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
uint32_t g_before;
bool g_fresh;
ui::Move g_move;
constexpr ULONGLONG kAfterKeys = 250;   // ms; the game reads its input a little later than we do
ULONGLONG g_repeatAt, g_askEmptyAt, g_keysAt;
DWORD g_slot = XUSER_MAX_COUNT;

// Straight from XInput, for when the game isn't reading (or in the preview).
bool fromXInput(input_block::Pad& pad) {
    static const auto getState = [] {
        HMODULE m = GetModuleHandleW(L"xinput1_4.dll");
        if (!m) m = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return reinterpret_cast<GetStateFn>(m ? reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState")) : nullptr);
    }();
    if (!getState) return false;
    XINPUT_STATE s{};
    if (g_slot >= XUSER_MAX_COUNT || getState(g_slot, &s) != ERROR_SUCCESS) {
        g_slot = XUSER_MAX_COUNT;
        if (GetTickCount64() < g_askEmptyAt) return false;   // asking about an empty slot is slow
        g_askEmptyAt = GetTickCount64() + 3000;
        for (DWORD i = 0; i < XUSER_MAX_COUNT && g_slot == XUSER_MAX_COUNT; i++)
            if (getState(i, &s) == ERROR_SUCCESS) g_slot = i;
        if (g_slot == XUSER_MAX_COUNT) return false;
    }
    const struct { WORD x; uint32_t ours; } same[] = {
        {XINPUT_GAMEPAD_A, input_block::A}, {XINPUT_GAMEPAD_B, input_block::B}, {XINPUT_GAMEPAD_X, input_block::X}, {XINPUT_GAMEPAD_Y, input_block::Y},
        {XINPUT_GAMEPAD_DPAD_UP, input_block::Up}, {XINPUT_GAMEPAD_DPAD_DOWN, input_block::Down}, {XINPUT_GAMEPAD_DPAD_LEFT, input_block::Left},
        {XINPUT_GAMEPAD_DPAD_RIGHT, input_block::Right}, {XINPUT_GAMEPAD_LEFT_SHOULDER, input_block::LB}, {XINPUT_GAMEPAD_RIGHT_SHOULDER, input_block::RB}};
    pad = {};
    for (const auto& b : same)
        if (s.Gamepad.wButtons & b.x) pad.buttons |= b.ours;
    pad.leftX = s.Gamepad.sThumbLX / 32768.f;
    pad.leftY = s.Gamepad.sThumbLY / 32768.f;
    pad.rightY = s.Gamepad.sThumbRY / 32768.f;
    return true;
}
}  // namespace

void reset() {
    g_fresh = false;
    g_move = ui::Move::None;
    g_keysAt = 0;
}

bool keysDown() {
    for (int key = 1; key < 0xFF; key++)
        if (key != VK_NUMLOCK && key != VK_CAPITAL && key != VK_SCROLL && (key < 0xC3 || key > 0xDA) && (GetAsyncKeyState(key) & 0x8000)) return true;   // C3 to DA: controllers
    return false;
}

bool poll(ui::Input& in, bool keys) {
    if (keys) g_keysAt = GetTickCount64();
    if (g_keysAt && GetTickCount64() - g_keysAt < kAfterKeys) {
        g_fresh = false;   // whatever is down afterwards was down already
        g_move = ui::Move::None;
        return false;
    }
    input_block::Pad p;
    if (!input_block::lastPad(p) && !fromXInput(p)) return false;
    if (!g_fresh) {
        g_fresh = true;
        g_before = p.buttons;
        return false;
    }
    const uint32_t down = p.buttons & ~g_before;
    g_before = p.buttons;
    bool any = false;
    const auto on = [&](uint32_t button, bool& flag) { if (down & button) flag = any = true; };
    on(input_block::A, in.accept);
    on(input_block::B, in.back);
    on(input_block::X, in.extra);
    on(input_block::LB, in.previousTab);
    on(input_block::RB, in.nextTab);

    ui::Move move = ui::Move::None;
    if ((p.buttons & input_block::Up) || p.leftY > 0.6f) move = ui::Move::Up;
    else if ((p.buttons & input_block::Down) || p.leftY < -0.6f) move = ui::Move::Down;
    else if ((p.buttons & input_block::Left) || p.leftX < -0.6f) move = ui::Move::Left;
    else if ((p.buttons & input_block::Right) || p.leftX > 0.6f) move = ui::Move::Right;
    const ULONGLONG now = GetTickCount64();
    if (move != ui::Move::None && (move != g_move || now >= g_repeatAt)) {
        g_repeatAt = now + (move != g_move ? 380 : 90);   // held: a pause first, then quickly on
        in.move = move;
        any = true;
    }
    g_move = move;
    if (any) in.device = ui::Device::Pad;
    return any;
}
}  // namespace ms::pad
