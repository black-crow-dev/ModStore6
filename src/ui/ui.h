// The parts screens are made of. A screen is one function that draws itself and asks "was this pressed?" as it goes; nothing
// is kept between two drawings except which item has the focus and how far each list is scrolled.
#pragma once
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "ui/canvas.h"

namespace ms::ui {
enum class Device { Mouse, Keyboard, Pad };
enum class Move { None, Up, Down, Left, Right };

// What the player did since the last drawing.
struct Input {
    float x = -1, y = -1;          // the pointer
    bool moved = false, pressed = false, released = false, held = false;
    float wheel = 0;               // notches, down is positive
    Move move = Move::None;
    bool accept = false, back = false, previousTab = false, nextTab = false, extra = false;   // extra: X, or Ctrl+F
    std::wstring typed;            // text, with \b for a deleted letter and \x7F for the Delete key
    bool selectAll = false;        // Ctrl+A
    bool erase = false;            // Backspace went down, not held: "back" wherever nothing is being typed
    bool keys = false;             // something happened on the keyboard or a mouse button
    Device device = Device::Mouse;
};

using Id = uint64_t;
Id id(std::string_view name, uint64_t part = 0);

class Ui {
public:
    explicit Ui(Canvas& canvas) : c(canvas) {}
    void begin(const Input& input);
    void end();                    // moves the focus; `again()` says whether something is still moving
    bool again() const { return m_again; }
    void redraw() { m_again = true; }

    // An item the player can choose. True when it was, in this drawing.
    bool item(Id id, const Rect& r);
    bool lit(Id id) const;         // the focus is on it, or the pointer over it
    void ring(Id id, const Rect& r, float radius);   // the mark of the focus, for keyboard and controller
    void focus(Id id) { m_focus = id; m_reveal = true; m_given = false; }
    Id focused() const { return m_focus; }
    void firstFocus(Id id) { m_first = id; }          // where the focus goes when it has no place
    void enable(bool on) { m_enabled = on; }          // off: items are drawn but can't be chosen (behind a dialog)

    // A list that scrolls up and down. Draw between the two calls, with everything moved by the returned amount.
    float scroll(Id id, const Rect& view, float contentHeight);
    void endScroll();
    void toTop(Id id) { m_scrolls.erase(id); }

    bool button(Id id, const Rect& r, const std::string& label, bool primary = false, const char* icon = nullptr);
    float buttonWidth(const std::string& label, bool icon = false);

    Canvas& c;
    Input in;

private:
    struct Item { Id id; Rect r; Id scroll; };
    struct Scroll { Rect view; float height = 0, at = 0, target = 0; };
    void moveFocus();
    void reveal(const Item& item);

    std::vector<Item> m_items;
    std::unordered_map<Id, Scroll> m_scrolls;
    Id m_focus = 0, m_first = 0, m_hover = 0, m_down = 0, m_scroll = 0;
    bool m_again = false, m_enabled = true, m_reveal = false;
    bool m_given = false;   // the focus was placed by us and the player hasn't moved it yet
};
}  // namespace ms::ui
