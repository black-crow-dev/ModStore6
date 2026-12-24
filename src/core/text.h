#pragma once
#include <string>
#include <string_view>

namespace ms {
std::wstring wide(std::string_view utf8);
std::string narrow(std::wstring_view utf16);
std::string lower(std::string_view utf8);      // letters without case or accents, for searching
}
