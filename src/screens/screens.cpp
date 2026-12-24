#include <algorithm>
#include "core/strings.h"
#include "screens/store.h"
#include "store/list.h"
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

    const list::State state = list::now();
    const float middle = c.height() / 2;
    if (!state.mods) {
        c.text({x, middle - 70, w, 60}, tr(state.loading ? S::Loading : S::NoList), {.size = 34, .color = kText, .weight = 700, .align = Align::Center});
        if (!state.loading) {
            c.text({x, middle, w, 40}, tr(S::NoListBody), {.size = 22, .color = kSoft, .align = Align::Center});
            const float again = ui.buttonWidth(tr(S::TryAgain));
            ui.firstFocus(id("again"));
            if (ui.button(id("again"), {x + (w - again) / 2, middle + 60, again, 52}, tr(S::TryAgain), true)) list::refresh();
        }
    } else {   // a plain list for now; the design comes with part 5
        const Style name{.size = 22, .color = kText, .weight = 600}, more{.size = 18, .color = kSoft};
        c.text({x, 124, w, 32}, state.offline ? tr(S::Offline) : tr(S::ModCount, {std::to_string(state.mods->mods.size())}), {.size = 20, .color = state.offline ? kWarn : kSoft});
        const Rect view{x - 10, 170, w + 20, c.height() - 250};
        float y = view.y + 10 + ui.scroll(id("list"), view, state.mods->mods.size() * 78.f + 20);
        for (const Mod& m : state.mods->mods) {
            const Rect row{x, y, w - 10, 68};
            y += 78;
            const Id me = id(m.id);
            ui.item(me, row);
            if (row.bottom() < view.y || row.y > view.bottom()) continue;
            c.fill(row, ui.lit(me) ? kCardHover : kCard, 12);
            ui.ring(me, row, 12);
            c.text({row.x + 20, row.y + 8, 520, 30}, m.name, name);
            c.text({row.x + 20, row.y + 37, 520, 26}, m.author + "  " + m.newest().name, {.size = 16, .color = kFaint});
            c.text({row.x + 560, row.y + 20, row.w - 580, 30}, m.summary, more);
        }
        ui.endScroll();
    }

    float right = x + w;
    const bool pad = ui.in.device == Device::Pad;
    hint(ui, right, c.height() - 58, pad ? "B" : "Esc", tr(S::Close));
    hint(ui, right, c.height() - 58, pad ? "A" : "Enter", tr(S::Select));
    return stay && !ui.in.back;
}
}  // namespace ms::store
