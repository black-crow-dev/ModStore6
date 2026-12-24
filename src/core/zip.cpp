#include "core/zip.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "core/text.h"
#include "miniz/miniz.h"

namespace ms {
namespace {
constexpr unsigned kMostFiles = 20000;
constexpr uint64_t kMostSize = 8ull << 30, kRatioFrom = 64u << 20, kRatio = 200;

std::string name(const char* raw, size_t size, bool utf8) {
    std::string s(raw, size);
    if (!utf8 && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(size), nullptr, 0) && size) {   // the old DOS letters
        std::wstring w(size, L'\0');
        w.resize(MultiByteToWideChar(437, 0, s.data(), static_cast<int>(size), w.data(), static_cast<int>(size)));
        s = narrow(w);
    }
    for (char& c : s)
        if (c == '\\') c = '/';
    while (s.starts_with("./")) s.erase(0, 2);
    return s;
}
}  // namespace

struct Zip::State {
    mz_zip_archive zip{};
    FILE* file = nullptr;
    ~State() {
        mz_zip_reader_end(&zip);
        if (file) fclose(file);
    }
};
Zip::Zip() = default;
Zip::~Zip() = default;

bool Zip::looksLikeOne(const std::filesystem::path& file) {
    char head[4] = {};
    FILE* f = _wfopen(file.c_str(), L"rb");
    if (!f) return false;
    const size_t n = fread(head, 1, 4, f);
    fclose(f);
    return n == 4 && (!memcmp(head, "PK\3\4", 4) || !memcmp(head, "PK\5\6", 4));
}

bool Zip::open(const std::filesystem::path& file, std::string& error) {
    m = std::make_unique<State>();
    m_files.clear();
    std::error_code e;
    const uint64_t packed = std::filesystem::file_size(file, e);
    m->file = e ? nullptr : _wfopen(file.c_str(), L"rb");
    if (!m->file || !mz_zip_reader_init_cfile(&m->zip, m->file, packed, 0)) { error = "it can't be read as a ZIP file"; return false; }
    const unsigned count = mz_zip_reader_get_num_files(&m->zip);
    if (count > kMostFiles) { error = "it has too many files"; return false; }
    uint64_t total = 0;
    for (unsigned i = 0; i < count; i++) {
        mz_zip_archive_file_stat s;
        if (!mz_zip_reader_file_stat(&m->zip, i, &s)) { error = "it is damaged"; return false; }
        const bool unix = (s.m_version_made_by >> 8) == 3;
        if (s.m_is_directory || (unix && ((s.m_external_attr >> 16) & 0170000) == 0120000)) continue;   // folders and links
        std::string raw(mz_zip_reader_get_filename(&m->zip, i, nullptr, 0), '\0');
        mz_zip_reader_get_filename(&m->zip, i, raw.data(), static_cast<mz_uint>(raw.size()));
        Entry entry{name(raw.data(), strlen(raw.c_str()), (s.m_bit_flag & 0x800) != 0), s.m_uncomp_size, i};
        if (entry.path.empty() || entry.path.back() == '/') continue;
        total += entry.size;
        if (total > kMostSize || (total > kRatioFrom && total / kRatio > packed)) { error = "it is far larger inside than it should be"; return false; }
        m_files.push_back(std::move(entry));
    }
    return true;
}

bool Zip::extract(const Entry& entry, const std::function<bool(const void*, size_t)>& write) {
    struct Out { const std::function<bool(const void*, size_t)>& write; uint64_t left; } out{write, entry.size};
    const auto part = [](void* to, mz_uint64, const void* data, size_t size) -> size_t {
        Out& o = *static_cast<Out*>(to);
        if (size > o.left) return 0;   // more than it said
        o.left -= size;
        return o.write(data, size) ? size : 0;
    };
    return mz_zip_reader_extract_to_callback(&m->zip, entry.index, part, &out, 0) && out.left == 0;
}
}  // namespace ms
