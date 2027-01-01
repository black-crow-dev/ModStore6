// Search, with the same filters and orders wherever a list of mods is shown. A controller gets keys on the screen.
#include <algorithm>
#include "core/settings.h"
#include "screens/pages.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
constexpr size_t kLongest = 60;
constexpr S kOrders[] = {S::Popular, S::New, S::UpdatedShort, S::ByName};
constexpr float kPick = 46, kChoice = 52;   // heights: of the buttons under the field, and of a choice in their panels
constexpr int kAcross = 5;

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
    if (icon) drawSign(ui, {x + 15, y + 11, 18, 18}, icon, words.color);
    ui.c.text({x + 17 + sign, y, w, 40}, label, words);
    x += w + 10;
    return chosen;
}

void orders(Ui& ui, float& x, float y, Order& order) {
    for (int i = 0; i < 4; i++)
        if (toggle(ui, id("order", i), x, y, tr(kOrders[i]), static_cast<int>(order) == i)) { order = static_cast<Order>(i); ui.redraw(); }
}

void type(SearchState& q, const std::wstring& typed) {
    std::wstring all = wide(q.text);
    for (const wchar_t ch : typed) {
        if (q.selected) {   // whatever comes takes its place
            q.selected = false;
            all.clear();
            if (ch == L'\b') continue;
        }
        if (ch == L'\x7F') continue;   // the place to type is always at the end: there is nothing after it
        if (ch != L'\b') { if (all.size() < kLongest) all += ch; continue; }
        if (!all.empty() && all.back() >= 0xDC00 && all.back() < 0xE000) all.pop_back();   // the second half of one sign
        if (!all.empty()) all.pop_back();
    }
    q.text = narrow(all);
}

std::vector<const Mod*> find(const Catalogue& mods, const SearchState& q, bool unreviewed) {
    std::vector<std::string> words;
    const std::string text = lower(q.text);
    for (size_t at = 0; at < text.size();) {
        const size_t from = text.find_first_not_of(' ', at);
        if (from == std::string::npos) break;
        at = std::min(text.find(' ', from), text.size());
        words.push_back(text.substr(from, at - from));
    }
    std::vector<const Mod*> out = choose(mods, q.category, q.order, unreviewed);
    std::erase_if(out, [&](const Mod* m) {
        if (q.made != Made::Any && madeFor(*m) != q.made) return true;
        if ((q.alone && !m->needs.empty()) || (q.noAdult && m->adult) || (q.reviewed && m->unreviewed) || (q.mine && (m->elsewhere || (mods.vise ? m->hook : m->vise)))) return true;
        return std::any_of(words.begin(), words.end(), [&](const std::string& w) { return m->search.find(w) == std::string::npos; });
    });
    if (!words.empty()) {   // those with it in the name first; the chosen order holds within each part
        const auto rank = [&](const Mod* m) { return m->sortName.starts_with(words[0]) ? 0 : m->sortName.find(words[0]) != std::string::npos ? 1 : 2; };
        std::stable_sort(out.begin(), out.end(), [&](const Mod* a, const Mod* b) { return rank(a) < rank(b); });
    }
    return out;
}

