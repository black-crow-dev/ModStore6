// VISE or ViceHook: the question for a player who has neither, and the line that says which one their mods run on. The store
// takes no side: both look the same, stand in the order of the alphabet, and neither is chosen beforehand.
#include <algorithm>
#include "screens/pages.h"
#include "store/installer.h"
#include "store/library.h"
#include "store/vise_home.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
struct Side {
    Base base;
    std::shared_ptr<const Catalogue> list;
    const Mod* mod = nullptr;       // the one the player wants, there
    bool can = false;
    uint64_t size = 0;
    std::string says, counts;
    Color ink = kSoft;
};

Side sideOf(Screens& s, Base base, const std::string& id, bool has) {
    Side o{base, side(*s.mods, base == Base::Vise)};
    const Mod* m = o.list->find(id);
    const bool runs = m && !m->elsewhere, here = canUse(s, base);
    o.can = runs && here;
    size_t made = 0, too = 0;
    for (const Mod& x : o.list->mods)
        if (!x.elsewhere && !x.hidden && x.leans()) (x.vise == (base == Base::Vise) ? made : too)++;
    o.counts = tr(S::RunsCount, {std::to_string(made), std::to_string(too)});
    if (!o.can) { o.says = tr(runs ? S::CantBe : S::CantRun); o.ink = kWarn; return o; }
    o.mod = m;
    const bool madeFor = m->vise == (base == Base::Vise), newer = wantsNewer(*o.list, *m);
    o.says = tr(madeFor ? S::MadeForThis : newer ? S::AsksNewer : S::RunsToo);
    o.ink = madeFor ? kGood : kWarn;
    std::vector<const Mod*> all = installer::shift(*o.list).parts;
    for (const Mod* x : installer::outline(*o.list, *m).mods)
        if (std::find(all.begin(), all.end(), x) == all.end() && !(x == m && has)) all.push_back(x);
    std::vector<std::string> counted;   // two can come from one download
    for (const Mod* x : all)
        if (std::find(counted.begin(), counted.end(), x->newest().sha256) == counted.end()) { counted.push_back(x->newest().sha256); o.size += x->newest().size; }
    if (const std::string from = direct(all); !from.empty()) o.counts += "\n" + from;
    return o;
}
}  // namespace

void choose(Screens& s, Ui& ui) {
    const Dialog d = s.dialog;
    const Mod* m = s.find(d.id);
    const auto close = [&] { s.dialog = {}; ui.focus(d.focus); ui.redraw(); };
    if (!m || base() != Base::None) return close();
    const Installed* is = library::now()->find(d.id);
    // Worked out once for each question: the list is long and this is drawn many times.
    static std::string of;
    static const Catalogue* with;
    static std::vector<Side> sides;
    if (of != d.id || with != s.mods.get()) sides = {sideOf(s, Base::ViceHook, d.id, is), sideOf(s, Base::Vise, d.id, is)};
    of = d.id;
    with = s.mods.get();
    const auto forget = [&] { of.clear(); with = nullptr; sides.clear(); };

    Canvas& c = ui.c;
    const float w = 980, gap = 24, inner = w - 80, half = (inner - gap) / 2, pad = 26;
    const Style body{.size = 20, .color = kSoft, .lines = 6};
    const std::string text = tr(S::ChooseBody, {m->name}) + (m->unreviewed && !is ? " " + tr(S::UnreviewedAsk, {m->author}) : "");
    const float words = c.measure(text, body, inner).h;
    float cards = 0;
    for (const Side& o : sides)
        cards = std::max(cards, pad + 44 + c.measure(o.says, {.size = 19, .weight = 600, .lines = 4}, half - 2 * pad).h + 12 + c.measure(o.counts, {.size = 17, .lines = 8}, half - 2 * pad).h + 24 + 54 + pad);
    const float h = 36 + 58 + words + 26 + cards + 28 + 54 + 36;
    c.fill({0, 0, c.width(), c.height()}, Color(0x05060A, 0.72f));
    const Rect box{(c.width() - w) / 2, (c.height() - h) / 2, w, h};
    c.fill(box, kBackTop, 18);
    c.outline(box, kLine, 1, 18);
    float y = box.y + 36;
    c.text({box.x + 40, y, inner, 44}, tr(S::ChooseTitle), {.size = 29, .color = kText, .weight = 700});
    y += 58;
    c.text({box.x + 40, y, inner, 0}, text, body);
    y += words + 26;
    const Side* chosen = nullptr;
    for (size_t i = 0; i < sides.size(); i++) {
        const Side& o = sides[i];
        const Rect card{box.x + 40 + static_cast<float>(i) * (half + gap), y, half, cards};
        c.fill(card, kCard, 14);
        c.outline(card, kLine, 1, 14);
        const float x = card.x + pad, in = half - 2 * pad;
        float at = card.y + pad;
        c.text({x, at, in, 36}, nameOf(o.base), {.size = 26, .color = o.can ? kText : kFaint, .weight = 700});
        at += 44;
        at += c.text({x, at, in, 0}, o.says, {.size = 19, .color = o.ink, .weight = 600, .lines = 4}).h + 12;
        c.text({x, at, in, 0}, o.counts, {.size = 17, .color = kFaint, .lines = 8});
        const Rect button{x, card.bottom() - pad - 54, in, 54};
        const std::string label = tr(S::UseIt, {nameOf(o.base)}) + (o.size ? " (" + sizeText(o.size) + ")" : "");
        if (o.can) { if (ui.button(id("use", i), button, label)) chosen = &o; }
        else c.text(button, label, {.size = 20, .color = kFaint, .weight = 600, .align = Align::Center, .middle = true});
    }
    y += cards + 28;
    const float b = ui.buttonWidth(tr(S::Cancel));
    ui.firstFocus(id("no"));
    const bool no = ui.button(id("no"), {box.right() - 40 - b, y, b, 54}, tr(S::Cancel)) || ui.in.back;
    if (chosen) {
        const Side o = *chosen;
        forget();
        // Where it touches nothing else there is nothing more to ask.
        const installer::Shift t = installer::shift(*o.list);
        const installer::Outline all = installer::outline(*o.list, *o.mod);
        close();
        if (t.carried || !t.parked.empty() || !t.woken.empty() || !t.left.empty() || !all.conflicts.empty() || installer::isByHand(*o.mod)) changeTo(s, ui, o.base, d.id);
        else installer::install(*o.list, *o.mod, {.base = o.base});
        if (s.dialog.kind != Dialog::None) s.dialog.focus = d.focus;
        return;
    }
    if (no) { forget(); close(); }
}

