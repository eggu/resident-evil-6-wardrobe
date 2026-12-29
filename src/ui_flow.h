// The panel's rows of controls wrap like text: a control goes on the current line when it fits in what is left of its
// table cell (or the window), else on the next line, so a narrow panel never cuts one off.
#pragma once
#include <algorithm>
#include <cfloat>
#include <string>
#include <vector>
#include "imgui.h"

inline float button_width(const char *label) { return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2; }
// In place of ImGui::SameLine() before a control `width` wide.
inline void flow(float width) {
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < width)
        ImGui::NewLine();
}
// A fixed control width, no wider than what is left.
inline float fit(float width) { return std::max(40.0f, std::min(width, ImGui::GetContentRegionAvail().x)); }

// ---- The window grows with what is opened ----
// Opening a section, or choosing what is edited (opened), makes the window tall enough for all of it, up to the
// screen's height. It never shrinks by itself, and a height set by hand stays until the next is opened.
inline int growFrames = 0;
inline void opened() { growFrames = 3; }
inline bool open_section(const char *label) { // ImGui::TreeNode
    const bool open = ImGui::TreeNode(label);
    if (open && ImGui::IsItemToggledOpen())
        growFrames = 3; // the table's columns, and with them wrapped text, settle a frame later
    return open;
}
inline void grow_window(float content) { // before ImGui::End; content: the height that shows everything
    if (growFrames <= 0)
        return;
    growFrames--;
    const float screen = ImGui::GetIO().DisplaySize.y;
    const float height = std::min(content, screen);
    const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    if (height <= size.y)
        return;
    ImGui::SetWindowSize(ImVec2(size.x, height));
    if (at.y + height > screen) // no room below: up
        ImGui::SetWindowPos(ImVec2(at.x, screen - height));
}

// ---- A long list ----
// Before BeginCombo: the list may take the larger room above or below its box, not ImGui's eight rows.
inline void tall_list() {
    const float top = ImGui::GetCursorScreenPos().y, below = ImGui::GetIO().DisplaySize.y - top - ImGui::GetFrameHeight();
    const float room = std::max(top, below) - ImGui::GetStyle().DisplaySafeAreaPadding.y * 2;
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, std::max(room, ImGui::GetFrameHeight() * 8)));
}
// After each entry: the list opens with the chosen one in its middle.
inline void show_chosen(bool chosen) {
    if (chosen && ImGui::IsWindowAppearing())
        ImGui::SetScrollHereY(0.5f);
}

// ---- Choices that stay on the panel ----
// One of a few as buttons in a row, the chosen one lit. The one clicked, or -1.
inline int choice_buttons(const char *id, const std::vector<std::string> &labels, int chosen) {
    int clicked = -1;
    ImGui::PushID(id);
    for (int i = 0; i < (int)labels.size(); i++) {
        if (i)
            flow(button_width(labels[i].c_str()));
        ImGui::PushID(i);
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(i == chosen ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
        if (ImGui::Button(labels[i].c_str()) && i != chosen)
            clicked = i;
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::PopID();
    return clicked;
}
// A list that stays open, in as many columns as its widest name leaves room for, scrolling over kListRows rows, or over as
// many as a taller panel has room for: each entry a TableNextColumn and a Selectable (list_entry). End with end_list when
// it is true. `before`: room in front of a name.
inline constexpr int kListRows = 8;
// The room below everything on the panel, had its lists kListRows rows, goes to the longer ones by what they lack. Measured
// in one frame, given in the next.
inline float listRoom = 0, listLack = 0, listTaken = 0, listLacks = 0; // the last frame's two, this one's so far
inline float list_more(int rows, float line) {
    const float lack = std::max(0, rows - kListRows) * line;
    const float more = lack > 0 && listLack > 0 ? (int)(lack * std::min(1.0f, listRoom / listLack) / line + 0.01f) * line : 0; // whole rows
    listLacks += lack, listTaken += more;
    return more;
}
inline float lists_frame(float left) { // after the panel's content; left: what of its height is not used, below 0 when it scrolls. What the lists were given
    const float given = listTaken;
    listRoom = std::max(0.0f, left + given), listLack = listLacks;
    listTaken = listLacks = 0;
    return given;
}
inline bool begin_list(const char *id, float widest, int count, float before = 0) {
    const ImGuiStyle &style = ImGui::GetStyle();
    const float room = ImGui::GetContentRegionAvail().x - style.WindowPadding.x * 2 - style.ScrollbarSize;
    const int columns = std::max(1, std::min(4, (int)(room / (widest + before + style.CellPadding.x * 2 + 1))));
    const float line = (before > 0 ? ImGui::GetFrameHeight() : ImGui::GetTextLineHeight()) + style.CellPadding.y * 2;
    const int rows = std::max(1, (count + columns - 1) / columns);
    if (ImGui::BeginChild(id, ImVec2(0, std::min(rows, kListRows) * line + list_more(rows, line) + style.WindowPadding.y * 2), ImGuiChildFlags_Borders)) {
        if (ImGui::BeginTable("list", columns, ImGuiTableFlags_SizingStretchSame))
            return true;
    }
    ImGui::EndChild();
    return false;
}
inline void end_list() {
    ImGui::EndTable();
    ImGui::EndChild();
}
inline float widest(const std::vector<std::string> &names) {
    float width = 0;
    for (const std::string &name : names)
        width = std::max(width, ImGui::CalcTextSize(name.c_str()).x);
    return width;
}
inline std::string cut_to(const std::string &text, float width) { // "..." where it is cut off
    if (ImGui::CalcTextSize(text.c_str()).x <= width)
        return text;
    std::string out = text;
    while (!out.empty() && ImGui::CalcTextSize((out + "...").c_str()).x > width) {
        while (out.size() > 1 && ((unsigned char)out.back() & 0xc0) == 0x80) // a UTF-8 letter whole
            out.pop_back();
        out.pop_back();
    }
    return out + "...";
}
// A name in its place, cut off where it ends; the whole of it on hover when it is.
inline bool list_entry(const char *name, bool chosen) {
    const bool cut = ImGui::CalcTextSize(name, nullptr, true).x > ImGui::GetContentRegionAvail().x;
    const bool clicked = ImGui::Selectable(name, chosen);
    if (cut && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", std::string(name).substr(0, std::string(name).find("##")).c_str());
    show_chosen(chosen);
    return clicked;
}
// The rows of an editor, a label and its control; the labels as wide as the longest of them, in this font.
inline bool begin_rows(const char *id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingFixedFit))
        return false;
    const float longest = std::max(ImGui::CalcTextSize("Pattern strength").x, ImGui::CalcTextSize("가장자리 밴드").x);
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoClip,
                            std::max(120.0f, longest + ImGui::GetStyle().CellPadding.x * 2 + ImGui::GetStyle().IndentSpacing)); // in a section
    ImGui::TableSetupColumn("control", ImGuiTableColumnFlags_WidthStretch);
    return true;
}
inline void labeled_row(const char *label) { // the label as it is
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}
// "(?)" after a heading, with what would be a line of its own on hover.
inline void hint(const char *text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}
