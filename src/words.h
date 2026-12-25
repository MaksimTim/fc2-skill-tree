// Everything the player reads, in every language there is. No engine code.
//
// A new language: a value of Language, its column in kPhrases and its row of kSkillWords in words.cpp,
// and its name among the choices of the setting in main.cpp. The tests check that nothing is missing.
#pragma once

#include "skills.h"

#include <initializer_list>
#include <string>
#include <string_view>

namespace SkillTree {

enum Language { kEnglish, kRussian, kLanguageCount };

// Any thread.
void Speak(Language language);
Language Spoken();
// The one to speak in a game of this language, which the engine names in English.
Language LanguageOf(std::string_view gameLanguage);

enum class Phrase {
    // The skill screen. {} stands for a number or a name.
    Title, Level, ToNext, LastLevel, Points, Survival, Movement, Combat, Scouting,
    Rank, FromLevel, Learn, Learnt, First, Available, NoPoints, Keys,
    NewLevel, OpenWith,
    // What brings experience, and what else is told of.
    Kill, Headshot, MacheteKill, RunOver, Burnt, VehicleWithEnemies, DiamondCase, Outpost, SafeHouse, BuddyFavour,
    Story, Faction, Buddy, Assassination, Convoy, Underground, Subversion, Mission,
    OneMoreDiamond, TwoMoreDiamonds, SecondWind,
    Count
};

// These last as long as the program.
const wchar_t* Say(Phrase phrase);
// With each {} filled in, in order.
std::wstring Say(Phrase phrase, std::initializer_list<std::wstring> parts);

struct SkillWords {
    Skill skill;
    const wchar_t* name;
    const wchar_t* about;
    const wchar_t* effects[kMaxRanks];  // of each rank
};
const SkillWords& WordsOf(int skill);

}
