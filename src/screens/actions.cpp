// Installing and removing: the buttons on a mod's page, and the questions they ask first.
#include <algorithm>
#include "game/reload.h"
#include "screens/pages.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/plan.h"
#include "store/vise_check.h"
#include "store/vise_home.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
float note(Ui& ui, float x, float y, float w, const std::string& text, Color ink) {
    return ui.c.text({x, y, w, 0}, text, {.size = 17, .color = ink, .weight = 600, .lines = 8}).h;
}
struct About { std::string text; Color ink; };
About aboutVise(const Mod& m) {
    if (vise::reachable()) {   // the player has VISE itself
        if (wantsNewerVise(m)) return {tr(S::ViseOlder, {m.viseLeast, vise::version()}), kWarn};
        const bool scripts = std::any_of(m.newest().rules.begin(), m.newest().rules.end(), [](const Rule& r) { return r.to.starts_with("@vise/scripts") || r.to.starts_with("@vise/packages"); });
        if (scripts && !vise::runsScripts()) return {tr(S::ViseNoScripts), kWarn};
        return {tr(S::ViseHome), kSoft};
    }
    if (const auto lacks = vise::known(m.newest().sha256))
        return *lacks ? About{tr(S::ViseLacks, {listed(vise::names(*lacks))}), kWarn} : About{tr(S::ViseFits), kSoft};
    return {(wantsNewerVise(m) ? tr(S::ViseNewer, {m.viseLeast}) : tr(S::ViseRuns)) + " " + tr(S::ViseLooks), wantsNewerVise(m) ? kWarn : kSoft};
}
// A change that is waiting: the button to apply it now, where that can be done, or what it is waiting for. The height.
float pending(Ui& ui, const Mod& m, float x, float y, float w, S restart) {
    if (!library::applies(m.id) || !(reload::asked() || reload::possible())) return 10 + note(ui, x, y + 10, w, tr(restart), kAccent);
    if (reload::asked()) return 10 + note(ui, x, y + 10, w, tr(S::ApplyAsked), kGood);
    const std::string now = tr(S::ApplyNow);
    if (ui.button(id("apply"), {x, y + 12, ui.buttonWidth(now, true), 48}, now, false, "\uE768")) { reload::ask(); ui.redraw(); }
    return 70 + ui.c.text({x, y + 70, w, 0}, tr(S::ApplyBody), {.size = 16, .color = kFaint, .lines = 4}).h;
}
}  // namespace

void ask(Screens& s, Ui& ui, Dialog::Kind kind, const std::string& id) {
    s.dialog = {kind, id, ui.focused(), kind == Dialog::Remove && !library::keptBy(id).empty()};
    if (const Mod* m = kind == Dialog::Install ? s.find(id) : nullptr) s.dialog.hook = m->vise;   // those gain the most from a new one
    ui.focus(0);
    ui.redraw();
}

void toggle(Screens& s, Ui& ui, const std::string& id, bool on) {
    const auto have = library::now();
    const Installed* is = have->find(id);
    bool doubt = !is && !on;   // a file put in by hand
    if (on) doubt = installer::asleep(s.mods.get(), id).size() > 1;
    else if (s.mods)
        for (const Installed& other : have->mods)
            if (const Mod* o = other.disabled ? nullptr : s.find(other.id))
                doubt = doubt || std::any_of(o->needs.begin(), o->needs.end(), [&](const Need& n) { return n.id == id; });
    if (doubt && !on) ask(s, ui, Dialog::Disable, id);
    else installer::enable(s.mods.get(), id, on);
}

