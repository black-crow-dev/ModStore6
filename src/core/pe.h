// The names a program file takes from another, and those it gives. Read from the file itself, which is not loaded.
#pragma once
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ms::pe {
std::vector<std::string> imports(std::string_view file, std::string_view from);   // from: "ViceHook.dll", in any case
std::unordered_set<std::string> exports(std::string_view file);
}
