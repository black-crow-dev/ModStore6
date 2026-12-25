// A few lines instead of a test framework.
#pragma once
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace test {
struct Case { const char* name; std::function<void()> run; };
std::vector<Case>& cases();
int& failures();
extern std::wstring gamePath;   // --game: the player's own game file, "" when not given
extern int rounds, seed;               // --rounds, --seed: how long the random tests go on, and where they begin
void removeAll(const std::filesystem::path& folder);   // waits a moment for a virus scanner to let go of its files
struct Add { Add(const char* name, std::function<void()> run) { cases().push_back({name, std::move(run)}); } };
}

#define TEST_JOIN2(a, b) a##b
#define TEST_JOIN(a, b) TEST_JOIN2(a, b)
#define TEST(name) \
    static void TEST_JOIN(test_, __LINE__)(); \
    static test::Add TEST_JOIN(add_, __LINE__)(name, TEST_JOIN(test_, __LINE__)); \
    static void TEST_JOIN(test_, __LINE__)()
#define CHECK(x) do { if (!(x)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); test::failures()++; } } while (0)
