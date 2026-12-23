// Host checks of src/part_data.h, src/tints.h and src/presets.h: parts.ini, the panel's states, 0.2.0 migration, the
// layers a texture gets, tint controls and presets.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "../src/presets.h"

int main() {
    const std::string ini =
        "; comment\r\n[skin]\r\nDefault=128,128,128\r\n"
        "[body skin]\r\nGroup=skin\r\nDefault=170,130,120\r\nTexture=x\\pl0520_22_hand_BM hand.z 2\r\n"
        "[socks]\r\nDefault=30,60,200\r\nTexture=x\\pl0520_22_hand_BM hand.z 1\r\nTexture=x\\pl0520_70_hand_d1_BM hand.z\r\n"
        "[holster]\r\nAlias=Holster\r\nDefault=128,128,128\r\n"
        "[gun]\r\nGroup=holster\r\nDefault=50,50,50\r\nTexture=x\\pl0520_30Holster_BM h.z 1\r\n"
        "[empty group]\r\nDefault=1,2,3\r\n"
        "[bad]\r\nTexture=x\\a_BM ..\\evil.z 1\r\nTexture=x\\b_BM m.z 0\r\n"
        "[pants]\r\nAlias=Pants\r\nTexture=x\\pl0520_23_pants_BM\r\n[pants]\r\nTexture=x\\other_BM\r\n";
    std::vector<PartDef> all = parts_parse(ini);
    std::vector<PartDef> defs = parts_shown(all);
    // groups without members and parts without textures are not shown; a repeated name keeps its first section
    assert(defs.size() == 6 && defs[0].name == "skin" && defs[3].name == "holster" && defs[5].name == "pants");
    assert(defs[5].textures.size() == 1 && defs[5].textures[0].path == "x\\pl0520_23_pants_BM");
    assert(defs[1].group == "skin" && defs[1].textures[0].mask == "hand.z" && defs[1].textures[0].label == 2);
    assert(defs[2].textures[1].label == 1); // a mask without a label: 1
    assert(std::fabs(defs[2].color[2] - 200 / 255.0f) < 1e-6f && defs[3].alias == "Holster");
    for (const PartDef &d : all) // a mask outside the folder, or label 0, is dropped
        if (d.name == "bad")
            assert(d.textures.empty());

    // states: "on r,g,b [opacity%]"; whole percents only, 100 not written
    bool on;
    float rgb[3], opacity;
    assert(part_state_parse("on 255,0,10 40", on, rgb, &opacity) && on && rgb[0] == 1 && std::fabs(opacity - 0.4f) < 1e-6f);
    assert(part_state_parse("off 1,2,3", on, rgb, &opacity) && !on && opacity == 1);
    assert(!part_state_parse("on 1,2", on, rgb) && !part_state_parse("maybe 1,2,3", on, rgb) && !part_state_parse("on 1,2,3 101", on, rgb));
    assert(part_state_format(true, rgb, 0.4f) == "on 1,2,3 40" && part_state_format(false, rgb) == "off 1,2,3");
    bool hidden = false;
    assert(part_state_parse("off 1,2,3 40 hide", on, rgb, &opacity, &hidden) && hidden && !on && std::fabs(opacity - 0.4f) < 1e-6f);
    assert(part_state_parse("on 1,2,3", on, rgb, &opacity, &hidden) && !hidden && !part_state_parse("on hide", on, rgb));
    assert(part_state_format(false, rgb, 1, true) == "off 1,2,3 hide");
    {
        std::vector<PartDef> d = parts_parse("[top]\nHide=1\nTexture=a\\b\\pl_top_BM\n[skirt]\nTexture=a\\pl_skirt_BM\n");
        assert(d.size() == 2 && d[0].hideable && !d[1].hideable);
        std::vector<PartState> st = part_states_from(d, {{"top", "off 1,2,3 hide"}, {"skirt", "off 1,2,3 hide"}});
        assert(st[0].hidden && !st[1].hidden); // only a part with Hide=1
    }
    assert(parts_section("Sherry", "Asia") == "Parts Sherry/Asia");

    // the layers a texture gets: parts that are on, in data order, skin only for the game's own costume
    std::vector<PartState> states(defs.size());
    states[1].on = true, states[2].on = true, states[2].opacity = 0.5f, states[4].on = true;
    std::vector<PartUse> uses = texture_uses(defs, states, "X\\PL0520_22_HAND_BM", true);
    assert(uses.size() == 2 && uses[0].label == 2 && uses[1].label == 1 && uses[1].opacity == 0.5f);
    uses = texture_uses(defs, states, "x\\pl0520_22_hand_BM", false);
    assert(uses.size() == 1 && uses[0].label == 1); // the skin part is left out under a mod
    states[2].opacity = 0;
    assert(texture_uses(defs, states, "x\\pl0520_22_hand_BM", false).empty()); // 0%: as loaded
    assert(texture_uses(defs, states, "x\\pl0520_30Holster_BM", true).size() == 1);
    assert(texture_uses(defs, states, "x\\pl0520_22_hand", true).empty());

    // states from INI rows: a part's own row, else its group's; a reset under a group with a row leaves "off"
    std::vector<std::pair<std::string, std::string>> rows = {{"holster", "on 255,0,0"}, {"socks", "on 0,0,255 50"}, {"pants", "garbage"}};
    std::vector<PartState> from = part_states_from(defs, rows);
    assert(from[4].on && from[4].rgb[0] == 1);                                  // gun: its group's row
    assert(from[2].on && from[2].opacity == 0.5f && from[2].rgb[2] == 1);       // socks: its own
    assert(!from[1].on && std::fabs(from[1].rgb[0] - 170 / 255.0f) < 1e-6f);   // body skin: no rows, its default
    assert(!from[5].on);                                                       // a row that does not read: off
    rows.emplace_back("gun", part_reset_row(defs[4], rows));
    assert(rows.back().second == "off 50,50,50" && !part_states_from(defs, rows)[4].on);
    assert(part_reset_row(defs[2], rows).empty()); // no group: the row just goes
    // 0.2.0 [Parts] lines: Character.Costume.Part=r,g,b becomes "on r,g,b" on the part of that name or alias
    std::string ch, co, part, state;
    assert(part_line_migrate("Sherry.Asia.Holster", "200,0,0", ch, co, part, state) && ch == "Sherry" && co == "Asia" && part == "Holster" &&
           state == "on 200,0,0");
    assert(!part_line_migrate("Sherry.Asia", "1,2,3", ch, co, part, state) && !part_line_migrate("A.B.C", "1,2", ch, co, part, state));
    assert(part_name_matches(defs[3], "holster") && part_name_matches(defs[5], "PANTS") && !part_name_matches(defs[4], "Holster"));
    PartDef body;
    body.name = "body group", body.alias = "Body"; // a split map's group keeps the 0.2.0 name as its alias
    assert(part_name_matches(body, "body") && !part_name_matches(body, "pants"));
    PartDef dress;
    dress.name = "dress under";
    assert(part_name_matches(dress, "Dress_under"));

    // tints (RE5's controls): color + brightness + opacity <-> the multiplier
    float color[3], brightness, mult[3];
    assert(tint_controls_parse("1 0.5 0 2", color, brightness, mult, &opacity) && mult[0] == 2 && mult[1] == 1 && mult[2] == 0 && opacity == 1);
    assert(tint_controls_parse("1 0.5 0 2 0.5", color, brightness, mult, &opacity) && std::fabs(mult[0] - 1.5f) < 1e-6f && opacity == 0.5f);
    assert(!tint_controls_parse("1 0.5", color, brightness, mult) && !tint_controls_parse("2 0 0 1", color, brightness, mult));
    assert(tint_controls_parse("0.5 0.5 0.5", color, brightness, mult) && brightness == 1 && mult[0] == 0.5f); // old triple
    bool paint = true;
    assert(tint_controls_parse("1 0.5 0 2", color, brightness, mult, &opacity, &paint) && !paint);
    assert(tint_controls_parse("1 1 1 1 0.5 paint", color, brightness, mult, &opacity, &paint) && paint && opacity == 0.5f && color[0] == 1);
    assert(!tint_controls_parse("1 1 1 paint", color, brightness, mult) && !tint_controls_parse("1 1 1 1 paints", color, brightness, mult));
    float white[3] = {1, 1, 1};
    assert(tint_controls_format(white, 1, 1, true) == "1.000000 1.000000 1.000000 1.000000 paint");
    assert(tint_texture("data\\chara\\pl\\pl0500\\model\\pl0520_23_pants_BM") && !tint_texture("data\\x\\pants_NM") &&
           !tint_texture("effect\\mod\\x_BM"));
    assert(tint_section("Ada", "A") == "Tint Ada/A");

    // presets: RE5's format; an RE5 preset's stockings and glasses are read and dropped
    PresetSnapshot snap;
    assert(preset_decode({"Format=2", "Stockings=", "Glasses=hide", "Part.gun=on 200,0,0", "Tint.x\\pants_BM=1 1 1 2"}, snap));
    assert(snap.parts.size() == 1 && snap.tints.size() == 1 && preset_encode(snap).size() == 3);
    // RE6's own stockings ride along (Stocking=, the [Stockings] row); a bad row makes the preset unreadable
    assert(preset_decode({"Format=2", "Stocking=on 20,18,18 15 thigh m=sheer p=fishnet"}, snap) && snap.stocking == "on 20,18,18 15 thigh m=sheer p=fishnet");
    assert(preset_encode(snap).back() == "Stocking=on 20,18,18 15 thigh m=sheer p=fishnet");
    assert(!preset_decode({"Format=2", "Stocking=sometimes"}, snap));
    { // every choice: mod, outfit, figure, wear; one the preset lacks is left as it is
        PresetSnapshot all, now;
        assert(preset_decode({"Format=2", "Mod=Hound Wolf Sheva", "Outfit=Helena.Omake01@Hound Wolf Sheva", "Figure=140,90,120", "Briefs=4,2", "Wear=0"}, all) && all.briefs == "4,2");
        assert(all.mod == "Hound Wolf Sheva" && all.outfit == "Helena.Omake01@Hound Wolf Sheva" && all.figure == "140,90,120" && all.wear == "0");
        PresetSnapshot back;
        assert(preset_decode(preset_encode(all), back) && preset_encode(back) == preset_encode(all));
        assert(!preset_decode({"Format=2", "Mod="}, back));
        now = all;
        assert(!preset_differs(all, now));
        now.wear = std::string("game");
        assert(preset_differs(all, now));
        PresetSnapshot old; // a sample: only parts and tints
        assert(!preset_differs(old, now));
        now.parts.push_back("gun=on 200,0,0");
        assert(preset_differs(old, now));
    }
    assert(!preset_decode({"Part.gun=on 200,0,0"}, snap));            // no format
    assert(!preset_decode({"Format=2", "Part.gun=sometimes"}, snap)); // a bad state
    assert(preset_name_valid("Red") && !preset_name_valid("(none)") && !preset_name_valid("a=b") && !preset_name_valid(""));
    SharedPreset share{"Sherry/Asia", "Red", snap}, back;
    std::string text = preset_share_encode(share);
    assert(preset_share_decode(text, back) && back.costume == "Sherry/Asia" && back.name == "Red" && preset_encode(back.look) == preset_encode(snap));
    assert(!preset_share_decode("RE5 Wardrobe preset 1\nCostume=a\nName=b\nFormat=2\n", back));                  // another game
    assert(!preset_share_decode(std::string(kPresetShareHeader) + "\nCostume=a\nName=b\nFormat=2\nPart.[x=on 1,2,3\n", back)); // a section start
    std::vector<std::string> list = {"a", "b", "c"};
    for (unsigned draw = 0; draw < 12; draw++)
        assert(preset_random(list, "b", draw) != "b" && !preset_random(list, "b", draw).empty());
    assert(preset_random({}, "", 3).empty() && preset_random({"only"}, "only", 5) == "only");
    // shuffle: a draw at each load after the first look (which only takes the count)
    assert(!preset_shuffle_due(false, 0, 3, false) && !preset_shuffle_due(true, 3, 3, false) && preset_shuffle_due(true, 3, 4, false));
    assert(!preset_shuffle_due(true, 3, 4, true)); // a mod chosen in the figure viewer: no draw
    assert(!preset_name_valid(kPresetShuffle)); // never a saved preset's name
    // an outfit: Helena's head parts and Sherry's body parts, "body skin" merged (Helena's grafted neck and Sherry's
    // body), Helena's boots and Sherry's face dropped (not worn), Sherry's mask under her folder
    std::vector<PartDef> helena = parts_parse("[hair]\nTexture=h\\hair_BM\n[boots]\nTexture=h\\boots_BM\n[skin]\n[body skin]\nGroup=skin\nTexture=h\\neck_skin_BM\n");
    std::vector<PartDef> sherry = parts_parse("[face]\nTexture=s\\face_BM\n[shoes]\nTexture=s\\shoes_BM shoes.z 1\n[body skin]\nTexture=s\\skin_BM\n");
    std::vector<PartDef> both = outfit_parts(helena, sherry, "..\\S\\", {"h\\hair_bm", "h\\neck_skin_bm", "s\\shoes_bm", "s\\skin_bm"});
    std::vector<std::string> names;
    for (const PartDef &p : both)
        names.push_back(p.name);
    assert((names == std::vector<std::string>{"hair", "skin", "body skin", "shoes"}));
    assert(both[2].textures.size() == 2 && both[3].textures[0].mask == "..\\S\\shoes.z");
    // a donor's hideable part stays hideable when the receiver has a part of the same name
    std::vector<PartDef> top = outfit_parts(parts_parse("[shirts]\nTexture=h\\top_BM\n"), parts_parse("[shirts]\nHide=1\nTexture=s\\top_BM\n"), "", {"s\\top_bm"});
    assert(top.size() == 1 && top[0].hideable);
    // and one of a name the receiver has, but does not wear now, starts with its own color
    top = outfit_parts(parts_parse("[shirts]\nDefault=255,0,0\nTexture=h\\top_BM\n"), parts_parse("[shirts]\nDefault=0,0,255\nTexture=s\\top_BM\n"), "", {"s\\top_bm"});
    assert(top.size() == 1 && top[0].color[2] == 1 && top[0].color[0] == 0);
    puts("test_part_data: ok");
}
