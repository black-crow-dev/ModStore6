// Reading ZIP files, with the limits that keep a bad one from filling the disk.
#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ms {
class Zip {
public:
    struct Entry { std::string path; uint64_t size = 0; unsigned index = 0; };   // with /, as the archive writes it
    Zip();
    ~Zip();
    bool open(const std::filesystem::path& file, std::string& error);
    const std::vector<Entry>& files() const { return m_files; }                  // folders are left out
    bool extract(const Entry& entry, const std::function<bool(const void*, size_t)>& write);
    static bool looksLikeOne(const std::filesystem::path& file);
private:
    struct State;
    std::unique_ptr<State> m;
    std::vector<Entry> m_files;
};
}
