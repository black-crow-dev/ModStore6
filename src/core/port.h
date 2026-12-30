// The port that runs the game. They all run the same build of it and load mods in about the same way; the list of mods keeps
// a mark for each of them.
#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ms::port {
struct Port { std::string name; std::vector<std::string> ids; };   // ids: in aVIary's list; none for a port we don't know
Port of(std::string_view program);   // by the name of its program: vodka.exe
const Port& now();
std::filesystem::path program();     // where that is, also when the port has given itself another name
std::filesystem::path home(const std::filesystem::path& program);   // the port's own folder, for a program of it
std::filesystem::path game();        // the folder of the game itself, "" when nothing says where it is
void pretend(std::string_view program);   // for the tests and the preview
}