float actions(Screens& s, Ui& ui, const Mod& m, float x, float y, float w) {
    constexpr float tall = 54;
    const installer::Progress p = installer::of(m.id);
    const Installed* is = nullptr;
    const auto have = library::now();
    is = have->find(m.id);
    const Id main = id("main"), second = id("second");
    ui.firstFocus(main);
    float at = y;
    switch (p.phase) {
    case installer::Phase::Waiting:
    case installer::Phase::Downloading:
    case installer::Phase::Installing: {
        const float part = p.total ? std::min(1.f, static_cast<float>(static_cast<double>(p.done) / p.total)) : 0;
        const std::string what = p.phase == installer::Phase::Waiting ? tr(S::Waiting) : tr(p.phase == installer::Phase::Downloading ? S::DownloadingNow : S::InstallingNow, {p.mod});
        ui.c.text({x, at, w - 80, 28}, what, {.size = 18, .color = kText, .weight = 600});
        ui.c.text({x, at, w, 28}, std::to_string(static_cast<int>(part * 100)) + "%", {.size = 18, .color = kSoft, .align = Align::Right});
        ui.c.fill({x, at + 36, w, 10}, kCard, 5);
        if (part > 0.02f) ui.c.fill({x, at + 36, w * part, 10}, kAccent, 5);
        at += 62;
        const std::string cancel = tr(S::Cancel);
        if (ui.button(main, {x, at, ui.buttonWidth(cancel), 48}, cancel)) installer::cancel(m.id);
        return at + 48 - y;
    }
    case installer::Phase::Asks:
        if (s.dialog.kind == Dialog::None) ask(s, ui, p.lacks ? Dialog::Lacks : Dialog::Replace, m.id);
        break;
    case installer::Phase::Failed: {
        at += note(ui, x, at, w, tr(S::ErrorTitle), kBad) + 4;
        at += ui.c.text({x, at, w, 0}, p.error, {.size = 17, .color = kSoft, .lines = 6}).h + 14;
        const float retry = ui.buttonWidth(tr(S::Retry)), cancel = ui.buttonWidth(tr(S::Cancel));
        if (ui.button(main, {x, at, retry, tall}, tr(S::Retry), true)) {
            installer::cancel(m.id);
            if (!is || installer::hasUpdate(m, *is)) installer::install(*s.mods, m);
        }
        if (ui.button(second, {x + retry + 12, at, cancel, tall}, tr(S::Cancel))) installer::cancel(m.id);
        return at + tall - y;
    }
    case installer::Phase::None: break;
    }
    if (is) {
        const std::string remove = tr(S::Remove);
        const float rw = ui.buttonWidth(remove, true);
        const bool newer = installer::hasUpdate(m, *is), clash = newer && installer::clashes(*s.mods, m), fresh = newer && !clash;
        if (fresh) {
            if (ui.button(main, {x, at, w, tall}, tr(S::UpdateTo, {m.newest().name, sizeText(m.newest().size)}), true, "\uE896")) {
                if (installer::outline(*s.mods, m).mods.size() > 1 || wantsNewerVise(m)) ask(s, ui, Dialog::Install, m.id);
                else installer::install(*s.mods, m);
            }
            at += tall + 8;
            ui.c.text({x, at, w, 28}, tr(S::HasVersion, {is->version}), {.size = 17, .color = kFaint});
            at += 36;
        }
        if (clash) at += note(ui, x, at, w, tr(S::HookAndVise), kWarn) + 14;
        if (!fresh && is->version != m.newest().name) {
            ui.c.text({x, at, w, 28}, tr(S::HasVersion, {is->version}), {.size = 17, .color = kFaint});
            at += 34;
        }
        const Color ink = is->disabled ? kWarn : kGood;
        ui.c.text({x, at, 30, 34}, is->disabled ? "\uE769" : "\uE73E", {.size = 20, .color = ink, .middle = true, .icon = true});
        ui.c.text({x + 32, at, w - 32, 34}, tr(is->disabled ? S::DisabledWord : S::InstalledWord), {.size = 21, .color = ink, .weight = 600, .middle = true});
        at += 46;
        const std::string sw = tr(is->disabled ? S::Enable : S::Disable);
        const float sww = ui.buttonWidth(sw);
        if (ui.button(fresh ? id("switch") : main, {x, at, sww, tall}, sw, is->disabled && !fresh)) toggle(s, ui, m.id, is->disabled);
        if (ui.button(second, {x + sww + 12, at, rw, tall}, remove, false, "\uE74D")) ask(s, ui, Dialog::Remove, m.id);
        at += tall;
        if (const Version* old = installer::earlier(m, *is)) {
            const std::string back = tr(S::GoBack, {old->name});
            if (ui.button(id("goback"), {x, at + 12, ui.buttonWidth(back, true), 48}, back, false, "\uE7A7")) ask(s, ui, Dialog::GoBack, m.id);
            at += 60;
        }
        if (library::waits(m.id)) at += pending(ui, m, x, at, w, is->disabled ? S::RestartApplies : S::RestartToUse);
        return at - y;
    }
    if (m.vise && vise::there() && !vise::reachable()) return note(ui, x, at, w, tr(S::ViseIsThere), kWarn);
    if (installer::clashes(*s.mods, m)) return note(ui, x, at, w, tr(S::HookAndVise), kWarn);
    const bool hand = !library::waits(m.id) && installer::isByHand(m);
    if (ui.button(main, {x, at, w, tall}, hand ? tr(S::ReplaceWith, {m.newest().name, sizeText(m.newest().size)}) : tr(S::InstallSize, {sizeText(m.newest().size)}), true, "\uE896")) {
        const installer::Outline o = installer::outline(*s.mods, m);
        if (hand || m.vise || o.mods.size() > 1 || !o.byHand.empty() || !o.conflicts.empty() || !o.asleep.empty() || !o.hookNew.empty()) ask(s, ui, Dialog::Install, m.id);
        else installer::install(*s.mods, m);
    }
    at += tall;
    if (library::waits(m.id)) at += pending(ui, m, x, at, w, S::RestartToDrop);
    if (m.vise) {
        const About about = aboutVise(m);
        at += 12 + ui.c.text({x, at + 12, w, 0}, about.text, {.size = 17, .color = about.ink, .lines = 8}).h;
    }
    if (hand) at += 10 + note(ui, x, at + 10, w, tr(S::IsByHand), kWarn);
    return at - y;
}

