#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace ms::files {
std::optional<std::string> read(const std::filesystem::path& file, size_t most = 64u << 20);
// Renames, over a file that is there. Virus scanners hold a new file open for a moment, so it is tried for up to a second.
bool move(const std::filesystem::path& from, const std::filesystem::path& to);
bool write(const std::filesystem::path& file, std::string_view data);   // all of it or nothing: a crash leaves the old file
std::string version(const std::filesystem::path& file);   // that a program file gives for itself; "" when it doesn't
}
