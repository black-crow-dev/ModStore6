// Installing and removing: the buttons on a mod's page, and the questions they ask first.
#include <algorithm>
#include "core/paths.h"
#include "core/text.h"
#include "game/reload.h"
#include "screens/pages.h"
#include "store/cars.h"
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
// How it goes with a mod that needs VISE or ViceHook, on the side it would be installed on. Nothing to say: it was made for that.
About about(const Catalogue& list, const Mod& m) {
    if (!m.leans()) return {};
    if (list.vise && m.vise) {
        if (wantsNewer(list, m)) return {tr(S::ViseOlder, {m.viseLeast, vise::version()}), kWarn};
        const bool scripts = std::any_of(m.newest().rules.begin(), m.newest().rules.end(), [](const Rule& r) { return r.to.starts_with("@vise/scripts") || r.to.starts_with("@vise/packages"); });
        if (scripts && !vise::byHand(true).empty() && !vise::runsScripts()) return {tr(S::ViseNoScripts), kWarn};
        return {};
    }
    if (!list.vise && !m.vise) return {};
    const auto lacks = vise::known(m.newest().sha256, list.vise);
    if (list.vise) {
        if (lacks) return *lacks ? About{tr(S::HookLacks, {std::to_string(*lacks)}), kWarn} : About{tr(S::HookFits), kSoft};
        return {(wantsNewer(list, m) ? tr(S::HookNewer, {m.hookLeast, list.bridge}) : tr(S::HookRuns)) + " " + tr(S::ViseLooks), kWarn};
    }
    if (lacks) return *lacks ? About{tr(S::ViseLacks, {listed(vise::names(*lacks))}), kWarn} : About{tr(S::ViseFits), kSoft};
    return {(wantsNewer(list, m) ? tr(S::ViseNewer, {m.viseLeast, viseOn(list, m)}) : tr(S::ViseRuns)) + " " + tr(S::ViseLooks), kWarn};
}
// A change that is waiting: the button to apply it now, where that can be done, or what it is waiting for. The height.
float pending(Ui& ui, const Mod& m, float x, float y, float w, S restart) {
    if (!library::applies(m.id) || !(reload::asked() || reload::possible())) return 10 + note(ui, x, y + 10, w, tr(restart), kAccent);
    if (reload::asked()) return 10 + note(ui, x, y + 10, w, tr(S::ApplyAsked), kGood);
    const std::string now = tr(S::ApplyNow);
    if (ui.button(id("apply"), {x, y + 12, ui.buttonWidth(now, true), 48}, now, false, "\uE768")) { reload::ask(); ui.redraw(); }
    return 70 + ui.c.text({x, y + 70, w, 0}, tr(S::ApplyBody), {.size = 16, .color = kFaint, .lines = 4}).h;
}
Base baseOf(const Catalogue& list) { return list.vise ? Base::Vise : Base::ViceHook; }

// Installs a mod, after the questions it takes.
void begin(Screens& s, Ui& ui, const Mod& m) {
    const Base now = base();
    if (m.id == "vise" || m.id == "vicehook") {
        const Base it = m.id == "vise" ? Base::Vise : Base::ViceHook;
        if (now != it) return changeTo(s, ui, it);
    } else if (m.leans() && now == Base::None) {
        return ask(s, ui, Dialog::Choose, m.id);
    } else if (m.elsewhere) {
        return changeTo(s, ui, otherThan(now), m.id);
    }
    const installer::Outline o = installer::outline(*s.mods, m);
    if (m.unreviewed || !o.moved.empty() || !o.rests.empty() || (m.leans() && m.vise != s.mods->vise) || !about(*s.mods, m).text.empty() || installer::isByHand(m) || o.mods.size() > 1 || m.newest().direct || !o.byHand.empty() || !o.conflicts.empty() || !o.asleep.empty() || !o.hookNew.empty()) ask(s, ui, Dialog::Install, m.id);
    else installer::install(*s.mods, m);
}
}  // namespace

