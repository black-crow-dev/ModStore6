// The row's code against stand-ins for the game's layout and widgets, alone and beside rows of other mods.
#include "../src/game/icon.cpp"        // for the names inside them
#include "../src/game/pause_row.cpp"
#include <cstdlib>
#include <string>
#include <vector>
#include "core/settings.h"
#include "game/game.h"
#include "test.h"

using namespace ms;
using namespace ms::pause_row;

namespace {
constexpr uintptr_t kFakeBase = 0x140000000, kHighlightKind = 0x61A0F90;
constexpr size_t kStyleKey = 0x12C;
constexpr uint32_t kGameLabels[] = {0x8860E613, 0xA08ABCF1, 0x487E79D9, 0x0D50921B, 0x343AA933, kSettingsLabel};
constexpr size_t kPanelMark = 0xF0, kSourceText = 0x100, kHasFocus = 0xF8;   // free places in the stand-ins
void* make() { return calloc(1, 0x400); }

// ---- layout ----
void append(void* parent, void* c) {
    at<void*>(c, kParent) = parent;
    void** slot = &at<void*>(parent, kFirstChild);
    while (*slot) slot = &at<void*>(*slot, kNextSibling);
    *slot = c;
}
void* element(const char* name, uint32_t label) {
    void *row = make(), *tag = make();
    char* text = static_cast<char*>(calloc(1, 64));
    strcpy(text, name);
    at<const char*>(tag, 0) = "Name";
    at<uint8_t>(tag, kFlags) = 0x20;
    at<char*>(tag, kBytes) = text;
    at<uint32_t>(tag, kBytesUsed) = static_cast<uint32_t>(strlen(name) + 1);
    at<uint32_t>(tag, kBytesRoom) = 64;
    append(row, tag);
    at<uint32_t>(row, kSourceText) = label;
    return row;
}
void* stack(const char* type = "rage__fwuiStackPanel") {
    void *panel = make(), *tag = make();
    at<const char*>(tag, 0) = "type";
    at<const char*>(tag, 8) = type;
    append(panel, tag);
    return panel;
}
void* layout(const char* outer = "rage__fwuiStackPanel", bool names = true) {
    void *holder = stack(outer), *list = make();
    append(holder, list);
    for (int i = 0; i < 6; i++) append(list, element(names ? kGameNames[i] : i == 5 ? "pm_setting" : "pm_another", kGameLabels[i]));
    append(list, stack());
    return list;
}
std::string nameAt(void* list, int i) { Name n; return nameOf(child(list, i), n) ? n.text : ""; }

void* copyElement(void* from) {
    Name name;
    nameOf(from, name);
    return element(name.text, at<uint32_t>(from, kSourceText));
}
void insertAfter(void* copy, void* before) {
    at<void*>(copy, kNextSibling) = at<void*>(before, kNextSibling);
    at<void*>(before, kNextSibling) = copy;
    at<void*>(copy, kParent) = at<void*>(before, kParent);
}
void otherModAddsRow(void* list) {   // next to Settings, still saying Settings
    void* copy = copyElement(child(list, 5));
    Name n;
    nameOf(copy, n);
    n.text[n.size - 3] = '~';
    n.text[n.size - 2] = '1';
    insertAfter(copy, child(list, 5));
}

// ---- widgets ----
void* panel(uintptr_t kindOf, std::vector<void*> inside) {
    void* w = make();
    at<uintptr_t>(w, 0) = kFakeBase + kindOf;
    at<uint8_t>(w, kPanelMark) = 1;
    at<uint32_t>(w, kChildCount) = static_cast<uint32_t>(inside.size());
    void** array = static_cast<void**>(calloc(inside.size() + 1, 8));
    for (size_t i = 0; i < inside.size(); i++) array[i] = inside[i];
    at<void**>(w, kChildren) = array;
    return w;
}
void* leaf(uintptr_t kindOf) { void* w = make(); at<uintptr_t>(w, 0) = kFakeBase + kindOf; return w; }
void* widgetRow(uint32_t label) {
    void *bar = leaf(kHighlightKind), *icon = leaf(kIconKind), *text = leaf(kTextKind);
    at<uint32_t>(bar, kStyleKey) = 0x11;
    at<uint64_t>(icon, kTextureSet) = kIconSet;
    at<uint32_t>(icon, kTexture) = kSettingsIcon[0];
    at<uint32_t>(text, kLabel) = label;
    at<uint64_t>(text, kResolved) = 0xABCD;
    void* row = panel(kRowKind, {bar, icon, text});
    at<uint32_t>(row, kStyle) = kSelectedLook | 1;
    return row;
}
std::vector<void*> g_rows;
void* g_shown;   // the list on the screen
void* widgets(void* list) {
    g_rows.clear();
    for (int i = 0; i < count(list) - 1; i++) g_rows.push_back(widgetRow(at<uint32_t>(child(list, i), kSourceText)));
    std::vector<void*> all = g_rows;
    all.push_back(panel(0x631AD00, {}));
    return g_shown = panel(0x631AD00, all);
}
void takeOut(size_t i) {   // as Remove Store does: the widget leaves the list that is on the screen
    void* list = g_shown;
    void** children = at<void**>(list, kChildren);
    for (size_t k = i; k + 1 < at<uint32_t>(list, kChildCount); k++) children[k] = children[k + 1];
    at<uint32_t>(list, kChildCount)--;
    g_rows.erase(g_rows.begin() + i);
}
uint32_t labelOf(size_t i) { return at<uint32_t>(at<void**>(g_rows[i], kChildren)[2], kLabel); }
uint64_t iconSetOf(size_t i) { return at<uint64_t>(at<void**>(g_rows[i], kChildren)[1], kTextureSet); }
uint32_t iconOf(size_t i) { return at<uint32_t>(at<void**>(g_rows[i], kChildren)[1], kTexture); }
void select(size_t row) {
    for (size_t i = 0; i < g_rows.size(); i++) {
        at<uint32_t>(at<void**>(g_rows[i], kChildren)[0], kStyleKey) = i == row ? 0x22 : 0x11;
        at<bool>(g_rows[i], kHasFocus) = i == row;
    }
}
void look(size_t row, uint32_t style) { at<uint32_t>(at<void**>(g_rows[row], kChildren)[0], kStyleKey) = style; }

int g_reachedGame, g_presses;
bool g_pageOpen;   // a mod with a hook at the router's start shows its own page over the menu
void (*g_during)();
void open(void* list) {   // the game reads each layout twice, then builds the widgets
    reading(list);
    reading(list);
    attach(nullptr, panel(0x631AD00, {widgets(list)}), 0);
}
void reset() {
    g_base = kFakeBase;
    g_attach = [](void*, void*, uint8_t) { if (g_during) g_during(); };
    g_route = [](void*, void* event) { return g_pageOpen ? 1 : actions(event, 0, nullptr, 0); };
    g_actions = [](void*, uint32_t, void*, uint8_t) { g_reachedGame++; return 0; };
    g_pageOpen = false;
    g_isPanel = [](void* w) { return at<uint8_t>(w, kPanelMark) == 1 ? w : nullptr; };
    g_attribute = [](void* e, const char* name) -> void* {
        for (void* c = at<void*>(e, kFirstChild); c; c = at<void*>(c, kNextSibling))
            if (at<const char*>(c, 0) && !strcmp(at<const char*>(c, 0), name)) return c;
        return nullptr;
    };
    g_copy = copyElement;
    g_insertAfter = insertAfter;
    g_pressed = [] { g_presses++; };
    g_on = true;
    g_attachesToLook = 0;
    g_ours = nullptr;
    g_isFocused = [](void* w) { return at<bool>(w, kHasFocus); };
    g_during = nullptr;
    g_reachedGame = g_presses = 0;
    icon::g_on = false;
}
void* accept() { return leaf(kAcceptEvent); }
}  // namespace

