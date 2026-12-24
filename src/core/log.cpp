#include "core/log.h"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include "core/paths.h"

namespace ms {
namespace {
std::mutex g_lock;
FILE* g_file;
}

void openLog() {
    std::lock_guard lock(g_lock);
    if (g_file) return;
    const auto now = paths::data() / L"ModStore.log", before = paths::data() / L"ModStore.previous.log";
    MoveFileExW(now.c_str(), before.c_str(), MOVEFILE_REPLACE_EXISTING);
    g_file = _wfsopen(now.c_str(), L"wb", _SH_DENYWR);
}

void log(const char* format, ...) {
    std::lock_guard lock(g_lock);
    if (!g_file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_file, "[%02u:%02u:%02u.%03u] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    vfprintf(g_file, format, args);
    va_end(args);
    fputc('\n', g_file);
    fflush(g_file);
}
}  // namespace ms
