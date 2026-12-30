#include "ui/window.h"
#include <windowsx.h>

namespace ms::ui {
namespace {
constexpr wchar_t kClass[] = L"ModStoreWindow";
HINSTANCE module() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, kClass, &m);
    return m;
}
bool held(int key) { return (GetKeyState(key) & 0x8000) != 0; }
LONG_PTR style(HWND w) { return GetWindowLongPtrW(w, GWL_EXSTYLE); }
RECT inside(HWND w) {
    RECT r{};
    GetClientRect(w, &r);
    MapWindowPoints(w, nullptr, reinterpret_cast<POINT*>(&r), 2);
    return r;
}
// The biggest visible window of this process that `fits`, ours aside.
HWND biggest(bool (*fits)(HWND, HWND), HWND game) {
    struct Find { bool (*fits)(HWND, HWND); HWND game, best; LONG area; } find{fits, game};
    EnumWindows([](HWND w, LPARAM to) -> BOOL {
        auto& f = *reinterpret_cast<Find*>(to);
        DWORD process = 0;
        GetWindowThreadProcessId(w, &process);
        wchar_t name[32] = L"";
        RECT r;
        GetClassNameW(w, name, 32);
        if (process != GetCurrentProcessId() || !IsWindowVisible(w) || !wcscmp(name, kClass) || !GetClientRect(w, &r)) return TRUE;
        if (r.right * r.bottom > f.area && f.fits(w, f.game)) { f.best = w; f.area = r.right * r.bottom; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&find));
    return find.best;
}
}  // namespace

HWND gameWindow() {
    const HWND game = biggest([](HWND w, HWND) { return !(style(w) & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT)); }, nullptr);
    return game ? game : biggest([](HWND, HWND) { return true; }, nullptr);
}
HWND blackBehind(HWND game) {
    return biggest([](HWND w, HWND game) {
        const RECT a = inside(w), b = inside(game);
        return w != game && (style(w) & WS_EX_NOACTIVATE) && !(style(w) & (WS_EX_TRANSPARENT | WS_EX_LAYERED))
            && a.left <= b.left && a.top <= b.top && a.right >= b.right && a.bottom >= b.bottom;
    }, game);
}

bool Window::open(HWND game, int width, int height) {
    WNDCLASSEXW c{sizeof c};
    c.lpfnWndProc = handle;
    c.hInstance = module();
    c.lpszClassName = kClass;
    RegisterClassExW(&c);   // again is harmless
    m_game = game;
    if (game) {
        m_behind = blackBehind(game);
        m_window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kClass, L"Mod Store", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, module(), this);
        if (!m_window) return false;
        follow();
    } else {
        RECT r{0, 0, width, height};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        m_window = CreateWindowExW(0, kClass, L"Mod Store", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                                   nullptr, nullptr, module(), this);
        if (!m_window) return false;
        ShowWindow(m_window, SW_SHOW);
        m_shown = true;
        GetClientRect(m_window, &r);
        m_w = r.right;
        m_h = r.bottom;
    }
    GetCursorPos(&m_pointer);
    return true;
}

void Window::close() {
    if (!m_window) return;
    const bool front = GetForegroundWindow() == m_window;
    if (front && m_game) SetForegroundWindow(m_game);   // before ours goes, or Windows would pick another program
    DestroyWindow(m_window);
    m_window = nullptr;
}

// Stays exactly over the game's picture and the black beside it, and steps aside when the player goes to another program.
void Window::follow() {
    DWORD process = 0;
    const HWND front = GetForegroundWindow();
    GetWindowThreadProcessId(front, &process);
    if (!IsWindow(m_game)) {
        m_closing = true;
        return;
    }
    if ((front && process != GetCurrentProcessId()) || IsIconic(m_game)) {
        if (m_shown) ShowWindow(m_window, SW_HIDE);
        m_shown = false;
        return;
    }
    const HWND under = m_behind && IsWindowVisible(m_behind) ? m_behind : m_game;
    RECT r, now;
    POINT corner{};
    GetClientRect(under, &r);
    ClientToScreen(under, &corner);
    GetWindowRect(m_window, &now);
    if (r.right < 1 || r.bottom < 1) return;
    if (!m_shown || now.left != corner.x || now.top != corner.y || r.right != m_w || r.bottom != m_h) {
        m_w = r.right;
        m_h = r.bottom;
        SetWindowPos(m_window, HWND_TOPMOST, corner.x, corner.y, m_w, m_h, SWP_SHOWWINDOW | SWP_NOCOPYBITS);
        m_shown = m_changed = true;
    }
    if (front == m_game || front == m_behind || !front) {
        ClipCursor(nullptr);
        SetForegroundWindow(m_window);
        SetFocus(m_window);
    }
}

void Window::pump(Input& input) {
    m_input = &input;
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        // Straight to us: a mod may have put itself in front of our window, taking it for the game's, and would act on the mouse too.
        if (m.hwnd == m_window) on(m.message, m.wParam, m.lParam);
        else DispatchMessageW(&m);
    }
    if (m_game && !m_closing) follow();
    POINT at = m_pointer;
    ScreenToClient(m_window, &at);
    input.x = static_cast<float>(at.x);   // pixels; the caller turns them into units
    input.y = static_cast<float>(at.y);
    m_input = nullptr;
}

