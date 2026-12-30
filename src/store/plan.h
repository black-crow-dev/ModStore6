// Which file of a download goes where, by the rules in the list. They mean here exactly what they mean in aVIary.
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "core/zip.h"
#include "store/catalogue.h"

namespace ms::store {
struct Placement { size_t file; std::string to; bool follows = false; };   // the number in the archive's list; the place in mods
// A mod made for ViceHook goes to VISE's plugins when that is what the player uses, unless one of its files is a .dll that the
// game loads itself, which works only in mods. True when they were put back there.
bool stays(std::vector<Placement>& places);
bool plan(const std::vector<Rule>& rules, const std::vector<Zip::Entry>& files, std::vector<Placement>& out, std::string& error);
bool matches(std::string_view pattern, std::string_view path);   // * ? [ab] {a,b} within a folder, ** across folders; any case
bool isProgram(std::string_view path);   // programs and scripts, which the store never places
bool isPlugin(std::string_view path);    // .dll and .asi: what Vodka and the script hooks load
std::string placeKey(std::string_view path);   // the same for two spellings Windows takes for one file
bool allowed(std::string_view place);    // where a mod may put a file: in mods, or in a folder beside the game that isn't the port's
bool ours(std::string_view path);        // the store itself, which no mod may touch
}