float running(Screens& s, Ui& ui, float x, float y, float w) {
    if (!s.mods) return 0;
    const Base now = base();
    std::string text;
    Color ink = kWarn;
    bool calm = false;   // nothing the player has to look at
    struct Way { std::string label; Base to; bool retry = false, fix = false; };
    std::vector<Way> ways;
    // A change that is under way, or that didn't work.
    for (const Base to : {Base::ViceHook, Base::Vise}) {
        const installer::Progress p = installer::of(idOf(to));
        if (p.agreed.base == Base::None && p.phase != installer::Phase::Waiting && p.phase != installer::Phase::Downloading && p.phase != installer::Phase::Installing) continue;
        if (p.phase == installer::Phase::None) continue;
        if (p.phase == installer::Phase::Failed || p.phase == installer::Phase::Asks) {
            text = p.error;
            ink = kBad;
            ways = {{tr(S::Retry), to, true}, {tr(S::Cancel), Base::None, true}};
        } else {
            text = p.phase == installer::Phase::Waiting ? tr(S::Waiting) : tr(p.phase == installer::Phase::Downloading ? S::DownloadingNow : S::InstallingNow, {p.mod}) + (p.total ? " " + std::to_string(p.done * 100 / p.total) + "%" : "");
            ink = kText;
            calm = true;
            if (p.phase != installer::Phase::Installing) ways = {{tr(S::Cancel), Base::None, true}};
        }
    }
    const bool sleeps = now == Base::Vise && vise::sleeps();
    if (!text.empty()) {}
    else if (installer::bothHooks()) {
        text = tr(S::BothHooks);
        for (const Base to : {Base::ViceHook, Base::Vise})
            if (canUse(s, to)) ways.push_back({tr(S::KeepOne, {nameOf(to)}), to});
    } else if (const size_t n = installer::behind(*s.mods); n && now == Base::None) {
        text = tr(S::NoneRuns, {std::to_string(n)});
        for (const Base to : {Base::ViceHook, Base::Vise})
            if (canUse(s, to)) ways.push_back({tr(S::UseIt, {nameOf(to)}), to});
    } else if (n && canUse(s, now)) {
        text = tr(S::Behind, {std::to_string(n), nameOf(otherThan(now)), nameOf(now)});
        ways.push_back({tr(S::MoveThem, {nameOf(now)}), now});
    } else if (now != Base::None) {
        const bool away = now == Base::Vise && !vise::lies().empty(), can = away && vise::fixable();
        const installer::Progress fix = installer::of("vise");
        text = sleeps ? tr(S::ViseSleeps) : away ? viseAway(can ? S::ViseFixAll : S::ViseAwayAll) : now == Base::Vise && installer::fixed() ? tr(S::ViseFixed) : tr(S::RunsOn, {nameOf(now)});
        if (!sleeps && !away) { ink = kText; calm = true; }
        if (away && fix.phase == installer::Phase::Failed) { text = fix.error; ink = kBad; }
        if (can) ways.push_back({tr(S::Fix), Base::None, true, true});
        if (canUse(s, otherThan(now))) ways.push_back({tr(S::ChangeTo, {nameOf(otherThan(now))}), otherThan(now)});
    }
    if (text.empty()) return 0;
    const Rect box{x, y, w, 80};
    ui.c.fill(box, kCard, kRadius);
    ui.c.outline(box, calm ? kLine : ink, 1, kRadius);
    float right = box.right() - 16;
    for (size_t i = ways.size(); i-- > 0;) {
        const float bw = ui.buttonWidth(ways[i].label);
        right -= bw;
        if (ui.button(id("way", i), {right, y + 15, bw, 50}, ways[i].label)) {
            if (ways[i].retry) for (const Base to : {Base::ViceHook, Base::Vise}) installer::cancel(idOf(to));
            if (ways[i].fix) installer::fixVise();
            if (ways[i].to != Base::None) changeTo(s, ui, ways[i].to);
            ui.redraw();
        }
        right -= 12;
    }
    ui.c.text({box.x + 24, y, right - box.x - 36, 80}, text, {.size = 18, .color = ink, .weight = 600, .lines = 3, .middle = true});
    return 96;
}
}  // namespace ms::store