TEST("the row is added once, last, with its own name, text and icon") {
    reset();
    void* list = layout();
    open(list);
    CHECK(count(list) == 8);
    CHECK(nameAt(list, 5) == "PREFAB_List_Item_Settings" && nameAt(list, 6) == "PREFAB_List_Item_Setti~MS");
    CHECK(labelOf(5) == kSettingsLabel && labelOf(6) == text::kRow);
    CHECK(iconOf(5) == kSettingsIcon[0] && iconOf(6) == kStoreIcon[0] && iconSetOf(6) == kIconSet);   // without an icon of our own
    CHECK(at<uint32_t>(g_rows[6], kStyle) == 1 && at<uint32_t>(g_rows[5], kStyle) == (kSelectedLook | 1));
    void* again = layout();   // the menu is opened a second time
    open(again);
    CHECK(count(again) == 8 && labelOf(6) == text::kRow);
}

namespace {
// The game's textures: what our icon asks for, in order.
uint64_t g_storeObject;
bool g_inStore;
int g_textures, g_registered, g_refuse;   // g_refuse: 1 the texture, 2 adding it, 3 its place, 4 a fault
float g_gameIcon;
void gameTextures(float size) {
    g_storeObject = 0x1234;
    g_inStore = false;
    g_textures = g_registered = g_refuse = 0;
    g_gameIcon = size;
    icon::g_made = 0;
    icon::g_on = true;
    icon::g_game = {&g_storeObject, 0x1234,
        [](uint64_t, const icon::About* about, uint32_t, uint32_t, const icon::Pixels* from, uint32_t, uint8_t, void*, uint64_t, void*) -> void* {
            if (g_refuse == 4) return *reinterpret_cast<void* volatile*>(8);
            const int size = g_gameIcon ? static_cast<int>(g_gameIcon) : 64;
            if (g_refuse == 1 || about->width != size || about->height != size || about->levels != 1 || from->bytes != uint64_t(size) * size * 4) return nullptr;
            g_textures++;
            return make();
        },
        [](void* set) { return set; },
        [](void*, uint32_t name, void*) { return g_refuse != 2 && name == icon::kTextures[(g_textures - 1) % 2]; },
        [](void** store, uint32_t* place, uint64_t name, void*) {
            if (g_refuse == 3 || *store != &g_storeObject || name != icon::kSet) return;
            *place = 7;
            g_inStore = true;
            g_registered++;
        },
        [](void*, uint64_t name) { return g_inStore && name == icon::kSet; },
        [](uint64_t) { return make(); },
        [](float* size, uint64_t, uint32_t, uint8_t*, uint8_t*) -> void* { size[0] = size[1] = g_gameIcon; return size; }};
}
}  // namespace

