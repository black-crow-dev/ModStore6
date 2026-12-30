// The frame around every page: the name, the tabs, the hints, and going from page to page.
#include <windows.h>
#include <algorithm>
#include <utility>
#include "core/version.h"
#include "game/reload.h"
#include "screens/pages.h"
#include "screens/store.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/pictures.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

Screens* makeScreens() { return new Screens; }
void freeScreens(Screens* screens) { delete screens; }

void Screens::go(Ui& ui, Page to) {
    page().focus = ui.focused();
    if (to.kind == PageKind::Grid) ui.toTop(id("grid" + to.id));
    if (to.kind == PageKind::Details) ui.toTop(id("details" + to.id));
    if (to.kind == PageKind::Settings) ui.toTop(id("settings"));
    pages.push_back(std::move(to));
    ui.focus(0);
    ui.redraw();
}
bool Screens::back(Ui& ui) {
    if (pages.size() < 2) return false;
    pages.pop_back();
    ui.focus(page().focus);
    ui.redraw();
    return true;
}
void Screens::tab(Ui& ui, PageKind kind) {
    if (pages.size() == 1 && page().kind == kind) return;
    pages.assign(1, Page{kind});
    ui.focus(0);
    ui.redraw();
}

namespace {
void hint(Ui& ui, float& right, float y, const char* key, const char* what) {   // from right to left
    const Style words{.size = 17, .color = kSoft}, cap{.size = 15, .color = kText, .weight = 600, .align = Align::Center, .middle = true};
    const float w = ui.c.measure(what, words).w, k = std::max(30.f, ui.c.measure(key, cap).w + 18);
    right -= w;
    ui.c.text({right, y + 3, w + 4, 28}, what, words);
    right -= k + 10;
    ui.c.fill({right, y, k, 30}, kCard, 8);
    ui.c.outline({right, y, k, 30}, kLine, 1, 8);
    ui.c.text({right, y, k, 30}, key, cap);
    right -= 28;
}

struct Tab { PageKind kind; S name; };
constexpr Tab kTabs[] = {{PageKind::Discover, S::Discover}, {PageKind::Categories, S::Categories}, {PageKind::Search, S::Search}, {PageKind::Installed, S::InstalledTab}};

void header(Screens& s, Ui& ui, float x, float w, bool& stay) {
    Canvas& c = ui.c;
    c.fill({x, 40, 7, 36}, kAccent, 3.5f);
    float at = x + 22;
    at += c.text({at, 28, 400, 60}, "Mod Store", {.size = 34, .color = kText, .weight = 700, .middle = true}).w + 10;
    at += c.text({at, 47, 100, 24}, MODSTORE_VERSION, {.size = 16, .color = kFaint}).w + 34;
    const PageKind root = s.pages.front().kind;
    int current = 0;
    for (int i = 0; i < static_cast<int>(std::size(kTabs)); i++) {
        std::string name = tr(kTabs[i].name);
        const size_t news = kTabs[i].kind == PageKind::Installed && s.mods ? installer::updates(*s.mods).size() : 0;
        const bool here = kTabs[i].kind == root;
        const Style style{.size = 21, .color = here ? kText : kSoft, .weight = 600, .middle = true};
        const float words = c.measure(name, {.size = 21, .weight = 600}).w;
        const Rect r{at, 34, words + 36 + (news ? 34 : 0), 48};
        const Id me = id("tab", i);
        if (here) current = i;
        if (ui.item(me, r)) s.tab(ui, kTabs[i].kind);
        if (ui.lit(me)) c.fill(r, kCard, 10);
        ui.ring(me, r, 10);
        c.text({r.x + 18, r.y, words + 4, r.h}, name, style);
        if (news) {
            c.fill({r.x + words + 26, r.y + 12, 25, 25}, kAccent, 12.5f);
            c.text({r.x + words + 26, r.y + 12, 25, 25}, std::to_string(news), {.size = 15, .color = kOnAccent, .weight = 700, .align = Align::Center, .middle = true});
        }
        if (here) c.fill({r.x + 18, r.bottom() - 5, words, 3}, kAccent, 1.5f);
        at = r.right() + 6;
    }
    const int tabs = static_cast<int>(std::size(kTabs));
    if (ui.in.nextTab) s.tab(ui, kTabs[(current + 1) % tabs].kind);
    if (ui.in.previousTab) s.tab(ui, kTabs[(current + tabs - 1) % tabs].kind);

    const bool deep = s.pages.size() > 1;
    const std::string label = tr(deep ? S::Back : S::Close);
    const float button = ui.buttonWidth(label, deep);
    if (ui.button(id("leave"), {x + w - button, 34, button, 48}, label, false, deep ? "\uE72B" : nullptr) && !s.back(ui)) stay = false;
    const Rect gear{x + w - button - 14 - 48, 34, 48, 48};
    const Id me = id("gear");
    const bool there = s.page().kind == PageKind::Settings;
    if (ui.item(me, gear) && !there) {
        pictures::measure();
        s.keysOpen = false;
        s.go(ui, {PageKind::Settings});
    }
    c.fill(gear, ui.lit(me) ? kCardHover : kCard, 12);
    c.outline(gear, kLine, 1, 12);
    ui.ring(me, gear, 12);
    c.text(gear, "\uE713", {.size = 21, .color = there ? kAccent : kText, .align = Align::Center, .middle = true, .icon = true});
    selfButton(s, ui, gear.x - 14, 34);
}

int today() {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return static_cast<int>(((static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 864000000000ull);
}
}  // namespace

bool draw(Screens& s, Ui& ui) {
    Canvas& c = ui.c;
    s.state = list::now();
    if (s.state.mods != s.mods || s.stale) {
        s.stale = false;
        s.mods = s.state.mods;
        s.shelves = s.mods ? arrange(*s.mods, today()) : Shelves{};
    }
    if (s.then) ui.focus(std::exchange(s.then, 0));
    bool stay = true;
    const bool searching = s.page().kind == PageKind::Search;
    // Backspace takes a letter away while the player types, and goes back everywhere else, as in the game's own menus.
    const bool typing = s.page().kind == PageKind::Search && s.dialog.kind == Dialog::None && s.mods;
    if (ui.in.erase) {
        s.erasing = typing;
        if (!typing) ui.in.back = true;
    }
    if (!s.erasing) std::erase(ui.in.typed, L'\b');
    if (!searching) s.search.selected = false;
    const bool asking = s.dialog.kind != Dialog::None;
    if (asking) {   // the page stays behind the question, and answers to nothing
        ui.enable(false);
        ui.in.extra = ui.in.selectAll = ui.in.nextTab = ui.in.previousTab = false;
        ui.in.typed.clear();
        ui.in.wheel = 0;
    } else if (ui.in.back) {
        if (searching && s.search.keys) { s.search.keys = false; ui.focus(id("field")); ui.redraw(); }
        else if (searching && s.search.panel) { ui.focus(id("pick", s.search.panel)); s.search.panel = SearchState::None; ui.redraw(); }
        else if (!s.back(ui)) stay = false;
    }
    if (ui.in.extra && s.mods) { s.tab(ui, PageKind::Search); ui.focus(id("field")); }

    const float w = std::min(c.width() - 2 * kMargin, kMaxWidth), x = (c.width() - w) / 2;
    c.fill({0, 0, c.width(), c.height()}, kBack);
    header(s, ui, x, w, stay);
    const Area area{x, w, 104, c.height() - 72};

    if (s.page().kind == PageKind::Installed) {
        installed(s, ui, area);
    } else if (s.page().kind == PageKind::Settings) {
        settingsPage(s, ui, area);
    } else if (!s.mods) {
        if (s.state.loading) {
            c.text({x, c.height() / 2 - 40, w, 60}, tr(S::Loading), {.size = 28, .color = kSoft, .align = Align::Center});
        } else {
            message(ui, area, tr(S::NoList), tr(S::NoListBody));
            const float again = ui.buttonWidth(tr(S::TryAgain));
            ui.firstFocus(id("again"));
            if (ui.button(id("again"), {x + (w - again) / 2, c.height() / 2 + 50, again, 52}, tr(S::TryAgain), true)) list::refresh();
        }
    } else {
        switch (s.page().kind) {
        case PageKind::Discover: discover(s, ui, area); break;
        case PageKind::Categories: categories(s, ui, area); break;
        case PageKind::Search: search(s, ui, area); break;
        case PageKind::Installed: case PageKind::Settings: break;
        case PageKind::Grid: grid(s, ui, area); break;
        case PageKind::Details: details(s, ui, area); break;
        }
    }

    const float y = c.height() - 50;
    if (const int n = library::waiting()) {
        const int soon = static_cast<int>(library::states().size());
        const bool now = soon == n && (reload::asked() || reload::possible());
        const std::string words = !now ? tr(S::RestartFor, {std::to_string(n)}) : reload::asked() ? tr(S::ApplyAsked) : tr(S::ApplyReady, {std::to_string(n)});
        c.text({x, y + 3, w * 0.6f, 28}, words, {.size = 18, .color = kAccent, .weight = 600});
    }
    else if (s.state.offline && s.mods) c.text({x, y + 3, w * 0.6f, 28}, tr(S::Offline), {.size = 17, .color = kWarn});
    else if (s.mods) c.text({x, y + 3, w * 0.6f, 28}, tr(showsUnreviewed() ? S::Source : S::SourceOne), {.size = 16, .color = kFaint});
    float right = x + w;
    const bool pad = ui.in.device == Device::Pad;
    hint(ui, right, y, pad ? "B" : "Esc", tr(asking ? S::Cancel : s.pages.size() > 1 ? S::Back : S::Close));
    hint(ui, right, y, pad ? "A" : "Enter", tr(S::Select));
    hint(ui, right, y, pad ? "LB / RB" : "Tab", tr(S::SwitchTab));
    if (s.mods && !searching) hint(ui, right, y, pad ? "X" : "Ctrl F", tr(S::Search));
    if (asking) {
        ui.enable(true);
        answer(s, ui);
    }
    return stay;
}
}  // namespace ms::store
