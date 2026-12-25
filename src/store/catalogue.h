// The list of mods. It is aVIary's (https://github.com/CrumbleCode/aVIary-registry, MIT), signed by its makers; a list whose
// signature doesn't fit is not used.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ms::store {
struct Rule {
    std::string from, to;                        // from the archive (a name, a folder or a pattern) to a place in mods, "" or "sub/" or a file
    bool plugins = false;                        // meant for VISE's plugins folder: a .dll there is for a plugin, not for the game
};
struct Version {
    std::string name, released;                  // released: 2026-12-22
    std::string url, sha256;
    uint64_t size = 0;
    bool works = false;                          // known to work on this port; otherwise nobody has said
    std::vector<Rule> rules;
    std::vector<std::string> keep;               // files in mods that an update leaves alone: the player's settings
    std::string changes;
};
struct Need { std::string id, least; };
struct Mod {
    std::string id, name, author, homepage, licence, summary, description, howTo, created;
    bool adult = false;                          // 18+: not on the front page
    bool framework = false;                      // made for other mods rather than for the player
    bool vise = false;                           // made for VISE; ViceHook runs it for players who don't have that
    std::string viseLeast;                       // the oldest VISE it says it works with, if it says so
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
struct Catalogue {
    std::string generated;                       // when the list was made: 2026-12-23T18:29:33Z
    std::vector<Mod> mods;                       // only those the store can install
    std::unordered_map<std::string, size_t> index;
    int listed = 0;                              // how many the list has in all
    const Mod* find(std::string_view id) const;
};

bool signedByAviary(std::string_view json, std::string_view signature);
std::shared_ptr<const Catalogue> parse(std::string_view json, std::string& error);
bool wantsNewerVise(const Mod& mod);   // than the player has, or without VISE, than the one ViceHook does the work of
int compareVersions(std::string_view a, std::string_view b);   // below, 0 or above zero, like strcmp
bool safePath(std::string_view path);   // a plain relative path that stays where it is put
}
