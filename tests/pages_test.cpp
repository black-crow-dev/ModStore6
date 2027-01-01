#include <windows.h>
#include <algorithm>
#include "core/files.h"
#include "core/paths.h"
#include "core/settings.h"
#include "screens/pages.h"
#include "screens/store.h"
#include "store/pictures.h"
#include "test.h"
#include "ui/canvas.h"
#include "ui/ui.h"

using namespace ms;
using namespace ms::store;

TEST("numbers, dates and sizes read naturally in both languages") {
    setLang(Lang::English);
    CHECK(shortNumber(7) == "7" && shortNumber(1000) == "1K" && shortNumber(1250) == "1.2K" && shortNumber(558955) == "559K" && shortNumber(1200000) == "1.2M");
    CHECK(dateText("2026-12-22T10:00:00Z") == "Dec 22, 2026" && dateText("x") == "x" && dateText("2026-99-99") == "2026-99-99");
    CHECK(sizeText(1) == "1 KB" && sizeText(145759) == "146 KB" && sizeText(2500000) == "2.5 MB" && sizeText(797512256) == "798 MB");
    setLang(Lang::Portuguese);
    CHECK(shortNumber(1250) == "1,2 mil" && dateText("2026-12-05") == "5 de dez. de 2026" && sizeText(2500000) == "2,5 MB");
    CHECK(tr(S::Changes, {"1.2"}) == "Novidades da versão 1.2");
    setLang(Lang::English);
}

TEST("the signs of Markdown are taken out, the words stay") {
    CHECK(plainText("## What's **new**\r\n\r\n- One `x`\n  - Two\n[Docs](https://a.b) <br>ok\n\n\n```\ncode\n```") ==
          "What's new\n\n\xE2\x80\xA2 One x\n    \xE2\x80\xA2 Two\nDocs ok\n\ncode");
    CHECK(plainText("a < b and #1") == "a < b and #1" && plainText("[open").size() == 5 && plainText("").empty());
}

TEST("orders, categories and featured mods") {
    Catalogue l;
    for (int i = 0; i < 20; i++) {
        Mod m;
        m.id = "m" + std::to_string(i);
        m.name = std::string(1, static_cast<char>('T' - i));
        m.sortName = lower(m.name);
        m.downloads = i;
        m.created = "2026-12-" + std::to_string(10 + i);
        m.categories = {i % 2 ? "camera" : "music"};
        if (i != 19) m.images = {"https://github.com/x.png"};
        m.versions.push_back({"1", "2026-12-" + std::to_string(30 - i)});
        l.mods.push_back(m);
    }
    CHECK(choose(l, "", Order::Popular).front()->id == "m19" && choose(l, "", Order::Name).front()->id == "m19");
    CHECK(choose(l, "music", Order::Popular).size() == 10 && choose(l, "music", Order::Updated).front()->id == "m0" && choose(l, "none", Order::Name).empty());
    const Shelves a = arrange(l, 1), b = arrange(l, 2);
    CHECK(a.featured.size() == 3 && a.featured[0] != b.featured[0] && a.categories.size() == 2);
    for (const Mod* m : a.featured) CHECK(!m->images.empty());
    CHECK(arrange(Catalogue{}, 5).featured.empty());
}

TEST("the signs of the categories can be drawn, and each category has one") {
    ui::Canvas c;
    CHECK(c.start() && c.resize(200, 200));
    std::vector<const char*> seen;
    for (const char* name : {"gameplay", "vehicles", "menus", "tools", "camera", "music", "characters", "multiplayer", "trainers", "weapons", kClothes, kCars, "new"}) {
        const char* icon = lookOf(name).icon;
        CHECK(std::find(seen.begin(), seen.end(), icon) == seen.end());
        seen.push_back(icon);
        c.begin();
        c.fill({0, 0, 2000, 2000}, ui::Color(0x000000));
        c.lines({0, 0, c.width(), c.height()}, icon, 60, ui::Color(0xFFFFFF), ui::Color(0xFFFFFF));
        c.end();
        size_t lit = 0;
        for (int i = 0; i < 200 * 200; i++) lit += (c.pixels()[i] & 0xFF) > 128;
        CHECK(lit > 2000 && lit < 24000);   // a shape, not nothing and not the whole field
    }
    setLang(Lang::English);
    CHECK(modCount(1) == "1 mod" && modCount(0) == "0 mods" && categoryName("coop") == "Co-op" && categoryName("maps") == "Maps");
}

