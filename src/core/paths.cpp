#include "core/paths.h"
#include <windows.h>
#include "core/port.h"

namespace ms::paths {
namespace {
std::filesystem::path g_mods, g_data, g_dll, g_port;
}

void initTo(const std::filesystem::path& mods, const std::filesystem::path& port) {
    g_mods = mods;
    g_dll = mods / L"ModStore.dll";
    g_data = mods / L"ModStore";
    g_port = port.empty() ? mods.parent_path() : port;
    std::error_code ignored;
    std::filesystem::create_directories(g_data, ignored);
}

void init(void* module) {
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(static_cast<HMODULE>(module), name.data(), static_cast<DWORD>(name.size())));
    initTo(std::filesystem::path(name).parent_path());
    g_dll = name;
    port::begin(g_mods);
    g_port = port::home(port::program(), g_mods);
}

const std::filesystem::path& mods() { return g_mods; }
const std::filesystem::path& dll() { return g_dll; }
const std::filesystem::path& port() { return g_port; }
const std::filesystem::path& data() { return g_data; }
}  // namespace ms::paths
