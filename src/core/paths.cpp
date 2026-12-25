#include "core/paths.h"
#include <windows.h>

namespace ms::paths {
namespace {
std::filesystem::path g_mods, g_data, g_dll;
}

void initTo(const std::filesystem::path& mods) {
    g_mods = mods;
    g_dll = mods / L"ModStore.dll";
    g_data = mods / L"ModStore";
    std::error_code ignored;
    std::filesystem::create_directories(g_data, ignored);
}

void init(void* module) {
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(static_cast<HMODULE>(module), name.data(), static_cast<DWORD>(name.size())));
    initTo(std::filesystem::path(name).parent_path());
    g_dll = name;
}

const std::filesystem::path& mods() { return g_mods; }
const std::filesystem::path& dll() { return g_dll; }
const std::filesystem::path& data() { return g_data; }
}  // namespace ms::paths
