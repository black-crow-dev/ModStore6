#include "core/port.h"
#include <windows.h>
#include "core/text.h"

namespace ms::port {
namespace {
Port& current() {
    static Port p = [] {
        wchar_t path[1024];
        const DWORD n = GetModuleFileNameW(nullptr, path, 1024);
        const std::string whole = narrow(std::wstring_view(path, n < 1024 ? n : 0));
        return of(whole.substr(whole.rfind('\\') + 1));
    }();
    return p;
}
}  // namespace

Port of(std::string_view program) {
    const std::string s = lower(program);
    if (s == "vodka.exe") return {"Vodka", {"vodka"}};
    // LarpCity and larp-more-better have the same program names (larp-znver5.exe is for some processors), so both marks count.
    if (s == "larp.exe" || (s.starts_with("larp-") && s.ends_with(".exe"))) return {"Larp", {"larpcity", "larp-more-better"}};
    return {};
}
const Port& now() { return current(); }
void pretend(std::string_view program) { current() = of(program); }
}  // namespace ms::port
