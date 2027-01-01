// Discover, Categories, and the grid of one category or order.
#include <algorithm>
#include <map>
#include "screens/pages.h"
#include "store/plan.h"
#include "store/vise_home.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

namespace {
bool before(const Mod* a, const Mod* b, Order order) {
    switch (order) {
    case Order::Popular: if (a->downloads != b->downloads) return a->downloads > b->downloads; break;
    case Order::Newest: if (a->created != b->created) return a->created > b->created; break;
    case Order::Updated: if (a->newest().released != b->newest().released) return a->newest().released > b->newest().released; break;
    case Order::Name: break;
    }
    return a->sortName < b->sortName;
}

// The words beside the picture, never over it: most pictures are screenshots full of text.
bool hero(Ui& ui, const Mod& m, const Rect& r, bool large) {
    Canvas& c = ui.c;
    const Id me = id(m.id, 100);
    const bool chosen = ui.item(me, r);
    if (r.bottom() < 0 || r.y > c.height()) return chosen;
    const Color back = ui.lit(me) ? kCardHover : kCard;
    c.fill(r, back, kRadius);
    ui.ring(me, r, kRadius);
    if (large) {
        const float words = std::floor(r.w * 0.36f);
        const Rect p{r.x + words, r.y, r.w - words, r.h};
        picture(ui, m, 0, p, kRadius);
        c.fade({p.x, p.y, 130, p.h}, back, back.with(0), 0, true);
        const float x = r.x + 36, w = words - 40;
        const float name = c.measure(m.name, {.size = 38, .weight = 700, .lines = 2}, w).h, about = c.measure(m.summary, {.size = 20, .lines = 4}, w).h;
        float y = r.midY() - (30 + name + 14 + about) / 2;
        c.text({x, y, w, 26}, tr(S::Featured), {.size = 17, .color = kAccent, .weight = 700});
        c.text({x, y + 30, w, name}, m.name, {.size = 38, .color = kText, .weight = 700, .lines = 2});
        c.text({x, y + 44 + name, w, about}, m.summary, {.size = 20, .color = kSoft, .lines = 4});
    } else {
        const Rect p{r.x + 10, r.y + 10, std::floor(r.w * 0.46f), r.h - 20};
        picture(ui, m, 0, p, 9);
        const float x = p.right() + 20, w = r.right() - x - 18;
        const float name = c.measure(m.name, {.size = 23, .weight = 700, .lines = 2}, w).h, about = c.measure(m.summary, {.size = 16, .lines = 3}, w).h;
        const float y = r.midY() - (name + 6 + about) / 2;
        c.text({x, y, w, name}, m.name, {.size = 23, .color = kText, .weight = 700, .lines = 2});
        c.text({x, y + name + 6, w, about}, m.summary, {.size = 16, .color = kSoft, .lines = 3});
    }
    return chosen;
}
}  // namespace

void cards(Screens& s, Ui& ui, const std::vector<const Mod*>& mods, float x, float y, float width, size_t most, uint64_t shelf) {
    const float w = cardWidth(width);
    for (size_t i = 0; i < mods.size() && i < most; i++) {
        const Rect r{x + (i % kColumns) * (w + kGap), y + (i / kColumns) * (kCardHeight + kGap), w, kCardHeight};
        if (card(ui, *mods[i], r, shelf)) s.go(ui, {PageKind::Details, mods[i]->id});
    }
}

Made madeFor(const Mod& m) {
    if (m.vise || m.id == "vise") return Made::Vise;
    return m.hook || m.id == "vicehook" ? Made::ViceHook : Made::Neither;
}

std::vector<const Mod*> choose(const Catalogue& mods, const std::string& category, Order order, bool unreviewed) {
    std::vector<const Mod*> out;
    for (const Mod& m : mods.mods)
        if (shown(m, unreviewed) && (category.empty() || std::find(m.categories.begin(), m.categories.end(), category) != m.categories.end())) out.push_back(&m);
    std::sort(out.begin(), out.end(), [order](const Mod* a, const Mod* b) { return before(a, b, order); });
    return out;
}

