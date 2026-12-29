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
    { // a part that can be moved: its middle, where it sits on each wearer, and off that place the panel's own
        std::vector<PartDef> d = parts_parse("[cap]\nHide=1\nMove=0,160.5,-1\nFit=Helena 0.5,-0.2,3,104\nFit=Helena.Asia 1,0,0,100\nFit=Ada 1,2\nFit=Sherry\nTexture=a\\cap_BM\n"
                                             "[bad]\nMove=1,2\nTexture=a\\bad_BM\n[far]\nMove=0,1e20,-1\nFit=Ada 51,0,0,100\nFit=Ada 0,0,0,501\nFit=Ada 0,0,0,0\nFit=Ada 0,0,0,1%\nTexture=a\\far_BM\n[still]\nFit=Helena 1,1,1,90\nTexture=a\\still_BM\n");
        assert(d[0].movable && d[0].pivot[1] == 160.5f && d[0].pivot[2] == -1 && d[0].fits.size() == 2 && !d[1].movable && !d[3].movable);
        assert(!d[2].movable && d[2].fits.size() == 1 && d[2].fits[0].second.size == 1); // slips are not taken, a hat made to vanish is
        PartState s;
        PartPlace at = part_place(d[0], s, "Helena.Usa");
        assert(std::fabs(at.up - 0.5f) < 1e-6f && std::fabs(at.ahead + 0.2f) < 1e-6f && at.tilt == 3 && at.size == 104);
        assert(part_place(d[0], s, "Helena.Asia").up == 1 && part_place(d[0], s, "Ada.A").none() && part_place(d[0], s, "Sherry.Monitor").none());
        s.place.up = -0.5f, s.place.size = 110;
        at = part_place(d[0], s, "Helena.Usa");
        assert(at.up == 0 && std::fabs(at.size - 114.4f) < 1e-3f && part_place(d[3], s, "Helena.Usa").none()); // a part that cannot be moved stays
        PartPlace place;
        assert(part_state_parse("off 1,2,3 40 at=0.5,-1.2,-3,95 hide", on, rgb, &opacity, &hidden, &place) && hidden && std::fabs(opacity - 0.4f) < 1e-6f);
        assert(place.up == 0.5f && place.ahead == -1.2f && place.tilt == -3 && place.size == 95);
        assert(part_state_format(false, rgb, 0.4f, true, place) == "off 1,2,3 40 at=0.5,-1.2,-3,95 hide" && part_state_format(false, rgb, 1, false, PartPlace()) == "off 1,2,3");
        assert(part_state_parse("on 1,2,3 at=0,0,0,100", on, rgb, &opacity, &hidden, &place) && place.none() && !hidden && opacity == 1);
        for (const char *wrong : {"on 1,2,3 at=1,2,3", "on 1,2,3 at=1,2,3,100x", "on 1,2,3 at=nan,0,0,100", "on 1,2,3 40 at=0,0,0,100 40", "on 1,2,3 hide hide", "on 1,2,3 there"})
            assert(!part_state_parse(wrong, on, rgb));
        assert(part_state_parse("on 1,2,3 at=99,-99,99,1", on, rgb, &opacity, &hidden, &place) && place.up == kPlaceShift && place.ahead == -kPlaceShift && place.tilt == kPlaceTilt &&
               place.size == 100 - kPlaceSize); // an edited row: within what the panel offers
        std::vector<PartState> st = part_states_from(d, {{"cap", "off 1,2,3 at=1,0,0,100"}, {"still", "off 1,2,3 at=1,0,0,100"}});
        assert(st[0].place.up == 1 && st[2].place.none());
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
    { // the hair color a worn mod brings: until her hair has a row of its own, "off" (her own color) included
        std::vector<PartDef> her = parts_parse("[hair]\nDefault=123,105,88\nTexture=a\\pl_hair_BM\n[dress]\nTexture=a\\pl_dress_BM\n");
        std::vector<PartState> st = part_states_from(her, {}, "on 27,28,34 85");
        assert(st[0].on && std::fabs(st[0].rgb[2] - 34 / 255.0f) < 1e-6f && st[0].opacity == 0.85f && !st[1].on);
        assert(!part_states_from(her, {})[0].on && !part_states_from(her, {{"hair", "off 123,105,88"}}, "on 27,28,34")[0].on);
        assert(part_states_from(her, {{"hair", "on 255,0,0"}}, "on 27,28,34")[0].rgb[0] == 1);
        // and a cutscene's face takes that color, and nothing else, on the chapter's own costume's hair
        std::vector<PartDef> stage = parts_parse("[coat]\nTexture=a\\coat_BM\n[hair]\nTexture=a\\other_hair_BM\n");
        std::vector<PartState> cut = hair_states(her, part_states_from(her, {{"dress", "on 1,2,3"}}, "on 255,28,34"), stage);
        assert(cut.size() == 2 && !cut[0].on && cut[1].on && cut[1].rgb[0] == 1);
        assert(hair_states(her, part_states_from(her, {}), stage).empty() && hair_states(her, part_states_from(her, {}, "on 1,2,3"), {}).empty());
        assert(!part_states_from(her, {}, "on black")[0].on && !part_states_from({her[1]}, {}, "on 27,28,34")[0].on);
    }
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
    assert(preset_decode({"Format=2", "Part.cap=off 1,2,3 at=0.5,0,-3,95 hide"}, snap) && snap.parts == std::vector<std::string>{"cap=off 1,2,3 at=0.5,0,-3,95 hide"});
    snap = PresetSnapshot();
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
    { // Ada A's looks on Carla and back: own clothes and mods become an outfit there, Carla's outfit her own clothes
        auto look = [](const char *mod, const char *outfit) { PresetSnapshot s; s.mod = mod, s.outfit = outfit; return s; };
        auto body = [](const std::string &mod, uint8_t id) { return mod == "Both" || (mod == "A only" && id == 0x00) || (mod == "Carla only" && id == 0x02); };
        auto is = [&](const PresetSnapshot &s, const char *mod, const char *outfit) { return s.mod == mod && s.outfit == outfit; };
        const char *rows[][4] = {{"original", "own", "original", "Ada.A"}, {"A only", "own", "original", "Ada.A@A only"}, {"Both", "own", "Both", "own"},
                                 {"original", "Ada.Carla", "original", "own"}, {"original", "Ada.Carla@Carla only", "Carla only", "own"},
                                 {"original", "Sherry.Monitor@Gown", "original", "Sherry.Monitor@Gown"}, {"(shuffle)", "own", "(shuffle)", "own"}};
        for (auto &r : rows) {
            PresetSnapshot there = preset_worn_on(look(r[0], r[1]), 6, 0x00, 0x02, body);
            assert(is(there, r[2], r[3]) && is(preset_worn_on(there, 6, 0x02, 0x00, body), r[0], r[1]));
        }
        PresetSnapshot old; // without clothes: over what is worn
        assert(!preset_worn_on(old, 6, 0x00, 0x02, body).outfit && is(preset_worn_on(look("original", "own"), 6, 0x02, 0x02, body), "original", "own"));
    }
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
    top = outfit_parts(parts_parse("[cap]\nTexture=s\\cap_BM\n"), parts_parse("[cap]\nMove=0,160,0\nFit=Helena 1,0,0,100\nTexture=s\\cap_BM\n"), "", {"s\\cap_bm"}); // nor does it stop being movable
    assert(top.size() == 1 && top[0].movable && top[0].pivot[1] == 160 && top[0].fits.size() == 1);
    // and one of a name the receiver has, but does not wear now, starts with its own color
    top = outfit_parts(parts_parse("[shirts]\nDefault=255,0,0\nTexture=h\\top_BM\n"), parts_parse("[shirts]\nDefault=0,0,255\nTexture=s\\top_BM\n"), "", {"s\\top_bm"});
    assert(top.size() == 1 && top[0].color[2] == 1 && top[0].color[0] == 0);
    // a group of the receiver's of which nothing is worn is not there: a donor's part of its name starts with its own color
    top = outfit_parts(parts_parse("[shirt]\nDefault=128,128,128\n[blouse]\nGroup=shirt\nTexture=h\\top_BM\n"), parts_parse("[shirt]\nDefault=0,0,255\nTexture=s\\top_BM\n"), "", {"s\\top_bm"});
    assert(top.size() == 1 && top[0].color[2] == 1 && top[0].color[0] == 0);
    // a donor's part in a group stays in it when the receiver has one of its name (Leon EX1's own hat)
    top = outfit_parts(parts_parse("[hat]\nTexture=h\\hat_BM\n"), parts_parse("[hat set]\nHide=1\n[hat]\nGroup=hat set\nHide=1\nTexture=s\\cap_BM\n"), "", {"h\\hat_bm", "s\\cap_bm"});
    assert(top.size() == 2 && top[0].name == "hat" && top[0].group == "hat set" && top[0].hideable && top[1].name == "hat set");
    // what a costume itself has on the head (Hide=head): hidden in the head's archive alone, by itself under an outfit that has something there,
    // until a row says otherwise; it keeps its own row beside an outfit's part of its name, and a body part of its map is not worn
    std::vector<PartDef> ex = parts_parse("[flower]\nDefault=1,2,3\nHide=head\nTexture=a\\flower_BM\n[belts]\nHide=1\nTexture=a\\Flower_BM\n");
    std::vector<PartDef> gown = parts_parse("[flower]\nTexture=s\\dress_BM m.z 1\n"), hat = parts_parse("[hat]\nHide=1\nMove=0,160,0\nTexture=s\\cap_BM\n[flower]\nTexture=s\\dress_BM m.z 1\n");
    const std::set<std::string> dressed = {"a\\flower_bm", "s\\dress_bm", "s\\cap_bm"};
    assert(ex[0].onHead && ex[0].hideable && !ex[0].away && !ex[1].onHead && !part_states_from(ex, {})[0].hidden);
    top = outfit_parts(ex, gown, "", dressed); // nothing on the outfit's head: it stays, and can be hidden
    assert(top.size() == 2 && top[0].name == "costume flower" && top[0].hideable && !top[0].away && top[1].name == "flower" && !top[1].hideable);
    top = outfit_parts(ex, hat, "", dressed);
    assert(top.size() == 3 && top[0].away && part_states_from(top, {})[0].hidden && !part_states_from(top, {{"costume flower", "off 1,2,3"}})[0].hidden);
    assert(part_states_from(top, {{"costume flower", "nonsense"}})[0].hidden && part_default(top[0]).hidden && !part_default(top[1]).hidden);
    // Hide=face: under the outfit's hat too, until a row hides it
    ex = parts_parse("[glasses]\nHide=face\nTexture=a\\flower_BM\n");
    top = outfit_parts(ex, hat, "", dressed);
    assert(ex[0].onHead && ex[0].hideable && !ex[0].covers && top[0].hideable && !top[0].away && !part_states_from(top, {})[0].hidden);
    assert(part_states_from(top, {{"glasses", "off 1,2,3 hide"}})[0].hidden);
    // Hide=cover: hair and face are not whole under it, so only what an outfit has there takes its place
    ex = parts_parse("[cap]\nHide=cover\nTexture=a\\flower_BM\n");
    assert(ex[0].onHead && !ex[0].hideable && !outfit_parts(ex, gown, "", dressed)[0].hideable);
    top = outfit_parts(ex, hat, "", dressed);
    assert(top[0].name == "cap" && top[0].hideable && part_states_from(top, {})[0].hidden);
    // a group with Hide= and Move= of its own: its row says it for the member that has them, the others stay as they are
    std::vector<PartDef> set = parts_shown(parts_parse("[hat set]\nHide=1\nMove=0,160,0\n[hat]\nGroup=hat set\nHide=1\nMove=0,160,0\nTexture=s\\cap_BM c.z 1\n[hat trim]\nGroup=hat set\nTexture=s\\cap_BM c.z 2\n"));
    assert(set.size() == 3 && set[0].hideable && set[0].movable);
    std::vector<PartState> given = part_states_from(set, {{"hat set", "off 1,2,3 at=1,0,0,90 hide"}});
    assert(given[0].hidden && given[1].hidden && given[1].place.size == 90 && !given[2].hidden && given[2].place.none());
    // Hidden=1: hidden until its row says otherwise, for a part that can be hidden; a reset hides it again
    std::vector<PartDef> off = parts_parse("[roses]\nHidden=1\nHide=1\nDefault=1,2,3\nTexture=s\\rose_BM\n[cloth]\nHidden=1\nTexture=s\\cloth_BM\n[boots]\nHide=1\nHidden=0\nTexture=s\\boot_BM\n");
    assert(off[0].away && !off[1].away && !off[2].away); // whichever line comes first
    assert(part_states_from(off, {})[0].hidden && !part_states_from(off, {})[1].hidden && !part_default(off[1]).hidden);
    assert(!part_states_from(off, {{"roses", "off 1,2,3"}})[0].hidden && !part_states_from(off, {{"roses", "on 9,9,9"}})[0].hidden);
    top = outfit_parts(parts_parse("[shirts]\nTexture=h\\top_BM\n[roses]\nTexture=h\\own_BM\n"), off, "", {"s\\rose_bm", "s\\cloth_bm", "s\\boot_bm", "h\\own_bm"}); // worn by another, whose own clothes have a part of its name
    assert(top[0].name == "roses" && top[0].textures.size() == 2 && part_states_from(top, {})[0].hidden);
    // a group's: for its members that can be hidden
    set = parts_shown(parts_parse("[hat set]\nHide=1\nHidden=1\n[hat]\nGroup=hat set\nHide=1\nTexture=s\\cap_BM c.z 1\n[hat trim]\nGroup=hat set\nTexture=s\\cap_BM c.z 2\n"));
    given = part_states_from(set, {});
    assert(given[0].hidden && given[1].hidden && !given[2].hidden && part_reset_row(set[1], {{"hat set", "on 1,2,3"}}) == part_state_format(false, set[1].color, 1, true));
    off = parts_parse("[hair]\nHide=1\nHidden=1\nTexture=s\\hair_BM\n"); // the hair color a mod brings is no choice of the player's
    assert(part_states_from(off, {}, "on 9,9,9")[0].hidden && part_states_from(off, {}, "on 9,9,9")[0].on && !part_states_from(off, {{"hair", "on 9,9,9"}}, "on 1,1,1")[0].hidden);
    for (const char *order : {"[set]\nHidden=1\n[hat]\nGroup=set\nHide=1\nTexture=s\\cap_BM\n", "[hat]\nGroup=set\nHide=1\nTexture=s\\cap_BM\n[set]\nHidden=1\n"}) // one that hides nothing itself says nothing, before or after them
        for (const PartDef &d : parts_parse(order))
            assert(!d.away);
    // the rows a mod brings (modinfo.ini Part.<name>=): the state with no row, a group's for its members; the player's rows win, and a reset gives them back
    set = parts_shown(parts_parse("[hat set]\nHide=1\nMove=0,160,0\n[hat]\nGroup=hat set\nHide=1\nMove=0,160,0\nTexture=s\\cap_BM c.z 1\n[hat trim]\nGroup=hat set\nTexture=s\\cap_BM c.z 2\n[dress]\nDefault=1,2,3\nTexture=s\\d_BM\n"));
    const std::vector<PartDef> plain = set;
    start_parts(set, {{"hat set", "off 1,2,3 at=1,0,0,90 hide"}, {"Hat Trim", "on 9,9,9 50 hide"}, {"dress", "on 200,0,0"}, {"none", "on 1,1,1"}});
    given = part_states_from(set, {});
    assert(given[0].hidden && given[1].hidden && given[1].place.size == 90 && given[2].on && given[2].opacity == 0.5f && !given[2].hidden && given[2].place.none() && given[3].on);
    for (size_t i = 0; i < set.size(); i++)
        assert(!part_changed(set[i], given[i]) && !part_changed(plain[i], part_states_from(plain, {})[i]));
    given = part_states_from(set, {{"dress", "off 200,0,0"}, {"hat set", "off 1,2,3"}});
    assert(!given[3].on && part_changed(set[3], given[3]) && !given[1].hidden && !given[2].on); // his group's row, before the mod's for a member
    assert(part_reset_row(set[1], {{"hat set", "off 1,2,3"}}) == "off 1,2,3 at=1,0,0,90 hide" && part_reset_row(set[3], {}).empty());
    PartState recolored = part_default(plain[3]);
    recolored.rgb[0] = 1;
    assert(!part_changed(plain[3], recolored)); // a color that is off
    recolored.on = true;
    assert(part_changed(plain[3], recolored));
    const auto tints = tint_rows({{"data\\A_BM", "1 1 1 1"}}, {{"data\\a_bm", "0 0 0 1"}, {"data\\b_BM", "1 0 0 1 paint"}});
    assert(tints.size() == 2 && tints[0].second == "1 1 1 1" && tints[1].first == "data\\b_BM");
    // the kinds the panel shows together: the first word known decides, a name unknown is clothing
    assert(part_kind("dress") == kClothes && part_kind("jacket body") == kClothes && part_kind("bodysuit") == kClothes && part_kind("kurage") == kClothes && part_kind("cape") == kClothes);
    assert(part_kind("hat trim") == kHeadwear && part_kind("cap") == kHeadwear && part_kind("headband set") == kHeadwear && part_kind("hair pin set") == kHeadwear && part_kind("earrings") == kHeadwear);
    assert(part_kind("hair") == kBody && part_kind("head") == kBody && part_kind("sunglasses") == kHeadwear && part_kind("glass") == kMetal && part_kind("glove studs") == kShoes);
    assert(part_kind("cords") == kTrims && part_kind("arm bands") == kTrims && part_kind("gems") == kMetal && part_kind("glassblend") == kMetal && part_kind("accessories") == kMetal);
    assert(part_kind("belt and pouch") == kGear && part_kind("armor") == kGear && part_kind("holster and straps") == kGear && part_kind("heels") == kShoes && part_kind("gloves") == kShoes);
    assert(part_kind("briefs") == kUnderwear && part_kind("tights") == kUnderwear && part_kind("body skin") == kBody && part_kind("eyelash") == kBody && part_kind("arms") == kBody && part_kind("skin") == kBody);
    puts("test_part_data: ok");
}
