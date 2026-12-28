// What a mod made for VISE uses that ViceHook doesn't have. Told from its own files, after the download: the version it asks
// for says little, since a mod can ask for a new VISE and use nothing new. docs/VISE.md has the rules.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ms::store::vise {
enum Part : uint32_t {
    Spawn = 1, Money = 2, Items = 4, Clothes = 8, Phone = 16, Menus = 32, Pictures = 64, Map = 128, Hints = 256, Saves = 512,
    Sound = 1024, Moves = 2048, Story = 4096, Core = 8192, Other = 16384, Cars = 32768, Weather = 65536
};
uint32_t inScript(std::string_view source);    // a .luau file; the parts it uses, 0 for none
uint32_t inPlugin(std::string_view program);   // an .asi file
bool matters(std::string_view file);           // by its name: one of those two kinds
uint32_t inFile(std::string_view file, std::string_view data);
constexpr char kComparedWith[] = "0.36";       // the ViceHook the rules were made from

// Remembered by the fingerprint of the package, so that the page of the mod can say it.
// onVise: a mod made for ViceHook, run by VISE; then it is how many functions are missing. Else a mod made for VISE, run by ViceHook.
std::optional<uint32_t> known(const std::string& sha256, bool onVise = false);
void remember(const std::string& sha256, bool onVise, uint32_t parts);
std::vector<std::string> names(uint32_t parts);   // for the player
}
