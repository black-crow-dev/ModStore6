// What the player's mods run on: VISE or ViceHook, never both. And where VISE is, when they have it, and which of its folders
// the store may fill.
#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ms::store {
enum class Base { None, ViceHook, Vise };
Base base();                                   // the one that is there and not turned off; VISE when both are
const char* idOf(Base base);                   // in the list
bool isPart(std::string_view id);              // one of the two, or something that is of no use without ViceHook
}
namespace ms::store::vise {
// A place that starts with this is in a folder beside the game's program, not in mods: "@vise/plugins/x.asi".
constexpr char kHome[] = "@vise/";
constexpr char kWork[] = "@vise/ModStore/";    // the store's own folder there, for when mods is on another drive
bool isHome(std::string_view place);
bool portFolder(std::string_view name);        // one that VISE or a port keeps beside the game, where no mod may put anything
std::string home(std::string_view place);      // "plugins/x.asi" to a place; what goes to a mods folder that is ours is just that
std::string shown(std::string_view place);     // for the player

bool there();                                  // VISE is installed
bool reachable();                              // and it is beside the game's program, where the store can put files
bool apart();                                  // the game's program and mods are on two drives, where a file can't just change its name
std::filesystem::path lies();                  // where a VISE is that isn't reachable; empty when that isn't known
bool fixable();                                // the game hasn't loaded that one, and a copy of it can go beside the program
std::vector<std::string> parts(const std::filesystem::path& folder);   // what such a copy takes along: VISE, its mods and settings
std::string told();                            // all of that for the log, without naming the player's folders
std::string version();                         // "" when it doesn't say
bool runsScripts();                            // its part for scripts is there
enum class TakesCars { No, Yes, ByHand };
TakesCars takesCars();                              // it is beside the game and new enough for Autoport (cars.h); ByHand: the player has put that in
bool own(std::string_view place);              // a file that VISE brings, which no mod may replace or take away
bool program(std::string_view place);          // one of VISE that lies beside the game's program, with .disabled or the like or not
bool canBe();                                  // the store could put VISE here
std::vector<std::string> byHand(bool on);      // the files that load a VISE which didn't come from the store, when it is on (or off)
bool sleeps();                                 // it is there and on since before the game started, and the game hasn't loaded it
void started();                                // the game starts: what is there now is what it loads
void look();                                   // something has changed there
void pretend(bool there);                      // for the tests and the preview
void pretendApart(bool apart);
}
