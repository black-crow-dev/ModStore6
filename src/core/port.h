// The port that runs the game: Vodka, or another of the Larp family. They load mods the same way and answer the game with the
// same code; the list of mods keeps a mark for each of them.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace ms::port {
struct Port { std::string name; std::vector<std::string> ids; };   // ids: in aVIary's list; none for a port we don't know
Port of(std::string_view program);   // by the name of its program: vodka.exe
const Port& now();
void pretend(std::string_view program);   // for the tests and the preview
}
