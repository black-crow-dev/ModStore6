#pragma once
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ms::hash {
// SHA-256, as 64 lowercase letters and digits.
class Sha256 {
public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    void add(const void* data, size_t size);
    std::string done();
private:
    void* m_algorithm = nullptr;
    void* m_hash = nullptr;
};
std::string sha256(std::string_view data);
std::string sha256(const std::filesystem::path& file);   // "" when it can't be read
std::optional<std::vector<uint8_t>> base64(std::string_view text);   // spaces and line ends are skipped
bool ed25519(std::string_view message, std::string_view signature64, std::string_view publicKey64);
}
