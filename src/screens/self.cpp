// The question about a new version of the store itself.
#include "core/settings.h"
#include "core/version.h"
#include "screens/pages.h"
#include "store/self.h"

namespace ms::store {
using namespace ui;
using namespace ui::theme;

float selfButton(Screens& s, Ui& ui, float right, float y) {
    const self::State is = self::now();
    if (is.phase == self::Phase::None) return 0;
    const bool ready = is.phase == self::Phase::Ready;
    const std::string label = tr(ready ? S::SelfReady : S::SelfOut, {is.next.version});
    const float w = ui.buttonWidth(label, true);
    if (ui.button(id("self"), {right - w, y, w, 48}, label, !ready, ready ? "\uE73E" : "\uE896")) ask(s, ui, Dialog::Self, "");
    return w;
}

void answerSelf(Screens& s, Ui& ui) {
    const self::State is = self::now();
    Canvas& c = ui.c;
    const std::string title = "Mod Store " + is.next.version, have = tr(S::HasVersion, {MODSTORE_VERSION});
    const std::string& other = is.next.english.empty() ? is.next.portuguese : is.next.english;
    const std::string& news = lang() == Lang::Portuguese && !is.next.portuguese.empty() ? is.next.portuguese : other;
    std::string state;
    Color ink = kSoft;
    if (is.phase == self::Phase::Working) state = tr(S::InstallingNow, {is.next.version});
    if (is.phase == self::Phase::Ready) { state = tr(S::SelfRestart); ink = kGood; }
    if (is.phase == self::Phase::Failed) { state = tr(S::SelfFailed); ink = kBad; }

    const float w = 760, inner = w - 80;
    const Style body{.size = 20, .color = kSoft, .lines = 14}, line{.size = 20, .color = ink, .weight = 600, .lines = 4};
    const float newsTall = news.empty() ? 0 : c.measure(news, body, inner).h + 20, stateTall = state.empty() ? 0 : c.measure(state, line, inner).h + 20;
    const float h = 36 + 46 + 40 + newsTall + stateTall + 48 + 30 + 54 + 36;
    c.fill({0, 0, c.width(), c.height()}, Color(0x05060A, 0.72f));
    const Rect box{(c.width() - w) / 2, (c.height() - h) / 2, w, h};
    c.fill(box, kBackTop, 18);
    c.outline(box, kLine, 1, 18);
    float x = box.x + 40, y = box.y + 36;
    c.text({x, y, inner, 44}, title, {.size = 29, .color = kText, .weight = 700});
    c.text({x, y + 46, inner, 28}, have, {.size = 17, .color = kFaint});
    y += 86;
    if (!news.empty()) { c.text({x, y, inner, 0}, news, body); y += newsTall; }
    if (!state.empty()) { c.text({x, y, inner, 0}, state, line); y += stateTall; }
    float across = x;
    if (toggle(ui, id("alone"), across, y, tr(S::SelfAlone), settings::updatesAlone())) { settings::updateAlone(!settings::updatesAlone()); ui.redraw(); }

    y = box.bottom() - 36 - 54;
    const bool can = is.phase == self::Phase::Found || is.phase == self::Phase::Failed;
    const std::string yes = tr(is.phase == self::Phase::Failed ? S::Retry : S::Update), no = tr(can ? S::NotNow : S::Close);
    const float a = can ? ui.buttonWidth(yes) + 14 : 0, b = ui.buttonWidth(no);
    ui.firstFocus(id(can ? "yes" : "no"));
    if (can && ui.button(id("yes"), {box.right() - 40 - a + 14, y, a - 14, 54}, yes, true)) {   // the question stays, to say how it went
        self::install();
        ui.focus(id("no"));
        ui.redraw();
        return;
    }
    if (!ui.button(id("no"), {box.right() - 40 - a - b, y, b, 54}, no) && !ui.in.back) return;
    const Id back = s.dialog.focus;
    s.dialog = {};
    ui.focus(back);
    ui.redraw();
}
}  // namespace ms::store
