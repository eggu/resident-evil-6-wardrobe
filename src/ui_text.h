// The panel's language ([Panel] Language: en, ko or auto = the Windows language). T(english, korean) picks a text;
// tr(english) looks up a row label or a data name (necklines, band numbers) and keeps the English when it has none.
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
        // part names (Wardrobe\_parts); the rest stay as the data names them
        {"skin", "피부"}, {"eyes", "눈"}, {"eyelash", "속눈썹"}, {"hair", "머리카락"}, {"face", "얼굴"}, {"hands", "손"},
        {"boots", "부츠"}, {"body", "몸"}, {"pants", "바지"}, {"eye shine", "눈 반사광"}, {"jacket", "재킷"},
        {"body skin", "몸 피부"}, {"vest", "조끼"}, {"shirt", "셔츠"}, {"head", "머리"}, {"gear", "장비"}, {"stole", "스톨"},
        {"shirts", "셔츠"}, {"dress", "드레스"}, {"cape", "망토"}, {"shoes", "구두"}, {"heels", "굽"}, {"gems", "보석"}, {"suit", "슈트"}, {"plates", "보호판"},
        {"panels", "패널"}, {"lights", "빛 줄기"}, {"trim", "테두리"}, {"gold", "금색 장식"}, {"silver", "은색 장식"}, {"cords", "끈 장식"}, {"feathers", "깃털"}, {"bra", "브라"}, {"briefs", "팬티"}, {"straps", "하네스 끈"}, {"lace", "레이스와 벨트"}, {"bottom", "하의"}, {"accessories", "액세서리"}, {"gun", "총"}, {"glove", "장갑"}, {"cloth", "천"},
        {"arms", "팔"}, {"leather", "가죽"}, {"holster", "홀스터"}, {"trousers", "바지"}, {"shoes", "신발"}, {"legs", "다리"},
        {"eyeshadow", "아이섀도"}, {"dress", "드레스"}, {"sword", "검"}, {"suits", "슈트"}, {"socks", "양말"},
        {"sleeves", "소매"}, {"shoe", "신발"}, {"sandal", "샌들"}, {"pouches and shoes", "파우치와 신발"},
        {"necklace", "목걸이"}, {"logo", "로고"}, {"knife", "나이프"}, {"katana", "카타나"}, {"jacket body", "재킷 몸판"},
        {"hooded", "후드"}, {"hat", "모자"}, {"gloves", "장갑"}, {"glass", "유리"}, {"flower", "꽃"}, {"equipment", "장비"},
        {"emblem", "엠블럼"}, {"denim", "데님"}, {"coat", "코트"}, {"cap", "모자"}, {"beard", "수염"}, {"armor", "갑옷"},
        {"arm bands", "팔 밴드"}, {"patch", "패치"}, {"metal", "금속"}, {"inner", "안감"}, {"harness", "하네스"},
        {"holsters and pouches", "홀스터와 파우치"}, {"holster and straps", "홀스터와 끈"}, {"dress under", "드레스 안"},
        {"bodysuit", "바디슈트"}, {"blouse", "블라우스"}, {"belts", "벨트"}, {"belt and pouch", "벨트와 파우치"},
        {"belt and cuffs", "벨트와 소맷단"}, {"neckline", "목선"},
        // parts and tint rows
        {"texture", "텍스처"}, {"mode", "방식"}, {"color filter", "색 필터"}, {"brightness", "밝기"}, {"opacity", "불투명도"},
    };
    if (!uiKorean)
        return en;
    auto it = ko.find(en);
    return it == ko.end() ? en : it->second;
}
