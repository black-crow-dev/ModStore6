#include <windows.h>
#include <filesystem>
#include "core/log.h"
#include "core/paths.h"
#include "test.h"

namespace test {
std::vector<Case>& cases() { static std::vector<Case> all; return all; }
int& failures() { static int n; return n; }
std::wstring gamePath;
void removeAll(const std::filesystem::path& folder) {
    std::error_code e;
    for (int i = 0; i < 20; i++) {
        std::filesystem::remove_all(folder, e);
        if (!std::filesystem::exists(folder, e)) return;
        Sleep(50);
    }
    printf("  left behind: %ls\n", folder.c_str());
}
}

int wmain(int count, wchar_t** args) {
    for (int i = 1; i + 1 < count; i++)
        if (!wcscmp(args[i], L"--game")) test::gamePath = args[i + 1];
    const auto folder = std::filesystem::temp_directory_path() / (L"modstore-tests-" + std::to_wstring(GetCurrentProcessId()));
    ms::paths::initTo(folder);
    int failed = 0;
    for (const auto& one : test::cases()) {
        ms::paths::initTo(folder);   // a test may have pointed it at a folder that is gone
        const int before = test::failures();
        one.run();
        const bool ok = test::failures() == before;
        printf("%s %s\n", ok ? "ok  " : "FAIL", one.name);
        failed += !ok;
    }
    printf("%zu tests, %d failed%s\n", test::cases().size(), failed, test::gamePath.empty() ? " (without the game file)" : "");
    test::removeAll(folder);
    return failed ? 1 : 0;
}
