// The list of mods. It is aVIary's (https://github.com/CrumbleCode/aVIary-registry, MIT), signed by its makers; a list whose
// signature doesn't fit is not used. Mods that only our own second list has come after them (docs/MORE-MODS.md). VISE and ViceHook can be newer than in the list (official.h).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "store/official.h"
#include "store/vise_home.h"

namespace ms::store {
struct Rule {
    std::string from, to;                        // from the archive (a name, a folder or a pattern) to a place in mods, "" or "sub/" or a file
    bool plugins = false;                        // meant for VISE's plugins folder: a .dll there is for a plugin, not for the game
    bool follows = false;                        // meant for mods, and goes to VISE's plugins with a mod made for ViceHook (plan.h)
    bool program = false;                        // an .exe that the mod runs by itself; aVIary's people looked at it. The store never runs one
    bool whole = false;                          // the download goes there as it is, still packed
};
struct Version {
    std::string name, released;                  // released: 2026-12-22
    std::string url, sha256;
    uint64_t size = 0;
    bool works = false;                          // known to work on this port; otherwise nobody has said
    std::vector<Rule> rules;
    std::vector<std::string> keep;               // files in mods that an update leaves alone: the player's settings
    std::string changes;
    bool direct = false;                         // straight from its author: not in the list yet
};
struct Need { std::string id, least; };
struct Mod {
    std::string id, name, author, homepage, licence, summary, description, howTo, created;
    bool adult = false;                          // 18+: not on the front page
    bool framework = false;                      // made for other mods rather than for the player
    bool vise = false;                           // made for VISE; ViceHook runs most of those too
    std::string viseLeast;                       // the oldest VISE it says it works with, if it says so
    bool hook = false;                           // made for ViceHook, or for a mod that is; VISE runs most of those too
    std::string hookLeast;                       // likewise
    bool elsewhere = false;                      // runs only on the other one of the two
    bool leans() const { return vise || hook; }  // it needs one of them
    bool packed = false;                         // a car that Autoport adds here, not s21carloader (cars.h)
    bool unreviewed = false;                     // from the second list: nobody looked at it
    bool hidden = false;                         // a part of another mod that VISE mods need: not shown by itself
    std::vector<std::string> categories, images, hotkeys, conflicts;
    std::vector<std::string> claims;             // files in mods this mod is known by, lowercase
    std::vector<Need> needs;
    std::vector<Version> versions;               // the newest first
    int64_t downloads = 0, stars = 0;
    std::string sortName;                        // the name without case and accents
    std::string search;                          // name, author, summary and categories, without case and accents
    const Version& newest() const { return versions.front(); }
};
// The list has two sides: what is installed where, and what has to come along, with VISE and with ViceHook. Both are read at
// once, so a player who has neither can be asked, and one who has either can change.
struct Catalogue {
    bool vise = false;                           // this is the side of VISE
    const Catalogue* other = nullptr;            // the other side; the two live and go together
    std::weak_ptr<const void> both;
    std::string bridge;                          // the ViceHook that VISE does the work of
    vise::TakesCars carsOnVise = vise::TakesCars::No;      // whether the VISE that was there when it was read can take cars
    std::string generated;                       // when the list was made: 2026-12-23T18:29:33Z
    std::vector<Mod> mods;                       // only those the store can install
    std::unordered_map<std::string, size_t> index;
    int listed = 0;                              // how many the list has in all
    std::unordered_set<std::string> others;      // ids of those it has and the store can't install
    const Mod* find(std::string_view id) const;
};

bool signedByAviary(std::string_view json, std::string_view signature);
bool signedByUs(std::string_view more, std::string_view signature);   // the second list
std::string madeAt(std::string_view json);   // when a list was made, "" when it isn't one
constexpr char kUnreviewed[] = "unreviewed";   // the category those mods have besides their own
constexpr char kClothes[] = "clothes", kCars[] = "cars";   // these two the store tells by itself: the list has them among other kinds
constexpr char kCarLoader[] = "s21carloader";   // adds cars to the game, and all that are made for it need it
bool addsCars(const Mod& mod);   // that loader, Autoport, or a car
bool isAutoport(const Mod& mod);   // by its project: it may have another id in aVIary's list one day
std::vector<std::string> programs(const Catalogue& list, const Mod& mod);   // names of the .exe files that come with it, or with a mod it needs
std::shared_ptr<const Catalogue> parse(std::string_view json, std::string& error, const std::vector<official::Release>& newer = {}, std::string_view more = {});   // the side of what the player uses
std::shared_ptr<const Catalogue> side(const Catalogue& list, bool vise);
bool wantsNewer(const Catalogue& list, const Mod& mod);   // VISE or ViceHook than there is on this side
const char* viseOn(const Catalogue& hook, const Mod& mod);   // the VISE that ViceHook does the work of, for this mod
int compareVersions(std::string_view a, std::string_view b);   // below, 0 or above zero, like strcmp
bool safePath(std::string_view path);   // a plain relative path that stays where it is put
}
