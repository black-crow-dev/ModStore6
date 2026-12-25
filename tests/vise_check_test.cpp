#include <windows.h>
#include <filesystem>
#include "core/files.h"
#include "core/paths.h"
#include "core/strings.h"
#include "store/vise_check.h"
#include "test.h"

using namespace ms;
using namespace ms::store;
namespace fs = std::filesystem;

TEST("what a VISE script uses that ViceHook doesn't have") {
    using namespace vise;
    CHECK(inScript("vise.log('hi') vise.ui.text('x') vise.gameui.phone.app_add('a','b','c') vise.gameui.notice('x')") == 0);
    CHECK(inScript("vise.menu.sync(x)") == Menus);
    CHECK(inScript("local ui = vise.gameui\nlocal p = ui.phone\np.call_show(1)\nui.page({})") == (Phone | Menus));
    CHECK(inScript("local p: any = vise.gameui and vise.gameui.phone\nif p then p.feed_post(1) end") == Phone);
    CHECK(inScript("local add = vise.spawn.add_rule") == Spawn);
    CHECK(inScript("vise.native.call(\"VISE::_ADD_CASH\", 'i32->b', 5) call('VISE::_CREATE_PED')") == (Money | Spawn));
    CHECK(inScript("vise.native.call('VISE::_SET_TEXT_LABEL') vise.native.call('VISE::_GET_TIMECYCLE_VAR')") == 0);
    CHECK(inScript("vise.native.call('VISE::_SOMETHING_NEW')") == Other);
    // Not used: in a comment, in a text, under another name, or only asked about.
    CHECK(inScript("-- vise.menu.sync(x)\n--[[ vise.menu.sync\n VISE::_ADD_CASH ]] --[==[ ]] vise.menu.sync ]==] local a = 1") == 0);
    CHECK(inScript("print('vise.menu.sync') other.menu.sync() my.vise.menu.sync()") == 0);
    CHECK(inScript("if vise.gameui.phone.is_open() then vise.spawn.clear() vise.gameui.picture_release(1) end") == 0);
    // Cut short or odd: it ends, that's all.
    for (const char* odd : {"", "local", "local x =", "'", "\"abc\\", "--[[", "[==[ x", "vise.", "vise", "local x = vise\nx", "VISE::_"}) inScript(odd);
    CHECK(inScript("local v = vise\nv.menu.sync()") == Menus);
}

TEST("what a VISE plugin uses that ViceHook doesn't have") {
    using namespace std::string_view_literals;
    CHECK(vise::inPlugin("MZ\0\0vise_plugin_init\0"sv) == 0);
    CHECK(vise::inPlugin("MZ\0vise_core_get_gameui_api\0VISE::_ADD_CASH\0"sv) == (vise::Core | vise::Money));
}

TEST("what was found in a package is remembered") {
    const fs::path root = fs::temp_directory_path() / ("modstore-vise-" + std::to_string(GetCurrentProcessId())) / "mods";
    fs::create_directories(root / "x");
    paths::initTo(root);
    CHECK(vise::inFile("scripts/A.LUAU", "vise.menu.sync(x)") == vise::Menus && vise::inFile("a.txt", "vise.menu.sync(x)") == 0);
    CHECK(!vise::known("aa"));
    vise::remember("aa", false, vise::Menus | vise::Phone);
    vise::remember("bb", false, 0);
    paths::initTo(root / "x");
    CHECK(!vise::known("aa"));
    paths::initTo(root);
    CHECK(vise::known("aa") == (vise::Menus | vise::Phone) && vise::known("bb") == 0u && vise::names(*vise::known("aa")).size() == 2);
    files::write(root / "ModStore" / "cache" / "vise-check.json", "{\"rules\":\"x\",\"mods\":[1]}");
    paths::initTo(root / "x");
    vise::known("aa");
    paths::initTo(root);
    CHECK(!vise::known("aa"));
    test::removeAll(root.parent_path());
}
