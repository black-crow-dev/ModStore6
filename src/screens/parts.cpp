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
        {"gameplay", {icons::kGamepad, {0x7D2F8F}, {0x2A154D}, S::Gameplay}},   {"vehicles", {icons::kCar, {0x12789A}, {0x11254D}, S::Vehicles}},
        {"menus", {icons::kMenu, {0xB9502F}, {0x43183A}, S::Menus}},            {"tools", {icons::kWrench, {0x1E8069}, {0x0F2D3D}, S::Tools}},
        {"camera", {icons::kCamera, {0xAE3579}, {0x331549}, S::Camera}},        {"music", {icons::kTape, {0xB8304C}, {0x3A123D}, S::Music}},
        {"characters", {icons::kPeople, {0x3F55BF}, {0x1B1B52}, S::Characters}}, {"multiplayer", {icons::kLinked, {0x6048C4}, {0x211A54}, S::Multiplayer}},
        {"coop", {icons::kLinked, {0x6048C4}, {0x211A54}, S::Coop}},             {"trainers", {icons::kBolt, {0xA87322}, {0x451D38}, S::Trainers}},       {"weapons", {icons::kPistol, {0x93394A}, {0x291631}, S::Weapons}}};
    for (const auto& one : all)
        if (category == one.id) return one.look;
    return {icons::kBox, {0x4A5170}, {0x20242F}, S::Other};
}
void drawSign(Ui& ui, const Rect& box, const char* icon, Color ink) {
    if (*icon == 'M') ui.c.shape(box, icon, ink, ink);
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

void sunset(Ui& ui, const Rect& box, const char* icon) {
    ui.c.shape(box, icons::kSun, {0xFFB45E}, {0xFF4E8C});
    const float in = std::min(box.w, box.h) * 0.17f;
    ui.c.shape(box.inset((box.w - std::min(box.w, box.h)) / 2 + in, (box.h - std::min(box.w, box.h)) / 2 + in), icon, {0x2A1140}, {0x170A28});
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
        sunset(ui, {r.x, r.y + r.h * 0.16f, r.w, r.h * 0.68f}, look.icon);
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
