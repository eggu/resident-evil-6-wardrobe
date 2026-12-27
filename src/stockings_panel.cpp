// The Wardrobe tab's Stockings section, for a costume with stocking data (stockings.h), as RE5 Wardrobe's: on or off,
// the fabric (plain or a library material) with its color, denier and gloss, a library pattern with its color, size,
// angle, strength and depth, tights or a thigh-high with its band (plain or a library cut: its numbers and its parts' own
// colors) and top; Random draws a look, Take off clears it. Only on the game's own costume (a mod's legs are its
// own). Saved when the mouse is let go, and the worker composes again.
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "imgui.h"
#include "ui_flow.h"
#include "ui_text.h"
#include "wardrobe.h"

struct UiStocking {
    StockingLook look;
    bool dirty = false;
};
bool stocking_presets_row(int character, uint8_t costume, StockingLook &look); // presets_panel.cpp: the shared stocking presets
void end_stocking_shuffle(int character, uint8_t costume);
static std::map<int, UiStocking> shownLooks; // render thread: costume -> the look as the panel edits it
void stockings_panel_reload() { shownLooks.clear(); }

static void row(const char *label) { // the label translated (ui_text.h tr); "  x": a sub-row of x
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    bool sub = label[0] == ' ' && label[1] == ' ';
    if (sub)
        ImGui::TextUnformatted("  "), ImGui::SameLine(0, 0);
    ImGui::TextUnformatted(tr(sub ? label + 2 : label));
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}
// A list of library names with `none` first (the empty name); true when another was chosen.
static bool library_combo(const char *id, const char *none, const std::vector<std::string> &names, std::string &chosen) {
    bool changed = false;
    if (ImGui::BeginCombo(id, chosen.empty() ? none : chosen.c_str())) {
        if (ImGui::Selectable(none, chosen.empty()) && !chosen.empty())
            chosen.clear(), changed = true;
        for (const std::string &n : names)
            if (ImGui::Selectable(n.c_str(), n == chosen) && n != chosen)
                chosen = n, changed = true;
        ImGui::EndCombo();
    }
    return changed;
}
static float chance() { return rand() / (float)RAND_MAX; }
// Half the time a saturated color, otherwise anything from near black to pale (RE5 random_color).
static void random_color(float out[3]) {
    float h = chance() * 6, s = chance() < 0.5f ? 0.7f + 0.3f * chance() : chance(), v = 0.08f + 0.92f * chance();
    float c = v * s, x = c * (1 - std::fabs(std::fmod(h, 2.0f) - 1)), m = v - c;
    float rgb[6][3] = {{c, x, 0}, {x, c, 0}, {0, c, x}, {0, x, c}, {x, 0, c}, {c, 0, x}};
    for (int i = 0; i < 3; i++)
        out[i] = std::round((rgb[(int)h % 6][i] + m) * 255) / 255;
}
// Whether a cut's number applies to it: the cut has the number or the key it goes with.
static bool cut_has(const std::map<std::string, std::string> &section, const CutNumber &n) {
    return section.count(n.key) || (*n.when && section.count(n.when));
}
static float library_number(const std::map<std::string, std::string> &section, const CutNumber &n) {
    auto it = section.find(n.key);
    return it != section.end() ? strtof(it->second.c_str(), nullptr) : n.fallback;
}
// A random look (RE5 randomize): fabric and pattern, colors, denier (more often sheer), gloss, the pattern's numbers,
// a length and a cut, the cut's numbers half the time each near the library's, sometimes its parts' own colors.
static void randomize(StockingLook &l) {
    auto pick = [](const std::vector<std::string> &list, float none) { return list.empty() || chance() < none ? std::string() : list[rand() % list.size()]; };
    bool on = l.on;
    l = StockingLook(), l.on = on;
    l.material = pick(stocking_library(0), 0.25f), l.pattern = pick(stocking_library(1), 0.35f);
    l.stretch = stocking_library_stretch(l.material);
    random_color(l.rgb);
    l.motifSet = !l.pattern.empty() && chance() < 0.5f;
    if (l.motifSet)
        random_color(l.motif);
    if (!l.pattern.empty()) {
        l.scale = std::round((0.7f + 0.8f * chance()) * 20) / 20;
        l.angle = chance() < 0.7f ? 0 : std::round((chance() < 0.5f ? -45.0f : 45.0f) * chance());
        l.strength = std::round((0.6f + 0.9f * chance()) * 20) / 20;
        l.depth = stocking_library_depth(l.pattern);
    }
    l.denier = std::round(12 + 98 * chance() * chance());
    l.gloss = std::round((0.2f + 1.8f * chance() * chance()) * 100) / 100;
    l.length = chance() < 0.5f ? StockingLength::Thigh : StockingLength::Tights;
    l.cut = pick(stocking_library(l.length == StockingLength::Thigh ? 2 : 3), 0.5f);
    if (!l.cut.empty()) {
        std::map<std::string, std::string> section = stocking_cut_section(l.cut);
        for (const CutNumber &n : kCutNumbers)
            if (cut_has(section, n) && chance() < 0.5f) {
                float v = std::clamp(library_number(section, n) + (n.high - n.low) * 0.25f * (2 * chance() - 1), n.low, n.high);
                l.cutValues[n.key] = n.high > 50 ? std::round(v) : std::round(v * 100) / 100;
            }
        l.partColors = chance() < 0.3f;
        for (auto &part : l.parts)
            random_color(part);
    }
}
// The cut's numbers (sliders for those it has) and Reset; true when one changed.
static bool cut_details(StockingLook &l, const StockingData &data) {
    bool crotch = false; // the openings' numbers only where the costume has a crotch map
    for (const std::string &c : data.crotches)
        crotch = crotch || !c.empty();
    std::map<std::string, std::string> section = stocking_cut_section(l.cut);
    bool changed = false;
    std::string piece = section.count("Piece") && section["Piece"].find("bow") != std::string::npos ? "bow" : "clasp";
    for (const CutNumber &n : kCutNumbers) {
        if (!cut_has(section, n) || (!strcmp(n.key, "BandAt") && l.length != StockingLength::Tights))
            continue;
        if (!strncmp(n.key, "Crotch", 6) && !crotch)
            continue;
        float library = library_number(section, n);
        auto at = l.cutValues.find(n.key);
        float v = at != l.cutValues.end() ? at->second : std::clamp(library, n.low, n.high);
        std::string label = n.label;
        if (size_t p = label.find("piece"); p != std::string::npos)
            label.replace(p, 5, piece);
        label = tr(label.c_str()); // before the capital: the table's keys are lower case
        label[0] = (char)toupper((unsigned char)label[0]);
        row(label.c_str());
        bool whole = n.high > 50; // rib counts
        if (ImGui::SliderFloat((std::string("##") + n.key).c_str(), &v, n.low, n.high, whole ? "%.0f" : "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
            v = whole ? std::round(v) : std::round(v * 100) / 100;
            if (std::fabs(v - library) < 1e-4f)
                l.cutValues.erase(n.key);
            else
                l.cutValues[n.key] = v;
            changed = true;
        }
    }
    row("");
    ImGui::BeginDisabled(l.cutValues.empty());
    if (ImGui::SmallButton(T("Reset band numbers", "밴드 수치 초기화")))
        l.cutValues.clear(), changed = true;
    ImGui::EndDisabled();
    return changed;
}
// A body's or the gloves' own look (B=, G=): fabric, color, denier, gloss, pattern and its color.
// `follows`: the stretch it has until it is given its own (the body: its share of the legs', gloves: the body's).
static bool own_look_rows(const char *id, body::Look &b, float follows) {
    bool changed = false;
    ImGui::PushID(id);
    row("  Fabric");
    if (library_combo("##m", T("plain", "기본"), stocking_library(0), b.material)) {
        float denier = stocking_library_denier(b.material);
        if (denier >= kDenierMin && denier <= kDenierMax)
            b.denier = denier;
        b.stretch = stocking_library_stretch(b.material) * kBodyPull;
        b.gloss = -1, changed = true;
    }
    row("  Color");
    changed |= ImGui::ColorEdit3("##c", b.rgb);
    row("  Denier");
    changed |= ImGui::SliderFloat("##d", &b.denier, kDenierMin, kDenierMax, "%.0f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
    b.denier = std::round(b.denier);
    row("  Stretch");
    float stretch = (b.stretch >= 0 ? b.stretch : follows) * 100;
    if (ImGui::SliderFloat("##st", &stretch, 0, body::kStretchMost * 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        b.stretch = std::round(stretch / 5) * 0.05f, changed = true;
    row("  Gloss");
    float gloss = b.gloss >= 0 ? b.gloss : stocking_library_gloss(b.material);
    if (ImGui::SliderFloat("##g", &gloss, 0, kGlossMax, "%.2f", ImGuiSliderFlags_AlwaysClamp))
        b.gloss = std::round(gloss * 100) / 100, changed = true;
    row("  Pattern");
    changed |= library_combo("##p", T("none", "없음"), stocking_library(1), b.pattern);
    if (!b.pattern.empty()) {
        row("  Pattern color");
        changed |= ImGui::ColorEdit3("##pc", b.motif);
    }
    ImGui::PopID();
    return changed;
}
// The body and the gloves (a costume whose data has the torso, arms and hands' map): true when something changed.
static bool body_controls(StockingLook &l) {
    bool changed = false;
    row("Body");
    if (ImGui::Combo("##body", &l.body, T("None\0Sleeveless\0With sleeves\0", "없음\0민소매\0소매 있음\0"))) {
        changed = true;
        if (l.body != 1 && !body::kKinds[l.neck].sleeves)
            l.neck = body::Crew;
        if (!l.body)
            l.ownBody = false;
    }
    if (l.body == 1) {
        row("Armhole");
        changed |= ImGui::SliderFloat("##armhole", &l.armhole, -0.5f, 6, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("How far out over the shoulder the body reaches (model units).", "몸이 어깨 바깥으로 얼마나 덮는지 (모델 단위)."));
    } else if (l.body == 2) {
        row("Sleeve length");
        changed |= ImGui::SliderFloat("##sleeve", &l.sleeve, 0.1f, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("A share of the arm from the armhole; 1 to the wrist.", "진동둘레부터 팔의 비율. 1이면 손목까지."));
    }
    if (l.body) {
        row("Neckline");
        if (ImGui::BeginCombo("##neck", tr(body::kKinds[l.neck].label))) {
            for (int k = 0; k < body::Kinds; k++)
                if (ImGui::Selectable(tr(body::kKinds[k].label), k == l.neck) && k != l.neck) {
                    const body::KindInfo &info = body::kKinds[k];
                    l.neck = k, l.neckValue = info.fallback, changed = true;
                    for (int e = 0; e < info.extras; e++)
                        l.neckExtra[e] = info.extra[e].fallback;
                    if (!info.sleeves)
                        l.body = 1; // the strapless and strapped kinds are sleeveless
                }
            ImGui::EndCombo();
        }
        const body::KindInfo &k = body::kKinds[l.neck];
        if (l.neck != body::Crew) {
            std::string label = tr(k.value);
            label[0] = (char)toupper((unsigned char)label[0]);
            row(label.c_str());
            changed |= ImGui::SliderFloat("##neckvalue", &l.neckValue, k.low, k.high, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            for (int e = 0; e < k.extras; e++) {
                std::string extra = tr(k.extra[e].label);
                extra[0] = (char)toupper((unsigned char)extra[0]);
                row(extra.c_str());
                changed |= ImGui::SliderFloat(e ? "##neckextra1" : "##neckextra0", &l.neckExtra[e], k.extra[e].low, k.extra[e].high, "%.1f",
                                              ImGuiSliderFlags_AlwaysClamp);
            }
        }
        row("Edge band");
        changed |= ImGui::SliderFloat("##hem", &l.hem, 0, kBodyHemMax, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("The band along the neckline, armholes and sleeve ends (0: none).", "넥라인, 진동둘레, 소매 끝을 따라가는 밴드 (0: 없음)."));
        if (l.hem > 0) {
            row("Edge density");
            changed |= ImGui::SliderFloat("##hemdensity", &l.hemDensity, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", T("How opaque that band is: 0 sheer as the stocking, 1 solid. It stands out as much either way.",
                                          "그 밴드의 진하기입니다. 0: 스타킹만큼 비침, 1: 불투명. 도드라지는 정도는 같습니다."));
        }
        row("Body look");
        changed |= ImGui::Checkbox("##ownbody", &l.ownBody);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Off: the body takes the legs' look.", "끄면 몸도 다리와 같은 모양입니다."));
        if (l.ownBody)
            changed |= own_look_rows("bodylook", l.bodyLook, l.stretch * kBodyPull);
    }
    row("Hands");
    int hands = l.hands;
    if (ImGui::Combo("##hands", &hands, T("Bare\0Gloves\0", "맨손\0장갑\0")))
        l.hands = hands != 0, l.glove = 0, l.ownGlove = l.ownGlove && l.hands, changed = true;
    if (l.hands) {
        if (!(l.body == 2 && l.sleeve >= 1)) {
            row("Glove length");
            changed |= ImGui::SliderFloat("##glove", &l.glove, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", T("0 at the wrist, 1 up to the armhole (never into a sleeve).", "0이면 손목, 1이면 진동둘레까지 (소매 안으로는 들어가지 않음)."));
        }
        row("Glove look");
        changed |= ImGui::Checkbox("##ownglove", &l.ownGlove);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Off: the gloves take the body's look (the legs' without one).", "끄면 장갑도 몸과 같은 모양입니다 (몸이 없으면 다리)."));
        if (l.ownGlove)
            changed |= own_look_rows("glovelook", l.gloveLook, body_stretch(l));
    }
    return changed;
}
// The pattern's own color (also the band's trim); true when it changed.
static bool motif_rows(StockingLook &l) {
    bool changed = false;
    row("Pattern color");
    bool own = l.motifSet;
    if (ImGui::Checkbox("##own", &own)) {
        l.motifSet = own, changed = true;
        if (own)
            memcpy(l.motif, l.rgb, sizeof l.motif);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Off: the pattern and the band's trim take the fabric's color.", "끄면 무늬와 밴드 장식이 직물 색을 따릅니다."));
    if (l.motifSet) {
        flow(120);
        ImGui::SetNextItemWidth(-FLT_MIN);
        changed |= ImGui::ColorEdit3("##motif", l.motif);
    }
    return changed;
}
// The controls, grouped: the fabric, the pattern, the length and band, the body and gloves; true when something changed.
static bool look_controls(UiStocking &s, const StockingData &data) {
    StockingLook &l = s.look;
    bool changed = false;
    row("Wear");
    changed |= ImGui::Checkbox("##on", &l.on);
    flow(120);
    ImGui::SetNextItemWidth(-FLT_MIN);
    changed |= ImGui::ColorEdit3("##color", l.rgb);
    row("Fabric");
    if (library_combo("##material", T("plain", "기본"), stocking_library(0), l.material)) {
        float denier = stocking_library_denier(l.material); // a material starts at its own denier, stretch and gloss
        if (denier >= kDenierMin && denier <= kDenierMax)
            l.denier = denier;
        l.stretch = stocking_library_stretch(l.material), l.gloss = -1, changed = true;
    }
    row("Denier");
    changed |= ImGui::SliderFloat("##denier", &l.denier, kDenierMin, kDenierMax, "%.0f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Sheer at 10-20, semi-opaque at 40, opaque from 80.", "10-20은 비침, 40은 반투명, 80부터 불투명."));
    l.denier = (float)(int)(l.denier + 0.5f); // whole deniers, as the INI keeps them
    row("Stretch");
    float stretch = l.stretch * 100;
    if (ImGui::SliderFloat("##stretch", &stretch, 0, kStretchMax * 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        l.stretch = std::round(stretch / 5) * 0.05f, changed = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Sheerer where the body is wide (hips most, then thighs, knees and calves), a little denser at the feet; a body stocking's body takes 70% of it, or its own under Body look; a larger body shape stretches them more. 0%: even; over 100%: exaggerated. Each fabric starts at its own.",
                                  "굵은 곳일수록 더 비치고(엉덩이, 허벅지, 무릎과 종아리 순) 발과 발목은 살짝 진해집니다. 바디 스타킹의 몸 부분은 다리의 70%만큼 적용되고, 몸 따로 꾸미기에서 따로 정할 수 있습니다. 체형을 키우면 더 늘어납니다. 0%: 고르게, 100% 넘게: 과장. 직물마다 제 값에서 시작합니다."));
    row("Gloss");
    float gloss = l.gloss >= 0 ? l.gloss : stocking_library_gloss(l.material);
    if (ImGui::SliderFloat("##gloss", &gloss, 0, kGlossMax, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
        l.gloss = (float)(int)(gloss * 100 + 0.5f) / 100;
        changed = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Shine: 0 is matte; each fabric starts at its own. Right-click Stockings to reset.", "윤기: 0은 무광. 직물마다 제 값에서 시작합니다. 스타킹을 오른쪽 클릭하면 초기화합니다."));
    row("Pattern");
    if (library_combo("##pattern", T("none", "없음"), stocking_library(1), l.pattern))
        l.depth = stocking_library_depth(l.pattern), changed = true;
    if (!l.pattern.empty()) {
        changed |= motif_rows(l);
        row("Pattern size");
        changed |= ImGui::SliderFloat("##scale", &l.scale, kScaleMin, kScaleMax, "%.2fx", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
        l.scale = (float)(int)(l.scale * 100 + 0.5f) / 100;
        row("Pattern angle");
        changed |= ImGui::SliderFloat("##angle", &l.angle, -90, 90, T("%.0f deg", "%.0f도"), ImGuiSliderFlags_AlwaysClamp);
        l.angle = std::round(l.angle);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("0 and +-90 wrap round the leg seamlessly; other angles meet at the back of the leg.", "0과 ±90은 다리를 이음매 없이 감쌉니다. 다른 각도는 다리 뒤에서 만납니다."));
        row("Pattern strength");
        changed |= ImGui::SliderFloat("##strength", &l.strength, 0, 2, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
        l.strength = std::round(l.strength * 100) / 100;
    }
    if (!l.pattern.empty() || (l.ownBody && !l.bodyLook.pattern.empty()) || (l.ownGlove && !l.gloveLook.pattern.empty())) {
        row("Pattern depth");
        float depth = l.depth * 100;
        if (ImGui::SliderFloat("##depth", &depth, 0, kDepthMax * 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
            l.depth = std::round(depth / 5) * 0.05f, changed = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("How far the pattern stands out: its relief and shading. 0%: flat. Nets, lace and seams start at 100%, printed patterns at 50%.", "무늬가 도드라지는 정도(요철과 음영). 0%: 평면. 망사, 레이스, 봉제선은 100%, 단순 무늬는 50%에서 시작합니다."));
    }
    row("Length");
    int length = l.length == StockingLength::Thigh;
    if (ImGui::Combo("##length", &length, T("Tights\0Thigh-high\0", "팬티스타킹\0니하이\0"))) {
        l.length = length ? StockingLength::Thigh : StockingLength::Tights;
        l.top = 0, l.cut.clear(), changed = true;
    }
    if (data.foot > 0) { // the legs' maps hold the feet: it may stop above the ankle
        row("Feet");
        int footless = l.footless;
        if (ImGui::Combo("##feet", &footless, T("Covered\0Footless\0", "덮음\0발 없음\0")))
            l.footless = footless != 0, changed = true;
    }
    row("Band");
    if (library_combo("##cut", l.length == StockingLength::Thigh ? T("plain", "기본") : T("none", "없음"), stocking_library(l.length == StockingLength::Thigh ? 2 : 3), l.cut))
        l.cutValues.clear(), changed = true;
    if (l.length == StockingLength::Thigh || !l.cut.empty()) {
        row("Top");
        float top = stocking_top(l, data.hem), low = data.hem - 45;
        if (ImGui::SliderFloat("##top", &top, low, data.hem, "%.1f", ImGuiSliderFlags_AlwaysClamp)) {
            l.top = (float)(int)(top * 10 + 0.5f) / 10;
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Height of the band's top on the thigh (model units); a tights band sits its own way above it.", "허벅지에서 밴드 윗단 높이 (모델 단위). 팬티스타킹 밴드는 그 위에 따로 놓입니다."));
    }
    if (!l.cut.empty()) {
        row("Band details");
        if (open_section("##details")) {
            changed |= cut_details(l, data);
            row("Band colors");
            if (ImGui::Checkbox("##parts", &l.partColors))
                changed = true;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", T("Own colors for the band, the garter straps and the clasps or bows (else the pattern color).", "밴드, 가터 끈, 고리나 리본에 따로 색을 줍니다 (끄면 무늬 색)."));
            if (l.partColors) {
                const char *names[3] = {"##band", "##straps", "##pieces"}, *labels[3] = {"Band", "Straps", "Clasps, bows"};
                for (int i = 0; i < 3; i++) {
                    row(labels[i]);
                    changed |= ImGui::ColorEdit3(names[i], l.parts[i]);
                }
            }
            ImGui::TreePop();
        }
    }
    if (l.pattern.empty() && !l.cut.empty())
        changed |= motif_rows(l); // no pattern: the color is the band's trim
    if (data.body.ready())
        changed |= body_controls(l);
    return changed;
}

void stockings_draw(int character, uint8_t costume, bool fit) {
    const StockingData *data = stocking_data(character, costume);
    if (!data) {
        if (fit && stockings_left_out() && stocking_look(character, costume).on) { // an outfit's own (panel.cpp dress_legs): why its legs are bare
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(T("Stockings", "스타킹"));
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.75f, 0.3f, 1));
            ImGui::TextWrapped("%s", T("Not shown: this look has stockings, which the NoStockings file leaves out. Install the main RE6 Wardrobe file to see them.",
                                       "보이지 않음: 이 모습에는 스타킹이 있지만 NoStockings 파일에는 스타킹이 빠져 있습니다. RE6 Wardrobe 본 파일을 설치하면 보입니다."));
            ImGui::PopStyleColor();
        }
        return;
    }
    int id = character << 8 | costume;
    auto it = shownLooks.find(id);
    if (it == shownLooks.end())
        it = shownLooks.emplace(id, UiStocking{stocking_look(character, costume), false}).first;
    UiStocking &s = it->second;
    ImGui::PushID("stockings");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    bool open = open_section(s.look.on && fit ? T("Stockings (on)###stockings", "스타킹 (입음)###stockings") : T("Stockings###stockings", "스타킹###stockings"));
    bool reset = false;
    if (ImGui::BeginPopupContextItem("reset")) {
        reset = ImGui::MenuItem(T("Reset", "초기화"));
        ImGui::EndPopup();
    }
    ImGui::TableNextColumn();
    bool apply = false;
    if (!fit)
        ImGui::TextDisabled("%s", T("Not with this costume mod.", "이 의상 모드에는 입힐 수 없습니다."));
    else if (s.dirty) { // edits wait for Apply: one compose per change set, not per slider
        apply = ImGui::SmallButton(T("Apply###apply", "적용###apply"));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Makes the stockings with these settings.", "이 설정으로 스타킹을 만듭니다."));
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Undo###undo", "되돌리기###undo")))
            s.look = stocking_look(character, costume), s.dirty = false;
    }
    if (reset)
        s.look = StockingLook(), s.look.stretch = kStretchNew, s.dirty = true;
    if (open) {
        if (fit) {
            if (ImGui::SmallButton(T("Random###random", "무작위###random")))
                randomize(s.look), s.look.on = true, s.dirty = true;
            ImGui::SameLine();
            if (ImGui::SmallButton(T("Take off###off", "벗기###off")))
                s.look.on = false, s.dirty = true;
            apply |= stocking_presets_row(character, costume, s.look); // a preset chosen is made at once
            s.dirty |= look_controls(s, *data);
        }
        ImGui::TreePop();
    }
    if (apply) {
        s.dirty = false;
        set_stocking_look(character, costume, s.look);
        end_stocking_shuffle(character, costume); // stockings set by hand stay
        save_settings();
        parts_changed();
    }
    ImGui::PopID();
}