TEST("our row has our icon, made once, and no other row does") {
    for (const float size : {0.0f, 128.0f}) {   // the game's own isn't loaded yet, or is
        reset();
        gameTextures(size);
        for (int i = 0; i < 3; i++) {
            open(layout());
            CHECK(iconSetOf(6) == icon::kSet && iconOf(6) == icon::kTextures[0]);
            CHECK(iconSetOf(5) == kIconSet && iconOf(5) == kSettingsIcon[0]);
        }
        CHECK(g_textures == 2 && g_registered == 1);
    }
    void* row = widgetRow(kSettingsLabel);   // the look of a selected row
    at<uint32_t>(at<void**>(row, kChildren)[1], kTexture) = kSettingsIcon[1];
    dress(panel(0x631AD00, {widgetRow(kSettingsLabel), row}));
    CHECK(at<uint32_t>(at<void**>(row, kChildren)[1], kTexture) == icon::kTextures[1]);
}

TEST("the row keeps the game's Store icon when ours can't be made") {
    for (int refuse = 1; refuse <= 4; refuse++) {
        reset();
        gameTextures(64);
        g_refuse = refuse;
        open(layout());
        CHECK(iconSetOf(6) == kIconSet && iconOf(6) == kStoreIcon[0] && labelOf(6) == text::kRow && g_on);
        g_refuse = 0;
        CHECK(!icon::ready() && !g_registered);   // it isn't tried again
    }
    reset();
    gameTextures(64);
    g_storeObject = 0;                            // the game hasn't made its store of textures
    CHECK(!icon::ready() && !g_textures);
    g_storeObject = 0x1234;
    CHECK(icon::ready() && icon::ready() && g_registered == 1);
    for (int i = 0; i < 5; i++) { g_inStore = false; icon::ready(); }   // thrown out each time
    CHECK(g_registered == 3 && !icon::ready());
}

