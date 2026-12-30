// Skill Tree: earns experience for the player's deeds, keeps it in the savegame, and lets the player
// spend the points of new levels on skills.
//
// The hooks only note what happened; the experience is added once a frame, on the game thread.
#include "alarm.h"
#include "orders.h"
#include "art.h"
#include "attribution.h"
#include "body.h"
#include "engine.h"
#include "health.h"
#include "progress.h"
#include "screen.h"
#include "skills.h"
#include "sound.h"
#include "tally.h"
#include "verbose.h"
#include "words.h"

#include <windows.h>

#include <intrin.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
    using namespace SkillTree;

    // Keys on the player's entity, which the game saves.
    constexpr char kXpKey[] = "SkillTree.XP";
    constexpr char kOutpostsKey[] = "SkillTree.OutpostsCounted";
    constexpr char kLuckSeedKey[] = "SkillTree.LuckSeed";  // drawn as Luck is learnt

    constexpr uint64_t kForgetEveryMs = 60'000;
    constexpr uint64_t kBurnLastsMs = 30'000;
    constexpr uint64_t kLeftVehicleMs = 10'000;  // a car the player has jumped out of still rolls
    constexpr float kFinishingReach = 3.0f;  // metres
    // For the log: who dies this soon after a wreck and this near it without having sat in it.
    constexpr uint64_t kBesideWreckMs = 2'000;
    constexpr float kBesideWreckReach = 4.0f;  // metres
    // Debris has no owner: it is taken for that of the player's wreck this soon after it and this near it.
    constexpr uint64_t kDebrisMs = 3'000;
    constexpr float kDebrisReach = 30.0f;  // metres
    constexpr int kMostCuts = 8;
    constexpr char kDebrisName[] = "SpawnedPhysEntity";
    constexpr size_t kDamageHealthSlot = 0xC0 / sizeof(void*);  // in the class of a soldier's counters

    struct Gain {
        int xp;
        const wchar_t* label;  // for the player, from Say
        std::string why;       // for the log
        int outposts = 0;  // the game's count of scouted outposts, for an outpost's gain
        bool scouting = false;  // an outpost, a safe house or a diamond case
        bool kill = false;
        bool headshot = false;
        bool machete = false;
    };

    // Vehicle damage may come from a physics thread, so all of this is behind the lock.
    std::mutex g_lock;
    std::vector<Gain> g_gains;
    Attribution g_attribution;
    std::unordered_map<uint64_t, uint64_t> g_burns;  // when each soldier was last burnt

    // The vehicle the player destroyed last.
    struct Wreck {
        uint64_t id = 0;
        uint64_t at = 0;
        std::array<float, 3> place{};
    };
    Wreck g_wreck;

    // The player as of the last frame: compared with, never followed.
    std::atomic<void*> g_player{nullptr};
    // The vehicle the player sat in as of the last frame, or 0.
    std::atomic<uint64_t> g_playerVehicle{0};
    // The one the player last sat in, and when.
    std::atomic<uint64_t> g_lastVehicle{0};
    std::atomic<uint64_t> g_lastVehicleAt{0};
    // What to speak: the game's own language, or a Language and one.
    constexpr const char* kLanguages[] = {"Auto", "English", "Russian"};
    static_assert(std::size(kLanguages) == kLanguageCount + 1);
    std::atomic<int> g_languageChoice{0};
    // For the diamond cases; the game thread's own.
    float g_luck = 0.0f;
    int g_extraDiamonds = 0;  // found and not yet told of
    std::atomic<DWORD> g_gameThread{0};

    // The component DamageHealth is working on, whose death it reports itself.
    thread_local const void* g_damaged = nullptr;

    // Whether its class has the soldiers' DamageHealth.
    bool IsSoldier(const void* counters) {
        const auto* methods = Engine::Read<const uintptr_t*>(counters, 0);
        return methods != nullptr && methods[kDamageHealthSlot] == Engine::SoldierDamage.address();
    }

    std::array<float, 3> PlaceOf(const void* entity) {
        return {Engine::Read<float>(entity, Engine::kEntityPosition),
                Engine::Read<float>(entity, Engine::kEntityPosition + 4),
                Engine::Read<float>(entity, Engine::kEntityPosition + 8)};
    }

    // The vehicle the player has destroyed this lately and this near the soldier, or 0. Under the lock.
    uint64_t WreckBeside(const void* soldier, uint64_t now, uint64_t within, float reach) {
        if (g_wreck.id == 0 || soldier == nullptr || now - g_wreck.at > within) {
            return 0;
        }
        const auto place = PlaceOf(soldier);
        const float distance = std::hypot(place[0] - g_wreck.place[0], place[1] - g_wreck.place[1],
                                          place[2] - g_wreck.place[2]);
        return distance <= reach ? g_wreck.id : 0;
    }

    Engine::UpdateFn g_originalUpdate = nullptr;
    Engine::StimFn g_originalSoldierDamage = nullptr;
    Engine::SetCounterFn g_originalSetCounter = nullptr;
    Engine::MayGoDownFn g_originalMayGoDown = nullptr;
    std::atomic<bool> g_macheteKills{false};
    Engine::GivePickupFn g_originalGiveDiamonds = nullptr;
    Engine::StimFn g_originalVehicleStim = nullptr;
    Engine::DamageFn g_originalVehicleDamage = nullptr;

    bool IsPlayer(const void* entity) { return entity != nullptr && entity == g_player.load(); }

    void Earn(Gain gain) {
        const std::scoped_lock guard(g_lock);
        g_gains.push_back(std::move(gain));
    }

    void Earn(int xp, const wchar_t* label, std::string why) { Earn(Gain{xp, label, std::move(why)}); }

    // What a hit was, for the soldier it may have killed.
    struct Hit {
        bool byPlayer = false;
        bool runOver = false;
        bool headshot = false;
        bool machete = false;
        bool debris = false;
        uint64_t sender = 0;  // a vehicle, when it burnt or blew him up
        std::string details;  // for the log
    };

    Hit ReadHit(const void* stim) {
        void* sender = Engine::Sender(stim);
        // An explosion may name nobody to blame, only what sent it.
        void* instigator = Engine::Instigator(stim);
        const bool unblamed = instigator == nullptr;
        if (unblamed) {
            instigator = sender;
        }
        // Whoever is run over is blamed on the vehicle, not on its driver.
        const uint64_t lastVehicle = g_lastVehicle;
        Hit hit;
        hit.sender = Engine::IdOf(sender);
        hit.runOver = lastVehicle != 0 && Engine::IdOf(instigator) == lastVehicle &&
                      GetTickCount64() - g_lastVehicleAt <= kLeftVehicleMs;
        hit.headshot = !hit.runOver && Engine::IsHeadshot(stim);
        // Nobody else goes at a soldier with a machete.
        hit.machete = Engine::StimDetail(stim) == Engine::kMachete;
        hit.byPlayer = IsPlayer(instigator) || hit.runOver || hit.machete;
        hit.debris = !hit.byPlayer && Engine::StimType(stim) == Engine::kCrush &&
                     Engine::EntityName(sender) == kDebrisName;
        if (g_verbose) {
            char tail[64];
            std::snprintf(tail, sizeof tail, "', damage type %d, detail %08X", Engine::StimType(stim),
                          Engine::StimDetail(stim));
            hit.details = "blamed on '" + (unblamed ? "nobody" : Engine::EntityName(instigator)) + "', sent by '" +
                          Engine::EntityName(sender) + tail;
        }
        return hit;
    }

    void SoldierDied(void* soldier, uint64_t vehicle, const Hit& hit) {
        const std::string name = Engine::EntityName(soldier);
        const int army = Engine::ArmyOf(soldier);
        if (!IsEnemy(army, name)) {
            if (g_verbose) {
                FCSE::Logf("no XP: '%s' was no enemy, army %d", name.c_str(), army);
            }
            return;
        }

        const uint64_t id = Engine::IdOf(soldier);
        const uint64_t now = GetTickCount64();
        bool credited = false;
        bool wrecked = false;
        bool burnt = false;
        uint64_t beside = 0;
        {
            const std::scoped_lock guard(g_lock);
            beside = vehicle == 0 ? WreckBeside(soldier, now, kBesideWreckMs, kBesideWreckReach) : 0;
            credited = g_attribution.CreditsDeath(id, vehicle, hit.byPlayer, now) ||
                       g_attribution.IsPlayersWork(hit.sender, now) ||
                       (hit.debris && WreckBeside(soldier, now, kDebrisMs, kDebrisReach) != 0);
            wrecked = g_attribution.SoldierDiedIn(vehicle, now);
            const auto burn = g_burns.find(id);
            burnt = burn != g_burns.end() && now - burn->second <= kBurnLastsMs;
        }

        if (beside != 0 && g_verbose) {
            FCSE::Logf("'%s' died beside vehicle %llu and did not sit in it", name.c_str(), beside);
        }
        if (credited) {
            Alarm::Killed(soldier);
            const bool machete = hit.byPlayer && hit.machete;
            const bool head = hit.byPlayer && hit.headshot;
            burnt = burnt && !hit.byPlayer && !machete;
            Gain gain{kXpKill + (machete ? kXpMacheteBonus : head ? kXpHeadshotBonus : 0),
                 machete       ? Say(Phrase::MacheteKill)
                 : head        ? Say(Phrase::Headshot)
                 : hit.runOver ? Say(Phrase::RunOver)
                 : burnt       ? Say(Phrase::Burnt)
                               : Say(Phrase::Kill),
                 std::string(machete ? "machete kill" : head ? "headshot kill" : hit.runOver ? "run over" : burnt ? "burnt" : "kill") +
                     (vehicle != 0 ? " in a vehicle: " : ": ") + name + ", army " + std::to_string(army)};
            gain.kill = true;
            gain.headshot = head;
            gain.machete = machete;
            Earn(std::move(gain));
            if (g_verbose && (!hit.byPlayer || hit.machete)) {
                FCSE::Logf("credited: %s", hit.details.c_str());
            }
        } else if (g_verbose) {
            FCSE::Logf("no XP: '%s' died in vehicle %llu, %s%s, %.0f m from the player, who left a vehicle %llu ms ago",
                       name.c_str(), vehicle, hit.details.c_str(), burnt ? ", was on fire" : "",
                       GetCurrentThreadId() == g_gameThread ? Engine::DistanceBetween(soldier, g_player) : -1.0f,
                       now - g_lastVehicleAt);
        }
        if (wrecked) {
            Earn(kXpVehicleWithEnemies, Say(Phrase::VehicleWithEnemies), "vehicle destroyed with enemies in it");
        }
    }

    // A soldier who may not go down dies of the hit instead.
    bool __fastcall MayGoDownDetour(void* counters, void* unused, const void* stim, float damage) {
        if (g_macheteKills && stim != nullptr && Engine::StimDetail(stim) == Engine::kMachete) {
            return false;
        }
        return g_originalMayGoDown(counters, unused, stim, damage);
    }

    void __fastcall SoldierDamageDetour(void* counters, void* unused, const void* stim) {
        const float before = Engine::SoldierHealth(counters);
        if (stim == nullptr || before <= 0.0f || g_player.load() == nullptr) {
            g_originalSoldierDamage(counters, unused, stim);
            return;
        }

        // Read first: the hit may throw him out of the car, and the stim is the engine's afterwards.
        void* soldier = Engine::EntityOf(counters);
        const uint64_t id = Engine::IdOf(soldier);
        const uint64_t vehicle = Engine::VehicleOf(soldier);
        const int type = Engine::StimType(stim);
        const Hit hit = ReadHit(stim);

        const uint64_t now = GetTickCount64();
        bool caughtFire = false;
        {
            const std::scoped_lock guard(g_lock);
            if (hit.byPlayer || g_attribution.IsPlayersWork(hit.sender, now)) {
                g_attribution.PlayerHitSoldier(id, now);
            }
            if (type == Engine::kBurn) {
                caughtFire = g_burns.insert_or_assign(id, now).second;
            }
        }
        if (caughtFire && g_verbose) {
            FCSE::Logf("on fire: '%s', %s%s", Engine::EntityName(soldier).c_str(), hit.details.c_str(),
                       hit.byPlayer ? " (the player)" : "");
        }

        const void* mind = Engine::AgentOf(soldier);
        const bool unaware = mind != nullptr && Engine::Read<int>(mind, Engine::kMindState) <= Engine::kMindAlerted;

        const void* outer = std::exchange(g_damaged, counters);
        g_originalSoldierDamage(counters, unused, stim);
        if (hit.machete && g_verbose) {
            FCSE::Logf("machete: '%s', %s, health %.0f, %.0f after the cut", Engine::EntityName(soldier).c_str(),
                       unaware ? "unaware" : "fighting", before, Engine::SoldierHealth(counters));
        }
        if (hit.machete && unaware && g_macheteKills) {
            // The game's own cut again, until it is enough.
            for (int more = 0; more < kMostCuts && Engine::SoldierHealth(counters) > 0.0f; ++more) {
                g_originalSoldierDamage(counters, unused, stim);
            }
        }
        g_damaged = outer;

        if (Engine::SoldierHealth(counters) <= 0.0f) {
            SoldierDied(soldier, vehicle, hit);
        } else {
            Orders::Learnt(mind);
        }
    }

    // A soldier on fire is left alive by the hit and finished off later by a timer or an animation, past
    // DamageHealth; so are some others. Every way ends in this setter, which all counters share.
    void __fastcall SetCounterDetour(void* counter, void* unused, float value, uint32_t idLow, uint32_t idHigh,
                                     const uint32_t* tag) {
        if (!Health::Adjust(g_player, counter, value)) {
            return;
        }
        // The machete's blow at a soldier on his feet does no damage: it sets the little health he is left on
        // the ground with, past DamageHealth.
        bool cutDown = false;
        if (tag != nullptr && *tag == Engine::kMachete && value > 0.0f && Engine::CounterValue(counter) > 0.0f &&
            GetCurrentThreadId() == g_gameThread) {
            void* owner = Engine::HealthOwner(counter);
            void* victim = owner != nullptr && IsSoldier(owner) ? Engine::EntityOf(owner) : nullptr;
            const float distance = victim != nullptr ? Engine::DistanceBetween(victim, g_player) : -1.0f;
            cutDown = g_macheteKills && distance >= 0.0f && distance <= kFinishingReach;
            if (g_verbose) {
                FCSE::Logf("machete blow%s: '%s' was to be left with %.0f of %.0f, %.1f m from the player: %s",
                           owner == nullptr ? " at no health of a counters component" : victim == nullptr ? " at no soldier" : "",
                           Engine::EntityName(victim).c_str(), value, Engine::CounterValue(counter), distance,
                           cutDown ? "killed" : "let be");
            }
            if (cutDown) {
                value = 0.0f;
                Tally::Worked(kSilentKill);
            }
        }
        void* soldier = nullptr;
        bool finishedOff = false;
        uint64_t vehicle = 0;
        if (value <= 0.0f && Engine::CounterValue(counter) > 0.0f && g_player.load() != nullptr) {
            void* owner = Engine::HealthOwner(counter);
            finishedOff = cutDown || (tag != nullptr && *tag == Engine::kFinishedOff);
            if (owner != nullptr && owner != g_damaged && (finishedOff || IsSoldier(owner)) &&
                !IsPlayer(Engine::EntityOf(owner))) {
                soldier = Engine::EntityOf(owner);
                vehicle = Engine::VehicleOf(soldier);
            }
        }
        g_originalSetCounter(counter, unused, value, idLow, idHigh, tag);
        if (soldier != nullptr && Engine::CounterValue(counter) <= 0.0f) {
            Hit hit;
            hit.details = "not by a hit";
            if (GetCurrentThreadId() == g_gameThread) {
                void* player = g_player;
                const float distance = Engine::DistanceBetween(soldier, player);
                if (finishedOff) {
                    // The killer's id comes along, but the game puts the soldier's own when it has lost him.
                    const uint64_t killer = static_cast<uint64_t>(idHigh) << 32 | idLow;
                    hit.machete = true;
                    hit.byPlayer = killer == Engine::IdOf(player) ||
                                   (distance >= 0.0f && distance <= kFinishingReach);
                }
                char text[96];
                std::snprintf(text, sizeof text, ", tag %08X, set by %llu, %.1f m from the player, by",
                              tag != nullptr ? *tag : 0, static_cast<uint64_t>(idHigh) << 32 | idLow, distance);
                hit.details += text + Engine::CallersInGame(_AddressOfReturnAddress());
            }
            SoldierDied(soldier, vehicle, hit);
        }
    }

    void __fastcall VehicleStimDetour(void* physics, void* unused, const void* stim) {
        void* instigator = stim != nullptr ? Engine::Instigator(stim) : nullptr;
        if (stim != nullptr && IsPlayer(instigator != nullptr ? instigator : Engine::Sender(stim))) {
            const uint64_t id = Engine::IdOf(Engine::EntityOf(physics));
            const std::scoped_lock guard(g_lock);
            g_attribution.PlayerHitVehicle(id, GetTickCount64());
        }
        g_originalVehicleStim(physics, unused, stim);
    }

    void __fastcall VehicleDamageDetour(void* physics, void* unused, float damage) {
        const float before = Engine::VehicleHealth(physics);
        g_originalVehicleDamage(physics, unused, damage);
        if (before <= 0.0f || Engine::VehicleHealth(physics) > 0.0f) {
            return;
        }

        void* entity = Engine::EntityOf(physics);
        const uint64_t id = Engine::IdOf(entity);
        const uint64_t now = GetTickCount64();
        bool rewarded = false;
        bool byPlayer = false;
        {
            const std::scoped_lock guard(g_lock);
            byPlayer = g_attribution.IsPlayersWork(id, now);
            rewarded = g_attribution.VehicleDestroyed(id, now);
            if (byPlayer && entity != nullptr) {
                g_wreck = {id, now, PlaceOf(entity)};
            }
        }
        if (rewarded) {
            Earn(kXpVehicleWithEnemies, Say(Phrase::VehicleWithEnemies), "vehicle destroyed with enemies in it");
        } else if (g_verbose) {
            FCSE::Logf("vehicle %llu broke down, %s", id, byPlayer ? "hit by the player" : "not hit by the player");
        }
    }

    // The arguments of a function entered at a mid-hook start past its return address.
    template <class T>
    T Argument(const FCSE_MidHookContext* ctx, int index) {
        return *reinterpret_cast<const T*>(ctx->esp + 4 + 4 * index);
    }

    void OnMissionCompleted(FCSE_MidHookContext* ctx) {
        const std::string id = Engine::StringAt(ctx->esp + 4);
        const MissionKind kind = KindOf(id);
        Earn(XpFor(kind), TitleOf(kind), std::string("mission (") + NameOf(kind) + "): " + id);
    }

    // The buddies' side quests do not go through MissionCompleted.
    void OnBuddyFavour(FCSE_MidHookContext*) { Earn(kXpBuddyFavour, Say(Phrase::BuddyFavour), "buddy side quest"); }

    void OnDiamondCase(FCSE_MidHookContext* ctx) {
        if (g_verbose) {
            FCSE::Logf("diamond case: argument %d", Argument<int>(ctx, 0));
        }
        Gain gain{kXpDiamondCase, Say(Phrase::DiamondCase), "diamond case"};
        gain.scouting = true;
        Earn(std::move(gain));
    }

    void OnOutpostScouted(FCSE_MidHookContext* ctx) {
        const int count = Argument<int>(ctx, 1);
        Gain gain{kXpOutpostScouted, Say(Phrase::Outpost), "outpost scouted, number " + std::to_string(count), count};
        gain.scouting = true;
        Earn(std::move(gain));
    }

    void OnUnlockSafeHouse(FCSE_MidHookContext* ctx) {
        if (Engine::Read<uint8_t>(reinterpret_cast<const void*>(ctx->ecx), Engine::kSafeHouseLocked) != 0) {
            Gain gain{kXpSafeHouse, Say(Phrase::SafeHouse), "safe house opened"};
            gain.scouting = true;
            Earn(std::move(gain));
        }
    }

    int ReadInt(void* entity, const char* key) {
        int32_t value = 0;
        return FCSE::ApiPointer()->EntityData->GetInt(entity, key, &value) ? value : 0;
    }

    void __fastcall GiveDiamondsDetour(uint8_t* pickup, void* unused, void* holder) {
        void* player = g_player;
        uint8_t& diamonds = pickup[Engine::kCaseDiamonds];
        const uint8_t before = diamonds;
        int extra = 0;
        if (player != nullptr && Engine::HeldEntity(holder) == player) {
            const uint64_t id = Engine::IdOf(Engine::EntityOf(pickup));
            extra = ExtraDiamonds(g_luck, static_cast<uint32_t>(ReadInt(player, kLuckSeedKey)), id);
            FCSE::Logf("diamond case %llu: %d in it, %d more by luck (chance %.0f%%)", id, before, extra,
                       g_luck * 100.0f);
        }
        diamonds = static_cast<uint8_t>(before + extra);
        g_originalGiveDiamonds(pickup, unused, holder);
        diamonds = before;
        g_extraDiamonds += extra;
        if (extra > 0) {
            Tally::Worked(kLuck);
        }
    }

    // The save is the only copy of the progress, so loading an older one takes it back by itself.
    void Apply(void* player, const Gain& gain, const Effects& effects) {
        const FCSE_EntityDataAPI* data = FCSE::ApiPointer()->EntityData;
        if (gain.outposts != 0) {
            // An outpost counts once: the game's own count has to have grown.
            if (gain.outposts <= ReadInt(player, kOutpostsKey)) {
                FCSE::Logf("no XP: %s, counted already", gain.why.c_str());
                return;
            }
            data->SetInt(player, kOutpostsKey, gain.outposts);
        }

        const int xp = gain.scouting ? static_cast<int>(static_cast<float>(gain.xp) * effects.scoutXp + 0.5f) : gain.xp;
        const int before = ReadInt(player, kXpKey);
        const int after = AddXp(before, xp);
        if (!data->SetInt(player, kXpKey, after)) {
            FCSE::Logf("the player's entity took no data - %d XP lost (%s)", xp, gain.why.c_str());
            return;
        }
        const int level = LevelFor(after);
        FCSE::Logf("+%d XP, %s | total %d, level %d", xp, gain.why.c_str(), after, level);
        Screen::AnnounceGain(gain.label, xp);
        if (xp > gain.xp) {
            Tally::Worked(kPathfinder);
        }
        if (level > LevelFor(before)) {
            FCSE::Logf("LEVEL UP: %d", level);
            Screen::AnnounceLevel(level);
        }
    }

    Progress ReadProgress(void* player) {
        Progress progress;
        progress.xp = ReadInt(player, kXpKey);
        for (int skill = 0; skill < kSkillCount; ++skill) {
            progress.ranks[skill] = ClampRank(skill, ReadInt(player, InfoOf(skill).key));
        }
        return progress;
    }

    void Learn(void* player, Progress& progress, int skill) {
        const int rank = progress.ranks[skill] + 1;
        if (!FCSE::ApiPointer()->EntityData->SetInt(player, InfoOf(skill).key, rank)) {
            FCSE::Logf("the player's entity took no data - %s not learnt", InfoOf(skill).key);
            return;
        }
        progress.ranks[skill] = rank;
        if (skill == kLuck && rank == 1) {
            LARGE_INTEGER ticks;
            QueryPerformanceCounter(&ticks);
            FCSE::ApiPointer()->EntityData->SetInt(player, kLuckSeedKey, static_cast<int32_t>(ticks.LowPart));
        }
        FCSE::Logf("learnt %s, rank %d, %d points left", InfoOf(skill).key, rank, PointsLeft(progress));
    }

    void ChooseLanguage() {
        const std::string game = Engine::GameLanguage();
        const int choice = g_languageChoice;
        const Language language = choice > 0 ? static_cast<Language>(choice - 1) : LanguageOf(game);
        static int told = -1;
        if (told != language) {
            told = language;
            FCSE::Logf("language: %s, the game's is '%s'", kLanguages[language + 1], game.c_str());
        }
        Speak(language);
    }

    void Tick() {
        g_gameThread = GetCurrentThreadId();
        ChooseLanguage();
        void* player = Engine::PlayerEntity();
        const bool changed = g_player.exchange(player) != player;
        g_playerVehicle = Engine::VehicleOf(player);
        Alarm::Follow(player);
        const uint64_t now = GetTickCount64();
        if (changed) {
            g_lastVehicle = 0;
        }
        if (g_playerVehicle != 0) {
            g_lastVehicleAt = now;
            g_lastVehicle = g_playerVehicle.load();
        }

        static uint64_t lastForget = 0;
        std::vector<Gain> gains;
        {
            const std::scoped_lock guard(g_lock);
            if (changed) {
                g_attribution.Clear();
                g_burns.clear();
                g_wreck = {};
            } else if (now - lastForget > kForgetEveryMs) {
                g_attribution.Forget(now);
                std::erase_if(g_burns, [&](const auto& each) { return now - each.second > kBurnLastsMs; });
                lastForget = now;
            }
            // Without a player there is nowhere to keep it, so it waits for one.
            if (player != nullptr) {
                gains.swap(g_gains);
            }
        }
        if (player == nullptr) {
            Body::Apply(nullptr, {});
            Orders::Follow(nullptr, false);
            g_macheteKills = false;
            Screen::NoPlayer();
            return;
        }
        if (changed) {
            Screen::NoPlayer();  // another player, another save: whatever was on the screen is gone
            const Progress loaded = ReadProgress(player);
            std::string ranks;
            for (int skill = 0; skill < kSkillCount; ++skill) {
                if (loaded.ranks[skill] > 0) {
                    ranks += std::string(" ") + InfoOf(skill).key + "=" + std::to_string(loaded.ranks[skill]);
                }
            }
            FCSE::Logf("player entity %llu: %d XP, level %d, skills:%s", Engine::IdOf(player), loaded.xp,
                       LevelFor(loaded.xp), ranks.empty() ? " none" : ranks.c_str());
            Health::Forget();
        }
        const Effects effects = EffectsOf(ReadProgress(player));
        for (const Gain& gain : gains) {
            Apply(player, gain, effects);
            if (gain.kill) {
                Health::OnKill(player, g_originalSetCounter, gain.headshot, gain.machete);
            }
        }
        if (const int extra = std::exchange(g_extraDiamonds, 0); extra > 0) {
            Screen::AnnounceGain(extra == 1 ? Say(Phrase::OneMoreDiamond) : Say(Phrase::TwoMoreDiamonds), 0);
        }
        if (Health::TookSecondWind()) {
            FCSE::Logf("second wind");
            Screen::AnnounceGain(Say(Phrase::SecondWind), 0);
        }
        Progress progress = ReadProgress(player);
        const int skill = Screen::Frame(progress);
        if (skill >= 0) {
            Learn(player, progress, skill);
        }
        const Effects inEffect = EffectsOf(progress);
        Health::Apply(inEffect);
        Body::Apply(player, inEffect);
        // Nobody misses a car.
        Orders::Follow(player, inEffect.selfReliant && g_playerVehicle == 0);
        g_macheteKills = inEffect.macheteKills;
        g_luck = inEffect.luck;
        Tally::Tell(now);
    }

    void __fastcall UpdateDetour(void* game, void* unused) {
        g_originalUpdate(game, unused);
        Tick();
    }

    template <class Fn>
    bool Hook(const char* what, const FCSE::Relocation<Fn>& target, Fn detour, Fn* original) {
        const bool hooked = target && FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(target.address()),
                                                               reinterpret_cast<void*>(detour),
                                                               reinterpret_cast<void**>(original));
        if (!hooked) {
            FCSE::Logf("%s: not available on this build", what);
        }
        return hooked;
    }

    void Listen(const char* what, const FCSE::Relocation<uint8_t*>& target, FCSE_MidHookHandler handler) {
        if (!target || !FCSE::ApiPointer()->MidHook(target.get(), handler)) {
            FCSE::Logf("%s: not available on this build", what);
        }
    }

    void __cdecl OnVerbose(const FCSE_SettingValue* value, void*) { g_verbose = value->asCheckbox; }
    void __cdecl OnPopups(const FCSE_SettingValue* value, void*) { Screen::ShowPopups(value->asCheckbox); }
    void __cdecl OnLanguage(const FCSE_SettingValue* value, void*) {
        g_languageChoice = value->asChoice >= 0 && value->asChoice <= kLanguageCount ? static_cast<int>(value->asChoice) : 0;
    }
    void __cdecl OnSounds(const FCSE_SettingValue* value, void*) { Sound::Enable(value->asCheckbox); }
    void __cdecl OnLook(const FCSE_SettingValue* value, void*) { Screen::SetLook(value->asChoice); }
    void __cdecl OnKey(const FCSE_SettingValue* value, void*) { Screen::SetKey(value->asChoice); }

    void LoadArt() {
        wchar_t program[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(nullptr, program, MAX_PATH);
        bool loaded = false;
        try {
            loaded = length != 0 && length < MAX_PATH &&
                     Art::Load(std::filesystem::path(program).parent_path().parent_path() / L"Data_Win32");
        } catch (const std::exception& error) {
            FCSE::Logf("reading the game's pictures: %s", error.what());
        }
        FCSE::Logf(loaded ? "the notebook's pictures are read" : "no pictures for the notebook: the classic screen instead");
    }
}

