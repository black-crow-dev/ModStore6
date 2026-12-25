// Where the mod keeps its things: a ModStore folder beside ModStore.dll. Deleting both removes the mod.
#pragma once
#include <filesystem>

namespace ms::paths {
void init(void* module);                       // the DLL; its folder is the mods folder
void initTo(const std::filesystem::path& mods, const std::filesystem::path& port = {});  // for the tests and the preview
const std::filesystem::path& mods();
const std::filesystem::path& dll();            // ModStore.dll itself
const std::filesystem::path& port();           // the folder of the program that runs the game
const std::filesystem::path& data();           // mods\ModStore, made on first use
}