bool Window::changed() {
    const bool was = m_changed;
    m_changed = false;
    return was;
}

void Window::show(const Canvas& canvas) {
    m_canvas = &canvas;
    if (HDC to = GetDC(m_window)) {
        BitBlt(to, 0, 0, canvas.pixelWidth(), canvas.pixelHeight(), canvas.dc(), 0, 0, SRCCOPY);
        ReleaseDC(m_window, to);
    }
}

void Window::pointer(bool visible) {
    if (visible == m_pointerVisible) return;
    m_pointerVisible = visible;
    SetCursor(visible ? LoadCursorW(nullptr, IDC_ARROW) : nullptr);
}

LRESULT CALLBACK Window::handle(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, w, l);
    if (message == WM_NCCREATE) self->m_window = window;
    return self->on(message, w, l);
}

LRESULT Window::on(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_CLOSE: m_closing = true; return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        if (!m_game && w != SIZE_MINIMIZED) { m_w = GET_X_LPARAM(l); m_h = GET_Y_LPARAM(l); }
        m_changed = true;
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT p;
        HDC to = BeginPaint(m_window, &p);
        if (m_canvas) BitBlt(to, 0, 0, m_canvas->pixelWidth(), m_canvas->pixelHeight(), m_canvas->dc(), 0, 0, SRCCOPY);
        EndPaint(m_window, &p);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(l) != HTCLIENT) break;
        SetCursor(m_pointerVisible ? LoadCursorW(nullptr, IDC_ARROW) : nullptr);
        return TRUE;
    default: break;
    }
    if (Input* in = m_input) {
        if ((message >= WM_KEYFIRST && message <= WM_KEYLAST) || (message > WM_MOUSEMOVE && message <= WM_MOUSELAST && message != WM_MOUSEWHEEL)) in->keys = true;
        const auto mouse = [&] { in->device = Device::Mouse; GetCursorPos(&m_pointer); };
        const auto move = [&](Move to) { in->move = to; in->device = Device::Keyboard; };
        switch (message) {
        case WM_MOUSEMOVE: {
            POINT now;
            GetCursorPos(&now);
            if (now.x == m_pointer.x && now.y == m_pointer.y) return 0;   // Windows also says so when nothing moved
            m_pointer = now;
            in->moved = true;
            in->device = Device::Mouse;
            return 0;
        }
        case WM_LBUTTONDOWN: SetCapture(m_window); mouse(); in->pressed = in->held = true; return 0;
        case WM_LBUTTONUP: ReleaseCapture(); mouse(); in->released = true; in->held = false; return 0;
        case WM_XBUTTONUP: mouse(); in->back = GET_XBUTTON_WPARAM(w) == XBUTTON1; return TRUE;
        case WM_MOUSEWHEEL: mouse(); in->wheel -= GET_WHEEL_DELTA_WPARAM(w) / static_cast<float>(WHEEL_DELTA); return 0;
        case WM_KEYDOWN: {
            const bool again = (l & (1 << 30)) != 0;
            switch (w) {
            case VK_UP: move(Move::Up); return 0;
            case VK_DOWN: move(Move::Down); return 0;
            case VK_LEFT: move(Move::Left); return 0;
            case VK_RIGHT: move(Move::Right); return 0;
            case VK_RETURN: if (!again) { in->accept = true; in->device = Device::Keyboard; } return 0;
            case VK_ESCAPE: if (!again) { in->back = true; in->device = Device::Keyboard; } return 0;
            case VK_BACK: if (!again) { in->erase = true; in->device = Device::Keyboard; } return 0;
            case VK_PRIOR: in->previousTab = true; in->device = Device::Keyboard; return 0;
            case VK_NEXT: in->nextTab = true; in->device = Device::Keyboard; return 0;
            case VK_TAB: (held(VK_SHIFT) ? in->previousTab : in->nextTab) = true; in->device = Device::Keyboard; return 0;
            case VK_DELETE: in->typed += L'\x7F'; in->device = Device::Keyboard; return 0;
            case 'A': if (held(VK_CONTROL)) { in->selectAll = true; in->device = Device::Keyboard; } return 0;
            case 'F': if (held(VK_CONTROL)) { in->extra = true; in->device = Device::Keyboard; } return 0;
            case 'V':
                if (held(VK_CONTROL) && OpenClipboard(m_window)) {
                    if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
                        if (auto* text = static_cast<const wchar_t*>(GlobalLock(data))) {
                            for (int i = 0; text[i] && i < 200; i++)
                                if (text[i] >= L' ') in->typed += text[i];
                            GlobalUnlock(data);
                        }
                    CloseClipboard();
                }
                return 0;
            default: return 0;
            }
        }
        case WM_CHAR:
            if (w == L'\b' || (w >= L' ' && w != 127)) in->typed += static_cast<wchar_t>(w);
            return 0;
        default: break;
        }
    }
    return DefWindowProcW(m_window, message, w, l);
}
}  // namespace ms::ui