extern "C" __declspec(dllexport) bool FCSE_Load(const FCSE_PluginAPI* api) {
    if (!FCSE::Bind(api) || api->apiVersion < 8) {
        return false;
    }
    if (!Engine::Ready()) {
        api->Log("the player or the vehicles were not found in this build - turned off");
        return false;
    }

    // Now, while the game has not yet opened its archives.
    LoadArt();

    static const FCSE_Setting settings[] = {
        {"Verbose log", FCSE_CHECKBOX(false), &OnVerbose, nullptr},
        {"Pop-up messages", FCSE_CHECKBOX(true), &OnPopups, nullptr},
        {"Skill screen key", FCSE_CHOICE(0), &OnKey, nullptr, Screen::kKeys, static_cast<uint32_t>(std::size(Screen::kKeys))},
        {"Language", FCSE_CHOICE(0), &OnLanguage, nullptr, kLanguages, static_cast<uint32_t>(std::size(kLanguages))},
        {"Skill screen sounds", FCSE_CHECKBOX(true), &OnSounds, nullptr},
        {"Skill screen look", FCSE_CHOICE(0), &OnLook, nullptr, Screen::kLooks, static_cast<uint32_t>(std::size(Screen::kLooks))}};
    api->RegisterSettings("SkillTree", settings, std::size(settings));

    if (!Hook("frame", Engine::Update, &UpdateDetour, &g_originalUpdate)) {
        return false;
    }
    Hook("kills", Engine::SoldierDamage, &SoldierDamageDetour, &g_originalSoldierDamage);
    Hook("deaths", Engine::SetCounter, &SetCounterDetour, &g_originalSetCounter);
    Hook("vehicle hits", Engine::VehicleStim, &VehicleStimDetour, &g_originalVehicleStim);
    Hook("vehicle wrecks", Engine::VehicleDamage, &VehicleDamageDetour, &g_originalVehicleDamage);
    Listen("missions", Engine::MissionCompleted, &OnMissionCompleted);
    Listen("buddy side quests", Engine::BuddyFavourDone, &OnBuddyFavour);
    Listen("diamond cases", Engine::DiamondCaseOpened, &OnDiamondCase);
    Hook("luck", Engine::GiveDiamonds, &GiveDiamondsDetour, &g_originalGiveDiamonds);
    Listen("outposts", Engine::OutpostScouted, &OnOutpostScouted);
    Listen("safe houses", Engine::UnlockSafeHouse, &OnUnlockSafeHouse);
    Health::Install();
    Body::Install();
    Alarm::Install();
    Orders::Install();
    Hook("machete", Engine::MayGoDown, &MayGoDownDetour, &g_originalMayGoDown);
    Screen::Install();
    return true;
}