namespace {
float panelHeight(const Screens& s) {
    if (!s.search.panel) return 0;
    const size_t choices = s.search.panel == SearchState::Category ? s.shelves.categories.size() + 1 : 1;
    return 14 + 32 + ((choices + kAcross - 1) / kAcross) * (kChoice + 8) - 8;
}

// A button that opens its choices, and says which one holds.
bool pick(Ui& ui, Id me, float& x, float y, const std::string& name, const std::string& value, const char* icon, bool open, bool set) {
    const Style soft{.size = 17, .color = kFaint, .middle = true}, words{.size = 18, .color = set ? kAccent : kText, .weight = 600, .middle = true};
    const float a = ui.c.measure(name, soft).w, b = value.empty() ? 0 : ui.c.measure(value, words).w + 10, sign_ = icon ? 28.f : 0.f, w = 20 + a + b + sign_ + 44;
    const Rect r{x, y, w, kPick};
    const bool chosen = ui.item(me, r);
    ui.c.fill(r, open || ui.lit(me) ? kCardHover : kCard, 12);
    ui.c.outline(r, set ? kAccent.with(0.6f) : kLine, 1, 12);
    ui.ring(me, r, 12);
    float at = x + 20;
    ui.c.text({at, y, a + 4, kPick}, name, soft);
    at += a + 10;
    if (icon) { drawSign(ui, {at, y + 13, 20, 20}, icon, words.color); at += sign_; }
    if (!value.empty()) ui.c.text({at, y, b + 4, kPick}, value, words);
    ui.c.text({r.right() - 36, y, 20, kPick}, open ? "\uE70E" : "\uE70D", {.size = 13, .color = kFaint, .middle = true, .icon = true});
    x += w + 12;
    return chosen;
}

// One of the choices in a panel.
bool choice(Ui& ui, Id me, const Rect& r, const std::string& name, const std::string& count, const char* icon, bool on) {
    const bool chosen = ui.item(me, r);
    if (on || ui.lit(me)) ui.c.fill(r, on ? kAccent.with(0.16f) : kCardHover, 10);
    ui.ring(me, r, 10);
    const Color ink = on ? kAccent : kSoft;
    drawSign(ui, {r.x + 16, r.y + 15, 22, 22}, icon ? icon : on ? "\uE73D" : "\uE739", ink);
    ui.c.text({r.x + 50, r.y, r.w - 100, r.h}, name, {.size = 18, .color = on ? kText : kSoft, .weight = 600, .middle = true});
    if (!count.empty()) ui.c.text({r.x, r.y, r.w - 16, r.h}, count, {.size = 16, .color = kFaint, .align = Align::Right, .middle = true});
    return chosen;
}

// Under the field: what to show, each behind a button, so that the mods get the room. The height.
float picks(Screens& s, Ui& ui, float x, float y, float w) {
    SearchState& q = s.search;
    const auto open = [&](SearchState::Panel p, Id first) {
        q.panel = q.panel == p ? SearchState::None : p;
        q.keys = false;
        if (q.panel) ui.focus(first);
        ui.in.accept = false;   // this press is used up
        ui.redraw();
    };
    const auto done = [&] {
        ui.focus(id("pick", q.panel));
        q.panel = SearchState::None;
        ui.redraw();
    };
    size_t at = 0;
    for (size_t i = 0; i < s.shelves.categories.size(); i++)
        if (s.shelves.categories[i].first == q.category) at = i + 1;
    const bool chosen = base() != Base::None;
    if (!chosen) q.mine = false;
    const int filters = q.alone + q.noAdult + q.reviewed + q.mine;
    float cx = x;
    if (pick(ui, id("pick", SearchState::Category), cx, y, tr(S::CategoryWord), q.category.empty() ? tr(S::AnyCategory) : categoryName(q.category), q.category.empty() ? nullptr : lookOf(q.category).icon,
             q.panel == SearchState::Category, !q.category.empty())) open(SearchState::Category, id("in", at));
    if (pick(ui, id("pick", SearchState::Sort), cx, y, tr(S::SortWord), tr(kOrders[static_cast<int>(q.order)]), nullptr, q.panel == SearchState::Sort, q.order != Order::Popular))
        open(SearchState::Sort, id("order", static_cast<int>(q.order)));
    const std::string made[] = {tr(S::All), "ViceHook", "VISE", tr(S::NeedsNeither)};
    if (pick(ui, id("pick", SearchState::MadeFor), cx, y, tr(S::MadeForWord), made[static_cast<int>(q.made)], nullptr, q.panel == SearchState::MadeFor, q.made != Made::Any))
        open(SearchState::MadeFor, id("made", static_cast<int>(q.made)));
    if (pick(ui, id("pick", SearchState::Filters), cx, y, tr(S::FiltersWord), filters ? std::to_string(filters) : "", nullptr, q.panel == SearchState::Filters, filters > 0))
        open(SearchState::Filters, id("only", 0));
    if (!q.category.empty() || q.order != Order::Popular || q.made != Made::Any || filters)
        if (link(ui, id("reset"), cx + ui.c.measure(tr(S::Clear), {.size = 18, .weight = 600}).w + 28, y + 5, tr(S::Clear))) {
            q.category.clear();
            q.order = Order::Popular;
            q.made = Made::Any;
            q.alone = q.noAdult = q.reviewed = q.mine = false;
            ui.focus(id("pick", SearchState::Category));
            ui.redraw();
        }
    y += kPick;
    const float tall = panelHeight(s);
    if (q.panel) {
        const Rect box{x, y + 14, w, tall - 14};
        ui.c.fill(box, kCard, kRadius);
        ui.c.outline(box, kLine, 1, kRadius);
        const float cell = (w - 32 - (kAcross - 1) * 8) / kAcross;
        const auto place = [&](size_t i) { return Rect{box.x + 16 + (i % kAcross) * (cell + 8), box.y + 16 + (i / kAcross) * (kChoice + 8), cell, kChoice}; };
        if (q.panel == SearchState::Category) {
            if (choice(ui, id("in", 0), place(0), tr(S::AnyCategory), "", "\uF0E2", q.category.empty())) { q.category.clear(); done(); }
            for (size_t i = 0; i < s.shelves.categories.size(); i++) {
                const auto& [name, count] = s.shelves.categories[i];
                if (choice(ui, id("in", i + 1), place(i + 1), categoryName(name), std::to_string(count), lookOf(name).icon, q.category == name)) { q.category = name; done(); }
            }
        } else if (q.panel == SearchState::Sort) {
            for (int i = 0; i < 4; i++)
                if (choice(ui, id("order", i), place(i), tr(kOrders[i]), "", static_cast<int>(q.order) == i ? "\uE73E" : " ", static_cast<int>(q.order) == i)) { q.order = static_cast<Order>(i); done(); }
        } else if (q.panel == SearchState::MadeFor) {
            for (int i = 0; i < 4; i++)
                if (choice(ui, id("made", i), place(i), made[i], std::to_string(s.shelves.made[i]), static_cast<int>(q.made) == i ? "\uE73E" : " ", static_cast<int>(q.made) == i)) { q.made = static_cast<Made>(i); done(); }
        } else {
            const struct { S name; bool& on; bool useful; } all[] = {   // not what Settings already hides
                {S::Alone, q.alone, true}, {S::NoAdult, q.noAdult, !settings::hideAdult()}, {S::HideUnreviewed, q.reviewed, showsUnreviewed()}, {S::FitsMine, q.mine, chosen}};
            for (int i = 0, nth = 0; i < 4; i++)
                if (all[i].useful && choice(ui, id("only", i), place(nth++), tr(all[i].name), "", nullptr, all[i].on)) { all[i].on = !all[i].on; ui.redraw(); }
        }
    }
    return kPick + tall + 18;
}
}  // namespace

