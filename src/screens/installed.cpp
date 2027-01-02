// The mods that are there: those from the store, and those put in by hand.
#include <algorithm>
#include "game/reload.h"
#include "screens/pages.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/plan.h"
#include "store/vise_home.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
const std::string kDot = "  \xC2\xB7  ";
constexpr float kRow = 92, kStep = kRow + 12;

struct Row {
    std::string id, name, line;
    const Mod* mod = nullptr;
    bool disabled = false, hand = false, fresh = false, broken = false;   // fresh: there is an update
};

void draw(Screens& s, Ui& ui, const Row& row, const Rect& r) {
    Canvas& c = ui.c;
    const std::string sw = tr(row.disabled ? S::Enable : S::Disable), remove = tr(S::Remove);
    const float sww = std::max(ui.buttonWidth(tr(S::Enable)), ui.buttonWidth(tr(S::Disable))), rw = ui.buttonWidth(remove, true);
    const std::string update = tr(S::Update);
    const float uw = row.fresh ? ui.buttonWidth(update) + 12 : 0;
    const std::string adopt = tr(S::Adopt);
    const bool can = row.hand && row.mod && !row.disabled && installer::isByHand(*row.mod) && !(row.mod->vise && vise::there() && !vise::reachable()) && !installer::clashes(*s.mods, *row.mod);
    const float aw = can ? ui.buttonWidth(adopt) + 12 : 0;
    const float buttons = row.hand ? aw + sww : uw + sww + 12 + rw;
    const Id me = id(row.id, 300);
    const Rect open{r.x, r.y, r.w - buttons - 40, r.h};
    c.fill(r, row.mod && ui.lit(me) ? kCardHover : kCard, kRadius);
    if (ui.item(me, open) && row.mod) s.go(ui, {PageKind::Details, row.mod->id});
    ui.ring(me, r, kRadius);
    const Rect image{r.x + 10, r.y + 10, 128, 72};
    if (row.mod) picture(ui, *row.mod, 0, image, 8);
    else {
        c.fill(image, kLine, 8);
        c.text(image, "\uE8F1", {.size = 28, .color = kFaint, .align = Align::Center, .middle = true, .icon = true});
    }
    const float x = image.right() + 22, w = open.right() - x - 330;
    c.text({x, r.y + 16, w, 32}, row.name, {.size = 22, .color = row.disabled ? kSoft : kText, .weight = 600});
    c.text({x, r.y + 50, w, 26}, row.line, {.size = 17, .color = kFaint});

    installer::Progress p = installer::of(row.id);
    if (p.phase == installer::Phase::None && row.hand && row.mod) p = installer::of(row.mod->id);
    std::string state;
    Color ink = kSoft;
    if (p.phase == installer::Phase::Failed) { state = p.error; ink = kBad; }
    else if (p.phase == installer::Phase::Asks) { state = tr(S::AskReplace); ink = kWarn; }
    else if (p.phase == installer::Phase::Waiting) state = tr(S::Waiting);
    else if (p.phase != installer::Phase::None) state = tr(p.phase == installer::Phase::Downloading ? S::DownloadingNow : S::InstallingNow, {p.total ? std::to_string(p.done * 100 / p.total) + "%" : ""});
    else if (library::waits(row.id)) {
        const bool soon = library::applies(row.id) && reload::asked();
        state = tr(soon ? S::ApplyAsked : S::RestartApplies);
        ink = soon ? kGood : kAccent;
        if (!soon && library::applies(row.id) && reload::possible()) state.clear();   // the button above says it
    }
    else if (row.broken) { state = tr(S::Broken); ink = kWarn; }
    else if (row.fresh) { state = tr(row.mod->newest().direct ? S::UpdateDirect : S::UpdateReady, {row.mod->newest().name}); ink = kGood; }
    else if (row.disabled) { state = tr(S::DisabledWord); ink = kWarn; }
    if (!state.empty()) {
        const Style style{.size = 17, .color = ink, .weight = 600, .align = Align::Right, .lines = 3};
        const float tall = c.measure(state, style, 310).h;
        c.text({open.right() - 310, r.midY() - tall / 2, 310, tall}, state, style);
    }
    float bx = r.right() - 20 - buttons;
    const float by = r.y + (kRow - 50) / 2;
    if (row.fresh && ui.button(id(row.id, 303), {bx, by, uw - 12, 50}, update, true)) {
        const auto have = library::now();
        if (const Installed* is = have->find(row.id); row.mod->newest().direct || (is && installer::otherWay(*row.mod, *is)) || installer::outline(*s.mods, *row.mod).mods.size() > 1) ask(s, ui, Dialog::Install, row.id);
        else installer::install(*s.mods, *row.mod);
    }
    if (can && ui.button(id(row.id, 304), {bx, by, aw - 12, 50}, adopt)) ask(s, ui, Dialog::Install, row.mod->id);
    bx += uw + aw;
    if (ui.button(id(row.id, 301), {bx, by, sww, 50}, sw)) toggle(s, ui, row.id, row.disabled);
    if (!row.hand && ui.button(id(row.id, 302), {bx + sww + 12, by, rw, 50}, remove, false, "\uE74D")) ask(s, ui, Dialog::Remove, row.id);
}
}  // namespace

