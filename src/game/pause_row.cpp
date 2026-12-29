#include "game/pause_row.h"
#include <windows.h>
#include <atomic>
#include <cstring>
#include "core/log.h"
#include "game/hook.h"
#include "game/icon.h"
#include "game/memory.h"
#include "game/text.h"

// The method, the addresses and the layouts come from Vice Patch (HexAbyss, MIT); see THIRD-PARTY.md.
namespace ms::pause_row {
namespace {
// The game (Xbox Series 1.0.2.1). Its only calls to the two functions we stand before, and the place inside the reader of
// layouts (0x4062610) where it is about to look at a list: a mod with a hook at the reader's start has added its rows by then.
constexpr uintptr_t kAttach = 0x57E5AB0, kAttachCall = 0x57E575D, kRoute = 0x22BEE30, kRouteCall = 0x22BEDEA, kReading = 0x4062643;
// The router gives an event to its lists of actions with a small function of its own, which ends in a jump to the one that runs
// them. A mod that holds the menu back while its page is open does so at the router's start, so a press that gets here is the
// menu's. The router itself can't be changed: VISE compares its first 46 bytes and adds no rows when they differ.
constexpr uintptr_t kActions = 0x22BF000, kActionsJump = 0x22BF15E;
constexpr uint8_t kReadingCode[8] = {0x44, 0x8A, 0x70, 0x1D, 0x41, 0x80, 0xFE, 0x09};
// Functions that are only called, and their first bytes.
constexpr uintptr_t kIsPanel = 0x593240, kAttribute = 0x44FDF0, kCopy = 0x40786E0, kInsertAfter = 0x4FB59E0,
                    kIsFocused = 0xC80C60;
constexpr uint8_t kIsPanelCode[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8D, 0x7C, 0x24, 0x24};
constexpr uint8_t kAttributeCode[] = {0x48, 0x83, 0xC1, 0x08, 0xE9};
constexpr uint8_t kCopyCode[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20};
constexpr uint8_t kInsertCode[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x39, 0xCA};
constexpr uint8_t kIsFocusedCode[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xCE, 0xE8};

// Kinds of widget, told by their method tables.
constexpr uintptr_t kRowKind = 0x6310470, kTextKind = 0x61A2C90, kTextKind2 = 0x61A38E0, kIconKind = 0x619DBA0,
                    kAcceptEvent = 0x6318160;
// A layout source: a tree of elements read before the widgets are made.
constexpr size_t kFirstChild = 0x48, kNextSibling = 0x30, kParent = 0x28, kFlags = 0x1A, kBytes = 0x50, kBytesUsed = 0x58, kBytesRoom = 0x5C;
// A widget.
constexpr size_t kChildCount = 0x16C, kChildren = 0x170, kLabel = 0x198, kResolved = 0x190, kStyle = 0x148, kTextureSet = 0x188, kTexture = 0x190;
constexpr LONG kSelectedLook = 0x2000;

constexpr uint32_t kSettingsLabel = 0x2226FB22;
constexpr uint64_t kIconSet = 0xF12C8D5E71C5119B;
constexpr uint32_t kSettingsIcon[2] = {0xEEEF2841, 0xB832F9A3}, kStoreIcon[2] = {0xFC40FF6E, 0x803C5B31};   // plain, selected
constexpr char kMark[] = "~MS";   // the end of our copy's name; tells it from every other row
constexpr int kGameRows = 6;
// What the layout calls the game's rows, in their order.
constexpr const char* kGameNames[] = {"PREFAB_List_Item_Map", "PREFAB_List_Item_Game", "PREFAB_List_Item_Offers",
                                      "PREFAB_List_Item_Help", "PREFAB_List_Item_PhotoMode", "PREFAB_List_Item_Settings"};

using AttachFn = void (*)(void*, void*, uint8_t);
using RouteFn = int (*)(void*, void*);
using ActionsFn = int (*)(void*, uint32_t, void*, uint8_t);
using PanelFn = void* (*)(void*);
using AttributeFn = void* (*)(void*, const char*);
using CopyFn = void* (*)(void*);
using InsertFn = void (*)(void*, void*);
using FocusedFn = bool (*)(void*);

uintptr_t g_base;
AttachFn g_attach;
RouteFn g_route;
ActionsFn g_actions;
PanelFn g_isPanel;
AttributeFn g_attribute;
CopyFn g_copy;
InsertFn g_insertAfter;
FocusedFn g_isFocused;
void (*g_pressed)();

std::atomic<bool> g_holdAccept;
std::atomic<bool> g_on;             // off after a fault: from then on the pause menu is left as the game makes it
std::atomic<int> g_attachesToLook;  // the widgets follow their source within a few attaches
std::atomic<void*> g_ours;          // our row in the menu built last

template <class T> T& at(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<char*>(object) + offset); }

void turnOff(const char* doing) {
    g_on = false;
    log("pause row: a fault while %s; the row is off until the game restarts", doing);
}

// ---- the layout source ----
int count(void* element) {
    int n = 0;
    for (void* c = at<void*>(element, kFirstChild); c && n < 64; c = at<void*>(c, kNextSibling)) n++;
    return n;
}
void* child(void* element, int index) {
    void* c = at<void*>(element, kFirstChild);
    while (c && index-- > 0) c = at<void*>(c, kNextSibling);
    return c;
}
bool isStack(void* element) {
    void* type = element ? g_attribute(element, "type") : nullptr;
    if (!type || at<uint8_t>(type, 0x10) != 0) return false;   // 0: a text
    const char* name = at<const char*>(type, 8);
    return name && strcmp(name, "rage__fwuiStackPanel") == 0;
}
struct Name { char* text; uint32_t size; };   // size counts the final zero
bool nameOf(void* row, Name& name) {
    int n = 0;
    for (void* c = at<void*>(row, kFirstChild); c && n < 64; c = at<void*>(c, kNextSibling), n++) {
        const char* tag = at<const char*>(c, 0);
        if (!tag || strcmp(tag, "Name") != 0) continue;
        if (!(at<uint8_t>(c, kFlags) & 0x20)) return false;   // not a buffer of its own
        name = {at<char*>(c, kBytes), at<uint32_t>(c, kBytesUsed)};
        return name.text && name.size > sizeof kMark && name.size <= 256 && at<uint32_t>(c, kBytesRoom) >= name.size &&
               name.text[name.size - 1] == 0;
    }
    return false;
}
bool isOurs(const Name& name) { return memcmp(name.text + name.size - sizeof kMark, kMark, sizeof kMark) == 0; }

int gameName(void* row) {   // which of the game's rows this is, -1 for any other
    Name name;
    if (!nameOf(row, name)) return -1;
    for (int i = 0; i < kGameRows; i++)
        if (strcmp(name.text, kGameNames[i]) == 0) return i;
    return -1;
}

// The Settings row when this is the pause list, else null. The list holds the game's rows, any that other mods added, then a
// hidden panel; all inside a stack panel. The rows are known by their names, as a mod may have put its own between them or
// taken some out. With other names the list must have its usual shape: six rows first. Another screen has a list of that shape
// inside a grid, and must be left alone. Called for every array of every layout the game reads, so it gives up as early as it can.
void* settingsIn(void* element) {
    const int n = count(element);
    if (n < 4 || n > 32 || !isStack(child(element, n - 1)) || !isStack(at<void*>(element, kParent))) return nullptr;
    void* settings = nullptr;
    int named = 0, rows = 0;
    void* c = at<void*>(element, kFirstChild);
    for (int i = 0; i < n - 1; i++, c = at<void*>(c, kNextSibling)) {
        const int which = gameName(c);
        if (which >= 0) named++;
        if (which == kGameRows - 1 && !settings) settings = c;
        if (i < kGameRows && at<void*>(c, kFirstChild)) rows++;
    }
    if (settings && named >= 3) return settings;
    return named == 0 && rows == kGameRows ? child(element, kGameRows - 1) : nullptr;
}

void addRow(void* list, void* settings) {
    // The parser is given each source twice, to measure and to build: look for our row instead of remembering addresses,
    // which the game uses again.
    for (int i = 0, n = count(list); i < n - 1; i++) {
        Name name;
        if (nameOf(child(list, i), name) && isOurs(name)) return;
    }
    void* last = child(list, count(list) - 2);
    void* copy = g_copy(settings);
    Name from, to;
    // Two rows with one name light up together, so without a name of its own the copy isn't used.
    if (!copy || !nameOf(settings, from) || !nameOf(copy, to) || from.text == to.text || from.size != to.size) {
        log("pause row: the Settings row could not be copied");
        g_on = false;
        return;
    }
    memcpy(to.text + to.size - sizeof kMark, kMark, sizeof kMark);
    g_insertAfter(copy, last);
}

// ---- the widgets ----
uintptr_t kind(void* widget) { return at<uintptr_t>(widget, 0) - g_base; }
bool isRow(void* widget) { return widget && kind(widget) == kRowKind; }

// Runs `visit` on the widget and everything inside it, until it returns true.
template <class Visit> bool each(void* widget, int depth, Visit& visit) {
    if (!widget || depth > 8) return false;
    if (visit(widget)) return true;
    if (!g_isPanel(widget)) return false;   // only a panel has children there; a text has other data
    const uint32_t n = at<uint32_t>(widget, kChildCount);
    void** children = at<void**>(widget, kChildren);
    if (!children || n > 512) return false;
    for (uint32_t i = 0; i < n; i++)
        if (each(children[i], depth + 1, visit)) return true;
    return false;
}
bool shows(void* row, uint32_t label) {
    auto visit = [label](void* w) { return (kind(w) == kTextKind || kind(w) == kTextKind2) && at<uint32_t>(w, kLabel) == label; };
    return each(row, 0, visit);
}

void* findList(void* widget, int depth, int& looked) {
    if (!widget || depth > 32 || ++looked > 4096 || !g_isPanel(widget)) return nullptr;
    const uint32_t n = at<uint32_t>(widget, kChildCount);
    void** children = at<void**>(widget, kChildren);
    if (!children || n > 512) return nullptr;
    int rows = 0;
    bool settings = false;
    for (uint32_t i = 0; i < n; i++)
        if (isRow(children[i])) {
            rows++;
            settings = settings || shows(children[i], kSettingsLabel);
        }
    if (rows >= 3 && settings) return widget;   // a mod may have taken some of the game's rows out already
    for (uint32_t i = 0; i < n; i++)
        if (void* found = findList(children[i], depth + 1, looked)) return found;
    return nullptr;
}

// Our copy is the last row that still says Settings; the game's own comes before it.
void* dress(void* list) {
    const uint32_t n = at<uint32_t>(list, kChildCount);
    void** children = at<void**>(list, kChildren);
    void* ours = nullptr;
    int settings = 0;
    for (uint32_t i = 0; i < n; i++)
        if (isRow(children[i]) && shows(children[i], kSettingsLabel)) {
            ours = children[i];
            settings++;
        }
    if (settings < 2) {
        log("pause row: the row did not reach the menu (%u entries, %d of them Settings)", n, settings);
        return nullptr;
    }
    const bool own = icon::ready();   // else the game's icon for its Store
    auto visit = [own](void* w) {
        if (kind(w) == kTextKind || kind(w) == kTextKind2) {
            at<uint32_t>(w, kLabel) = text::kRow;
            at<uint64_t>(w, kResolved) = 0;   // forget "Settings", so it asks for our text
        } else if (kind(w) == kIconKind && at<uint64_t>(w, kTextureSet) == kIconSet) {
            uint32_t& texture = at<uint32_t>(w, kTexture);
            for (int i = 0; i < 2; i++)
                if (texture == kSettingsIcon[i]) {
                    texture = own ? icon::kTextures[i] : kStoreIcon[i];
                    if (own) at<uint64_t>(w, kTextureSet) = icon::kSet;
                    break;
                }
        }
        return false;
    };
    each(ours, 0, visit);
    InterlockedAnd(&at<LONG>(ours, kStyle), ~kSelectedLook);   // a copy may start with the selected look
    log("pause row: in the menu, %u entries, with %s icon", n, own ? "its own" : "the game's Store");
    return ours;
}

// The game itself knows which row has the focus, and is asked about ours alone. How rows look says nothing: another mod can
// leave one of the game's rows lit, and a press that isn't taken here opens Settings, which our row is a copy of.
bool ourRowIsSelected() {
    static bool told;
    void* row = g_ours;
    if (!row) return false;
    __try {
        uintptr_t methods;
        if (memory::read(reinterpret_cast<uintptr_t>(row), methods) && methods == g_base + kRowKind && shows(row, text::kRow)) {
            if (g_isFocused(row)) return true;
            if (!told && (at<uint32_t>(row, kStyle) & kSelectedLook)) {
                told = true;
                log("pause row: a press went to the game while our row looked selected");
            }
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_ours = nullptr;   // its menu is gone
    return false;
}

// ---- the hooks: each step guarded, and the game's own function always called ----
void reading(void* element) {   // the game is about to look at an array of a layout
    if (!g_on || !element) return;
    __try {
        void* settings = settingsIn(element);
        if (!settings) return;
        addRow(element, settings);
        g_attachesToLook = 20;
    } __except (EXCEPTION_EXECUTE_HANDLER) { turnOff("adding the row"); }
}

void* onAttach(void* root) {
    __try {
        int looked = 0;
        void* list = findList(root, 0, looked);
        g_attachesToLook = list ? 0 : g_attachesToLook - 1;
        return list;
    } __except (EXCEPTION_EXECUTE_HANDLER) { turnOff("looking for the menu"); }
    return nullptr;
}
void onAttached(void* list) {
    __try {
        g_ours = dress(list);
    } __except (EXCEPTION_EXECUTE_HANDLER) { turnOff("naming the row"); }
}
void attach(void* node, void* root, uint8_t first) {
    void* list = g_on && root && g_attachesToLook > 0 ? onAttach(root) : nullptr;
    g_attach(node, root, first);
    if (list) onAttached(list);   // after the other mods, so what they write on our copy doesn't stay
}

bool isAccept(void* event) {
    __try { return event && at<uintptr_t>(event, 0) == g_base + kAcceptEvent; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
int route(void* router, void* event) {
    if (g_holdAccept && isAccept(event)) return 1;   // before any mod, so none of them takes the press that closed the store
    return g_route(router, event);
}
int actions(void* event, uint32_t count, void* list, uint8_t all) {
    if (g_on && isAccept(event) && ourRowIsSelected()) {
        g_pressed();
        return 1;   // handled: the Settings page that the copy would open stays closed
    }
    return g_actions(event, count, list, all);
}
}  // namespace

void holdAccept(bool on) { g_holdAccept = on; }

State install(uintptr_t gameBase, void (*pressed)()) {
    static int step;
    g_base = gameBase;
    g_pressed = pressed;
    if (step == 0) {
        const auto there = [gameBase](uintptr_t rva, const auto& code) { return hook::callable(gameBase + rva, code, sizeof code); };
        if (!there(kIsPanel, kIsPanelCode) || !there(kAttribute, kAttributeCode) || !there(kCopy, kCopyCode) || !there(kInsertAfter, kInsertCode) ||
            !there(kIsFocused, kIsFocusedCode))
            return State::Waiting;
        g_isPanel = reinterpret_cast<PanelFn>(gameBase + kIsPanel);
        g_attribute = reinterpret_cast<AttributeFn>(gameBase + kAttribute);
        g_copy = reinterpret_cast<CopyFn>(gameBase + kCopy);
        g_insertAfter = reinterpret_cast<InsertFn>(gameBase + kInsertAfter);
        g_isFocused = reinterpret_cast<FocusedFn>(gameBase + kIsFocused);
        step = 1;
    }
    // The reader goes last: once the row can appear, everything that makes it work is in place.
    for (; step <= 5; step++) {
        hook::Result result;
        if (step == 1) result = text::install(gameBase);
        else if (step == 2) result = hook::call(gameBase + kAttachCall, gameBase + kAttach, reinterpret_cast<void*>(&attach), reinterpret_cast<void**>(&g_attach));
        else if (step == 3) result = hook::call(gameBase + kRouteCall, gameBase + kRoute, reinterpret_cast<void*>(&route), reinterpret_cast<void**>(&g_route));
        else if (step == 4) result = hook::lastJump(gameBase + kActionsJump, gameBase + kActions, reinterpret_cast<void*>(&actions), reinterpret_cast<void**>(&g_actions));
        else result = hook::inside(gameBase + kReading, kReadingCode, &reading);
        if (result == hook::Result::Unexpected) return State::Waiting;
        if (result == hook::Result::Failed) return State::Off;
    }
    icon::install(gameBase);
    g_on = true;
    return State::Ready;
}
}  // namespace ms::pause_row