TEST("the icon is drawn whole, for each size") {
    for (const int n : {16, 32, 64, 100, 256}) {
        std::vector<uint8_t> look[2] = {std::vector<uint8_t>(n * n * 4), std::vector<uint8_t>(n * n * 4)};
        long long ink[2] = {};
        bool edge = false, even = true;
        for (int k = 0; k < 2; k++) {
            icon::draw(look[k].data(), n, k == 1);
            const auto shown = [&](int x, int y) { return look[k][(y * n + x) * 4 + 3]; };
            for (int y = 0; y < n; y++)
                for (int x = 0; x < n; x++) {
                    ink[k] += shown(x, y);
                    edge = edge || (shown(x, y) && (x == 0 || y == 0 || x == n - 1 || y == n - 1));
                    even = even && abs(shown(x, y) - shown(n - 1 - x, y)) <= 1;
                }
        }
        CHECK(!edge && even);
        CHECK(ink[0] > 255LL * n * n / 10 && ink[1] > ink[0] * 3 / 2);   // an outline, and a filled one
    }
}

TEST("only a press on our own row is taken") {
    reset();
    open(layout());
    for (size_t i = 0; i < 6; i++) { select(i); CHECK(route(nullptr, accept()) == 0); }
    CHECK(g_reachedGame == 6 && g_presses == 0);
    select(6);
    CHECK(route(nullptr, leaf(0x1234)) == 0);   // another command, e.g. back
    CHECK(g_reachedGame == 7 && g_presses == 0);
    CHECK(route(nullptr, accept()) == 1);
    CHECK(g_reachedGame == 7 && g_presses == 1);
    select(99);                                 // nothing selected
    CHECK(route(nullptr, accept()) == 0 && g_presses == 1);
}

TEST("a press under another mod's page doesn't open the store") {
    reset();
    open(layout());
    select(6);                                  // the mouse still moves the focus of the menu behind the page
    g_pageOpen = true;
    CHECK(route(nullptr, accept()) == 1 && g_presses == 0 && g_reachedGame == 0);
    g_pageOpen = false;
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1 && g_reachedGame == 0);
    holdAccept(true);                           // the store is open, or has just closed: nobody gets the press
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1);
    holdAccept(false);
}

TEST("our row works when another mod takes rows of the game out") {
    reset();
    open(layout());
    for (size_t left = 6; left-- > 2;) {   // Store first, as Remove Store does, then more of them
        takeOut(left == 5 ? 2 : 0);
        for (size_t i = 0; i < left; i++) { select(i); CHECK(route(nullptr, accept()) == 0); }
        g_presses = 0;
        select(left);
        CHECK(labelOf(left) == text::kRow && route(nullptr, accept()) == 1 && g_presses == 1);
    }
    // Taken out before we look for the list.
    reset();
    void* list = layout();
    reading(list);
    at<void*>(child(list, 1), kNextSibling) = child(list, 3);
    attach(nullptr, panel(0x631AD00, {widgets(list)}), 0);
    CHECK(g_rows.size() == 6 && labelOf(5) == text::kRow && labelOf(4) == kSettingsLabel);
    select(5);
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1);
}

TEST("our row opens the store whatever the other rows look like") {
    for (size_t other = 0; other < 6; other++)
        for (const uint32_t style : {0x22u, 0x33u}) {   // still lit, or another look: under the mouse, not to be used now
            reset();
            open(layout());
            select(6);
            look(other, style);
            CHECK(route(nullptr, accept()) == 1 && g_presses == 1 && g_reachedGame == 0);
            select(other);                              // and the other way round: ours is the one still lit
            look(6, 0x22);
            CHECK(route(nullptr, accept()) == 0 && g_presses == 1 && g_reachedGame == 1);
        }
}

TEST("rows of other mods stay theirs") {
    reset();
    void* list = layout();
    otherModAddsRow(list);
    otherModAddsRow(list);
    g_during = [] { at<uint32_t>(at<void**>(g_rows[6], kChildren)[2], kLabel) = 0x41000041; };   // one of them names its row
    open(list);
    CHECK(count(list) == 10);
    CHECK(labelOf(5) == kSettingsLabel && labelOf(6) == 0x41000041 && labelOf(7) == kSettingsLabel && labelOf(8) == text::kRow);
    select(6);
    CHECK(route(nullptr, accept()) == 0 && g_presses == 0);
    select(8);
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1);
}

