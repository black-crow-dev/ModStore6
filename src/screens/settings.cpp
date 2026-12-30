// Settings: what the player chooses once. Everything is kept in ModStore\settings.ini as soon as it is chosen.
#include "core/settings.h"
#include <algorithm>
#include "core/version.h"
#include "screens/pages.h"
#include "store/pictures.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
constexpr float kRow = 84, kApart = 10, kWide = 1100;
// The mods players use most take the function keys, so those come last.
constexpr const char* kKeys[] = {"Off", "End", "Home", "Insert", "Delete", "PageUp", "PageDown", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};

struct Rows {
    Ui& ui;
    float x, y, w;

    void title(S name) {
        ui.c.text({x, y + 14, w, 34}, tr(name), {.size = 22, .color = kText, .weight = 700});
        y += 58;
    }
    Rect box(S name, const std::string& about, float control, bool lit = false, float tall = kRow) {   // what it is, with room for what changes it
        const Rect r{x, y, w, tall};
        ui.c.fill(r, lit ? kCardHover : kCard, 12);
        ui.c.text({x + 24, y + 15, w - control - 60, 28}, tr(name), {.size = 20, .color = kText, .weight = 600});
        ui.c.text({x + 24, y + 44, w - control - 60, 26}, about, {.size = 17, .color = kFaint});
        y += tall + kApart;
        return r;
    }
    bool onOff(const char* what, S name, S about, bool on) {
        const Id me = id(what);
        const Rect place{x, y, w, kRow};
        const bool chosen = ui.item(me, place);
        const Rect r = box(name, tr(about), 90, ui.lit(me));
        ui.ring(me, r, 12);
        const Rect track{r.right() - 24 - 56, r.midY() - 15, 56, 30};
        ui.c.fill(track, on ? kAccent : kLine, 15);
        ui.c.fill({on ? track.right() - 27 : track.x + 3, track.y + 3, 24, 24}, on ? kOnAccent : kSoft, 12);
        return chosen;
    }
};

std::string keyName(const std::string& key) { return key == "Off" ? tr(S::NoKey) : key; }
}  // namespace

bool shown(const Mod& m, bool unreviewed) { return !m.hidden && (!m.unreviewed || unreviewed) && !(m.adult && settings::hideAdult()); }
bool showsUnreviewed() { return settings::unreviewed(); }

void showUnreviewed(Screens& s, Ui& ui, bool on) {
    settings::showUnreviewed(on);
    if (!on) {   // nothing may stay open that shows only those
        std::erase_if(s.pages, [](const Page& p) { return p.kind == PageKind::Grid && p.id == kUnreviewed; });
        if (s.search.category == kUnreviewed) s.search.category.clear();
        s.search.reviewed = false;
    }
    s.stale = true;
    ui.redraw();
}

bool offer(Screens& s, Ui& ui, float x, float y, float w, const std::string& title) {
    const std::string label = tr(S::ShowThem);
    const float button = ui.buttonWidth(label);
    ui.c.fill({x, y, w, kOffer}, kCard, kRadius);
    drawSign(ui, {x + 26, y + 28, 36, 36}, lookOf(kUnreviewed).icon, lookOf(kUnreviewed).ink);
    ui.c.text({x + 84, y + 18, w - button - 140, 30}, title, {.size = 21, .color = kText, .weight = 600});
    ui.c.text({x + 84, y + 49, w - button - 140, 28}, tr(S::OfferBody), {.size = 17, .color = kFaint});
    if (!ui.button(id("offer"), {x + w - button - 24, y + 20, button, 52}, label)) return false;
    showUnreviewed(s, ui, true);
    return true;
}

