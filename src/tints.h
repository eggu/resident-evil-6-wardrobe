// Tints (RE5 Wardrobe tints.h): an RGB multiplier over a texture of the costume, set as a color filter, a brightness
// (0..4) and an opacity. RE6 textures have no color scale: the multiplier is baked into the DXT endpoints (dxt.h
// tint_block), so a channel clamps at white. Pure: tests/test_part_data.cpp.
#pragma once
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const float kTintMax = 4;

inline float tint_clamp(float v) { return v < 0 ? 0 : v > kTintMax ? kTintMax : v; }
// The picker shows a normal 0..1 color; brightness keeps existing HDR multipliers losslessly.
inline float tint_color(const float rgb[3],float color[3]) {
    float brightness=std::fmax(rgb[0],std::fmax(rgb[1],rgb[2]));
    for(int i=0;i<3;i++) color[i]=brightness>0?rgb[i]/brightness:1;
    return brightness;
}
// Opacity mixes the multiplier with 1 (the texture as loaded): 0 keeps the original colors, 1 the full filter.
inline void tint_from_color(const float color[3],float brightness,float rgb[3],float opacity=1) {
    for(int i=0;i<3;i++) rgb[i]=tint_clamp(1+(color[i]*brightness-1)*opacity);
}
// New values keep the chosen color, including gray/black, separate from brightness; a fifth value is the opacity
// (0..1), absent at 1. Old triples and four-value lines still load. A trailing word "paint" (RE5 Wardrobe's Repaint)
// paints the texture in the color instead (white included; brightness is not used): `paint` says which.
inline bool tint_controls_parse(const std::string &text, float color[3], float &brightness, float rgb[3], float *opacity=nullptr, bool *paint=nullptr) {
    float values[5],mix=1; const char *p=text.c_str();int count=0;
    while(count<5) {
        char *end;float v=strtof(p,&end);if(end==p) break;
        if(!std::isfinite(v)) return false;
        values[count++]=v;p=end;
    }
    while(*p==' ' || *p=='\t') p++;
    bool painted=count>=4 && strncmp(p,"paint",5)==0;
    if(painted) for(p+=5;*p==' ' || *p=='\t';) p++;
    if(*p || count<3) return false;
    if(paint) *paint=painted;
    if(count==3) {
        for(int i=0;i<3;i++) rgb[i]=tint_clamp(values[i]);
        brightness=tint_color(rgb,color);
        if(brightness<=1) {
            for(int i=0;i<3;i++) color[i]=rgb[i];
            brightness=1;
        }
    } else {
        for(int i=0;i<3;i++) { if(values[i]<0 || values[i]>1) return false;color[i]=values[i]; }
        if(values[3]<0 || values[3]>kTintMax) return false;
        if(count==5 && (values[4]<0 || values[4]>1)) return false;
        brightness=values[3];mix=count==5?values[4]:1;tint_from_color(color,brightness,rgb,mix);
    }
    if(opacity) *opacity=mix;
    return true;
}
inline std::string tint_controls_format(const float color[3],float brightness,float opacity=1,bool paint=false) {
    char value[120];
    if(opacity<1) snprintf(value,sizeof value,"%.6f %.6f %.6f %.6f %.6f",color[0],color[1],color[2],brightness,opacity<0?0:opacity);
    else snprintf(value,sizeof value,"%.6f %.6f %.6f %.6f",color[0],color[1],color[2],brightness);
    return std::string(value)+(paint?" paint":"");
}

// A costume's tints: the player's rows (texture path, controls) and, of the textures without one, those the worn mod brings (modinfo.ini Tint.<texture>=).
inline std::vector<std::pair<std::string,std::string>> tint_rows(std::vector<std::pair<std::string,std::string>> rows,const std::vector<std::pair<std::string,std::string>> &brought) {
    const auto same=[](const std::string &a,const std::string &b) {
        if(a.size()!=b.size()) return false;
        for(size_t i=0;i<a.size();i++) if(tolower((unsigned char)a[i])!=tolower((unsigned char)b[i])) return false;
        return true;
    };
    const size_t own=rows.size();
    for(const auto &b:brought) {
        bool set=false;
        for(size_t i=0;i<own;i++) set=set || same(rows[i].first,b.first);
        if(!set) rows.push_back(b);
    }
    return rows;
}
// INI section of a costume's tints; keys are texture paths, values the controls.
inline std::string tint_section(const std::string &character, const std::string &costume) { return "Tint " + character + "/" + costume; }
// Splits a "key=value" line.
inline bool ini_pair(const std::string &line, std::string &key, std::string &value) {
    size_t eq = line.find('=');
    if (eq == std::string::npos || eq == 0)
        return false;
    key = line.substr(0, eq), value = line.substr(eq + 1);
    return true;
}
// A texture the Tint list offers: a color (_BM) map; normal, material and effect maps change lighting, not color.
inline bool tint_texture(const std::string &path) {
    size_t n = path.size();
    return path.compare(0, 7, "effect\\") != 0 && n > 3 && path[n - 3] == '_' && (path[n - 2] | 32) == 'b' && (path[n - 1] | 32) == 'm';
}
// The words of a texture's file name for the list: "data\...\pl0520_23_pants_BM" -> "pants (pl0520_23_pants_BM)".
inline std::string tint_label(const std::string &path, const std::string &parts) {
    size_t slash = path.rfind('\\');
    std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
    return (parts.empty() ? std::string() : parts + " ") + "(" + base + ")";
}