void answer(Screens& s, Ui& ui) {
    if (s.dialog.kind == Dialog::Self) return answerSelf(s, ui);
    const Dialog d = s.dialog;
    const Mod* m = s.find(d.id);
    const auto have = library::now();
    const Installed* is = have->find(d.id);
    const std::string name = m ? m->name : is ? is->name : d.id;

    struct Line { std::string text; Color ink; };
    std::vector<Line> lines;
    std::string title, yes;
    std::string choice;    // a switch below the text: ViceHook too
    bool adopts = false;   // it takes the place of one that was put in by hand
    if (d.kind == Dialog::Install && m) {
        const installer::Outline o = installer::outline(*s.mods, *m);
        adopts = installer::isByHand(*m);
        const uint64_t size = o.size + (d.hook ? o.hookSize : 0);
        title = tr(adopts ? S::AskAdopt : S::AskInstall, {name});
        yes = adopts ? tr(S::ReplaceWith, {m->newest().name, sizeText(size)}) : tr(S::InstallSize, {sizeText(size)});
        if (adopts) {
            const std::string has = installer::handVersion(*m);
            const bool newer = !has.empty() && compareVersions(has, m->newest().name) > 0;
            lines.push_back({tr(S::AdoptBody, {m->newest().name}) + (has.empty() || newer ? "" : " " + tr(S::AdoptFrom, {has})), kSoft});
            if (newer) lines.push_back({tr(S::AdoptNewer, {has, m->newest().name}), kWarn});
            lines.push_back({tr(S::AdoptKeeps), kSoft});
        }
        std::vector<std::string> also;
        for (const Mod* one : o.mods)
            if (one != m) also.push_back(one->name + " " + one->newest().name);
        if (!also.empty()) lines.push_back({tr(S::AlsoInstalls, {listed(also)}), kSoft});
        std::vector<std::string> wakes;
        for (const std::string& one : o.asleep) wakes.push_back(have->find(one)->name);
        if (!wakes.empty()) lines.push_back({tr(S::AlsoEnables, {listed(wakes)}), kSoft});
        if (m->vise) lines.push_back({aboutVise(*m).text, aboutVise(*m).ink});
        if (o.vise) lines.push_back({tr(S::ViseMany, {std::to_string(o.vise)}), kWarn});
        if (!o.older.empty()) lines.push_back({tr(S::HookOlder, {listed(o.older), s.find("vicehook") ? s.find("vicehook")->newest().name : ""}), kWarn});
        if (!o.byHand.empty()) lines.push_back({tr(S::NeedsByHand, {listed(o.byHand)}), kWarn});
        if (!o.hookNew.empty()) choice = tr(S::HookAlso, {o.hookHas, o.hookNew});
        if (o.hookByHand) lines.push_back({tr(S::HookByHand), kSoft});
        if (!o.conflicts.empty()) lines.push_back({tr(S::ClashesWith, {listed(o.conflicts)}), kWarn});
    } else if (const Version* old = d.kind == Dialog::GoBack && m && is ? installer::earlier(*m, *is) : nullptr) {
        title = tr(S::AskGoBack, {name, old->name});
        yes = tr(S::GoBack, {old->name});
        lines.push_back({tr(S::GoBackBody, {m->newest().name}), kSoft});
    } else if (d.kind == Dialog::Lacks) {
        title = tr(S::AskLacks, {name});
        yes = tr(S::Anyway);
        lines.push_back({tr(S::ViseLacks, {listed(vise::names(installer::of(d.id).lacks))}), kWarn});
        const Mod* hook = s.find("vicehook");
        if (hook && compareVersions(hook->newest().name, std::string(vise::kComparedWith) + ".99") > 0)
            lines.push_back({tr(S::HookUnknown, {vise::kComparedWith, hook->newest().name}), kSoft});
    } else if (d.kind == Dialog::Replace) {
        title = tr(S::AskReplace);
        yes = tr(S::Replace);
        lines.push_back({tr(S::ReplaceBody, {listed(installer::of(d.id).files)}), kSoft});
    } else {
        const bool off = d.kind == Dialog::Disable;
        title = tr(off ? S::AskDisable : S::AskRemove, {name});
        yes = tr(off ? S::Disable : S::Remove);
        std::vector<std::string> users;
        const std::string what = !is && placeKey(d.id) == "vicehook.dll" ? "vicehook" : d.id;
        for (const Installed& other : have->mods)
            if (const Mod* o = other.disabled ? nullptr : s.find(other.id))
                for (const Need& n : o->needs)
                    if (n.id == what) users.push_back(other.name);
        if (!users.empty()) lines.push_back({tr(S::NeededBy, {listed(users)}), kWarn});
        if (off && !is) lines.push_back({tr(S::DisableByHand, {d.id}), kSoft});
        if (!off) lines.push_back({tr(S::RemoveBody), kSoft});
        if (d.keeps) lines.push_back({tr(S::KeepsSettings), kSoft});
    }

    Canvas& c = ui.c;
    const float w = 760, inner = w - 80;
    float h = 40 + 50 + 30 + 56 + 36 + (choice.empty() ? 0.f : 66.f);
    for (const Line& l : lines) h += c.measure(l.text, {.size = 20, .lines = 7}, inner).h + 14;
    c.fill({0, 0, c.width(), c.height()}, Color(0x05060A, 0.72f));
    const Rect box{(c.width() - w) / 2, (c.height() - h) / 2, w, h};
    c.fill(box, kBackTop, 18);
    c.outline(box, kLine, 1, 18);
    float y = box.y + 36;
    c.text({box.x + 40, y, inner, 44}, title, {.size = 29, .color = kText, .weight = 700});
    y += 58;
    for (const Line& l : lines) y += c.text({box.x + 40, y, inner, 0}, l.text, {.size = 20, .color = l.ink, .lines = 7}).h + 14;
    if (float across = box.x + 40; !choice.empty() && toggle(ui, id("hook"), across, y, choice, d.hook)) { s.dialog.hook = !d.hook; ui.redraw(); }
    y = box.bottom() - 36 - 54;
    const float a = ui.buttonWidth(yes), b = ui.buttonWidth(tr(S::Cancel));
    ui.firstFocus(d.kind == Dialog::Install && !adopts ? id("yes") : id("no"));   // one press too many must not cost anything
    const bool agreed = ui.button(id("yes"), {box.right() - 40 - a, y, a, 54}, yes, true);
    const bool no = ui.button(id("no"), {box.right() - 40 - a - 14 - b, y, b, 54}, tr(S::Cancel)) || ui.in.back;
    if (!agreed && !no) return;
    const installer::Progress before = installer::of(d.id);
    if (d.kind == Dialog::Replace || d.kind == Dialog::Lacks) installer::cancel(d.id);   // the question is answered
    if (agreed && d.kind == Dialog::Remove) installer::remove(d.id);
    else if (agreed && d.kind == Dialog::Disable) installer::enable(s.mods.get(), d.id, false);
    else if (agreed && d.kind == Dialog::GoBack && m) installer::goBack(*m);
    else if (agreed && m && d.kind == Dialog::Lacks) installer::install(*s.mods, *m, {before.agreed.replace, true, before.agreed.newHook});
    else if (agreed && m) {
        const auto lacks = vise::known(m->newest().sha256);   // then the question has just said it
        const bool older = d.kind == Dialog::Install && !installer::outline(*s.mods, *m).older.empty();
        const bool hook = d.kind == Dialog::Replace ? before.agreed.newHook : older || (d.hook && !choice.empty());
        installer::install(*s.mods, *m, {d.kind == Dialog::Replace ? installer::Replace::All : adopts ? installer::Replace::Own : installer::Replace::Ask, lacks.has_value(), hook});
    }
    s.dialog = {};
    ui.focus(d.focus);
    ui.redraw();
}
}  // namespace ms::store
