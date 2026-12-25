// VISE itself, when the player has it: where it is, and which of its folders the store may fill. ViceHook doing VISE's work is
// something else (vise_check.h).
#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace ms::store::vise {
// A place that starts with this is in a folder beside the game's program, not in mods: "@vise/plugins/x.asi".
constexpr char kHome[] = "@vise/";
bool isHome(std::string_view place);
std::string home(std::string_view place);      // "plugins/x.asi" to a place; what goes to a mods folder that is ours is just that
std::string shown(std::string_view place);     // for the player

bool there();                                  // VISE is installed
bool reachable();                              // and its folders are where the store can put files
std::string version();                         // "" when it doesn't say
bool runsScripts();                            // its part for scripts is there
bool own(std::string_view place);              // a file that VISE brings, which no mod may replace or take away
void pretend(bool there);                      // for the tests and the preview
}
