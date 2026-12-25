// Search, with the same filters and orders wherever a list of mods is shown. A controller gets keys on the screen.
#include <algorithm>
#include "screens/pages.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
constexpr size_t kLongest = 60;

// A key of the on-screen keyboard.
bool key(Ui& ui, Id me, const Rect& r, const std::string& label, bool icon = false) {
    const bool chosen = ui.item(me, r);
    ui.c.fill(r, ui.lit(me) ? kCardHover : kCard, 8);
    ui.ring(me, r, 8);
    ui.c.text(r, label, {.size = icon ? 20.f : 22.f, .color = kText, .weight = icon ? 400 : 600, .align = Align::Center, .middle = true, .icon = icon});
    return chosen;
}

float keyboard(Ui& ui, SearchState& q, float x, float y) {   // its height
    constexpr const char* rows[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm.+'"};
    constexpr float size = 62, step = 70;
    if (ui.focused() == 0) ui.firstFocus(id("key", 'q'));
    for (int r = 0; r < 4; r++)
        for (int i = 0; rows[r][i]; i++)
            if (key(ui, id("key", static_cast<unsigned char>(rows[r][i])), {x + i * step, y + r * step, size, size}, std::string(1, rows[r][i])) && q.text.size() < kLongest)
                q.text += rows[r][i];
    const float right = x + 10 * step;
    if (key(ui, id("erase"), {right, y, 150, size}, "\uE750", true) && !q.text.empty()) q.text.pop_back();
    if (key(ui, id("space"), {right, y + step, 150, size}, tr(S::Space)) && !q.text.empty() && q.text.size() < kLongest) q.text += ' ';
    if (key(ui, id("clear"), {right, y + 2 * step, 150, size}, tr(S::Clear))) q.text.clear();
    if (key(ui, id("done"), {right, y + 3 * step, 150, size}, tr(S::Done))) q.keys = false;
    return 4 * step + 18;
}
}  // namespace

bool toggle(Ui& ui, Id me, float& x, float y, const std::string& label, bool on, const char* icon) {
    const Style words{.size = 17, .color = on ? kOnAccent : kSoft, .weight = 600, .middle = true};
    const float sign = icon ? 26.f : 0.f, w = ui.c.measure(label, words).w + sign + 34;
    const Rect r{x, y, w, 40};
    const bool chosen = ui.item(me, r);
    ui.c.fill(r, on ? (ui.lit(me) ? kAccentHover : kAccent) : (ui.lit(me) ? kCardHover : kCard), 20);
    if (!on) ui.c.outline(r, kLine, 1, 20);
    ui.ring(me, r, 20);
    if (icon) ui.c.text({x + 16, y, 22, 40}, icon, {.size = 16, .color = words.color, .middle = true, .icon = true});
    ui.c.text({x + 17 + sign, y, w, 40}, label, words);
    x += w + 10;
    return chosen;
}

void orders(Ui& ui, float& x, float y, Order& order) {
    constexpr S names[] = {S::Popular, S::New, S::UpdatedShort, S::ByName};
    for (int i = 0; i < 4; i++)
        if (toggle(ui, id("order", i), x, y, tr(names[i]), static_cast<int>(order) == i)) { order = static_cast<Order>(i); ui.redraw(); }
}

void type(std::string& text, const std::wstring& typed) {
    std::wstring all = wide(text);
    for (const wchar_t ch : typed) {
        if (ch != L'\b') { if (all.size() < kLongest) all += ch; continue; }
        if (!all.empty() && all.back() >= 0xDC00 && all.back() < 0xE000) all.pop_back();   // the second half of one sign
        if (!all.empty()) all.pop_back();
    }
    text = narrow(all);
}

std::vector<const Mod*> find(const Catalogue& mods, const SearchState& q) {
    std::vector<std::string> words;
    const std::string text = lower(q.text);
    for (size_t at = 0; at < text.size();) {
        const size_t from = text.find_first_not_of(' ', at);
        if (from == std::string::npos) break;
        at = std::min(text.find(' ', from), text.size());
        words.push_back(text.substr(from, at - from));
    }
    std::vector<const Mod*> out = choose(mods, q.category, q.order);
    std::erase_if(out, [&](const Mod* m) {
        if ((q.alone && !m->needs.empty()) || (q.noAdult && m->adult) || (q.noVise && m->vise)) return true;
        return std::any_of(words.begin(), words.end(), [&](const std::string& w) { return m->search.find(w) == std::string::npos; });
    });
    if (!words.empty()) {   // those with it in the name first; the chosen order holds within each part
        const auto rank = [&](const Mod* m) { return m->sortName.starts_with(words[0]) ? 0 : m->sortName.find(words[0]) != std::string::npos ? 1 : 2; };
        std::stable_sort(out.begin(), out.end(), [&](const Mod* a, const Mod* b) { return rank(a) < rank(b); });
    }
    return out;
}

