#include "core/files.h"
#include <windows.h>
#include <io.h>
#include <cstdio>
#include <mutex>

namespace ms::files {
std::optional<std::string> read(const std::filesystem::path& file, size_t most) {
    FILE* f = nullptr;
    for (int i = 0; !(f = _wfsopen(file.c_str(), L"rb", _SH_DENYNO)); i++) {   // a virus scanner may hold it for a moment
        if (GetLastError() != ERROR_SHARING_VIOLATION || i == 20) return std::nullopt;
        Sleep(50);
    }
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

// The version a program file gives for itself; "" when it doesn't.
std::string version(const std::filesystem::path& file) {
    static std::mutex lock;
    static std::filesystem::path last;
    static std::filesystem::file_time_type when;
    static std::string is;
    std::error_code e;
    const auto now = std::filesystem::last_write_time(file, e);
    if (e) return {};
    std::lock_guard guard(lock);
    if (file == last && now == when) return is;
    last = file;
    when = now;
    is.clear();
    const HMODULE m = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!m) return is;
    const HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(VS_VERSION_INFO), RT_VERSION);
    const HGLOBAL g = r ? LoadResource(m, r) : nullptr;
    const auto* data = g ? static_cast<const uint8_t*>(LockResource(g)) : nullptr;
    for (size_t i = 0, n = data ? SizeofResource(m, r) : 0; i + sizeof(VS_FIXEDFILEINFO) <= n; i += 4) {
        VS_FIXEDFILEINFO info;
        memcpy(&info, data + i, sizeof info);
        if (info.dwSignature != VS_FFI_SIGNATURE) continue;
        is = std::to_string(HIWORD(info.dwFileVersionMS)) + "." + std::to_string(LOWORD(info.dwFileVersionMS)) + "." + std::to_string(HIWORD(info.dwFileVersionLS));
        break;
    }
    FreeLibrary(m);
    return is == "0.0.0" ? is = "" : is;
}
}  // namespace ms::files
