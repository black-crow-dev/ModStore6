#include <windows.h>
#include "screens/pages.h"
#include "store/pictures.h"
#include "test.h"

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