void search(Screens& s, Ui& ui, const Area& a) {
    Canvas& c = ui.c;
    SearchState& q = s.search;
    if (ui.in.move != Move::None || ui.in.pressed || ui.in.accept || ui.in.back) q.selected = false;
    if (ui.in.selectAll && !q.text.empty()) { q.selected = true; ui.focus(id("field")); }
    if (!ui.in.typed.empty()) {
        const std::string before = q.text;
        type(q, ui.in.typed);
        if (q.text != before) { ui.toTop(id("found")); ui.focus(id("field")); }
    }
    const Rect field{a.x, a.top + 12, a.w, 60};
    const Id me = id("field");
    ui.firstFocus(me);
    if (ui.item(me, field) && ui.in.device == Device::Pad) { q.keys = !q.keys; q.panel = SearchState::None; ui.redraw(); }
    c.fill(field, kCard, 14);
    c.outline(field, ui.lit(me) ? kFaint : kLine, 1.5f, 14);
    ui.ring(me, field, 14);
    c.text({field.x + 22, field.y, 30, field.h}, "\uE721", {.size = 22, .color = kFaint, .middle = true, .icon = true});
    const Style style{.size = 23, .color = kText, .middle = true};
    const float x = field.x + 64;
    const float written = q.text.empty() ? 0 : c.measure(q.text, style).w;
    if (q.selected) c.fill({x - 3, field.y + 14, written + 6, 32}, kAccent.with(0.35f), 4);
    if (q.text.empty()) c.text({x + 6, field.y, field.w - 300, field.h}, tr(ui.in.device == Device::Pad ? S::SearchPad : S::SearchHint), {.size = 21, .color = kFaint, .middle = true});
    else c.text({x, field.y, field.w - 300, field.h}, q.text, style);
    if (!q.selected) c.fill({x + (q.text.empty() ? 0 : written + 2), field.y + 16, 2, 28}, kAccent);

    const std::vector<const Mod*> found = find(*s.mods, q);
    c.text({field.right() - 224, field.y, 200, field.h}, modCount(found.size()), {.size = 18, .color = kFaint, .align = Align::Right, .middle = true});

    const Rect view{a.x - 12, field.bottom() + 10, a.w + 24, a.bottom - field.bottom() - 10};
    const float above = (q.keys ? 298.f : 0.f) + kPick + 18 + panelHeight(s);
    // How many more there would be with those that nobody has reviewed.
    const size_t others = q.text.empty() || showsUnreviewed() ? 0 : find(*s.mods, q, true).size() - found.size();
    const float more = others ? kOffer + 18 : 0;
    const size_t rows = (found.size() + kColumns - 1) / kColumns;
    float y = view.y + 10 + ui.scroll(id("found"), view, above + std::max<float>(1, static_cast<float>(rows)) * (kCardHeight + kGap) + 24 + more);
    if (q.keys) y += keyboard(ui, q, a.x, y);
    y += picks(s, ui, a.x, y, a.w);
    if (others) {
        if (offer(s, ui, a.x, y, a.w, tr(S::OfferFound, {std::to_string(others)}))) ui.focus(id("field"));
        y += more;
    }
    if (found.empty()) {
        c.text({a.x, y + 90, a.w, 40}, tr(others ? S::NothingReviewed : S::NothingFound), {.size = 24, .color = kSoft, .align = Align::Center});
        if (!q.text.empty() && !others) c.text({a.x, y + 134, a.w, 34}, tr(S::NothingFoundWhy), {.size = 20, .color = kFaint, .align = Align::Center});
    }
    cards(s, ui, found, a.x, y, a.w, found.size(), 11);
    ui.endScroll();
}
}  // namespace ms::store