static std::vector<std::string> titles(const std::vector<const Mod*>& mods) {
    std::vector<std::string> out;
    for (const Mod* m : mods) out.push_back(m->name);
    return out;
}
std::string direct(const std::vector<const Mod*>& mods) {
    std::vector<std::string> names, seen;   // two can come from one download
    for (const Mod* m : mods) {
        const Version& v = m->newest();
        if (!v.direct || std::find(seen.begin(), seen.end(), v.sha256) != seen.end()) continue;
        seen.push_back(v.sha256);
        names.push_back(m->name + " " + v.name);
    }
    return names.empty() ? "" : tr(S::Direct, {listed(names)});
}
const char* nameOf(Base base) { return base == Base::Vise ? "VISE" : "ViceHook"; }
std::string viseAway(S text) {
    std::filesystem::path is = vise::lies(), should = paths::port();
    return tr(text, {narrow(is.make_preferred().wstring()), narrow(should.make_preferred().wstring())});
}
Base otherThan(Base base) { return base == Base::Vise ? Base::ViceHook : Base::Vise; }
bool canUse(const Screens& s, Base to) {
    if (!s.mods) return false;
    const auto list = side(*s.mods, to == Base::Vise);
    const Mod* m = list->vise == (to == Base::Vise) ? list->find(idOf(to)) : nullptr;
    if (to == Base::Vise) return vise::canBe() && ((m && !m->elsewhere) || !vise::byHand(true).empty() || !vise::byHand(false).empty());
    return (m && !m->elsewhere) && (!vise::there() || vise::reachable());
}
void changeTo(Screens& s, Ui& ui, Base to, const std::string& then) {
    if (!s.mods) return;
    ask(s, ui, Dialog::Change, then);
    s.dialog.base = to;
    s.dialog.shift = std::make_shared<installer::Shift>(installer::shift(*side(*s.mods, to == Base::Vise)));
}

void ask(Screens& s, Ui& ui, Dialog::Kind kind, const std::string& id) {
    s.dialog = {kind, id, ui.focused(), kind == Dialog::Remove && !library::keptBy(id).empty()};
    if (const Mod* m = kind == Dialog::Install ? s.find(id) : nullptr) s.dialog.hook = m->vise;   // those gain the most from a new one
    ui.focus(0);
    ui.redraw();
}

