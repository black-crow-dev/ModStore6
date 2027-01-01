#include <algorithm>
#include <cmath>
#include "screens/pages.h"
#include "store/library.h"
#include "store/pictures.h"
#include "ui/icons.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

Look lookOf(const std::string& category) {
    static const struct { const char* id; Look look; } all[] = {
        {"gameplay", {icons::kGamepad, {0x4A2C5E}, {0x2A1D42}, {0xDDA6FF}, S::Gameplay}}, {"vehicles", {icons::kCar, {0x1F4A63}, {0x16283F}, {0x8FDCFF}, S::Vehicles}},
        {"menus", {icons::kMenu, {0x5A3A2A}, {0x35211F}, {0xFFC09A}, S::Menus}},          {"tools", {icons::kWrench, {0x2F4F46}, {0x1A2E30}, {0x9BEBCB}, S::Tools}},
        {"camera", {icons::kCamera, {0x5C2F45}, {0x331D31}, {0xFFA3CC}, S::Camera}},      {"music", {icons::kNote, {0x5B2C2C}, {0x331A22}, {0xFFA79C}, S::Music}},
        {"characters", {icons::kPeople, {0x2B3B69}, {0x1B2341}, {0xA9BEFF}, S::Characters}}, {"multiplayer", {icons::kGlobe, {0x3B3568}, {0x211F3F}, {0xC1B5FF}, S::Multiplayer}},
        {"coop", {icons::kGlobe, {0x3B3568}, {0x211F3F}, {0xC1B5FF}, S::Coop}},           {"trainers", {icons::kBolt, {0x54452A}, {0x2F2822}, {0xFFDC94}, S::Trainers}},
        {kClothes, {icons::kShirt, {0x5A2F57}, {0x301C38}, {0xFFA9EC}, S::Clothes}},      {kCars, {icons::kCarFront, {0x1F4F52}, {0x152B36}, {0x8CF0E6}, S::Cars}},
        {"weapons", {icons::kAim, {0x51313A}, {0x2C1E29}, {0xFFABB8}, S::Weapons}},
        {kUnreviewed, {icons::kUnknown, {0x4B4327}, {0x2A2620}, {0xFFE08A}, S::Unreviewed}}};
    for (const auto& one : all)
        if (category == one.id) return one.look;
    return {icons::kBox, {0x343A4C}, {0x20242F}, {0xC4CCE0}, S::Other};
}
void drawSign(Ui& ui, const Rect& box, const char* icon, Color ink) {
    if (*icon == 'M') ui.c.lines(box, icon, 1.6f, ink, ink);
    else ui.c.text(box, icon, {.size = box.h * 0.86f, .color = ink, .align = Align::Center, .middle = true, .icon = true});
}
std::string modCount(size_t n) { return n == 1 ? tr(S::OneMod) : tr(S::ModCount, {std::to_string(n)}); }
std::string categoryName(const std::string& category) {
    const Look look = lookOf(category);
    if (look.name != S::Other || category.empty()) return tr(look.name);
    std::string name = category;   // one the store has no word for yet
    name[0] = static_cast<char>(toupper(static_cast<unsigned char>(name[0])));
    return name;
}

void emblem(Ui& ui, const Rect& box, const Look& look, bool lit) {
    const float size = std::min(box.w, box.h);
    if (!lit) return ui.c.lines(box, look.icon, size * 0.034f, look.ink.with(0.85f), look.ink.with(0.35f));
    ui.c.lines(box, look.icon, size * 0.13f, look.ink.with(0.07f), look.ink.with(0.05f));   // the glow of a neon tube
    ui.c.lines(box, look.icon, size * 0.075f, look.ink.with(0.13f), look.ink.with(0.08f));
    ui.c.lines(box, look.icon, size * 0.034f, look.ink, look.ink.with(0.8f));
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
        emblem(ui, r.inset(0, r.h * 0.29f), look);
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
    float at = top.x + 8;
    const auto warn = [&](const char* words) {
        const Style style{.size = 14, .color = kWarn, .weight = 600, .middle = true};
        const Rect mark{at, top.y + 8, c.measure(words, style).w + 20, 26};
        c.fill(mark, kBack.with(0.85f), 13);
        c.text({mark.x + 10, mark.y, mark.w, mark.h}, words, style);
        at = mark.right() + 6;
    };
    if (m.unreviewed) warn(tr(S::UnreviewedOne));
    if (addsCars(m)) warn(tr(S::Experimental));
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
    if (icon) drawSign(ui, {x + 13, y + 8, 18, 18}, icon, ink);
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