Shelves arrange(const Catalogue& mods, int day) {
    Shelves s;
    const auto front = [&](Order order) {
        auto all = choose(mods, "", order);
        std::erase_if(all, [](const Mod* m) { return m->adult || m->unreviewed; });
        return all;
    };
    s.github = choose(mods, kUnreviewed, Order::Popular);   // on a shelf of their own, below what was reviewed
    std::erase_if(s.github, [](const Mod* m) { return m->adult; });
    s.popular = front(Order::Popular);
    // Featured: three of the fifteen most downloaded that have a picture, others each day.
    std::vector<const Mod*> good;
    const Base now = base();
    const auto fits = [&](const Mod& m) {   // for this player: none made for the one they don't use; before they have chosen, all
        return now == Base::None || !(m.elsewhere || (now == Base::Vise ? m.hook || (m.vise && !mods.vise) : m.vise));
    };
    for (const Mod* m : s.popular)
        if (!m->images.empty() && !m->framework && fits(*m) && good.size() < 15) good.push_back(m);
    for (size_t i = 0; i < good.size() && i < 3; i++) s.featured.push_back(good[(static_cast<size_t>(day) * 3 + i) % good.size()]);
    s.fresh = front(Order::Newest);
    for (const Mod* m : front(Order::Updated))   // a new mod isn't also an updated one
        if (std::find(s.fresh.begin(), s.fresh.begin() + std::min<size_t>(kColumns, s.fresh.size()), m) == s.fresh.begin() + std::min<size_t>(kColumns, s.fresh.size()))
            s.updated.push_back(m);
    std::map<std::string, int> counts;
    for (const Mod& m : mods.mods) {
        if (!shown(m)) { s.others += m.unreviewed && !m.adult && !showsUnreviewed(); continue; }
        for (const std::string& c : m.categories) counts[c]++;
        s.made[static_cast<int>(madeFor(m))]++;
        s.made[0]++;
    }
    s.categories.assign(counts.begin(), counts.end());
    std::stable_sort(s.categories.begin(), s.categories.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    for (const Mod& m : mods.mods)
        if (!m.unreviewed || showsUnreviewed()) for (const Rule& r : m.newest().rules)
            if (isPlugin(r.from) && r.from.find_first_of("*?[{") == std::string::npos && (r.to.empty() || !r.to.ends_with('/')))
                s.files.emplace(placeKey(r.to.empty() ? r.from.substr(r.from.rfind('/') + 1) : r.to), &m);
    return s;
}

void discover(Screens& s, Ui& ui, const Area& a) {
    Canvas& c = ui.c;
    const Rect view{a.x - 12, a.top, a.w + 24, a.bottom - a.top};
    const float heroes = s.shelves.featured.size() == 3 ? 436.f : 0.f, shelf = 56 + kCardHeight + 34;
    float y = view.y + 12 + ui.scroll(id("discover"), view, 12 + (heroes ? heroes + 40 : 0) + 3 * shelf + (!s.shelves.github.empty() ? shelf + 26 : s.shelves.others ? 126 : 0));
    if (heroes) {
        const float side = (a.w - kGap) * 0.34f, big = a.w - kGap - side, half = (heroes - kGap) / 2;
        const auto& f = s.shelves.featured;
        ui.firstFocus(id(f[0]->id, 100));
        const Rect places[3] = {{a.x, y, big, heroes}, {a.x + big + kGap, y, side, half}, {a.x + big + kGap, y + half + kGap, side, half}};
        for (int i = 0; i < 3; i++)
            if (hero(ui, *f[i], places[i], i == 0)) s.go(ui, {PageKind::Details, f[i]->id});
        y += heroes + 40;
    }
    const struct { S title; const std::vector<const Mod*>& mods; Order order; } shelves[] = {
        {S::Popular, s.shelves.popular, Order::Popular}, {S::New, s.shelves.fresh, Order::Newest}, {S::Updated, s.shelves.updated, Order::Updated}};
    uint64_t n = 1;
    for (const auto& one : shelves) {
        c.text({a.x, y, 700, 40}, tr(one.title), {.size = 27, .color = kText, .weight = 700});
        if (link(ui, id("all", n), a.x + a.w, y + 2, tr(S::SeeAll))) s.go(ui, {PageKind::Grid, "", one.order});
        cards(s, ui, one.mods, a.x, y + 56, a.w, kColumns, n++);
        y += shelf;
    }
    if (!s.shelves.github.empty()) {
        c.text({a.x, y, 700, 40}, tr(S::FromGitHub), {.size = 27, .color = kText, .weight = 700});
        if (link(ui, id("all", n), a.x + a.w, y + 2, tr(S::SeeAll))) s.go(ui, {PageKind::Grid, kUnreviewed});
        c.text({a.x, y + 40, a.w * 0.7f, 28}, tr(S::FromGitHubBody), {.size = 18, .color = kFaint});
        cards(s, ui, s.shelves.github, a.x, y + 82, a.w, kColumns, n);
    } else if (s.shelves.others) {
        if (offer(s, ui, a.x, y, a.w, tr(S::OfferTitle, {std::to_string(s.shelves.others)})))
            for (const Mod* m : choose(*s.mods, kUnreviewed, Order::Popular))
                if (!m->adult) { s.then = id(m->id, n); break; }   // the first on the shelf that takes this place
    }
    ui.endScroll();
}

void categories(Screens& s, Ui& ui, const Area& a) {
    Canvas& c = ui.c;
    constexpr int columns = 4;
    constexpr float tall = 190;
    const auto& all = s.shelves.categories;
    const Rect view{a.x - 12, a.top, a.w + 24, a.bottom - a.top};
    const float y = view.y + 12 + ui.scroll(id("categories"), view, 24 + ((all.size() + columns - 1) / columns) * (tall + kGap));
    const float w = (a.w - (columns - 1) * kGap) / columns;
    if (!all.empty()) ui.firstFocus(id(all[0].first, 200));
    for (size_t i = 0; i < all.size(); i++) {
        const Rect r{a.x + (i % columns) * (w + kGap), y + (i / columns) * (tall + kGap), w, tall};
        const Id me = id(all[i].first, 200);
        if (ui.item(me, r)) s.go(ui, {PageKind::Grid, all[i].first});
        const Look look = lookOf(all[i].first);
        c.fade(r, look.from, look.to, kRadius);
        if (ui.lit(me)) c.outline(r, kText.with(0.5f), 1.5f, kRadius);
        ui.ring(me, r, kRadius);
        emblem(ui, {r.right() - 128, r.midY() - 50, 100, 100}, look, ui.lit(me));
        c.text({r.x + 28, r.bottom() - 90, r.w - 150, 40}, categoryName(all[i].first), {.size = 27, .color = kText, .weight = 700});
        c.text({r.x + 28, r.bottom() - 52, r.w - 150, 28}, modCount(all[i].second), {.size = 18, .color = kText.with(0.75f)});
    }
    ui.endScroll();
}

void grid(Screens& s, Ui& ui, const Area& a) {
    Page& p = s.page();
    const std::string category = p.id;
    float x = a.x;
    x += ui.c.text({x, a.top + 8, a.w * 0.5f, 46}, category.empty() ? tr(S::AllMods) : categoryName(category), {.size = 32, .color = kText, .weight = 700}).w + 18;
    const std::vector<const Mod*> mods = choose(*s.mods, category, p.order);
    x += ui.c.text({x, a.top + 20, 200, 30}, modCount(mods.size()), {.size = 19, .color = kFaint}).w + 34;
    orders(ui, x, a.top + 14, p.order);
    const Rect view{a.x - 12, a.top + 66, a.w + 24, a.bottom - a.top - 66};
    const float y = view.y + 12 + ui.scroll(id("grid" + category), view, 24 + static_cast<float>((mods.size() + kColumns - 1) / kColumns) * (kCardHeight + kGap));
    if (!mods.empty()) ui.firstFocus(id(mods.front()->id, 10));
    cards(s, ui, mods, a.x, y, a.w, mods.size(), 10);
    ui.endScroll();
}
}  // namespace ms::store
