// Installs mods: downloads, checks the fingerprint the list gives, unpacks, and has the library put the files in place. It works
// on a thread of its own that exists only while there is something to do, also when the store has been closed.
#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "store/catalogue.h"
#include "store/library.h"

namespace ms::store::installer {
// Files that didn't come from the store are only replaced with a yes: Ask stops for one, Own has it for this mod, All also for
// the mods it needs.
enum class Replace { Ask, Own, All };
struct Agreed {                         // what the player said yes to
    Replace replace = Replace::Ask;
    bool anyway = false;                // they know what ViceHook lacks for this mod made for VISE
    bool newHook = false;               // the newest ViceHook comes along, also over one that was put in by hand
};
enum class Phase { None, Waiting, Downloading, Installing, Asks, Failed };
struct Progress {
    Phase phase = Phase::None;
    uint64_t done = 0, total = 0;
    std::string mod;                    // the one being worked on: it may be one the chosen mod needs
    std::string error;                  // Failed
    std::vector<std::string> files;     // Asks: files that are there and didn't come from the store
    uint32_t lacks = 0;                 // Asks: parts of VISE it uses and ViceHook doesn't have (vise_check.h)
    Agreed agreed;                      // what the player had said yes to before
};
Progress of(std::string_view id);
bool busy();
bool finish(unsigned ms);               // waits until there is nothing to do

// What installing this mod comes down to.
struct Outline {
    std::vector<const Mod*> mods;       // in the order they are installed; the mod itself is the last
    std::vector<std::string> byHand;    // needed, there already, put there by hand: their version isn't known
    std::vector<std::string> older;     // needed, put there by hand and too old: it is replaced, after a question
    int vise = 0;                       // how many mods made for VISE there would be, when that is more than ViceHook runs
    std::vector<std::string> asleep;    // ids of needed mods that are disabled: they are enabled again
    std::vector<std::string> conflicts; // installed mods that don't go with one of these
    std::string hookHas, hookNew;       // it runs on ViceHook, and there is a newer one than the player has: a choice
    bool hookByHand = false;
    uint64_t hookSize = 0;              // what that choice adds
    uint64_t size = 0;
};
Outline outline(const Catalogue& list, const Mod& mod);
bool hasUpdate(const Mod& mod, const Installed& is);
std::vector<const Mod*> updates(const Catalogue& list);      // those there are, without the disabled and the held ones
const Version* earlier(const Mod& mod, const Installed& is);  // the version before the installed one, if the list still has it
void goBack(const Mod& mod);             // to that one
bool isByHand(const Mod& mod);          // its main files are there, but not from the store
std::string handVersion(const Mod& mod);   // the version those files give for themselves, "" when they don't

bool viseThere();                       // VISE itself is beside the game: mods made for it belong there
void pretendVise(bool there);           // for the tests and the preview
// VISE brings a ViceHook of its own, and two of them in one game crash it. So next to VISE the store never adds, updates or
// enables ViceHook, whatever asks for it.
bool clashes(const Catalogue& list, const Mod& mod);   // installing this one would do that
bool bothHooks();                       // it is so already
void install(const Catalogue& list, const Mod& mod, const Agreed& agreed = {});
void remove(const std::string& id);
void enable(const Catalogue* list, const std::string& id, bool on);   // with the disabled mods it needs, when on
std::vector<std::string> asleep(const Catalogue* list, const std::string& id);   // those
void cancel(std::string_view id);       // also clears a failure or a question
void open(void (*changed)());
void close();
}
