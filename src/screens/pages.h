// What the store's pages share. Each page is a function that draws itself (see ui/ui.h).
#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/strings.h"
#include "core/text.h"
#include "store/catalogue.h"
#include "store/installer.h"
#include "store/list.h"
#include "ui/theme.h"
#include "ui/ui.h"

namespace ms::store {
enum class PageKind { Discover, Categories, Search, Installed, Grid, Details, Settings };
enum class Order { Popular, Newest, Updated, Name };
enum class Made { Any, ViceHook, Vise, Neither };   // what a mod was made for
struct Page {
    PageKind kind = PageKind::Discover;
    std::string id;                  // a category, or a mod
    Order order = Order::Popular;
    ui::Id focus = 0;                // where the focus was when another page was opened on top
    int picture = 0;
};

struct SearchState {
    std::string text, category;      // category "": all
    Order order = Order::Popular;
    Made made = Made::Any;
    bool alone = false, noAdult = false, mine = false, reviewed = false;   // only mods that need no other; none marked 18+; none made for the one the player doesn't use; only aVIary's
    bool keys = false;               // the on-screen keyboard is up
    bool selected = false;           // the whole text is, after Ctrl+A
    enum Panel { None, Category, Sort, MadeFor, Filters } panel = None;   // the choices that are open under the field
};

struct Shelves {                     // what is worked out once from a list
    std::vector<const Mod*> featured, popular, fresh, updated, github;
    std::vector<std::pair<std::string, int>> categories;
    int made[4] = {};                // how many there are of each Made
    int others = 0;                  // mods nobody has reviewed, that the player hasn't asked to see
    std::unordered_map<std::string, const Mod*> files;   // main files -> the mod they belong to, to recognise those put in by hand
};

struct Dialog {                      // a question over the page
    enum Kind { None, Install, Replace, Lacks, Remove, Disable, GoBack, Self, Choose, Change, Instead } kind = None;
    std::string id;                  // of the mod; Change: the one to install then, if any
    ui::Id focus = 0;                // where the focus was
    bool keeps = false;              // Remove: some settings stay
    bool hook = false;               // Install: update ViceHook too, where there is a newer one
    Base base = Base::None;          // Change: to this one
    std::shared_ptr<const installer::Shift> shift;   // what that takes
};

struct Screens {
    std::shared_ptr<const Catalogue> mods;
    list::State state;
    Shelves shelves;
    SearchState search;
    Dialog dialog;
    ui::Id then = 0;                 // gets the focus in the next drawing, when it is there
    bool stale = false;              // the shelves have to be worked out again
    bool keysOpen = false;           // Settings: the keys to choose from
    bool erasing = false;            // Backspace went down while typing: only then does holding it take more letters away
    std::vector<Page> pages{Page{}};
    const Mod* find(std::string_view id) const { return mods ? mods->find(id) : nullptr; }
    Page& page() { return pages.back(); }
    void go(ui::Ui& ui, Page to);    // a page on top of this one
    bool back(ui::Ui& ui);           // false: this was the first
    void tab(ui::Ui& ui, PageKind kind);
};

struct Area { float x, w, top, bottom; };   // where a page may draw

void discover(Screens& s, ui::Ui& ui, const Area& a);
void categories(Screens& s, ui::Ui& ui, const Area& a);
void search(Screens& s, ui::Ui& ui, const Area& a);
void installed(Screens& s, ui::Ui& ui, const Area& a);   // also without a list
void grid(Screens& s, ui::Ui& ui, const Area& a);
void details(Screens& s, ui::Ui& ui, const Area& a);

Shelves arrange(const Catalogue& mods, int day);
bool showsUnreviewed();          // the player wants to see those
bool shown(const Mod& m, bool unreviewed = showsUnreviewed());   // in the lists; what is installed always is, on its own page
Made madeFor(const Mod& m);
std::vector<const Mod*> choose(const Catalogue& mods, const std::string& category, Order order, bool unreviewed = showsUnreviewed());
std::vector<const Mod*> find(const Catalogue& mods, const SearchState& what, bool unreviewed = showsUnreviewed());
void type(SearchState& q, const std::wstring& typed);   // \b takes the last letter away, or everything when it is selected
void cards(Screens& s, ui::Ui& ui, const std::vector<const Mod*>& mods, float x, float y, float width, size_t most, uint64_t shelf);

// settings.cpp
void settingsPage(Screens& s, ui::Ui& ui, const Area& a);   // also without a list
void showUnreviewed(Screens& s, ui::Ui& ui, bool on);
constexpr float kOffer = 92;     // its height
bool offer(Screens& s, ui::Ui& ui, float x, float y, float w, const std::string& title);   // to show the mods nobody has reviewed; true: they are from now on

// search.cpp
bool toggle(ui::Ui& ui, ui::Id id, float& x, float y, const std::string& label, bool on, const char* icon = nullptr);
void orders(ui::Ui& ui, float& x, float y, Order& order);

// actions.cpp
float actions(Screens& s, ui::Ui& ui, const Mod& m, float x, float y, float width);   // Install, Remove, how far it is; the height
void toggle(Screens& s, ui::Ui& ui, const std::string& id, bool on);   // enables or disables, asking first where it matters
void ask(Screens& s, ui::Ui& ui, Dialog::Kind kind, const std::string& id);
void answer(Screens& s, ui::Ui& ui);            // draws the question that is open
void changeTo(Screens& s, ui::Ui& ui, Base base, const std::string& then = {});   // asks; then: a mod to install after it
const char* nameOf(Base base);
Base otherThan(Base base);
std::string viseAway(S text);                  // where their VISE is and where it should be
bool canUse(const Screens& s, Base base);       // the store can put it here, or it is there
std::string direct(const std::vector<const Mod*>& mods);   // says which of them come straight from their author, "" when none does

// choose.cpp
void choose(Screens& s, ui::Ui& ui);            // VISE or ViceHook, side by side
float running(Screens& s, ui::Ui& ui, float x, float y, float w);   // what the mods run on, over the installed ones; the height

// self.cpp: the new version of the store itself
float selfButton(Screens& s, ui::Ui& ui, float right, float y);   // its width, 0 when there is none
void answerSelf(Screens& s, ui::Ui& ui);

// parts.cpp
constexpr int kColumns = 5;
constexpr float kGap = 22, kCardHeight = 330;
float cardWidth(float width);
bool card(ui::Ui& ui, const Mod& m, const ui::Rect& r, uint64_t shelf);   // true: chosen
bool link(ui::Ui& ui, ui::Id id, float right, float y, const std::string& label);
void picture(ui::Ui& ui, const Mod& m, size_t which, const ui::Rect& r, float radius);
float chip(ui::Ui& ui, float x, float y, const std::string& text, ui::Color ink, const char* icon = nullptr);   // its width
std::string listed(const std::vector<std::string>& names, size_t most = 6);   // a, b, c and 4 more
void message(ui::Ui& ui, const Area& a, const std::string& title, const std::string& body);

struct Look { const char* icon; ui::Color from, to, ink; S name; };   // ink: of the icon
void emblem(ui::Ui& ui, const ui::Rect& box, const Look& look, bool lit = false);   // the icon, large; lit like neon when chosen
Look lookOf(const std::string& category);
void drawSign(ui::Ui& ui, const ui::Rect& box, const char* icon, ui::Color ink);   // one of icons.h, or of the system's icon font
std::string modCount(size_t n);
std::string categoryName(const std::string& category);

// words.cpp
std::string shortNumber(int64_t n);          // 559K, 559 mil
std::string dateText(const std::string& iso);   // Dec 22, 2026
std::string sizeText(uint64_t bytes);
std::string plainText(const std::string& markdown);
}  // namespace ms::store