void installed(Screens& s, Ui& ui, const Area& a) {
    const auto have = library::now();
    std::vector<Row> store, hand;
    for (const Installed& m : have->mods) {
        Row r{m.id, m.name, m.author + kDot + m.version, s.find(m.id), m.disabled, false};
        if (s.mods && !r.mod) r.line += kDot + tr(s.mods->others.contains(m.id) ? S::NotForStore : S::NotListed);
        else if (!m.asked) r.line += kDot + tr(S::CameAlong);
        r.fresh = r.mod && !r.mod->elsewhere && installer::hasUpdate(*r.mod, m) && installer::of(m.id).phase != installer::Phase::Installing && !installer::clashes(*s.mods, *r.mod);
        r.broken = !library::whole(m);
        store.push_back(std::move(r));
    }
    std::sort(store.begin(), store.end(), [](const Row& x, const Row& y) { return lower(x.name) < lower(y.name); });
    for (const library::ByHand& h : library::byHand()) {
        const auto known = s.shelves.files.find(placeKey(h.file));
        const Mod* m = known == s.shelves.files.end() ? nullptr : known->second;
        hand.push_back({h.file, h.file, m ? tr(S::MaybeIs, {m->name}) : "", m, h.disabled, true});
    }
    if (store.empty() && hand.empty() && (!s.mods || base() == Base::None) && !installer::busy()) { message(ui, a, tr(S::NothingInstalled), tr(S::NothingInstalledBody)); return; }

    const Rect view{a.x - 12, a.top, a.w + 24, a.bottom - a.top};
    const std::vector<const Mod*> news = s.mods ? installer::updates(*s.mods) : std::vector<const Mod*>();
    const size_t ready = library::states().size();
    const bool apply = ready && !reload::asked() && reload::possible();
    const float top = news.empty() && !apply ? 0.f : 70.f, warns = s.mods && (base() != Base::None || installer::behind(*s.mods) || installer::of("vise").phase != installer::Phase::None || installer::of("vicehook").phase != installer::Phase::None) ? 96.f : 0.f;
    const float tall = 12 + warns + top + store.size() * kStep + (hand.empty() ? 0 : 96 + hand.size() * kStep) + 20;
    float y = view.y + 12 + ui.scroll(id("installed"), view, tall);
    if (!store.empty() || !hand.empty()) ui.firstFocus(id(store.empty() ? hand[0].id : store[0].id, 300));
    else ui.firstFocus(id("way", 0));
    if (warns > 0) y += running(s, ui, a.x, y, a.w);
    if (!news.empty()) {
        const std::string all = tr(S::UpdateAll, {std::to_string(news.size())});
        ui.firstFocus(id("updateall"));
        if (ui.button(id("updateall"), {a.x, y, ui.buttonWidth(all, true), 52}, all, true, "\uE896"))
            for (const Mod* m : news) {   // one that comes straight from its author gets its question, and a car that changes its loader
                const Installed* is = have->find(m->id);
                if (!m->newest().direct && !(is && installer::otherWay(*m, *is))) installer::install(*s.mods, *m);
                else if (s.dialog.kind == Dialog::None || m->id == "vicehook") ask(s, ui, Dialog::Install, m->id);
            }
    }
    if (apply) {
        const std::string all = tr(S::ApplyAll, {std::to_string(ready)});
        const float x = news.empty() ? a.x : a.x + ui.buttonWidth(tr(S::UpdateAll, {std::to_string(news.size())}), true) + 14, w = ui.buttonWidth(all, true);
        if (news.empty()) ui.firstFocus(id("applyall"));
        if (ui.button(id("applyall"), {x, y, w, 52}, all, news.empty(), "\uE768")) { reload::ask(); ui.redraw(); }
        ui.c.text({x + w + 20, y, a.x + a.w - x - w - 20, 52}, tr(S::ApplyBody), {.size = 16, .color = kFaint, .lines = 2, .middle = true});
    }
    y += top;
    for (const Row& r : store) { draw(s, ui, r, {a.x, y, a.w, kRow}); y += kStep; }
    if (!hand.empty()) {
        y += 14;
        ui.c.text({a.x, y, a.w, 36}, tr(S::ByHandTitle), {.size = 25, .color = kText, .weight = 700});
        ui.c.text({a.x, y + 38, a.w, 28}, tr(S::ByHandBody), {.size = 18, .color = kFaint});
        y += 82;
        for (const Row& r : hand) { draw(s, ui, r, {a.x, y, a.w, kRow}); y += kStep; }
    }
    ui.endScroll();
}
}  // namespace ms::store
