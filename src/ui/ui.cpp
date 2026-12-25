#include "ui/ui.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include "ui/theme.h"

namespace ms::ui {
using namespace theme;

Id id(std::string_view name, uint64_t part) {
    Id h = 14695981039346656037ull ^ part * 0x9E3779B97F4A7C15ull;
    for (const char c : name) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h ? h : 1;
}

void Ui::begin(const Input& input) {
    in = input;
    m_items.clear();
    m_again = false;
    m_enabled = true;
    m_hover = 0;
    m_first = 0;
    m_scroll = 0;
    if (in.pressed) m_down = 0;
}

bool Ui::item(Id id, const Rect& r) {
    if (!m_enabled) return false;
    m_items.push_back({id, r, m_scroll});
    const bool visible = !m_scroll || m_scrolls[m_scroll].view.has(in.x, in.y);
    const bool over = in.device == Device::Mouse && visible && r.has(in.x, in.y);
    if (over) m_hover = id;
    if (over && in.pressed) m_down = id;
    if (over && in.released && m_down == id) {
        m_focus = id;
        return true;
    }
    return in.accept && m_focus == id;
}

bool Ui::lit(Id id) const { return m_enabled && (in.device == Device::Mouse ? m_hover == id : m_focus == id); }

void Ui::ring(Id id, const Rect& r, float radius) {
    if (m_enabled && m_focus == id && in.device != Device::Mouse) c.outline(r.inset(-5), kAccent, 3, radius + 5);
}

float Ui::scroll(Id id, const Rect& view, float contentHeight) {
    Scroll& s = m_scrolls[id];
    s.view = view;
    s.height = contentHeight;
    if (m_enabled && in.wheel != 0 && view.has(in.x, in.y)) s.target += in.wheel * 130;
    s.target = std::clamp(s.target, 0.f, std::max(0.f, contentHeight - view.h));
    s.at += (s.target - s.at) * 0.35f;
    if (std::abs(s.target - s.at) < 0.6f) s.at = s.target;
    else m_again = true;
    m_scroll = id;
    c.clip(view);
    return -s.at;
}

void Ui::endScroll() {
    c.unclip();
    const Scroll& s = m_scrolls[m_scroll];
    if (s.height > s.view.h + 1) {   // how far down the list is
        const float tall = std::max(48.f, s.view.h * s.view.h / s.height);
        c.fill({s.view.right() - 6, s.view.y + (s.view.h - tall) * s.at / (s.height - s.view.h), 6, tall}, kLine, 3);
    }
    m_scroll = 0;
}

void Ui::reveal(const Item& item) {
    if (!item.scroll) return;
    Scroll& s = m_scrolls[item.scroll];
    const float top = item.r.y - s.view.y + s.at, bottom = top + item.r.h, room = 40;   // its place in the whole list
    if (top - room < s.target) s.target = top - room;
    else if (bottom + room > s.target + s.view.h) s.target = bottom + room - s.view.h;
    s.target = std::clamp(s.target, 0.f, std::max(0.f, s.height - s.view.h));
    m_again = true;
}

// The nearest item in the direction of the move; being in line counts for more than being near.
void Ui::moveFocus() {
    const auto now = std::find_if(m_items.begin(), m_items.end(), [this](const Item& i) { return i.id == m_focus; });
    if (now == m_items.end()) return;
    // Where things will be once the lists stop moving, so quick presses don't get lost.
    const auto place = [this](const Item& i) {
        if (!i.scroll) return i.r;
        const Scroll& s = m_scrolls[i.scroll];
        return i.r.moved(0, s.at - s.target);
    };
    const Rect a = place(*now);
    const Item* best = nullptr;
    float least = 1e9f;
    const bool sideways = in.move == Move::Left || in.move == Move::Right;
    if (now->scroll && !sideways) {   // going back up through a long text, up to the item it hangs under
        Scroll& s = m_scrolls[now->scroll];
        if (in.move == Move::Up && a.bottom() < s.view.y) {
            s.target = std::max(0.f, s.target - 260);
            m_again = true;
            return;
        }
    }
    for (const bool strict : {true, false}) {
    for (const Item& i : m_items) {
        if (i.id == m_focus || (!strict && i.scroll == now->scroll)) continue;
        const Rect b = place(i);
        float along = 0, aside = 0;
        if (in.move == Move::Up) along = a.y - b.bottom();
        if (in.move == Move::Down) along = b.y - a.bottom();
        if (in.move == Move::Left) along = a.x - b.right();
        if (in.move == Move::Right) along = b.x - a.right();
        if (along < -4) continue;
        if (in.move == Move::Down && now->scroll && i.scroll != now->scroll && (b.x > a.right() || a.x > b.right())) continue;   // beside, not below
        if (sideways) aside = std::max({0.f, b.y - a.bottom(), a.y - b.bottom()}) * 3 + (b.midY() < a.y || b.midY() > a.bottom() ? 20 : 0);
        else aside = std::max({0.f, b.x - a.right(), a.x - b.right()}) + std::abs(b.x - a.x) * 0.05f;
        if (strict && sideways && std::max(b.y - a.bottom(), a.y - b.bottom()) > 0) continue;   // left and right stay in the row...
        const float score = std::max(0.f, along) + aside + (i.scroll == now->scroll ? 0 : 5000);   // first within the same list
        if (score < least) {
            least = score;
            best = &i;
        }
    }
    if (best || !sideways) break;   // ...unless there is only something beside the list
    }
    if (now->scroll && in.move == Move::Down && (!best || best->scroll != now->scroll)) {   // nothing more to choose, but more to read
        Scroll& s = m_scrolls[now->scroll];
        const float most = std::max(0.f, s.height - s.view.h);
        if (s.target < most) {
            s.target = std::min(most, s.target + 260);
            m_again = true;
            return;
        }
    }
    if (best) {
        m_focus = best->id;
        reveal(*best);
        m_again = true;
    }
}

void Ui::end() {
    const auto find = [this] { return std::find_if(m_items.begin(), m_items.end(), [this](const Item& i) { return i.id == m_focus; }); };
    auto now = find();
    if (std::none_of(m_items.begin(), m_items.end(), [this](const Item& i) { return i.id == m_first; })) m_first = 0;   // a page may name a button it doesn't have
    if (in.move != Move::None || in.accept || (in.device == Device::Mouse && m_hover)) m_given = false;
    if (m_given && m_first && m_focus != m_first) now = m_items.end();   // the page has got its content now
    if (now == m_items.end() && !m_items.empty()) {
        m_given = true;
        m_focus = m_first ? m_first : m_items.front().id;
        now = find();
        if (now == m_items.end()) m_focus = m_items.front().id;
        if (in.device != Device::Mouse) m_again = true;
    } else if (in.move != Move::None) {
        moveFocus();
    } else if (m_reveal && now != m_items.end()) {
        reveal(*now);
    }
    m_reveal = false;
    if (in.released) m_down = 0;
    // The next step with the arrows starts from where the pointer was.
    if (in.device == Device::Mouse && m_hover) m_focus = m_hover;
}

float Ui::buttonWidth(const std::string& label, bool icon) {
    return c.measure(label, {.size = 20, .weight = 600}).w + 56 + (icon ? 32 : 0);
}

bool Ui::button(Id id, const Rect& r, const std::string& label, bool primary, const char* icon) {
    const bool chosen = item(id, r);
    const bool on = lit(id);
    const float round = std::min(r.h / 2, 12.f);
    c.fill(r, primary ? (on ? kAccentHover : kAccent) : (on ? kCardHover : kCard), round);
    if (!primary) c.outline(r, kLine, 1, round);
    ring(id, r, round);
    const Color ink = primary ? kOnAccent : kText;
    const float words = c.measure(label, {.size = 20, .weight = 600}).w, sign = icon ? 32.f : 0.f;
    float x = r.midX() - (words + sign) / 2;
    if (icon) {
        c.text({x, r.y, 24, r.h}, icon, {.size = 20, .color = ink, .middle = true, .icon = true});
        x += sign;
    }
    c.text({x, r.y, r.right() - x - 8, r.h}, label, {.size = 20, .color = ink, .weight = 600, .middle = true});
    return chosen;
}
}  // namespace ms::ui
