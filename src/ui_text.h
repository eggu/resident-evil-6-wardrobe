// The panel's language ([Panel] Language: en, ko or auto = the Windows language). T(english, korean) picks a text;
// tr(english) looks up a row label or a data name (necklines, band numbers) and keeps the English when it has none.
// Part names (Wardrobe\_parts) are never looked up: they stay English, so new parts need no update of the mod.
// Korean needs the Hangul glyphs main.cpp merges into the font; without them the panel stays English.
#pragma once
#include <map>
#include <string>
extern bool uiKorean; // panel.cpp, set once per frame before anything draws
inline const char *T(const char *en, const char *ko) { return uiKorean ? ko : en; }
inline const char *tr(const char *en) {
    static const std::map<std::string, const char *> ko = {
        // stockings rows
        {"Wear", "입기"}, {"Fabric", "직물"}, {"Colour", "색"}, {"Color", "색"}, {"Denier", "데니어"}, {"Stretch", "늘어남"}, {"Gloss", "광택"}, {"Pattern", "무늬"},
        {"Pattern size", "무늬 크기"}, {"Pattern angle", "무늬 각도"}, {"Pattern strength", "무늬 세기"}, {"Pattern depth", "무늬 입체감"}, {"Pattern color", "무늬 색"},
        {"Length", "길이"}, {"Feet", "발"}, {"Band", "밴드"}, {"Top", "윗단 높이"}, {"Band details", "밴드 세부"},
        {"Band colors", "밴드 색"}, {"Straps", "끈"}, {"Clasps, bows", "고리, 리본"}, {"Body", "몸"}, {"Armhole", "진동둘레"},
        {"Sleeve length", "소매 길이"}, {"Neckline", "넥라인"}, {"Edge band", "가장자리 밴드"}, {"Edge density", "가장자리 진하기"}, {"Body look", "몸 따로 꾸미기"},
        {"Hands", "손"}, {"Glove length", "장갑 길이"}, {"Glove look", "장갑 따로 꾸미기"},
        // necklines (stocking_body.h kKinds: label, value, extras)
        {"crew (to the neck)", "크루 (목까지)"}, {"round (scoop)", "라운드 (스쿱)"}, {"V neck", "V넥"}, {"halter", "홀터"},
        {"camisole", "캐미솔"}, {"tube top", "튜브톱"}, {"neckline size", "넥라인 크기"}, {"V depth", "V 깊이"},
        {"V width", "V 너비"}, {"neck band", "목 밴드"}, {"strap width", "끈 너비"}, {"front height", "앞 높이"},
        {"back height", "뒤 높이"},
        // band numbers (stockings.h kCutNumbers; "piece" made clasp or bow)
        {"band height", "밴드 높이"}, {"band position", "밴드 위치"}, {"brief density", "팬티 밀도"}, {"brief ribs", "팬티 골"},
        {"girdle line density", "거들 선 밀도"}, {"girdle line height", "거들 선 높이"}, {"opening hem", "트임 단"},
        {"opening size", "트임 크기"}, {"front opening depth", "앞 트임 깊이"}, {"front opening height", "앞 트임 높이"},
        {"front opening size", "앞 트임 크기"}, {"back opening depth", "뒤 트임 깊이"}, {"back opening height", "뒤 트임 높이"},
        {"back opening size", "뒤 트임 크기"}, {"seam position", "솔기 위치"}, {"seam start", "솔기 시작"}, {"seam width", "솔기 너비"},
        {"strap pattern length", "끈 무늬 길이"},
        {"clasp drop", "고리 처짐"}, {"clasp height", "고리 높이"}, {"clasp position", "고리 위치"}, {"clasp width", "고리 너비"},
        {"bow drop", "리본 처짐"}, {"bow height", "리본 높이"}, {"bow position", "리본 위치"}, {"bow width", "리본 너비"},
        // the kinds of parts (part_data.h part_kind)
        {"Clothes", "옷"}, {"Headwear", "모자와 머리 장식"}, {"Trims", "장식"}, {"Metal and gems", "금속과 보석"}, {"Gear", "장비"}, {"Shoes and gloves", "신발과 장갑"}, {"Underwear and tights", "속옷과 타이즈"},
        // parts and tint rows
        {"texture", "텍스처"}, {"mode", "방식"}, {"color filter", "색 필터"}, {"brightness", "밝기"}, {"opacity", "불투명도"},
    };
    if (!uiKorean)
        return en;
    auto it = ko.find(en);
    return it == ko.end() ? en : it->second;
}