void search(Screens& s, Ui& ui, const Area& a) {
    Canvas& c = ui.c;
    SearchState& q = s.search;
    if (!ui.in.typed.empty()) {
        const std::string before = q.text;
        type(q.text, ui.in.typed);
        if (q.text != before) { ui.toTop(id("found")); ui.focus(id("field")); }
    }
    const Rect field{a.x, a.top + 12, a.w, 60};
    const Id me = id("field");
    ui.firstFocus(me);
    if (ui.item(me, field) && ui.in.device == Device::Pad) { q.keys = !q.keys; ui.redraw(); }
    c.fill(field, kCard, 14);
    c.outline(field, ui.lit(me) ? kFaint : kLine, 1.5f, 14);
    ui.ring(me, field, 14);
    c.text({field.x + 22, field.y, 30, field.h}, "\uE721", {.size = 22, .color = kFaint, .middle = true, .icon = true});
    const Style style{.size = 23, .color = kText, .middle = true};
    const float x = field.x + 64;
    if (q.text.empty()) c.text({x + 6, field.y, field.w - 300, field.h}, tr(ui.in.device == Device::Pad ? S::SearchPad : S::SearchHint), {.size = 21, .color = kFaint, .middle = true});
    else c.text({x, field.y, field.w - 300, field.h}, q.text, style);
    c.fill({x + (q.text.empty() ? 0 : c.measure(q.text, style).w + 2), field.y + 16, 2, 28}, kAccent);

    const std::vector<const Mod*> found = find(*s.mods, q);
    c.text({field.right() - 224, field.y, 200, field.h}, tr(S::ModCount, {std::to_string(found.size())}), {.size = 18, .color = kFaint, .align = Align::Right, .middle = true});

    const Rect view{a.x - 12, field.bottom() + 10, a.w + 24, a.bottom - field.bottom() - 10};
    const float above = (q.keys ? 298.f : 0.f) + 118;
    const size_t rows = (found.size() + kColumns - 1) / kColumns;
    float y = view.y + 10 + ui.scroll(id("found"), view, above + std::max<float>(1, static_cast<float>(rows)) * (kCardHeight + kGap) + 24);
    if (q.keys) y += keyboard(ui, q, a.x, y);
    float cx = a.x;
    if (toggle(ui, id("in", 0), cx, y, tr(S::All), q.category.empty())) { q.category.clear(); ui.redraw(); }
    uint64_t n = 1;
    for (const auto& [name, count] : s.shelves.categories)
        if (toggle(ui, id("in", n++), cx, y, categoryName(name), q.category == name, lookOf(name).icon)) { q.category = q.category == name ? "" : name; ui.redraw(); }
    y += 52;
    cx = a.x;
    orders(ui, cx, y, q.order);
    cx += 24;
    if (toggle(ui, id("alone"), cx, y, tr(S::Alone), q.alone, q.alone ? "\uE73E" : nullptr)) { q.alone = !q.alone; ui.redraw(); }
    if (toggle(ui, id("adult"), cx, y, tr(S::NoAdult), q.noAdult, q.noAdult ? "\uE73E" : nullptr)) { q.noAdult = !q.noAdult; ui.redraw(); }
    if (toggle(ui, id("vise"), cx, y, tr(S::NoVise), q.noVise, q.noVise ? "\uE73E" : nullptr)) { q.noVise = !q.noVise; ui.redraw(); }
    y += 62;
    if (found.empty()) c.text({a.x, y + 90, a.w, 40}, tr(S::NothingFound), {.size = 24, .color = kSoft, .align = Align::Center});
    cards(s, ui, found, a.x, y, a.w, found.size(), 11);
    ui.endScroll();
}
}  // namespace ms::store
