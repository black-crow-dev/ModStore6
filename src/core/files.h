#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace ms::files {
std::optional<std::string> read(const std::filesystem::path& file, size_t most = 64u << 20);
bool write(const std::filesystem::path& file, std::string_view data);   // all of it or nothing: a crash leaves the old file
}
