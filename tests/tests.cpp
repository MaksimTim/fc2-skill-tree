#include "gamma.h"
#include "attribution.h"
#include "feed.h"
#include "gamefiles.h"
#include "progress.h"
#include "skills.h"
#include "words.h"

#include <vector>
#include <cstdint>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <string_view>

using namespace SkillTree;

static int g_failed = 0;
#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::printf("FAILED %d: %s\n", __LINE__, #condition);      \
            ++g_failed;                                                \
        }                                                              \
    } while (false)

static void Missions() {
    CHECK(KindOf("A1SM03") == MissionKind::Story);
    CHECK(KindOf("A2LM08") == MissionKind::Library);
    CHECK(KindOf("A1BU00") == MissionKind::Buddy);
    CHECK(KindOf("A1AS07") == MissionKind::Assassination);
    CHECK(KindOf("A1CV02") == MissionKind::Convoy);
    CHECK(KindOf("A1LM01_SUBVERT") == MissionKind::Subversion);
    CHECK(KindOf("HOUSE_CLEANING1_SUBVERT") == MissionKind::Subversion);
    CHECK(KindOf("GRIN") == MissionKind::Underground);
    CHECK(KindOf("SAVE_BUDDY") == MissionKind::Other);
    CHECK(KindOf("") == MissionKind::Other);
    CHECK(KindOf("A1") == MissionKind::Other);
}

static void Levels() {
    CHECK(LevelFor(0) == 1);
    CHECK(LevelFor(XpToNext(1) - 1) == 1);
    CHECK(LevelFor(XpToNext(1)) == 2);
    for (int level = 1; level <= kMaxLevel; ++level) {
        CHECK(LevelFor(XpAtLevel(level)) == level);
        CHECK(level == 1 || LevelFor(XpAtLevel(level) - 1) == level - 1);
    }
    CHECK(LevelFor(INT_MAX) == kMaxLevel);
    CHECK(AddXp(INT_MAX - 1, 10) == INT_MAX);
    CHECK(AddXp(5, 10) == 15);
}