TEST("a picture is cut to measure, and junk is no picture") {
    // A 4x2 bitmap: the left half red, the right half blue.
    std::string bmp(54 + 4 * 2 * 4, '\0');
    BITMAPFILEHEADER head{0x4D42, static_cast<DWORD>(bmp.size()), 0, 0, 54};
    BITMAPINFOHEADER info{sizeof info, 4, 2, 1, 32, BI_RGB};
    memcpy(bmp.data(), &head, 14);
    memcpy(bmp.data() + 14, &info, 40);
    for (int i = 0; i < 8; i++) { const uint32_t c = i % 4 < 2 ? 0xFFFF0000 : 0xFF0000FF; memcpy(bmp.data() + 54 + i * 4, &c, 4); }
    const auto p = pictures::decode(bmp, 40, 40);
    CHECK(p && p->w == 40 && p->h == 40 && (p->data[0] & 0xFFFFFF) == 0xFF0000 && (p->data[39] & 0xFFFFFF) == 0x0000FF);
    CHECK(!pictures::decode("not a picture", 10, 10) && !pictures::decode("", 10, 10));
    CHECK(pictures::allowed("https://raw.githubusercontent.com/a/b.png") && !pictures::allowed("https://example.com/a.png") && !pictures::allowed("http://github.com/a.png"));
}

TEST("search finds all the words anywhere, names first, within the filters") {
    Catalogue l;
    const auto add = [&](const char* name, const char* more, int64_t downloads, const char* category, bool needs = false, bool adult = false) {
        Mod m;
        m.id = m.sortName = lower(name);
        m.name = name;
        m.search = lower(std::string(name) + "\n" + more);
        m.downloads = downloads;
        m.categories = {category};
        m.adult = adult;
        if (needs) m.needs.push_back({"x", ""});
        m.versions.push_back({"1", "2026-12-01"});
        l.mods.push_back(m);
    };
    add("Photo Mode", "better camera", 900, "camera");
    add("Câmera Livre", "voe pelo mapa", 10, "camera", true);
    add("Free Camera", "fly", 50, "camera");
    add("Bikes", "camera shake", 999, "vehicles", false, true);
    SearchState q;
    CHECK(find(l, q).size() == 4 && find(l, q)[0]->name == "Bikes");
    q.text = "camera";
    CHECK(find(l, q).size() == 4 && find(l, q)[0]->name == "Câmera Livre" && find(l, q)[1]->name == "Free Camera" && find(l, q)[2]->name == "Bikes");
    q.text = "  CÂMERA  fly ";
    CHECK(find(l, q).size() == 1);
    q.text = "camera";
    q.alone = q.noAdult = true;
    CHECK(find(l, q).size() == 2);
    q.category = "vehicles";
    CHECK(find(l, q).empty());
    q = {};
    settings::hideAdult(true);
    CHECK(find(l, q).size() == 3 && arrange(l, 0).categories.size() == 1);
    settings::hideAdult(false);
}

TEST("mods can be told apart by what they were made for") {
    Catalogue l;
    const auto add = [&](const char* id, bool vise, bool hook, bool elsewhere = false) {
        Mod m;
        m.id = m.name = m.sortName = m.search = id;
        m.vise = vise;
        m.hook = hook;
        m.elsewhere = elsewhere;
        m.categories = {"tools"};
        m.versions.push_back({"1", "2026-12-01"});
        l.mods.push_back(m);
    };
    add("script", true, false);
    add("script-of-vise-only", true, false, true);   // also those that the one in use can't run
    add("plugin", false, true);
    add("plain", false, false);
    add("vicehook", false, false);
    add("vise", false, false);
    l.mods.push_back(l.mods.front());
    l.mods.back().id = "part";
    l.mods.back().hidden = true;
    const auto names = [&](Made made, const char* text = "") {
        SearchState q;
        q.made = made;
        q.text = text;
        q.order = Order::Name;
        std::string out;
        for (const Mod* m : find(l, q)) out += m->id + " ";
        return out;
    };
    CHECK(names(Made::Vise) == "script script-of-vise-only vise " && names(Made::ViceHook) == "plugin vicehook " && names(Made::Neither) == "plain ");
    CHECK(names(Made::Any) == "plain plugin script script-of-vise-only vicehook vise " && names(Made::ViceHook, "plug") == "plugin " && names(Made::ViceHook, "script").empty());
    const Shelves s = arrange(l, 0);
    CHECK(s.made[0] == 6 && s.made[1] == 2 && s.made[2] == 3 && s.made[3] == 1);
}

TEST("mods that nobody reviewed have a shelf of their own, and a filter") {
    Catalogue l;
    for (int i = 0; i < 4; i++) {
        Mod m;
        m.id = m.name = m.sortName = m.search = "m" + std::to_string(i);
        m.unreviewed = i % 2;
        m.downloads = 100 * i;
        m.images = {"https://raw.githubusercontent.com/a/b/HEAD/x.png"};
        if (m.unreviewed) m.categories = {kUnreviewed};
        m.versions.push_back({"1", "2026-12-01"});
        l.mods.push_back(m);
    }
    settings::showUnreviewed(false);
    SearchState q;
    const Shelves without = arrange(l, 0);   // until the player asks for them they are only counted
    CHECK(without.github.empty() && without.others == 2 && without.categories.empty() && find(l, q).size() == 2 && find(l, q, true).size() == 4);
    settings::showUnreviewed(true);
    const Shelves s = arrange(l, 0);
    CHECK(s.others == 0 && s.categories.size() == 1);
    CHECK(s.popular.size() == 2 && s.fresh.size() == 2 && s.github.size() == 2 && s.github[0]->id == "m3");
    for (const Mod* m : s.featured) CHECK(!m->unreviewed);
    CHECK(find(l, q).size() == 4);
    q.reviewed = true;
    CHECK(find(l, q).size() == 2);
    settings::showUnreviewed(false);
}

