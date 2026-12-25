#include "core/files.h"
#include <windows.h>
#include <io.h>
#include <cstdio>

namespace ms::files {
std::optional<std::string> read(const std::filesystem::path& file, size_t most) {
    FILE* f = _wfsopen(file.c_str(), L"rb", _SH_DENYNO);
    if (!f) return std::nullopt;
    std::string out;
    char buffer[65536];
    size_t n;
    while ((n = fread(buffer, 1, sizeof buffer, f)) > 0 && out.size() <= most) out.append(buffer, n);
    const bool ok = !ferror(f) && out.size() <= most;
    fclose(f);
    if (!ok) return std::nullopt;
    return out;
}

bool move(const std::filesystem::path& from, const std::filesystem::path& to) {
    for (int i = 0;; i++) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        const DWORD error = GetLastError();
        if ((error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) || i == 20) return false;
        Sleep(50);
    }
}

bool write(const std::filesystem::path& file, std::string_view data) {
    std::error_code ignored;
    std::filesystem::create_directories(file.parent_path(), ignored);
    auto part = file;
    part += L".part";
    FILE* f = _wfopen(part.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size() && fflush(f) == 0 && _commit(_fileno(f)) == 0;
    if (fclose(f) != 0 || !ok || !move(part, file)) {
        DeleteFileW(part.c_str());
        return false;
    }
    return true;
}
}  // namespace ms::files
