#include <algorithm>
#include <cmath>
#include "screens/pages.h"
#include "store/library.h"
#include "store/pictures.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

Look lookOf(const std::string& category) {
    static const struct { const char* id; Look look; } all[] = {
        {"gameplay", {"\uE7FC", {0x4A2C5E}, {0x2A1D42}, S::Gameplay}}, {"vehicles", {"\uE804", {0x1F4A63}, {0x16283F}, S::Vehicles}},
        {"menus", {"\uE8FD", {0x5A3A2A}, {0x35211F}, S::Menus}},       {"tools", {"\uE90F", {0x2F4F46}, {0x1A2E30}, S::Tools}},
        {"camera", {"\uE722", {0x5C2F45}, {0x331D31}, S::Camera}},     {"music", {"\uE8D6", {0x5B2C2C}, {0x331A22}, S::Music}},
        {"characters", {"\uE716", {0x2B3B69}, {0x1B2341}, S::Characters}}};
    for (const auto& one : all)
        if (category == one.id) return one.look;
    return {"\uE8F1", {0x343A4C}, {0x20242F}, S::Other};
}
std::string categoryName(const std::string& category) {
    const Look look = lookOf(category);
    if (look.name != S::Other || category.empty()) return tr(look.name);
    std::string name = category;   // one the store has no word for yet
    name[0] = static_cast<char>(toupper(static_cast<unsigned char>(name[0])));
    return name;
}

float cardWidth(float width) { return std::floor((width - (kColumns - 1) * kGap) / kColumns); }

void picture(Ui& ui, const Mod& m, size_t which, const Rect& r, float radius) {
    Canvas& c = ui.c;
    if (which < m.images.size()) {
        const auto pixels = [&](float v) { return static_cast<int>(std::lround(v * c.scale())); };
        if (const auto p = pictures::get(m.images[which], pixels(r.right()) - pixels(r.x), pixels(r.bottom()) - pixels(r.y))) {
            c.picture(r, p, radius);
            return;
        }
    }
    const Look look = lookOf(m.categories.empty() ? "" : m.categories.front());
    c.fade(r, look.from, look.to, radius);
    if (which >= m.images.size() || pictures::failed(m.images[which]))
        c.text(r, look.icon, {.size = std::min(r.h * 0.36f, 96.f), .color = kText.with(0.34f), .align = Align::Center, .middle = true, .icon = true});
}

bool card(Ui& ui, const Mod& m, const Rect& r, uint64_t shelf) {
    Canvas& c = ui.c;
    const Id me = id(m.id, shelf);
    const bool chosen = ui.item(me, r);
    if (r.bottom() < 0 || r.y > c.height()) return chosen;   // not on screen: nothing to draw, no picture to fetch
    c.fill(r, ui.lit(me) ? kCardHover : kCard, kRadius);
    ui.ring(me, r, kRadius);
    const Rect top{r.x + 8, r.y + 8, r.w - 16, std::floor((r.w - 16) * 9 / 16)};
    picture(ui, m, 0, top, 9);
    if (library::now()->find(m.id)) {
        const Rect mark{top.right() - 40, top.y + 10, 30, 30};
        c.fill(mark, kGood, 15);
        c.text(mark, "\uE73E", {.size = 16, .color = kBack, .align = Align::Center, .middle = true, .icon = true});
    }
    const float x = r.x + 18, w = r.w - 36;
    float y = top.bottom() + 12;
    c.text({x, y, w, 28}, m.name, {.size = 20, .color = kText, .weight = 600});
    c.text({x, y + 30, w, 48}, m.summary, {.size = 16, .color = kSoft, .lines = 2});
    c.text({x, r.bottom() - 32, w * 0.62f, 24}, m.author, {.size = 15, .color = kFaint});
    const std::string count = shortNumber(m.downloads);
    const float n = c.measure(count, {.size = 15}).w;
    c.text({r.right() - 18 - n, r.bottom() - 32, n + 4, 24}, count, {.size = 15, .color = kFaint});
    c.text({r.right() - 18 - n - 21, r.bottom() - 30, 16, 20}, "\uE896", {.size = 13, .color = kFaint, .icon = true});
    return chosen;
}

bool link(Ui& ui, Id me, float right, float y, const std::string& label) {
    const Style style{.size = 18, .color = kAccent, .weight = 600, .middle = true};
    const float w = ui.c.measure(label, style).w;
    const Rect r{right - w - 24, y, w + 24, 36};
    const bool chosen = ui.item(me, r);
    if (ui.lit(me)) ui.c.fill(r, kCard, 9);
    ui.ring(me, r, 9);
    ui.c.text({r.x + 12, r.y, w + 4, r.h}, label, style);
    return chosen;
}

float chip(Ui& ui, float x, float y, const std::string& text, Color ink, const char* icon) {
    const Style style{.size = 16, .color = ink, .weight = 600, .middle = true};
    const float words = ui.c.measure(text, style).w, sign = icon ? 24.f : 0.f, w = words + sign + 28;
    ui.c.fill({x, y, w, 34}, kCard, 17);
    ui.c.outline({x, y, w, 34}, kLine, 1, 17);
    if (icon) ui.c.text({x + 13, y, 20, 34}, icon, {.size = 15, .color = ink, .middle = true, .icon = true});
    ui.c.text({x + 14 + sign, y, words + 4, 34}, text, style);
    return w;
}

std::string listed(const std::vector<std::string>& names, size_t most) {
    std::string out;
    for (size_t i = 0; i < names.size() && i < most; i++) out += (i ? ", " : "") + names[i];
    return names.size() > most ? tr(S::AndMore, {out, std::to_string(names.size() - most)}) : out;
}

void message(Ui& ui, const Area& a, const std::string& title, const std::string& body) {
    const float middle = (a.top + a.bottom) / 2;
    ui.c.text({a.x, middle - 80, a.w, 60}, title, {.size = 34, .color = kText, .weight = 700, .align = Align::Center});
    ui.c.text({a.x + a.w / 2 - 450, middle - 16, 900, 70}, body, {.size = 22, .color = kSoft, .align = Align::Center, .lines = 2});
}
}  // namespace ms::store