TEST("a copy that still says Settings and stays lit doesn't take our row's press") {
    reset();
    void* list = layout();
    otherModAddsRow(list);
    open(list);
    CHECK(labelOf(5) == kSettingsLabel && labelOf(6) == kSettingsLabel && labelOf(7) == text::kRow);
    select(7);
    look(5, 0x22);
    look(6, 0x22);
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1);
    for (const size_t i : {5, 6}) { select(i); CHECK(route(nullptr, accept()) == 0 && g_presses == 1); }
}

TEST("the row that Larp adds for its own settings stays, and ours comes after it") {
    reset();
    void* list = layout();
    insertAfter(element("pm_larp_settings", 0x7777), child(list, 5));
    open(list);
    CHECK(count(list) == 9 && labelOf(6) == 0x7777 && labelOf(7) == text::kRow);
    select(6);
    CHECK(route(nullptr, accept()) == 0 && g_presses == 0);
    select(7);
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1);
}

TEST("the menu is known when a mod changed its rows before us") {
    reset();
    void* list = layout();
    insertAfter(element("another_mods_row", 0x7777), child(list, 1));                       // one of its own, above Settings
    at<void*>(child(list, 2), kNextSibling) = child(list, 4);                               // Store taken out
    open(list);
    CHECK(count(list) == 8 && nameAt(list, 6) == "PREFAB_List_Item_Setti~MS");
    CHECK(labelOf(2) == 0x7777 && labelOf(5) == kSettingsLabel && labelOf(6) == text::kRow);
    select(6);
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1);
    reset();
    list = layout("rage__fwuiStackPanel", false);   // names that aren't known: told by its shape
    open(list);
    CHECK(count(list) == 8 && labelOf(6) == text::kRow);
    void* one = stack();                            // Settings alone is not the pause menu
    void* other = make();
    append(one, other);
    append(other, element("a", 1));
    append(other, element("b", 2));
    append(other, element(kGameNames[5], kSettingsLabel));
    append(other, stack());
    reading(other);
    CHECK(count(other) == 4);
}

TEST("other layouts and a menu without our row are left alone") {
    reset();
    void* grid = layout("rage__fwuiGrid");
    reading(grid);
    CHECK(count(grid) == 7 && g_attachesToLook == 0);
    void* few = make();
    append(few, element("one", 1));
    reading(few);
    CHECK(count(few) == 1);
    void* list = layout();
    void* built = widgets(list);   // built without our copy, as another mod can cause
    dress(built);
    CHECK(labelOf(5) == kSettingsLabel && g_on);
}

TEST("a fault turns the row off, and the game goes on") {
    reset();
    void* list = layout();
    g_copy = [](void*) -> void* { return *reinterpret_cast<void* volatile*>(8); };
    reading(list);
    CHECK(!g_on && count(list) == 7);
    CHECK(route(nullptr, accept()) == 0 && g_reachedGame == 1);
    reset();
    open(layout());
    select(6);
    void* row = g_rows[6];
    g_ours = reinterpret_cast<void*>(0x10);      // the menu was freed
    CHECK(route(nullptr, accept()) == 0 && g_presses == 0 && g_on && !g_ours);
    g_ours = row;
    at<uint32_t>(at<void**>(row, kChildren)[2], kLabel) = 0x7777;   // another row is in its place now
    CHECK(route(nullptr, accept()) == 0 && g_presses == 0 && !g_ours);
    open(layout());                              // the next menu works again
    select(6);
    CHECK(route(nullptr, accept()) == 1 && g_presses == 1);
}

TEST("the hotkey's name is understood") {
    CHECK(settings::keyOf("F3") == VK_F3 && settings::keyOf("f12") == VK_F12 && settings::keyOf("delete") == VK_DELETE);
    CHECK(!settings::keyOf("F0") && !settings::keyOf("F25") && !settings::keyOf("F") && !settings::keyOf("F3x") && !settings::keyOf("Off"));
}
