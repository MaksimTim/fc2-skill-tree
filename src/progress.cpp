#include "progress.h"

#include "words.h"

#include <climits>

namespace SkillTree {

MissionKind KindOf(std::string_view id) {
    const auto has = [&](std::string_view part) { return id.find(part) != std::string_view::npos; };
    // The faction and buddy missions have a variant that betrays or subverts the plan.
    if (has("SUBVERT")) {
        return MissionKind::Subversion;
    }
    if (has("GRIN")) {
        return MissionKind::Underground;
    }
    // "A<act><kind><number>": the engine too reads the kind at positions 2 and 3.
    if (id.size() >= 4 && id[0] == 'A' && id[1] >= '1' && id[1] <= '3') {
        const std::string_view kind = id.substr(2, 2);
        if (kind == "SM") return MissionKind::Story;
        if (kind == "LM") return MissionKind::Library;
        if (kind == "BU") return MissionKind::Buddy;
        if (kind == "AS") return MissionKind::Assassination;
        if (kind == "CV") return MissionKind::Convoy;
    }
    return MissionKind::Other;
}

const char* NameOf(MissionKind kind) {
    switch (kind) {
        case MissionKind::Story: return "story";
        case MissionKind::Library: return "faction";
        case MissionKind::Buddy: return "buddy";
        case MissionKind::Assassination: return "assassination";
        case MissionKind::Convoy: return "convoy";
        case MissionKind::Underground: return "underground";
        case MissionKind::Subversion: return "subversion";
        case MissionKind::Other: break;
    }
    return "other";
}

const wchar_t* TitleOf(MissionKind kind) {
    switch (kind) {
        case MissionKind::Story: return Say(Phrase::Story);
        case MissionKind::Library: return Say(Phrase::Faction);
        case MissionKind::Buddy: return Say(Phrase::Buddy);
        case MissionKind::Assassination: return Say(Phrase::Assassination);
        case MissionKind::Convoy: return Say(Phrase::Convoy);
        case MissionKind::Underground: return Say(Phrase::Underground);
        case MissionKind::Subversion: return Say(Phrase::Subversion);
        case MissionKind::Other: break;
    }
    return Say(Phrase::Mission);
}

int XpFor(MissionKind kind) {
    switch (kind) {
        case MissionKind::Story: return 400;
        case MissionKind::Library: return 300;
        case MissionKind::Buddy: return 200;
        case MissionKind::Assassination:
        case MissionKind::Convoy:
        case MissionKind::Underground: return 150;
        case MissionKind::Subversion: return 100;
        case MissionKind::Other: break;
    }
    return 50;
}

int XpToNext(int level) { return 400 + 60 * level; }

int XpAtLevel(int level) {
    int total = 0;
    for (int each = 1; each < level; ++each) {
        total += XpToNext(each);
    }
    return total;
}

int LevelFor(int xp) {
    int level = 1;
    while (level < kMaxLevel && xp >= XpToNext(level)) {
        xp -= XpToNext(level);
        ++level;
    }
    return level;
}

int AddXp(int xp, int gain) { return xp > INT_MAX - gain ? INT_MAX : xp + gain; }

}
