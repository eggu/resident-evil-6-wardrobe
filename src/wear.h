// Wear: a costume's texture sets uPlTex{CC}{set}0_{n}.arc are its states of wear, n 0 clean and each higher n with
// more torn and dirty (_dN) maps (every set on disk surveyed 2026-12-10). Each set holds its models' materials named
// <model>_<n> and every texture they name; a texture path holds the same bytes in every set. The chosen state k is
// served under each state n the game loads: set n with every model's material taken from set k (renamed _n) where k
// has that model, plus k's textures n lacks. A model only n has (a head drawn only when damaged) keeps n's.
// Pure: tests/test_wear.cpp.
#pragma once
#include <set>
#include "outfit.h"

namespace wear {
using outfit::kMrlType;

// "<model>" of "<model>_<n>" (lower case), or empty when the path does not end in _<n>.
inline std::string model_of(const std::string &path, int n) {
    std::string low = lower(path), tail = "_" + std::to_string(n);
    if (low.size() <= tail.size() || low.compare(low.size() - tail.size(), tail.size(), tail) != 0)
        return {};
    return low.substr(0, low.size() - tail.size());
}

// Set n's archive (table `setSource`) worn as state k (table `chosenSource`).
inline std::vector<outfit::PlanEntry> plan(const std::vector<ArcEntry> &set, int n, int setSource, const std::vector<ArcEntry> &chosen, int k,
                                           int chosenSource) {
    std::map<std::string, size_t> chosenMaterials;
    for (size_t i = 0; i < chosen.size(); i++)
        if (chosen[i].type == kMrlType && !model_of(chosen[i].path, k).empty())
            chosenMaterials[model_of(chosen[i].path, k)] = i;
    std::set<std::string> have;
    for (const ArcEntry &e : set)
        if (e.type == kTexType)
            have.insert(lower(e.path));
    std::vector<outfit::PlanEntry> out;
    for (size_t i = 0; i < set.size(); i++) {
        auto c = set[i].type == kMrlType ? chosenMaterials.find(model_of(set[i].path, n)) : chosenMaterials.end();
        if (c == chosenMaterials.end()) {
            out.push_back(outfit::PlanEntry{setSource, i, set[i], {}});
            continue;
        }
        ArcEntry renamed = chosen[c->second];
        renamed.path = set[i].path;
        out.push_back(outfit::PlanEntry{chosenSource, c->second, renamed, {}});
    }
    for (size_t i = 0; i < chosen.size(); i++)
        if (chosen[i].type == kTexType && !have.count(lower(chosen[i].path)))
            out.push_back(outfit::PlanEntry{chosenSource, i, chosen[i], {}});
    return out;
}

// The INI value of a state ("0" clean, "2" ...), and back; false for anything else ("game", empty).
inline bool parse_state(const std::string &s, int &state) {
    if (s.size() != 1 || s[0] < '0' || s[0] > '9')
        return false;
    return state = s[0] - '0', true;
}

} // namespace wear