void toggle(Screens& s, Ui& ui, const std::string& id, bool on) {
    const auto have = library::now();
    const Installed* is = have->find(id);
    if (on) {   // only one of the two runs, and a mod that needs one doesn't bring back the other by itself
        const Base it = id == "vise" ? Base::Vise : id == "vicehook" || placeKey(id) == "vicehook.dll" ? Base::ViceHook : Base::None, now = base();
        const Mod* m = s.find(id);
        if (it != Base::None && now != it && canUse(s, it)) return changeTo(s, ui, it);
        if (m && is && m->leans() && !isPart(id)) {
            if (now == Base::None) return ask(s, ui, Dialog::Choose, id);
            if (m->elsewhere) return changeTo(s, ui, otherThan(now), id);
            if (is->on != now) return changeTo(s, ui, now, id);
        }
    }
    if (const Mod* m = on && is ? s.find(id) : nullptr; m && installer::otherWay(*m, *is)) return begin(s, ui, *m);   // its files are put in place anew
    if (on && is && !installer::sameAs(id).empty()) return ask(s, ui, Dialog::Instead, id);
    bool doubt = !on && (!is || cars::adds(*is));   // a file put in by hand, or cars that a save may have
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
        if (s.dialog.kind == Dialog::None) ask(s, ui, p.lacks ? Dialog::Lacks : !p.same.empty() ? Dialog::Instead : Dialog::Replace, m.id);
        break;
    case installer::Phase::Failed: {
        at += note(ui, x, at, w, tr(S::ErrorTitle), kBad) + 4;
        at += ui.c.text({x, at, w, 0}, p.error, {.size = 17, .color = kSoft, .lines = 6}).h + 14;
        const auto list = p.agreed.base == Base::None ? s.mods : side(*s.mods, p.agreed.base == Base::Vise);
        const Mod* again = list->find(m.id);
        const installer::Older older = again ? installer::older(*list, *again, p) : installer::Older{};
        if (older.mod) {
            const std::string name = older.mod->name + " " + older.version->name, size = sizeText(older.version->size);
            at += ui.c.text({x, at, w, 0}, tr(S::OlderBody, {name}), {.size = 17, .color = kSoft, .lines = 6}).h + 14;
            if (ui.button(main, {x, at, w, tall}, older.mod != again ? tr(S::InstallWith, {name}) : tr(is ? S::UpdateTo : S::InstallVersion, {older.version->name, size}), true, "\uE896")) {
                installer::cancel(m.id);
                installer::install(*list, *again, older.agreed);
            }
            at += tall + 12;
        }
        const float retry = ui.buttonWidth(tr(S::Retry)), cancel = ui.buttonWidth(tr(S::Cancel));
        if (ui.button(older.mod ? id("retry") : main, {x, at, retry, tall}, tr(S::Retry), !older.mod)) {
            installer::cancel(m.id);
            const Base base = p.agreed.base != Base::None && p.agreed.base != ms::store::base() ? p.agreed.base : Base::None;
            if (again && (!is || base != Base::None || installer::hasUpdate(m, *is) || installer::otherWay(m, *is))) installer::install(*list, *again, {.base = base});
        }
        if (ui.button(second, {x + retry + 12, at, cancel, tall}, tr(S::Cancel))) installer::cancel(m.id);
        return at + tall - y;
    }
    case installer::Phase::None: break;
    }
    if (is) {
        const std::string remove = tr(S::Remove);
        const float rw = ui.buttonWidth(remove, true);
        const bool newer = !m.elsewhere && installer::hasUpdate(m, *is), clash = newer && installer::clashes(*s.mods, m), fresh = newer && !clash;
        if (fresh) {
            if (ui.button(main, {x, at, w, tall}, tr(S::UpdateTo, {m.newest().name, sizeText(m.newest().size)}), true, "\uE896")) {
                if (m.newest().direct || installer::otherWay(m, *is) || installer::outline(*s.mods, m).mods.size() > 1 || wantsNewer(*s.mods, m)) ask(s, ui, Dialog::Install, m.id);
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
        if (is->disabled && is->parked && m.elsewhere && base() != Base::None) at += note(ui, x, at, w, tr(S::OnlyOn, {nameOf(otherThan(base())), nameOf(base())}), kSoft) + 12;
        if (!is->disabled && !fresh && installer::otherWay(m, *is)) {
            const Need* by = m.packed ? &m.needs.back() : nullptr;
            const Mod* loader = s.find(by ? by->id : kCarLoader);
            at += note(ui, x, at, w, tr(m.packed ? S::CarToVise : S::CarFromVise), kWarn) + 12;
            const std::string use = tr(S::CarUse, {loader ? loader->name : kCarLoader});
            if (ui.button(id("way"), {x, at, ui.buttonWidth(use), 48}, use)) begin(s, ui, m);
            at += 60;
        }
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
    const Base now = base();
    if (m.leans() && vise::there() && !vise::reachable()) {
        if (vise::lies().empty()) return note(ui, x, at, w, tr(m.vise ? S::ViseIsThere : S::HookAndVise), kWarn);
        const installer::Progress fix = installer::of("vise");
        const bool failed = fix.phase == installer::Phase::Failed;
        if (fix.phase != installer::Phase::None && !failed) return note(ui, x, at, w, tr(S::InstallingNow, {"VISE"}), kSoft);
        const bool can = vise::fixable();
        at += note(ui, x, at, w, failed ? fix.error : viseAway(can ? S::ViseFix : S::ViseAway), failed ? kBad : kWarn);
        if (!can) return at - y;
        if (ui.button(main, {x, at + 14, w, tall}, tr(failed ? S::Retry : S::Fix), true)) { installer::cancel("vise"); installer::fixVise(); }
        return at + 14 + tall - y;
    }
    const bool itself = m.id == "vise" || m.id == "vicehook";
    const Base other = m.elsewhere || itself ? (m.id == "vise" || (m.leans() && !s.mods->vise) ? Base::Vise : Base::ViceHook) : Base::None;
    if (other != Base::None && other != now) {   // it takes a change, or a first choice
        if (!canUse(s, other)) return note(ui, x, at, w, itself ? tr(S::CantBe) : tr(S::OnlyOnThis, {nameOf(other)}) + " " + tr(S::CantBe), kWarn);
        if (ui.button(main, {x, at, w, tall}, now != Base::None ? tr(S::ChangeTo, {nameOf(other)}) : itself ? tr(S::UseIt, {nameOf(other)}) : tr(S::InstallSize, {sizeText(m.newest().size)}), true, "\uE896")) begin(s, ui, m);
        at += tall;
        if (library::waits(m.id)) at += pending(ui, m, x, at, w, S::RestartToDrop);
        if (!itself) at += 12 + note(ui, x, at + 12, w, now == Base::None ? tr(S::OnlyOnThis, {nameOf(other)}) : tr(S::OnlyOn, {nameOf(other), nameOf(now)}), kWarn);
        return at - y;
    }
    if (installer::clashes(*s.mods, m)) return note(ui, x, at, w, tr(S::HookAndVise), kWarn);
    const bool hand = !library::waits(m.id) && installer::isByHand(m);
    if (ui.button(main, {x, at, w, tall}, hand ? tr(S::ReplaceWith, {m.newest().name, sizeText(m.newest().size)}) : tr(S::InstallSize, {sizeText(m.newest().size)}), true, "\uE896")) begin(s, ui, m);
    at += tall;
    if (library::waits(m.id)) at += pending(ui, m, x, at, w, S::RestartToDrop);
    if (m.leans()) {
        const About it = now == Base::None ? About{tr(S::ChooseLater), kSoft} : about(*s.mods, m);
        if (!it.text.empty()) at += 12 + ui.c.text({x, at + 12, w, 0}, it.text, {.size = 17, .color = it.ink, .lines = 8}).h;
    }
    if (m.unreviewed) at += 12 + note(ui, x, at + 12, w, tr(S::UnreviewedNote), kWarn);
    if (hand) at += 10 + note(ui, x, at + 10, w, tr(S::IsByHand), kWarn);
    return at - y;
}

void answer(Screens& s, Ui& ui) {
    if (s.dialog.kind == Dialog::Self) return answerSelf(s, ui);
    if (s.dialog.kind == Dialog::Choose) return choose(s, ui);
    const Dialog d = s.dialog;
    const Mod* m = s.find(d.id);
    const auto have = library::now();
    const Installed* is = have->find(d.id);
    const std::string name = m ? m->name : is ? is->name : d.id;

    struct Line { std::string text; Color ink; };
    std::vector<Line> lines;
    std::string title, yes;
    std::string choice;    // a switch below the text: ViceHook too
    Base instead = Base::None;   // a third way out: use the one the mod was made for
    bool adopts = false;   // it takes the place of one that was put in by hand
    if (d.kind == Dialog::Install && m) {
        const installer::Outline o = installer::outline(*s.mods, *m);
        adopts = installer::isByHand(*m);
        const uint64_t size = o.size + (d.hook ? o.hookSize : 0);
        const bool again = is && installer::otherWay(*m, *is) && !installer::hasUpdate(*m, *is);   // the same version, put in place for the other loader of cars
        title = tr(adopts ? S::AskAdopt : again ? S::AskUse : is ? S::AskUpdate : S::AskInstall, {name});
        yes = again ? tr(S::InstallSize, {sizeText(size)}) : adopts ? tr(S::ReplaceWith, {m->newest().name, sizeText(size)}) : is ? tr(S::UpdateTo, {m->newest().name, sizeText(size)}) : tr(S::InstallSize, {sizeText(size)});
        if (m->unreviewed && !is) lines.push_back({tr(S::UnreviewedAsk, {m->author}), kWarn});
        if (adopts) {
            const std::string has = installer::handVersion(*m);
            const bool newer = !has.empty() && compareVersions(has, m->newest().name) > 0;
            lines.push_back({tr(S::AdoptBody, {m->newest().name}) + (has.empty() || newer ? "" : " " + tr(S::AdoptFrom, {has})), kSoft});
            if (newer) lines.push_back({tr(S::AdoptNewer, {has, m->newest().name}), kWarn});
            lines.push_back({tr(S::AdoptKeeps), kSoft});
        }
        std::vector<std::string> also;
        for (const Mod* one : o.mods)
            if (one != m && std::find(o.moved.begin(), o.moved.end(), one) == o.moved.end()) also.push_back(one->name + " " + one->newest().name);
        if (!also.empty()) lines.push_back({tr(S::AlsoInstalls, {listed(also)}), kSoft});
        for (const Mod* one : o.mods)
            if (one != m && one->unreviewed && !have->find(one->id)) lines.push_back({tr(S::UnreviewedAlong, {one->name}), kWarn});
        if (!o.moved.empty()) lines.push_back({tr(S::CarsMove, {listed(titles(o.moved))}), kSoft});
        if (!o.rests.empty()) lines.push_back({tr(S::CarsOne) + (o.stops.empty() ? "" : " " + tr(S::CarsStop, {listed(o.stops)})), o.stops.empty() ? kSoft : kWarn});
        if (!o.moved.empty() || (is && !is->disabled && installer::otherWay(*m, *is))) lines.push_back({tr(S::CarSave), kWarn});
        std::vector<const Mod*> come = o.mods;
        if (d.hook && !o.hookNew.empty()) come.push_back(s.find("vicehook"));
        if (const std::string straight = direct(come); !straight.empty()) lines.push_back({straight, kSoft});
        std::vector<std::string> wakes;
        for (const std::string& one : o.asleep) wakes.push_back(have->find(one)->name);
        if (!wakes.empty()) lines.push_back({tr(S::AlsoEnables, {listed(wakes)}), kSoft});
        if (const About it = about(*s.mods, *m); !it.text.empty()) {
            lines.push_back({it.text, it.ink});
            const Base made = m->vise ? Base::Vise : Base::ViceHook;
            if (made != baseOf(*s.mods) && !is && canUse(s, made)) instead = made;
        }
        if (o.vise) lines.push_back({tr(S::ViseMany, {std::to_string(o.vise)}), kWarn});
        if (!o.older.empty()) lines.push_back({tr(S::HookOlder, {listed(o.older), s.find("vicehook") ? s.find("vicehook")->newest().name : ""}), kWarn});
        if (!o.byHand.empty()) lines.push_back({tr(S::NeedsByHand, {listed(o.byHand)}), kWarn});
        if (!o.hookNew.empty()) choice = tr(S::HookAlso, {o.hookHas, o.hookNew});
        if (o.hookByHand) lines.push_back({tr(S::HookByHand), kSoft});
        if (!o.conflicts.empty()) lines.push_back({tr(S::ClashesWith, {listed(o.conflicts)}), kWarn});
    } else if (d.kind == Dialog::Change && d.shift) {
        const installer::Shift& to = *d.shift;
        const Base now = base(), from = otherThan(d.base);
        const auto list = side(*s.mods, d.base == Base::Vise);
        const Mod* then = d.id.empty() ? nullptr : list->find(d.id);
        const installer::Outline o = then ? installer::outline(*list, *then) : installer::Outline{};
        uint64_t size = to.size;
        for (const Mod* one : o.mods)
            if (std::find(to.parts.begin(), to.parts.end(), one) == to.parts.end() && !(one == then && is)) size += one->newest().size;
        title = tr(now == Base::None || now == d.base ? S::AskUse : S::AskChange, {nameOf(d.base)});
        yes = size ? tr(S::ChangeGet, {sizeText(size)}) : tr(S::Change);
        if (now == Base::None) yes = size ? tr(S::InstallSize, {sizeText(size)}) : tr(S::UseIt, {nameOf(d.base)});
        std::vector<std::string> also;
        for (const Mod* one : to.parts) also.push_back(one->name + " " + one->newest().name);
        for (const Mod* one : o.mods)
            if (std::find(to.parts.begin(), to.parts.end(), one) == to.parts.end() && !(one == then && is)) also.push_back(one->name + " " + one->newest().name);
        if (then && then->unreviewed && !is) lines.push_back({tr(S::UnreviewedAsk, {then->author}), kWarn});
        if (now == from) lines.push_back({tr(S::ChangeOff, {nameOf(from)}), kSoft});
        if (!also.empty()) lines.push_back({tr(S::ChangeGets, {listed(also)}), kSoft});
        std::vector<const Mod*> come = to.parts;
        come.insert(come.end(), o.mods.begin(), o.mods.end());
        if (const std::string straight = direct(come); !straight.empty()) lines.push_back({straight, kSoft});
        if (to.carried) lines.push_back({to.carried == 1 ? tr(S::ChangeMovesOne) : tr(S::ChangeMoves, {std::to_string(to.carried)}), kSoft});
        if (!to.woken.empty()) lines.push_back({tr(S::ChangeWoken, {listed(to.woken)}), kSoft});
        if (then && !is) if (const About it = about(*list, *then); !it.text.empty()) lines.push_back({it.text, it.ink});
        if (!to.parked.empty()) lines.push_back({tr(S::ChangeParked, {nameOf(from), listed(to.parked)}), kWarn});
        if (!to.doubtful.empty()) lines.push_back({tr(S::ChangeDoubt, {nameOf(d.base), listed(to.doubtful)}), kWarn});
        if (!to.left.empty() && now != d.base) lines.push_back({tr(S::ChangeLeft, {listed(to.left)}), kWarn});
        if (!o.conflicts.empty()) lines.push_back({tr(S::ClashesWith, {listed(o.conflicts)}), kWarn});
        lines.push_back({tr(S::ChangeRestart), kSoft});
    } else if (const Version* old = d.kind == Dialog::GoBack && m && is ? installer::earlier(*m, *is) : nullptr) {
        title = tr(S::AskGoBack, {name, old->name});
        yes = tr(S::GoBack, {old->name});
        lines.push_back({tr(S::GoBackBody, {m->newest().name}), kSoft});
    } else if (d.kind == Dialog::Lacks) {
        title = tr(S::AskLacks, {name});
        yes = tr(S::Anyway);
        const installer::Progress p = installer::of(d.id);
        const bool onVise = p.agreed.base == Base::None ? s.mods->vise : p.agreed.base == Base::Vise;
        lines.push_back({onVise ? tr(S::HookLacks, {std::to_string(p.lacks)}) : tr(S::ViseLacks, {listed(vise::names(p.lacks))}), kWarn});
        const Mod* hook = s.find("vicehook");
        if (!onVise && hook && compareVersions(hook->newest().name, std::string(vise::kComparedWith) + ".99") > 0)
            lines.push_back({tr(S::HookUnknown, {vise::kComparedWith, hook->newest().name}), kSoft});
    } else if (d.kind == Dialog::Instead) {
        std::vector<std::string> others;
        for (const std::string& one : is ? installer::sameAs(d.id) : installer::of(d.id).same)
            if (const Installed* other = have->find(one)) others.push_back(other->name);
        title = tr(S::AskInstead, {name});
        yes = tr(S::InsteadYes);
        lines.push_back({tr(S::InsteadBody, {listed(others)}), kWarn});
        lines.push_back({tr(S::InsteadOff), kSoft});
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
        if (is && !is->disabled && cars::adds(*is)) lines.push_back({tr(S::CarSave), kWarn});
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
    const std::string third = instead == Base::None ? "" : tr(S::ChangeTo, {nameOf(instead)});
    ui.firstFocus(d.kind == Dialog::Install && !adopts && instead == Base::None ? id("yes") : id("no"));   // one press too many must not cost anything
    if (!third.empty() && ui.button(id("instead"), {box.x + 40, y, ui.buttonWidth(third), 54}, third)) {
        const Id focus = d.focus;
        changeTo(s, ui, instead, d.id);
        s.dialog.focus = focus;
        return;
    }
    const bool agreed = ui.button(id("yes"), {box.right() - 40 - a, y, a, 54}, yes, true);
    const bool no = ui.button(id("no"), {box.right() - 40 - a - 14 - b, y, b, 54}, tr(S::Cancel)) || ui.in.back;
    if (!agreed && !no) return;
    const installer::Progress before = installer::of(d.id);
    if (d.kind == Dialog::Replace || d.kind == Dialog::Lacks || d.kind == Dialog::Instead) installer::cancel(d.id);   // the question is answered
    if (agreed && d.kind == Dialog::Remove) installer::remove(d.id);
    else if (agreed && d.kind == Dialog::Disable) installer::enable(s.mods.get(), d.id, false);
    else if (agreed && d.kind == Dialog::Instead && is) {
        for (const std::string& one : installer::sameAs(d.id)) installer::enable(s.mods.get(), one, false);
        installer::enable(s.mods.get(), d.id, true);
    }
    else if (agreed && d.kind == Dialog::GoBack && m) installer::goBack(*m);
    else if (agreed && d.kind == Dialog::Change) {
        const auto list = side(*s.mods, d.base == Base::Vise);
        const Mod* then = d.id.empty() ? nullptr : list->find(d.id);
        if (then) installer::install(*list, *then, {.replace = installer::isByHand(*then) ? installer::Replace::Own : installer::Replace::Ask, .base = d.base});
        else installer::use(*list);
    }
    else if (agreed && m && (d.kind == Dialog::Lacks || d.kind == Dialog::Instead || (d.kind == Dialog::Replace && (before.agreed.base != Base::None || before.agreed.instead)))) {   // as it was agreed before
        const auto list = before.agreed.base == Base::None ? s.mods : side(*s.mods, before.agreed.base == Base::Vise);
        installer::Agreed how = before.agreed;
        if (d.kind == Dialog::Lacks) how.anyway = true;
        else if (d.kind == Dialog::Instead) how.instead = true;
        else how.replace = installer::Replace::All;
        if (const Mod* it = list->find(d.id)) installer::install(*list, *it, how);
    }
    else if (agreed && m) {
        const auto lacks = vise::known(m->newest().sha256, s.mods->vise);   // then the question has just said it
        const bool older = d.kind == Dialog::Install && !installer::outline(*s.mods, *m).older.empty();
        const bool hook = d.kind == Dialog::Replace ? before.agreed.newHook : older || (d.hook && !choice.empty());
        std::vector<const Mod*> same;   // ViceLuau is a part of ViceHook's download: one answer does for both
        if (d.kind == Dialog::Install && m->newest().direct)
            for (const Mod* u : installer::updates(*s.mods))
                if (u != m && u->newest().sha256 == m->newest().sha256) same.push_back(u);
        installer::install(*s.mods, *m, {d.kind == Dialog::Replace ? installer::Replace::All : adopts ? installer::Replace::Own : installer::Replace::Ask, lacks.has_value(), hook, Base::None, false, d.kind == Dialog::Replace ? before.agreed.changed : std::vector<std::string>{}});
        for (const Mod* u : same) if (installer::of(u->id).phase == installer::Phase::None) installer::install(*s.mods, *u);
    }
    s.dialog = {};
    ui.focus(d.focus);
    ui.redraw();
}
}  // namespace ms::store