void settingsPage(Screens& s, Ui& ui, const Area& a) {
    Canvas& c = ui.c;
    const float w = std::min(a.w, kWide), x = a.x + (a.w - w) / 2;
    const Rect view{a.x - 12, a.top, a.w + 24, a.bottom - a.top};
    const bool look = settings::lookForUpdates();

    // The keys to choose from take as many lines as they need.
    const Style word{.size = 17, .weight = 600};
    float keysTall = 0;
    if (s.keysOpen) {
        float at = 0;
        keysTall = 50;
        for (const char* key : kKeys) {
            const float wide = c.measure(keyName(key), word).w + 34;
            if (at + wide > w - 48) { at = 0; keysTall += 50; }
            at += wide + 10;
        }
        keysTall += 20;
    }
    const float tall = 12 + 58 + 3 * 58 + (look ? 8 : 7) * (kRow + kApart) + keysTall + 24;
    Rows rows{ui, x, view.y + 12 + ui.scroll(id("settings"), view, tall), w};
    c.text({x, rows.y, w, 46}, tr(S::Settings), {.size = 32, .color = kText, .weight = 700});
    rows.y += 50;
    ui.firstFocus(id("unreviewed"));

    rows.title(S::SettingsMods);
    if (rows.onOff("unreviewed", S::SetUnreviewed, S::SetUnreviewedAbout, settings::unreviewed())) showUnreviewed(s, ui, !settings::unreviewed());
    if (rows.onOff("adult", S::SetAdult, S::SetAdultAbout, settings::hideAdult())) {
        settings::hideAdult(!settings::hideAdult());
        s.search.noAdult = false;
        s.stale = true;
        ui.redraw();
    }

    rows.title(S::SettingsStore);
    {
        const settings::Speaks now = settings::speaks();
        const std::string names[] = {tr(S::Automatic), "English", "Português"};
        float wide = 0;
        for (const std::string& n : names) wide += c.measure(n, word).w + 44;
        const Rect r = rows.box(S::SetLanguage, tr(S::SetLanguageAbout), wide);
        float at = r.right() - 14 - wide;
        for (int i = 0; i < 3; i++)
            if (toggle(ui, id("speaks", i), at, r.midY() - 20, names[i], static_cast<int>(now) == i)) {
                settings::speak(static_cast<settings::Speaks>(i));
                setLang(settings::language());
                ui.redraw();
            }
    }
    {
        const std::string key = keyName(settings::openKeyName());
        const float wide = c.measure(key, word).w + 34;
        const Rect head{rows.x, rows.y, rows.w, kRow};   // the whole row opens the keys, so that a controller doesn't pass it by
        const bool open = s.keysOpen, chosen = ui.item(id("key"), head);
        const Rect r = rows.box(S::SetKey, tr(S::SetKeyAbout), wide + 30, ui.lit(id("key")), kRow + keysTall);
        ui.ring(id("key"), head, 12);
        c.text({r.right() - 24 - wide - 24, r.y, wide, kRow}, key, {.size = 19, .color = kAccent, .weight = 600, .align = Align::Right, .middle = true});
        c.text({r.right() - 24 - 14, r.y, 20, kRow}, open ? "\uE70E" : "\uE70D", {.size = 13, .color = kFaint, .middle = true, .icon = true});
        if (chosen) { s.keysOpen = !open; ui.redraw(); }
        if (open) {
            float kx = r.x + 24, ky = r.y + kRow + 10;
            for (size_t i = 0; i < std::size(kKeys); i++) {
                if (kx + c.measure(keyName(kKeys[i]), word).w + 34 > r.right() - 24) { kx = r.x + 24; ky += 50; }
                if (toggle(ui, id("keys", i), kx, ky, keyName(kKeys[i]), settings::openKeyName() == kKeys[i])) {
                    settings::openWith(kKeys[i]);
                    s.keysOpen = false;
                    ui.focus(id("key"));
                    ui.redraw();
                }
            }
        }
    }
    if (rows.onOff("look", S::SetLook, S::SetLookAbout, look)) { settings::lookForUpdates(!look); ui.redraw(); }
    if (look && rows.onOff("without", S::SetAlone, S::SetAloneAbout, settings::updatesAlone())) { settings::updateAlone(!settings::updatesAlone()); ui.redraw(); }
    {
        const int64_t kept = pictures::kept();
        const std::string label = tr(S::Clear);
        const float wide = kept > 0 ? ui.buttonWidth(label) : 0;
        const Rect r = rows.box(S::SetPictures, tr(S::SetPicturesAbout, {kept < 0 ? "..." : sizeText(static_cast<uint64_t>(kept))}), wide);
        if (kept > 0 && ui.button(id("pictures"), {r.right() - 24 - wide, r.midY() - 24, wide, 48}, label)) {
            pictures::forget();
            ui.focus(id(look ? "without" : "look"));   // the button goes away
            ui.redraw();
        }
    }

    rows.title(S::SettingsAbout);
    rows.box(S::SetVersion, "github.com/black-crow-dev/ModStore6", 0);
    ui.endScroll();
}
}  // namespace ms::store
