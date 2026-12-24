#include <algorithm>
#include "core/strings.h"
#include "screens/store.h"
#include "ui/theme.h"
#include "ui/ui.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

struct Screens {};
Screens* makeScreens() { return new Screens; }
void freeScreens(Screens* screens) { delete screens; }

namespace {
void hint(Ui& ui, float& right, float y, const char* key, const char* what) {   // from right to left
    const Style words{.size = 17, .color = kSoft}, cap{.size = 15, .color = kText, .weight = 600, .align = Align::Center, .middle = true};
    const float w = ui.c.measure(what, words).w, k = std::max(30.f, ui.c.measure(key, cap).w + 18);
    right -= w;
    ui.c.text({right, y + 3, w + 4, 28}, what, words);
    right -= k + 10;
    ui.c.fill({right, y, k, 30}, kCard, 8);
    ui.c.outline({right, y, k, 30}, kLine, 1, 8);
    ui.c.text({right, y, k, 30}, key, cap);
    right -= 28;
}
}  // namespace

bool draw(Screens&, Ui& ui) {
    Canvas& c = ui.c;
    const float w = std::min(c.width() - 2 * kMargin, kMaxWidth), x = (c.width() - w) / 2;
    c.fade({0, 0, c.width(), c.height()}, kBackTop, kBack);

    c.fill({x, 50, 8, 40}, kAccent, 4);
    c.text({x + 24, 40, 500, 60}, "Mod Store", {.size = 38, .color = kText, .weight = 700, .middle = true});
    const float close = ui.buttonWidth(tr(S::Close));
    bool stay = !ui.button(id("close"), {x + w - close, 46, close, 48}, tr(S::Close));

    const float middle = c.height() / 2;
    c.text({x, middle - 70, w, 60}, tr(S::EmptyTitle), {.size = 42, .color = kText, .weight = 700, .align = Align::Center});
    c.text({x, middle, w, 40}, tr(S::EmptyBody), {.size = 22, .color = kSoft, .align = Align::Center});

    float right = x + w;
    const bool pad = ui.in.device == Device::Pad;
    hint(ui, right, c.height() - 58, pad ? "B" : "Esc", tr(S::Close));
    hint(ui, right, c.height() - 58, pad ? "A" : "Enter", tr(S::Select));
    return stay && !ui.in.back;
}
}  // namespace ms::store