static void Deaths() {
    Attribution a;
    CHECK(a.CreditsDeath(1, 0, true, 1000));
    CHECK(!a.CreditsDeath(1, 0, false, 1000));
    a.PlayerHitSoldier(1, 1000);
    CHECK(a.CreditsDeath(1, 0, false, 1000 + Attribution::kSoldierCreditMs));
    CHECK(!a.CreditsDeath(1, 0, false, 1001 + Attribution::kSoldierCreditMs));
    CHECK(!a.CreditsDeath(2, 0, false, 1000));
    // Burnt in a car the player shot.
    a.PlayerHitVehicle(7, 1000);
    CHECK(a.CreditsDeath(2, 7, false, 36'000));
    CHECK(!a.CreditsDeath(2, 8, false, 36'000));
}

static void Enemies() {
    CHECK(IsEnemy(0, "Blue_Faction.Assault_Caucasian_17"));
    CHECK(IsEnemy(1, "Faction_01.Grunt_129"));
    CHECK(IsEnemy(-1, ""));
    CHECK(!IsEnemy(2, "buddies.GRIN.GRIN_Operative"));
    CHECK(!IsEnemy(3, "buddies.Civilians.Male_Civilian"));
    CHECK(IsEnemy(3, "enemy_archetypes.Missions.Assassination_Target"));
}

static void Vehicles() {
    Attribution a;
    // Death first, wreck second, rewarded once.
    a.PlayerHitVehicle(7, 1000);
    CHECK(!a.SoldierDiedIn(7, 2000));
    CHECK(a.VehicleDestroyed(7, 3000));
    CHECK(!a.SoldierDiedIn(7, 3500));
    CHECK(!a.VehicleDestroyed(7, 4000));
    // Wreck first, then the explosion kills.
    a.PlayerHitVehicle(8, 1000);
    CHECK(!a.VehicleDestroyed(8, 1000));
    CHECK(a.SoldierDiedIn(8, 36'000));
    // An empty car, someone else's wreck, a hit long ago, no vehicle at all.
    a.PlayerHitVehicle(9, 1000);
    CHECK(!a.VehicleDestroyed(9, 1500));
    CHECK(!a.SoldierDiedIn(10, 1000));
    CHECK(!a.VehicleDestroyed(10, 1500));
    a.PlayerHitVehicle(11, 1000);
    CHECK(!a.SoldierDiedIn(11, 100'000));
    CHECK(!a.VehicleDestroyed(11, 100'000));
    CHECK(!a.SoldierDiedIn(0, 1000));
    // What is old is dropped, and a car may then count again.
    a.Forget(4000 + Attribution::kForgetMs + 100'000);
    a.PlayerHitVehicle(7, 500'000);
    CHECK(!a.VehicleDestroyed(7, 500'000));
    CHECK(a.SoldierDiedIn(7, 500'001));
}

static bool Near(float a, float b) { return std::abs(a - b) < 0.0001f; }

static void Skills() {
    Progress p;
    CHECK(PointsLeft(p) == 0);
    CHECK(ObstacleTo(p, kVitality) == Obstacle::NoPoints);
    CHECK(ObstacleTo(p, kSurgeon) == Obstacle::Locked);
    p.xp = XpAtLevel(3);
    CHECK(PointsLeft(p) == 2);
    CHECK(ObstacleTo(p, kVitality) == Obstacle::None);
    CHECK(ObstacleTo(p, kRecovery) == Obstacle::Locked);
    p.ranks[kVitality] = 1;
    CHECK(ObstacleTo(p, kRecovery) == Obstacle::None);
    CHECK(ObstacleTo(p, kVitality) == Obstacle::LowLevel);
    p.ranks[kRecovery] = 1;
    CHECK(PointsLeft(p) == 0);
    CHECK(ObstacleTo(p, kRecovery) == Obstacle::Maxed);
    CHECK(ObstacleTo(p, kSurgeon) == Obstacle::NoPoints);
    p.xp = 0;  // more spent than earned
    CHECK(PointsLeft(p) == 0);
    CHECK(ClampRank(kVitality, 99) == 2 && ClampRank(kSurgeon, -5) == 0);

    // The levels ranks open at.
    p = {};
    p.ranks[kStamina] = 1;
    p.xp = XpAtLevel(5) - 1;
    CHECK(ObstacleTo(p, kStamina) == Obstacle::LowLevel);
    p.xp = XpAtLevel(5);
    CHECK(ObstacleTo(p, kStamina) == Obstacle::None);
    p.ranks[kStamina] = 2;
    p.xp = XpAtLevel(10) - 1;
    CHECK(ObstacleTo(p, kStamina) == Obstacle::LowLevel);
    p.xp = XpAtLevel(10);
    CHECK(ObstacleTo(p, kStamina) == Obstacle::None);
    CHECK(LevelNeeded(kSecondWind, 1) == 10 && LevelNeeded(kRecovery, 1) == 1);

    // The tree itself: every skill can be reached, and all of it takes more points than there are.
    int ranks = 0;
    for (int skill = 0; skill < kSkillCount; ++skill) {
        const SkillInfo& info = InfoOf(skill);
        ranks += info.ranks;
        CHECK(info.ranks >= 1 && info.ranks <= kMaxRanks);
        CHECK(info.needs < skill);
        for (int i = 0; i < kMaxRanks; ++i) {
            for (int language = 0; language < kLanguageCount; ++language) {
                Speak(static_cast<Language>(language));
                CHECK(WordsOf(skill).skill == skill && WordsOf(skill).name != nullptr);
                CHECK((WordsOf(skill).effects[i] != nullptr) == (i < info.ranks));
            }
        }
        for (int other = 0; other < skill; ++other) {
            CHECK(std::string_view(info.key) != InfoOf(other).key);
        }
    }
    CHECK(ranks == 47);
    // A save from before a skill was put between two others: what is learnt behind it goes on working.
    Progress old;
    old.xp = XpAtLevel(kMaxLevel);
    old.ranks[kButcher] = 1;
    CHECK(old.ranks[kFury] == 0 && EffectsOf(old).macheteBars == 1);
    CHECK(PointsLeft(old) == kMaxLevel - 2 && ObstacleTo(old, kButcher) == Obstacle::Locked);
    old.ranks[kFury] = 1;
    CHECK(ObstacleTo(old, kButcher) == Obstacle::None);
    CHECK(LanguageOf("Russian") == kRussian && LanguageOf("russian") == kRussian);
    CHECK(LanguageOf("english") == kEnglish && LanguageOf("french") == kEnglish && LanguageOf("") == kEnglish);
    Speak(kEnglish);
    CHECK(Say(Phrase::Rank, {L"1", L"{}"}) == L"Rank 1 of {}" && Say(Phrase::Rank, {L"{}", L"3"}) == L"Rank {} of 3");
    Speak(kRussian);
    CHECK(Say(Phrase::Rank, {L"1", L"3"}) == L"Ранг 1 из 3");
    // Saves made before the tree grew.
    CHECK(std::string_view(InfoOf(kVitality).key) == "SkillTree.Vitality");
    CHECK(std::string_view(InfoOf(kRecovery).key) == "SkillTree.Recovery");
    CHECK(std::string_view(InfoOf(kSurgeon).key) == "SkillTree.Surgeon");
}

static void WhatSkillsDo() {
    const Effects none = EffectsOf({});
    CHECK(none.damage == 1.0f && none.burn == 1.0f && none.blast == 1.0f && none.fall == 1.0f && none.moving == 1.0f);
    CHECK(none.regenDelay == 1.0f && none.surgeryBars == 0.0f && !none.secondWind);
    CHECK(none.staminaDrain == 1.0f && none.staminaGain == 1.0f && none.jump == 1.0f && none.killStamina == 0.0f);
    CHECK(none.headshotRefill == 0.0f && none.macheteBars == 0 && none.scoutXp == 1.0f);
    CHECK(VisibilityShare(none, true, 100.0f) == 1.0f);
    CHECK(none.malaria == 1.0f && none.swim == 1.0f && none.creep == 1.0f && none.fury == 1.0f && none.wear == 1.0f && none.luck == 0.0f);

    Progress p;
    p.ranks.fill(99);  // a spoilt save
    const Effects all = EffectsOf(p);
    CHECK(Near(all.damage, 0.84f) && Near(all.burn, 0.4f) && Near(all.blast, 0.7f) && Near(all.fall, 0.4f));
    CHECK(Near(all.moving, 0.65f) && Near(all.regenDelay, 0.6f) && all.surgeryBars == 2.0f && all.secondWind);
    CHECK(Near(all.staminaDrain, 0.55f) && Near(all.staminaGain, 1.5f) && Near(all.jump, 1.4f));
    CHECK(Near(all.killStamina, 0.45f) && all.headshotRefill == 1.0f && all.macheteBars == 2);
    CHECK(Near(all.scoutXp, 1.5f) && all.macheteKills && all.selfReliant);
    CHECK(Near(all.malaria, 0.5f) && Near(all.swim, 1.3f) && Near(all.creep, 1.4f) && Near(all.fury, 0.6f) && Near(all.wear, 0.6f) && Near(all.luck, 0.6f));
    CHECK(Near(VisibilityShare(all, false, 50.0f), 0.7f) && Near(VisibilityShare(all, true, 50.0f), 0.49f));
    // At ten metres a soldier at ease, who needs 0.75, does not make out a crouching player.
    CHECK(VisibilityShare(all, true, 10.0f) < 0.75f && Near(VisibilityShare(all, true, 15.0f), 0.49f));
    CHECK(VisibilityShare(all, true, 3.0f) == 1.0f);
    CHECK(CreepSpeed(none, 2.5f) == 2.5f && Near(CreepSpeed(all, 2.5f), 3.5f) && Near(CreepSpeed(all, 1.25f), 1.75f));
    CHECK(Near(CreepSpeed(all, 3.0f), 3.5f) && CreepSpeed(all, 6.0f) == 6.0f && CreepSpeed(all, 0.0f) == 0.0f);
    CHECK(HearsSteps(none, false, 6.9f) && HearsSteps(none, true, 9.0f));  // the game's own say
    CHECK(HearsSteps(all, false, 0.9f) && !HearsSteps(all, false, 1.1f) && !HearsSteps(all, true, 0.1f));
    Progress first;
    first.ranks[kUnseen] = first.ranks[kShadow] = 1;
    CHECK(HearsSteps(EffectsOf(first), false, 4.9f) && !HearsSteps(EffectsOf(first), false, 5.1f));
    CHECK(HearsSteps(EffectsOf(first), true, 2.4f) && !HearsSteps(EffectsOf(first), true, 2.6f));

    CHECK(Near(RefillBar(50.0f, 20.0f, 100.0f, 0.5f), 55.0f) && Near(RefillBar(50.0f, 20.0f, 100.0f, 1.0f), 60.0f));
    CHECK(RefillBar(60.0f, 20.0f, 100.0f, 1.0f) == 60.0f && RefillBar(0.0f, 20.0f, 100.0f, 1.0f) == 0.0f);
}

static void Glimpses() {
    Sight sight;
    CHECK(HoldBack(sight, 1.0f, true, 0, 1000) == 1.0f && HoldBack(sight, 0.75f, true, 2000, 1000) == 0.75f);
    CHECK(sight.last == 0);  // too little to be made out by spends nothing
    // Nor does creeping up from behind, but he is not to know the player the moment he turns.
    for (uint64_t now = 1000; now < 60'000; now += 100) {
        CHECK(HoldBack(sight, 1.0f, false, 2000, now) < 0.75f);
    }
    for (uint64_t now = 60'000; now < 62'000; now += 100) {
        CHECK(HoldBack(sight, 1.0f, true, 2000, now) < 0.75f);
    }
    CHECK(HoldBack(sight, 1.0f, true, 2000, 62'000) == 1.0f);
    CHECK(HoldBack(sight, 1.0f, false, 2000, 66'000) == 1.0f);    // a short look away brings nothing back
    CHECK(HoldBack(sight, 1.0f, false, 2000, 67'100) < 0.75f);    // a while does
    CHECK(HoldBack(sight, 1.0f, true, 2000, 67'200) < 0.75f && sight.spentMs == 0);
    CHECK(HoldBack(sight, 1.0f, true, 2000, 70'200) < 0.75f && sight.spentMs == 500);  // a gap is no look
    CHECK(EffectsOf({}).graceMs == 0);
    // Killing quietly is a skill of its own, and does nothing else.
    Progress p;
    p.ranks.fill(kMaxRanks);
    p.ranks[kSilentKill] = 0;
    CHECK(!EffectsOf(p).macheteKills && !EffectsOf(p).selfReliant && EffectsOf(p).macheteBars == 2);
    Progress silent;
    silent.ranks[kSilentKill] = 1;
    CHECK(EffectsOf(silent).macheteKills && EffectsOf(silent).selfReliant && EffectsOf(silent).macheteBars == 0);
    CHECK(InfoOf(kSilentKill).needs == kShadow && LevelNeeded(kSilentKill, 1) == 10);
}

static void Luck() {
    for (const float chance : {0.0f, 0.3f, 0.6f}) {
        int lucky = 0;
        int two = 0;
        for (uint64_t id = 0; id < 20000; ++id) {
            const int extra = ExtraDiamonds(chance, 12345, 13084632538872297984u + id);
            CHECK(extra >= 0 && extra <= 2);
            CHECK(extra == ExtraDiamonds(chance, 12345, 13084632538872297984u + id));
            CHECK(ExtraDiamonds(0.6f, 12345, 13084632538872297984u + id) == extra || extra == 0);
            lucky += extra > 0;
            two += extra == 2;
        }
        CHECK(std::abs(lucky / 20000.0f - chance) < 0.02f);
        CHECK(std::abs(two - lucky / 2) < 400);
    }
    int differ = 0;
    for (uint64_t id = 0; id < 100; ++id) {
        differ += ExtraDiamonds(0.6f, 1, id) != ExtraDiamonds(0.6f, 2, id);
    }
    CHECK(differ > 20);  // another save, other cases
}

// What the monitor shows of `level` through a ramp.
static int Shown(const Gamma::Ramp& ramp, int channel, int level) { return (ramp[channel][level] + 128) / 257; }

static void Colours() {
    Gamma::Ramp plain;
    Gamma::Ramp lifted;
    for (int channel = 0; channel < 3; ++channel) {
        for (int level = 0; level < 256; ++level) {
            plain[channel][level] = static_cast<uint16_t>(level * 257);
            const double out = std::pow(level / 255.0, 1 / 1.28) * 1.06;
            lifted[channel][level] = static_cast<uint16_t>(std::min(out, 1.0) * 65535);
        }
    }
    const std::vector<uint32_t> panel{0xF5171410, 0xF5171410, 0xFFE2A842, 0x00000000, 0x80402010};
    auto pixels = panel;
    Gamma::Apply(pixels, Gamma::Undo(plain));
    CHECK(pixels == panel);

    const Gamma::Table undo = Gamma::Undo(lifted);
    CHECK(Shown(lifted, 0, 24) > 38);  // the trouble itself
    for (int level = 0; level < 256; ++level) {
        CHECK(std::abs(Shown(lifted, 0, undo[0][level]) - level) <= 2);
    }
    Gamma::Apply(pixels, undo);
    CHECK(pixels[3] == 0 && pixels[0] >> 24 == 0xF5 && pixels[4] >> 24 == 0x80);
    CHECK((pixels[0] >> 16 & 0xFF) < 0x17 && (pixels[2] >> 16 & 0xFF) < 0xE2);
    CHECK(Gamma::Undo(Gamma::Ramp{})[1][77] == 77);  // no ramp at all
}

static void Messages() {
    Feed f;
    f.Add(L"a", 10, 1000);
    f.Add(L"a", 15, 2000);
    CHECK((f.Lines() == std::vector<FeedLine>{{f.Lines()[0].label, 25, 2}}));
    f.Add(L"b", 50, 3000);
    CHECK(f.Lines().size() == 2 && f.Lines()[0].xp == 50);
    CHECK(f.Alphas(3000)[0] == 1.0f && f.Alphas(2000 + Feed::kShownMs - 70)[1] < 0.2f);
    f.Forget(2000 + Feed::kShownMs);  // the second "a" kept its line up until now
    CHECK(f.Lines().size() == 1 && f.Lines()[0].xp == 50);
    const wchar_t* const labels[] = {L"1", L"2", L"3", L"4", L"5", L"6", L"7"};
    for (const wchar_t* label : labels) {
        f.Add(label, 1, 4000);
    }
    CHECK(f.Lines().size() == kFeedLines && f.Lines()[0].label == labels[6]);
}

static void Files() {
    using GameFiles::Bytes;
    CHECK(GameFiles::PathKey("ui/textures/common/Hardcore.xbt") == 0xD580E9A0);
    // Four letters as they are, the same four again, and the end.
    const Bytes packed{21, 'a', 'b', 'c', 'd', 0x6C, 0, 0x11, 0, 0};
    const Bytes whole{'a', 'b', 'c', 'd', 'a', 'b', 'c', 'd'};
    CHECK(GameFiles::Unpack(packed, 8) == whole);
    CHECK(GameFiles::Unpack(packed, 7).empty() && GameFiles::Unpack(packed, 9).empty());
    CHECK(GameFiles::Unpack({}, 8).empty());
    for (size_t length = 0; length < packed.size(); ++length) {
        CHECK(GameFiles::Unpack(Bytes(packed.begin(), packed.begin() + length), 8).empty());
    }
    // Damaged data is refused or comes out the right size, and nothing worse.
    uint32_t random = 1;
    for (int i = 0; i < 200'000; ++i) {
        Bytes damaged(24);
        for (uint8_t& byte : damaged) {
            random = random * 1664525 + 1013904223;
            byte = static_cast<uint8_t>(random >> 24);
        }
        const size_t size = GameFiles::Unpack(damaged, 64).size();
        CHECK(size == 0 || size == 64);
    }

    // A texture of one block: a header of 12 bytes, that of a DDS, then red over blue.
    Bytes texture(12 + 128 + 8);
    const auto put = [&](size_t at, uint32_t value) {
        for (int i = 0; i < 4; ++i) {
            texture[at + i] = static_cast<uint8_t>(value >> 8 * i);
        }
    };
    put(0, 0x00584254);
    put(8, 12);
    put(12, 0x20534444);
    put(12 + 12, 4);
    put(12 + 16, 4);
    put(12 + 84, 0x31545844);
    put(12 + 128, 0x001FF800);
    put(12 + 132, 0x55550000);
    const Image image = GameFiles::Decode(texture);
    CHECK(image.width == 4 && image.height == 4 && image.pixels.size() == 16);
    CHECK(image.pixels.size() == 16 && image.pixels[0] == 0xFFFF0000 && image.pixels[15] == 0xFF0000FF);
    texture.pop_back();
    CHECK(GameFiles::Decode(texture).pixels.empty() && GameFiles::Decode({}).pixels.empty());
    CHECK(GameFiles::Read("no such folder", {"a", "b"}) == std::vector<Bytes>(2));
}

int main() {
    Files();
    Missions();
    Levels();
    Deaths();
    Enemies();
    Vehicles();
    Skills();
    WhatSkillsDo();
    Glimpses();
    Luck();
    Colours();
    Messages();
    std::printf(g_failed == 0 ? "all tests passed; level %d takes %d XP\n" : "%d failed (%d)\n",
                g_failed == 0 ? kMaxLevel : g_failed, XpAtLevel(kMaxLevel));
    return g_failed == 0 ? 0 : 1;
}
