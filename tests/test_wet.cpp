// Host tests of wet.h: a material mixed toward its wet numbers, what one is made of, and the joints the game leaves dry.
#include "../src/wet.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

typedef std::vector<float> Numbers;
static Numbers material(float color, float shine, float power) {
    Numbers n(80, 0.5f);
    wet::put(n.data(), false, {{color, color, color}, {shine, shine, shine}, power});
    wet::put(n.data(), true, {{color * 0.4f, color * 0.4f, color * 0.4f}, {8, 8, 8}, 800});
    return n;
}
static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f * (1 + std::fabs(b)); }

static void test_layout() {
    Numbers n(80);
    for (size_t i = 0; i < n.size(); i++)
        n[i] = (float)i;
    const wet::Look dry = wet::look(n.data(), false), wet = wet::look(n.data(), true);
    assert(dry.color[2] == 2 && dry.shine[0] == 36 && dry.power == 39 && wet.color[0] == 56 && wet.shine[2] == 62 && wet.power == 64);
}
static void test_mixed() {
    const Numbers n = material(1, 0.4f, 20);
    const wet::Look dry = wet::look(n.data(), false), soaked = wet::look(n.data(), true), half = wet::mixed(dry, soaked, 0.5f);
    assert(near(half.color[1], 0.7f) && near(half.shine[1], 4.2f) && near(half.power, 410) && wet::mixed(dry, soaked, 0) == dry);
    // the slider: from anywhere to anywhere, and back to the very numbers of the file
    for (int from = 0; from <= 100; from++)
        for (int to : {0, 1, 40, 99, 100})
            assert(wet::turned(wet::turned(dry, dry, soaked, from), dry, soaked, to) == wet::mixed(dry, soaked, to / 100.0f));
    assert(wet::turned(wet::turned(dry, dry, soaked, 73), dry, soaked, 0) == dry && wet::turned(dry, dry, dry, 50) == dry);
    // what the game sets stays, of its kind
    wet::Look burnt = wet::turned(dry, dry, soaked, 40);
    burnt.color[0] = burnt.color[1] = burnt.color[2] = 0.5f;
    const wet::Look still = wet::turned(burnt, dry, soaked, 0), scene{{0.8f, 0.8f, 0.8f}, {0.04f, 0.04f, 0.04f}, 500};
    assert(still.color[1] == 0.5f && still.shine[1] == dry.shine[1] && still.power == dry.power && wet::turned(scene, dry, soaked, 60) == scene);
}
static void test_materials() {
    assert(wet::stem("model\\pl0510_21_body_BM") == "body_bm" && wet::stem("x\\wdthrn_20_shirts_BM") == "shirts_bm" && wet::stem("wd5_pl0100_05arm_BM") == "arm_bm");
    assert(wet::stem("necklace") == "necklace" && wet::stem("") == "" && wet::stem("pl0600_01eye6L_BM") == "eye6l_bm");
    const wet::Look shiny{{1, 1, 1}, {0.4f, 0.4f, 0.4f}, 20}, dull{{1, 1, 1}, {0.1f, 0.1f, 0.1f}, 20};
    auto left = [](const wet::Look &dry, const char *color, const char *detail, bool blood) { return wet::soaked(dry, {}, {color, detail, blood, true}).color[0]; };
    assert(left(shiny, "pl0510_21_body_BM", "", true) == 1 && left(dull, "pl0600_00face_BM", "pl_skin_DM", true) == 1); // skin
    assert(left(shiny, "wdscar_20_shirts_BM", "wdscar_satin_DM", true) == wet::kSoaked && left(shiny, "pl0510_21_body_BM", "pl_cloth_DM", true) == wet::kSoaked); // a weave
    assert(left(dull, "x\\wdthrn_20_shirts_BM", "", true) == 1 && left(shiny, "wdofjw_24_gloves_BM", "", true) == 1); // our leather and metal
    assert(left(shiny, "wd5_pl0200_12arm_BM", "", true) == wet::kSoaked && left(shiny, "wd5_pl0200_holster_BM", "", true) == 1); // from RE5
    assert(left(shiny, "wd5_pl0f00_suit_BM", "", true) == wet::kSoaked && left(shiny, "wd5_em8500_04_BM", "", true) == wet::kSoaked && left(shiny, "wd5_em8500_06_BM", "", true) == 1);
    assert(left(shiny, "wd5_pl0100_05Arm_BM", "", true) == 1 && left(dull, "wd5_pl0600_04Arm_BM", "", false) == 1 && left(shiny, "wd5_pl0800_05arm_BM", "", true) == left(shiny, "wd5_pl0800_07Leg_BM", "", true));
    const wet::Look flat{{1, 1, 1}, {0, 0, 0}, 16}, top = wet::soaked(flat, {}, {"wd5_pl0100_06Body_BM", "", false, false}); // darker, with no shine to draw
    assert(top.color[0] == wet::kSoaked && top.shine[0] == 0 && wet::soaked(flat, {}, {"wd5_pl0100_33uphair_BM", "", false, false}) == flat);
    assert(left(shiny, "pl0200_07hand_BM", "", false) == wet::kSoaked);                                                 // gloves
    assert(left(shiny, "pl0570_00pants", "", true) == wet::kSoaked && left(dull, "shirts", "", true) == wet::kSoaked && left(shiny, "pl0590_00holster", "", true) == 1);
    assert(wet::soaked(shiny, {}, {"pl0600_01eye_BM", "", false, true}) == shiny && wet::soaked(dull, {}, {"pl0500_03hair_BM", "", false, false}) == dull);
    const wet::Look light{{2.5f, 1.5f, 0}, {0.1f, 0.1f, 0.1f}, 20}, dress = wet::soaked(light, {}, {"pl0620_dress_BM", "", true, true}); // of the dry color
    assert(near(dress.color[0], 1) && near(dress.color[1], 0.6f) && dress.color[2] == 0 && dress.shine[0] == 8);
    const wet::Look game{{0, 0, 0}, {10, 10, 10}, 1000}, shirt = wet::soaked(dull, game, {"pl0000_00shats_BM", "", true, true}); // its own wet shine
    assert(shirt.color[0] == wet::kSoaked && shirt.shine[0] == 10 && shirt.power == 1000);
    const wet::Look face = wet::soaked(shiny, {}, {"pl0500_00face_BM", "", false, false}); // a cutscene's: the slider wets it as the body
    assert(face.color[0] == 1 && face.shine[0] == wet::kFaceShines && face.power == 800 && wet::soaked(shiny, {}, {"pl0300_00eyeCov_BM", "", false, false}) == shiny);
    const wet::Look glove = wet::soaked(dull, game, {"pl0600_08hand_BM", "x_DM", true, false}); // a wet shine is not drawn
    assert(glove.color[2] == wet::kSoaked && glove.shine[1] == dull.shine[1] && glove.power == dull.power);
    const wet::Look dark{{0, 0.2f, 0}, {0, 0, 0}, 0}, glint{{1, 1, 1}, {0, 0, 0}, 1000};
    assert(wet::unsaid(shiny, {{0, 0, 0}, {8, 8, 8}, 800}) && !wet::unsaid(dark, dark) && !wet::unsaid(shiny, shiny));
    assert(wet::unsaid(shiny, glint) && wet::soaked(shiny, glint, {"pl0000_00eye_BM", "", false, true}) == shiny); // Leon's eyes keep their glint
}
static void test_damp() {
    // the game's own: Helena's skin, shirt and vest, Leon's jacket, dry (pl0100_0, pl0000_0) and in 2-2 (pl0100_1, pl0000_1)
    const struct { float shine, power, wet, wetShine, color, damp; } game[] = {{0.2f, 40, 1, 8, 1, 1}, {0.15f, 10, 0.4f, 5, 0.6f, 0.4f}, {0.08f, 12, 0.2f, 8, 0.8f, 0.3f}, {0.3f, 40, 0.2f, 12, 0.8f, 1}};
    for (const auto &m : game) {
        const wet::Look l = wet::damp({{1, 1, 1}, {m.shine, m.shine, m.shine}, m.power}, {{m.wet, m.wet, m.wet}, {m.wetShine, m.wetShine, m.wetShine}, 800});
        assert(std::fabs(l.color[1] - m.color) < 0.11f && std::fabs(l.shine[1] - m.damp) < 0.11f && l.power == 200);
    }
    const Numbers n = material(1, 0.4f, 20);
    const wet::Look dry = wet::look(n.data(), false), soaked = wet::look(n.data(), true), base = wet::damp(dry, soaked), soft = wet::damp(dry, soaked, wet::kSoftShine, wet::kSoftPower);
    assert(wet::damp(dry, dry) == dry); // eyes, hair
    const wet::Look metal{{1, 1, 1}, {2, 2, 2}, 800}, white{{1, 1, 1}, {0.1f, 0.1f, 0.1f}, 20}, dull{{0.9f, 0.9f, 0.9f}, {0.1f, 0.1f, 0.1f}, 20};
    assert(wet::damp(metal, {{1, 1, 1}, {8, 8, 8}, 800}) == metal);
    assert(wet::damp(white, dull).color[0] == 0.9f && wet::damp(white, dull).shine[0] == 0.1f && wet::damp(white, dull).power == 20); // not wetter than wet
    // the slider goes on from there, wherever it was
    for (int from = 0; from <= 100; from++)
        for (int to : {0, 1, 40, 99, 100})
            for (wet::From was : {wet::kFromDry, wet::kFromDamp, wet::kFromSoft})
                for (wet::From in : {wet::kFromDry, wet::kFromDamp, wet::kFromSoft}) // into such a stage and out of it: an extra costume's materials stay in memory
                    assert(wet::turned(wet::turned(dry, dry, soaked, from, was), dry, soaked, to, in) == wet::mixed(in == wet::kFromDry ? dry : in == wet::kFromDamp ? base : soft, soaked, to / 100.0f));
    assert(wet::damp_skin({{1, 1, 1}, {1, 1, 1}, 200}) && !wet::damp_skin(dry));
    assert(wet::first_costume("x\\pl0100_70body_d1_BM", 1) && wet::first_costume("pl0000_10Hand_BM", 0) && !wet::first_costume("x\\pl0110_00body_BM", 1) && !wet::first_costume("x\\pl0520_70_hand_d1_BM", 1) && !wet::first_costume("", 0));
}
static void test_skin() { // the stages where only skin shines
    // Leon and Helena in 2-2, skin alone elsewhere, and nobody else
    assert(wet::start_of(0, 0, 1) == wet::kAll && wet::start_of(1, 0, 1) == wet::kAll && wet::start_of(1, 0, 2) == wet::kDry && wet::start_of(1, 1, 1) == wet::kDry);
    assert(wet::start_of(5, 2, 1) == wet::kSkin && wet::start_of(5, 2, 2) == wet::kDry && wet::start_of(5, 0, 1) == wet::kDry && wet::start_of(2, 0, 1) == wet::kDry && wet::start_of(6, 0, 1) == wet::kDry);
    const auto skin = [](const char *color, const char *detail, bool blood) { return wet::is_skin({color, detail, blood, true}); };
    assert(skin("pl0510_21_body_BM", "", true) && skin("pl0500_00face_BM", "", false) && skin("pl0000_10Hand_BM", "pl_skin_DM", true));
    assert(!skin("pl0100_00eye_BM", "", true) && !skin("pl0200_07hand_BM", "", false) && !skin("wdthrn_24_gloves_BM", "", true) && !skin("pl0510_21_body_BM", "pl_cloth_DM", true) && !skin("pl0100_00_earLight_BM", "", true));
    const wet::Maps face{"pl0100_00face_BM", "", true, true}, arm{"pl0100_00body_BM", "", true, true}, shirt{"pl0100_21_shirt_BM", "pl_cloth_DM", true, true};
    for (wet::Start start : {wet::kFace, wet::kFaceAndSoftSkin, wet::kSkin})
        assert(wet::skin_from(start, face, 1) == wet::kFromDamp && wet::skin_from(start, face, wet::kLips) == wet::kFromDry && wet::skin_from(start, shirt, 1) == wet::kFromDry);
    assert(wet::skin_from(wet::kFace, arm, wet::kLips) == wet::kFromDry && wet::skin_from(wet::kFaceAndSoftSkin, arm, wet::kLips) == wet::kFromSoft && wet::skin_from(wet::kSkin, arm, wet::kLips) == wet::kFromDamp);
    assert(wet::dry_hands("data\\chara\\pl\\pl0100\\model\\pl0112") && !wet::dry_hands("data\\chara\\pl\\pl0100\\model\\pl0102") && !wet::dry_hands("data\\chara\\pl\\pl0100\\model\\pl0110"));
    // the game's own: Helena's arms and Sherry's hands, dry (pl0110_0, pl0520_0) and there (pl0110_2, pl0520_1), which it does not turn again
    const auto shining = [](float s, float power) { return wet::Look{{1, 1, 1}, {s, s, s}, power}; };
    const wet::Look water = shining(8, 800), arms = shining(0.7f, 100), hands = shining(1, 200);
    assert(wet::turned(shining(0.2f, 40), shining(0.2f, 40), water, 0, wet::kFromSoft) == arms && wet::turned(arms, arms, water, 0, wet::kFromSoft) == arms);
    assert(wet::turned(shining(0.36f, 30), shining(0.36f, 30), water, 0, wet::kFromDamp) == hands && wet::turned(hands, hands, water, 0, wet::kFromDamp) == hands);
}
static void test_characters() {
    assert(wet::event_face("data\\event\\face\\pl0100\\cs_pl0100") && !wet::event_face("data\\chara\\pl\\pl0100\\model\\pl0100"));
    assert(wet::character_of("data\\chara\\pl\\pl0500\\model\\pl0510") == 5 && wet::character_of("data\\event\\face\\pl0000\\cs_pl0001") == 0);
    assert(wet::character_of("data\\chara\\pl\\pl0700\\model\\pl0700") == 7 && wet::character_of("data\\chara\\pl\\pl0800\\model\\pl0800") < 0);
    assert(wet::character_of("data\\event\\face\\pl0640\\model\\cs_pl0640") < 0 && wet::character_of("data\\chara\\em\\em5100\\x") < 0 && wet::character_of("") < 0);
}
static void test_costumes() { // whose wetness a model takes: by its number, or none for what story costumes share
    const auto tens = [](const char *path, bool isBody) {
        bool body;
        const int t = wet::costume_tens(path, body);
        assert(body == isBody);
        return t;
    };
    assert(tens("data\\chara\\pl\\pl0500\\model\\pl0590", true) == 9 && tens("data\\chara\\pl\\pl0500\\model\\pl0593", false) == 9 && tens("data\\chara\\pl\\pl0100\\model\\pl0120", true) == 2);
    assert(tens("data\\chara\\pl\\pl0100\\model\\pl0103", false) == -1 && tens("data\\chara\\pl\\pl0500\\model\\pl0501", false) == -1 && tens("data\\chara\\pl\\pl0600\\model\\pl0623", false) == 2);
    assert(tens("data\\event\\face\\pl0500\\cs_pl0500", false) == -1 && tens("data\\chara\\pl\\pl0500\\model\\pl0590_1", false) == -1 && tens("data\\chara\\pl\\pl0500", false) == -1 && tens("", false) == -1);
    assert(tens("data\\chara\\pl\\pl0500\\model\\md000c_02", false) == -1 && tens("data\\chara\\pl\\pl0500\\model\\pl0690", false) == -1);
}
static void test_joints() {
    // the root, the hips (wet), the right thigh, a skirt's two bones, the chest (dry) and what hangs on it, one without a parent
    const struct { uint8_t id, parent, amount, want; } body[] = {{0, 255, 0, 0}, {15, 0, 200, 200}, {20, 1, 0, 200}, {130, 1, 0, 200}, {131, 3, 0, 200}, {3, 0, 0, 0}, {120, 5, 0, 0}, {140, 255, 7, 7}};
    std::vector<uint8_t> joints(8 * wet::kJoint, 0xee);
    for (int i = 0; i < 8; i++) {
        uint8_t *j = &joints[i * wet::kJoint];
        j[wet::kId] = body[i].id, j[wet::kParentIndex] = body[i].parent, j[wet::kAmount] = body[i].amount;
    }
    wet::hand_down(joints.data(), 8);
    for (int i = 0; i < 8; i++)
        assert(joints[i * wet::kJoint + wet::kAmount] == body[i].want && joints[i * wet::kJoint + wet::kAmount + 1] == 0xee);
}
int main() {
    test_layout();
    test_mixed();
    test_materials();
    test_damp();
    test_skin();
    test_characters();
    test_costumes();
    test_joints();
    puts("wet ok");
}
