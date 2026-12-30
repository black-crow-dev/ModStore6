// The mods the store has put in the mods folder. Every change is written down before it is made, so one that is cut short, by
// a crash or a power cut, is undone at the next start.
#pragma once
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "store/vise_home.h"

namespace ms::store {
struct PlacedFile {
    std::string path, sha256;        // its place in mods, or in a folder of VISE (vise_home.h); as it was installed
    uint64_t size = 0;
};
struct Installed {
    std::string id, name, author, version, released;
    bool asked = true;               // false: it came along because another mod needs it
    std::string held;                // the version the player went back from; it isn't offered as an update again
    bool disabled = false;           // its .dll and .asi files are named .disabled, so nothing loads them
    bool all = false;                // all of its files are: scripts and data that something loads by themselves
    bool parked = false;             // disabled by a change between VISE and ViceHook, not by the player: the way back enables it
    Base on = Base::ViceHook;        // its files are where this one wants them; it says nothing about a mod that needs neither
    std::vector<PlacedFile> files;
    std::vector<std::string> folders = {};   // made for it; they go when they are empty
};
struct Library {
    std::vector<Installed> mods;
    const Installed* find(std::string_view id) const;
};

namespace library {
void start();                        // at the start of the game: undo what was cut short, delete what was removed
std::shared_ptr<const Library> now();
bool waits(std::string_view id);     // changed since the game started; an id, or the name of a file put in by hand
std::vector<std::string> pending();  // all those, also what was removed
int waiting();                       // how many are
// Loading ViceHook's mods again is enough for this change. A .dll that the game loads itself needs a restart.
bool applies(std::string_view id);
std::map<std::string, std::string> states();   // of what is pending: to tell later what a reload has loaded
void applied(const std::map<std::string, std::string>& states, const std::vector<std::string>& broken);   // broken: .asi files that did not load
bool whole(const Installed& mod);    // false: a file that loads it was renamed or deleted by something else
std::filesystem::path where(std::string_view place);
std::string fileNow(const Installed& mod, const PlacedFile& file);   // its place now, with .disabled if so

struct Placing {
    std::filesystem::path from;      // a folder with the new files, each at its place
    std::vector<std::string> keep;   // patterns of settings an update leaves alone
    bool replace = false;            // the player agreed to replace files they put there themselves
};
struct Result {
    bool ok = false;
    std::vector<std::string> byHand;   // not ok, because these files are there and didn't come from the store
    std::string error;                 // for the player
};
Result place(Installed mod, const Placing& how);
Result remove(std::string_view id);
Result enable(const std::vector<std::string>& ids, bool on);   // ids, or names of files put in by hand

// A change between VISE and ViceHook: what is turned on and off and where the files of each mod go, all of it or nothing.
struct Turn {
    std::string id;                      // as above; also a file of a VISE that was put in by hand
    bool on = true, parked = false;
    std::vector<std::string> places;     // new ones for its files, in their order; none: they stay where they are
    Base base = Base::None;              // whose places those are
};
Result turn(const std::vector<Turn>& turns);
// A copy of a VISE that lies where the game doesn't load it goes beside the game's program. The old one stays.
Result copyVise();

// A .dll or .asi in the mods folder that the store didn't put there.
struct ByHand {
    std::string file;                // without .disabled
    bool disabled = false;
};
std::vector<ByHand> byHand();
std::vector<std::string> keptBy(std::string_view id);   // settings the player changed, which stay when it is removed
}
}
