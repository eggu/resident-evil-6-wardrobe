// The shared stand-in (common/imgui-panel-preview/include) plus the wide calls Wardrobe's panel uses.
#pragma once
#include_next <windows.h>
#include <cwchar>
#include <fstream>
#include <string>
typedef const wchar_t *LPCWSTR;
typedef wchar_t *LPWSTR;
#define CP_UTF8 65001
int WideCharToMultiByte(UINT page, DWORD flags, const wchar_t *in, int n, char *out, int size, const char *, BOOL *);
inline int MultiByteToWideChar(UINT, DWORD, const char *in, int n, wchar_t *out, int size) {
    if (out)
        for (int i = 0; i < n && i < size; i++)
            out[i] = (unsigned char)in[i];
    return n;
}
inline BOOL CreateDirectoryW(LPCWSTR, void *) { return 0; }
// The presets are read from the repo's own (data/Wardrobe/_presets: the samples); nothing is written. want empty: the
// section names, else that section's lines, each NUL-ended with one more at the end.
inline DWORD preview_presets(LPCWSTR want, LPWSTR out, DWORD size, LPCWSTR file) {
    std::string path = "data/Wardrobe/", line, section, text, name;
    std::wstring f = std::wstring(file).substr(std::wstring(file).find(L"_presets"));
    for (wchar_t c : f)
        path += c == L'\\' ? '/' : (char)c;
    for (; want && *want; want++)
        name += (char)*want;
    for (std::ifstream in(path); std::getline(in, line);)
        if (line[0] == '[') {
            section = line.substr(1, line.find(']') - 1);
            if (name.empty())
                text += section + '\0';
        } else if (line[0] != ';' && !name.empty() && section == name)
            text += line + '\0';
    if (text.size() + 2 > size)
        return size - 2;
    for (size_t i = 0; i < text.size(); i++)
        out[i] = (unsigned char)text[i];
    out[text.size()] = out[text.size() + 1] = 0;
    return (DWORD)text.size();
}
inline DWORD GetPrivateProfileSectionW(LPCWSTR section, LPWSTR out, DWORD size, LPCWSTR file) { return preview_presets(section, out, size, file); }
inline DWORD GetPrivateProfileSectionNamesW(LPWSTR out, DWORD size, LPCWSTR file) { return preview_presets(nullptr, out, size, file); }
inline BOOL WritePrivateProfileSectionW(LPCWSTR, LPCWSTR, LPCWSTR) { return 0; }
inline BOOL WritePrivateProfileStringW(LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR) { return 0; }
