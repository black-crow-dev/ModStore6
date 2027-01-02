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
    bool anyway = false;                // they know what this mod uses that isn't there: it was made for the other one
    bool newHook = false;               // the newest ViceHook comes along, also over one that was put in by hand
    Base base = Base::None;             // their mods run on this one from now on; the list is the side of that
    bool instead = false;               // the mods that change the same models or pictures are turned off for it
    std::vector<std::string> changed = {};   // fingerprints of versions whose file is another one by now: the version before is taken
};
enum class Phase { None, Waiting, Downloading, Installing, Asks, Failed };
struct Progress {
    Phase phase = Phase::None;
    uint64_t done = 0, total = 0;
    std::string mod;                    // the one being worked on: it may be one the chosen mod needs
    std::string error;                  // Failed
    std::vector<std::string> files;     // Asks: files that are there and didn't come from the store
    std::string changed;                // Failed: the mod whose file isn't the one that was checked; it may be one the chosen mod needs
    uint32_t lacks = 0;                 // Asks: parts of VISE it uses and ViceHook doesn't have (vise_check.h), or how many functions of ViceHook VISE hasn't
    std::vector<std::string> same;      // Asks: ids of mods that change the same models or pictures; only one of them would show
    Agreed agreed;                      // what the player had said yes to before
};
Progress of(std::string_view id);
std::vector<std::string> sameAs(std::string_view id);   // for an installed one: the enabled mods that change the same models or pictures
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
    std::vector<const Mod*> moved;      // cars that s21carloader had and Autoport takes: they are among the mods too
    std::vector<std::string> rests;     // ids, or a file put in by hand: turned off, as only one of the two may add cars
    std::vector<std::string> stops;     // names of cars that stop with that
    uint64_t size = 0;
};
Outline outline(const Catalogue& list, const Mod& mod);
bool otherWay(const Mod& mod, const Installed& is);   // a car that is there for the other one of s21carloader and Autoport
bool hasUpdate(const Mod& mod, const Installed& is);
std::vector<const Mod*> updates(const Catalogue& list);      // those there are, without the disabled and the held ones
const Version* earlier(const Mod& mod, const Installed& is);  // the version before the installed one, if the list still has it
void goBack(const Mod& mod);             // to that one
// A version whose file was changed after it was checked can't be installed. The one before it, if the list has one that will do.
struct Older {
    const Mod* mod = nullptr;           // null when there is none
    const Version* version = nullptr;
    Agreed agreed;                      // to install it with
};
Older older(const Catalogue& list, const Mod& mod, const Progress& failed);
bool isByHand(const Mod& mod);          // its main files are there, but not from the store
std::string handVersion(const Mod& mod);   // the version those files give for themselves, "" when they don't

// Going from VISE to ViceHook or back, or taking the first of the two. The mods that need one go along: their files move, and
// those that run only on the other one sleep until the player comes back to it.
struct Shift {
    std::vector<library::Turn> turns;
    std::vector<const Mod*> parts;            // to be downloaded first
    uint64_t size = 0;
    size_t carried = 0;                       // mods that go along
    std::vector<std::string> parked, woken;   // names of those that are turned off, and on again
    std::vector<std::string> doubtful;        // that ask for more than the other one has
    std::vector<std::string> left;            // put in by hand, or no longer in the list: the store doesn't move them, and they stop
    bool forward = false;                     // some of the player's mods are still set up for the other one
};
Shift shift(const Catalogue& to);             // the side of the one it goes to
void use(const Catalogue& to);
size_t behind(const Catalogue& list);         // how many mods are still set up for the other one, or have nothing to run them

// VISE brings a ViceHook of its own, and two of them in one game crash it. So next to VISE the store never adds, updates or
// enables ViceHook, whatever asks for it.
bool clashes(const Catalogue& list, const Mod& mod);   // installing this one would do that
bool bothHooks();                       // it is so already
void install(const Catalogue& list, const Mod& mod, const Agreed& agreed = {});
void remove(const std::string& id);
void fixVise();                         // library::copyVise, on the thread of its own; its progress is that of "vise"
bool fixed();                           // that was done since the game started
void enable(const Catalogue* list, const std::string& id, bool on);   // with the disabled mods it needs, when on
std::vector<std::string> asleep(const Catalogue* list, const std::string& id);   // those
void cancel(std::string_view id);       // also clears a failure or a question
void open(void (*changed)());
void close();
}