TEST("typing in Search, and over a selected text") {
    SearchState q;
    std::string& text = q.text;
    type(q, L"a\u00e7\u00e3o\b");
    CHECK(text == "açã");
    type(q, L"\xD83C\xDFAE");
    type(q, L"\b");
    CHECK(text == "açã");
    type(q, L"\b\b\b\b\b");
    CHECK(text.empty());
    type(q, std::wstring(500, L'x'));
    CHECK(text.size() == 60);
    type(q, L"\x7F");                      // Delete, with nothing selected
    CHECK(text.size() == 60);
    for (const wchar_t* key : {L"\b", L"\x7F"}) {
        text = "camera";
        q.selected = true;
        type(q, key);
        CHECK(text.empty() && !q.selected);
    }
    text = "camera";
    q.selected = true;
    type(q, L"car\bt");                   // a letter, or what is pasted, takes its place
    CHECK(text == "cat" && !q.selected);
}

TEST("a page that names a button it doesn't have comes to rest") {
    ui::Canvas c;
    CHECK(c.start() && c.resize(200, 200));
    ui::Ui u(c);
    ui::Input pad;
    pad.device = ui::Device::Pad;
    const auto frame = [&](bool button) {
        c.begin();
        u.begin(pad);
        u.item(ui::id("tab"), {0, 0, 50, 50});
        u.firstFocus(ui::id("main"));
        if (button) u.item(ui::id("main"), {100, 100, 50, 50});
        u.end();
        c.end();
    };
    for (int i = 0; i < 3; i++) frame(false);
    CHECK(!u.again() && u.focused() == ui::id("tab"));
    for (int i = 0; i < 3; i++) frame(true);   // it is there now, and gets the focus after all
    CHECK(!u.again() && u.focused() == ui::id("main"));
}

TEST("what is chosen in Settings is kept, and a file from before still works") {
    using namespace settings;
    const auto file = paths::data() / L"settings.ini";
    files::write(file, "; mine\r\n[Keys]\r\nOpen=F3\r\n[Updates]\r\nLook=On\r\nAlone=On\r\n");
    load();
    CHECK(openKey() == VK_F3 && updatesAlone() && !unreviewed() && !hideAdult() && speaks() == Speaks::Auto && language() == systemLang());
    openWith("PageUp");
    showUnreviewed(true);
    hideAdult(true);
    lookForUpdates(false);
    speak(Speaks::Portuguese);
    CHECK(language() == Lang::Portuguese);
    load();
    CHECK(openKey() == VK_PRIOR && openKeyName() == "PageUp" && unreviewed() && hideAdult() && !lookForUpdates() && updatesAlone() && speaks() == Speaks::Portuguese);
    CHECK(files::read(file).value_or("").starts_with("; mine"));
    openWith("Off");
    load();
    CHECK(openKey() == 0 && openKeyName() == "Off");
    std::filesystem::remove(file);
    load();
    CHECK(openKeyName() == "End" && lookForUpdates() && !updatesAlone() && !unreviewed() && files::read(file)->find("Unreviewed=Off") != std::string::npos);
}

TEST("the saved pictures are measured, and cleared") {
    const auto folder = paths::data() / L"cache" / L"pictures";
    CHECK(files::write(folder / L"a.img", std::string(3000, 'x')) && files::write(folder / L"b.img", std::string(500, 'x')) && files::write(folder / L"keep.txt", "1"));
    const auto wait = [] { for (int i = 0; i < 300 && pictures::kept() < 0; i++) Sleep(10); return pictures::kept(); };
    pictures::measure();
    CHECK(wait() == 3500);
    pictures::forget();
    CHECK(wait() == 0 && !files::read(folder / L"a.img") && files::read(folder / L"keep.txt"));
}

TEST("the Settings page is drawn with and without a list, and hides what it turns off") {
    ui::Canvas c;
    CHECK(c.start() && c.resize(1440, 1080));
    ui::Ui ui(c);
    Screens* s = makeScreens();
    s->pages = {Page{}, Page{PageKind::Grid, kUnreviewed}, Page{PageKind::Settings}};
    s->keysOpen = true;
    s->search.category = kUnreviewed;
    const auto frame = [&](ui::Input in) { c.begin(); ui.begin(in); const bool stay = draw(*s, ui); ui.end(); c.end(); return stay; };
    for (int i = 0; i < 3; i++) CHECK(frame({}));
    showUnreviewed(*s, ui, false);
    CHECK(s->pages.size() == 2 && s->page().kind == PageKind::Settings && s->search.category.empty());
    ui::Input back;
    back.back = true;
    CHECK(frame(back) && s->page().kind == PageKind::Discover);
    freeScreens(s);
}
