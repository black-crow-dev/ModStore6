// Stands in for ViceHook: loads copies of the .asi files beside it, and loads them again when asked, as ViceHook does.
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
struct Loaded { HMODULE module; std::string name; uint32_t error; };
std::vector<Loaded> g_list;
int g_generation;
fs::path folder() {
    wchar_t path[1024];
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&g_generation), &self);
    GetModuleFileNameW(self, path, 1024);
    return fs::path(path).parent_path();
}
}  // namespace

extern "C" {
__declspec(dllexport) void pluginsReload() {
    for (const Loaded& l : g_list)
        if (l.module) FreeLibrary(l.module);
    g_list.clear();
    const fs::path copies = folder().parent_path() / ("copies-" + std::to_string(++g_generation));
    fs::create_directories(copies);
    for (const auto& f : fs::directory_iterator(folder())) {
        if (f.path().extension() != L".asi") continue;
        fs::copy_file(f.path(), copies / f.path().filename());
        const HMODULE m = LoadLibraryW((copies / f.path().filename()).c_str());
        g_list.push_back({m, f.path().filename().string(), m ? 0 : GetLastError()});
    }
}
__declspec(dllexport) int getPluginCount() { return static_cast<int>(g_list.size()); }
__declspec(dllexport) int getPluginInfo(int i, char* name, int cap, uint32_t* error) {
    if (i < 0 || i >= getPluginCount()) return -1;
    lstrcpynA(name, g_list[i].name.c_str(), cap);
    *error = g_list[i].error;
    return static_cast<int>(g_list[i].name.size());
}
}
BOOL WINAPI DllMain(HINSTANCE, DWORD, void*) { return TRUE; }
