#include <algorithm>
#include "core/port.h"
#include "screens/pages.h"
#include "store/vise_check.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
void section(Ui& ui, float x, float& y, float w, const std::string& title, const std::string& body, int lines = 0) {
    if (body.empty()) return;
    ui.c.text({x, y, w, 34}, title, {.size = 22, .color = kText, .weight = 700});
    y += 38;
    y += ui.c.text({x, y, w, 0}, body, {.size = 18, .color = kSoft, .lines = lines}).h + 30;
}
void fact(Ui& ui, float x, float& y, float w, const std::string& name, const std::string& value, Color ink = kText) {
    if (value.empty()) return;
    ui.c.text({x, y, w * 0.42f, 28}, name, {.size = 17, .color = kFaint});
    y += std::max(28.f, ui.c.text({x + w * 0.42f, y, w * 0.58f, 0}, value, {.size = 17, .color = ink, .lines = 4}).h) + 8;
}
std::string join(const std::vector<std::string>& all) {
    std::string out;
    for (const std::string& s : all) out += (out.empty() ? "" : ", ") + s;
    return out;
}
}  // namespace

void details(Screens& s, Ui& ui, const Area& a) {
    Canvas& c = ui.c;
    Page& p = s.page();
    const Mod* found = s.mods->find(p.id);
    if (!found) { message(ui, a, tr(S::GoneTitle), tr(S::GoneBody)); return; }
    const Mod& m = *found;
    const Version& v = m.newest();
    const float side = 470, gap = 48, w = a.w - side - gap, x = a.x;

    // Left, scrolling: the pictures and what the authors say.
    const float tall = w * 9 / 16 * 0.86f;
    const Rect view{a.x - 12, a.top, w + 24, a.bottom - a.top};
    static float height;   // of the last drawing; one page is shown at a time
    float y = view.y + 12 + ui.scroll(id("details" + m.id), view, height);
    const float from = y;
    const int count = static_cast<int>(m.images.size());
    p.picture = std::clamp(p.picture, 0, std::max(0, count - 1));
    const Rect large{x, y, w, tall};
    const Id frame = id("picture");
    if (ui.item(frame, large) && count > 1) { p.picture = (p.picture + 1) % count; ui.redraw(); }
    picture(ui, m, p.picture, large, kRadius);
    ui.ring(frame, large, kRadius);
    y += tall + 16;
    if (count > 1) {
        const float thumb = 132, each = thumb + 12;
        const int fit = std::min(count, static_cast<int>((w + 12) / each));
        for (int i = 0; i < fit; i++) {
            const Rect r{x + i * each, y, thumb, 76};
            const Id me = id("small", i);
            if (ui.item(me, r)) { p.picture = i; ui.redraw(); }
            picture(ui, m, i, r, 8);
            if (i == p.picture) c.outline(r, kText, 2, 8);
            ui.ring(me, r, 8);
        }
        y += 76 + 28;
    } else {
        y += 12;
    }
    section(ui, x, y, w, tr(S::About), m.description.empty() ? m.summary : plainText(m.description));
    section(ui, x, y, w, tr(S::HowTo), plainText(m.howTo));
    section(ui, x, y, w, tr(S::Changes, {v.name}), plainText(v.changes), 40);
    const float now = y - from + 40;
    if (std::abs(now - height) > 1) ui.redraw();
    height = now;
    ui.endScroll();

    // Right: the name, and the facts.
    const float rx = a.x + w + gap;
    static float facts;   // the height of the last drawing, as above
    float ry = a.top + 12 + ui.scroll(id("facts" + m.id), {rx - 12, a.top, side + 24, a.bottom - a.top}, facts);
    const float above = ry;
    ry += c.text({rx, ry, side, 0}, m.name, {.size = 34, .color = kText, .weight = 700, .lines = 2}).h + 4;
    c.text({rx, ry, side, 30}, m.author, {.size = 20, .color = kAccent, .weight = 600});
    ry += 40;
    ry += c.text({rx, ry, side, 0}, m.summary, {.size = 19, .color = kSoft, .lines = 4}).h + 22;
    float cx = rx;
    const auto put = [&](const std::string& words, Color ink, const char* icon) {   // on to the next line when it doesn't fit
        if (cx > rx && cx + c.measure(words, {.size = 16, .weight = 600}).w + 52 > rx + side) { cx = rx; ry += 42; }
        cx += chip(ui, cx, ry, words, ink, icon) + 10;
    };
    for (const std::string& k : m.categories) if (k != kUnreviewed) put(categoryName(k), kSoft, lookOf(k).icon);
    if (m.unreviewed) put(tr(S::UnreviewedOne), kWarn, "\uE7BA");
    if (addsCars(m)) put(tr(S::Experimental), kWarn, "\uE7BA");
    const bool across = base() != Base::None && (m.elsewhere || (m.leans() && m.vise != s.mods->vise));
    if (m.leans()) put(tr(m.vise ? S::MadeForVise : S::MadeForHook), across ? kWarn : kSoft, nullptr);
    else if (v.works) put(tr(S::Works, {port::now().name}), kGood, "\uE73E");
    ry += 56;
    ry += actions(s, ui, m, rx, ry, side) + 24;
    const auto warn = [&](const std::string& words) { ry += c.text({rx, ry - 8, side, 0}, words, {.size = 17, .color = kWarn, .weight = 600, .lines = 8}).h + 12; };
    if (addsCars(m)) warn(tr(S::CarsNote));
    if (const auto exes = programs(*s.mods, m); !exes.empty() && !library::now()->find(m.id)) warn(tr(S::ProgramNote, {listed(exes)}));
    c.fill({rx, ry, side, 1}, kLine);
    ry += 22;
    fact(ui, rx, ry, side, tr(S::VersionWord), v.name);
    fact(ui, rx, ry, side, tr(S::Released), dateText(v.released));
    fact(ui, rx, ry, side, tr(S::Size), sizeText(v.size));
    fact(ui, rx, ry, side, tr(S::Downloads), shortNumber(m.downloads));
    fact(ui, rx, ry, side, tr(S::Licence), m.licence);
    fact(ui, rx, ry, side, tr(S::Hotkeys), join(m.hotkeys));
    const auto names = [&](const std::string& other) { const Mod* o = s.mods->find(other); return o ? o->name : other; };
    std::vector<std::string> needs, against;
    if (m.leans() && (m.elsewhere || base() == Base::None)) needs.push_back(m.elsewhere ? nameOf(s.mods->vise ? Base::ViceHook : Base::Vise) : tr(S::Either));
    const bool runs = !m.elsewhere && base() == (s.mods->vise ? Base::Vise : Base::ViceHook);
    if (m.leans() && !m.elsewhere && base() != Base::None && !runs) needs.push_back(nameOf(m.vise ? Base::Vise : Base::ViceHook));   // VISE is there, but out of reach
    const bool stands = m.leans() && runs && m.vise != s.mods->vise;   // the other one does the work here
    for (const Need& n : m.needs)
        if (stands && n.id == (s.mods->vise ? "vise" : "vicehook")) needs.push_back(tr(S::InPlaceOf, {nameOf(m.vise ? Base::Vise : Base::ViceHook), names(n.id)}));
        else if (!isPart(n.id) || runs) needs.push_back(names(n.id));
    if (m.packed && m.needs.size() == 1) needs.push_back("Autoport");   // the player's own
    for (const std::string& n : m.conflicts) against.push_back(names(n));
    fact(ui, rx, ry, side, tr(S::Needs), join(needs));
    fact(ui, rx, ry, side, tr(S::Conflicts), join(against), kWarn);
    std::string page = m.homepage;
    if (page.starts_with("https://")) page = page.substr(8);
    fact(ui, rx, ry, side, tr(S::Homepage), page);
    const float full = ry - above + 30;
    if (std::abs(full - facts) > 1) ui.redraw();
    facts = full;
    ui.endScroll();
}
}  // namespace ms::store
