#include <windows.h>
#include <filesystem>
#include "core/log.h"
#include "core/paths.h"
#include "test.h"

namespace test {
std::vector<Case>& cases() { static std::vector<Case> all; return all; }
int& failures() { static int n; return n; }
std::wstring gamePath;
int rounds = 3, seed = 1;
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
    int part = 0, parts = 1, n = 0, ran = 0;
    std::wstring only, but;
    for (int i = 1; i + 1 < count; i++)
        if (!wcscmp(args[i], L"--game")) test::gamePath = args[i + 1];
        else if (!wcscmp(args[i], L"--part")) swscanf(args[i + 1], L"%d/%d", &part, &parts);   // some of them, to run the others at the same time
        else if (!wcscmp(args[i], L"--rounds")) test::rounds = _wtoi(args[i + 1]);
        else if (!wcscmp(args[i], L"--seed")) test::seed = _wtoi(args[i + 1]);
        else if (!wcscmp(args[i], L"--only")) only = args[i + 1];
        else if (!wcscmp(args[i], L"--not")) but = args[i + 1];
    const auto folder = std::filesystem::temp_directory_path() / (L"modstore-tests-" + std::to_wstring(GetCurrentProcessId()));
    ms::paths::initTo(folder);
    int failed = 0;
    for (const auto& one : test::cases()) {
        const std::wstring name(one.name, one.name + strlen(one.name));
        if (name.find(only) == std::wstring::npos || (!but.empty() && name.find(but) != std::wstring::npos) || n++ % parts != part) continue;
        ran++;
        ms::paths::initTo(folder);   // a test may have pointed it at a folder that is gone
        const int before = test::failures();
        one.run();
        const bool ok = test::failures() == before;
        printf("%s %s\n", ok ? "ok  " : "FAIL", one.name);
        failed += !ok;
    }
    printf("%zu tests, %d failed%s\n", static_cast<size_t>(ran), failed, test::gamePath.empty() ? " (without the game file)" : "");
    test::removeAll(folder);
    return failed ? 1 : 0;
}
