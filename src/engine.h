// What the mod reads of the running game, and the game's functions it listens to.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "fcse_api.h"

namespace SkillTree::Engine {

template <class T>
T Read(const void* object, ptrdiff_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(object) + offset);
}

// The entity a counted holder leads to, a component's entity, and an entity's id; null and 0 for none.
void* HeldEntity(const void* holder);
void* EntityOf(const void* component);
uint64_t IdOf(const void* entity);

// Game thread only.
void* PlayerEntity();
std::string EntityName(void* entity);
// The language the game was started in, such as "russian", or nothing.
std::string GameLanguage();
// The id of the vehicle the pawn `entity` sits in, or 0.
uint64_t VehicleOf(void* entity);

inline constexpr ptrdiff_t kEntityPosition = 0x60;  // three floats

// How far apart two entities are, in metres; negative when it cannot be told.
float DistanceBetween(void* one, void* other);

// The game's functions under way, innermost first, as RVAs of its Dunia.dll, for the log.
std::string CallersInGame(const void* stackFrom);

// The pawn of the character `entity`, its component that moves it, and its mind; null for what has none.
void* PawnOf(void* entity);
const void* AgentOf(void* entity);
// What a mind is at: up to 2 at ease or alerted, 3 to 5 fighting, 6 wounded, 7 dead.
inline constexpr ptrdiff_t kMindState = 0x274;
inline constexpr int kMindAlerted = 2;
// Whether a pawn, which may be null, sprints or slides, and whether it crouches.
bool RunsOrSlides(const void* pawn);
bool Slides(const void* pawn);
bool Crouches(const void* pawn);
// Whether it swims, on the surface or under it.
bool Swims(const void* pawn);

// The army the character `entity` is of, or -1 when that is not known.
int ArmyOf(void* entity);

// An engine std::string passed by value on the stack at `address`.
std::string StringAt(uintptr_t address);

// A damage stim: who caused it, what sent it (a grenade, say), and whether it struck the head.
void* Instigator(const void* stim);
void* Sender(const void* stim);
// The CRC-32 of the name of what dealt it: 0xAB3FB98A for a bullet.
uint32_t StimDetail(const void* stim);
bool IsHeadshot(const void* stim);
// 3 bullet, 4 crush (blasts, cars), 5 cut, 7 burn.
int StimType(const void* stim);
inline constexpr int kCrush = 4;
inline constexpr int kBurn = 7;
inline constexpr int kBang = 1;  // a shot or a blast, as soldiers hear it; and a running engine
// The details of an engine's noise: of the player's car, and of the soldiers' own. Seen in the logs, names unknown.
inline constexpr bool IsEngineNoise(uint32_t detail) { return detail == 0x77221323 || detail == 0x6D0597A3; }
// The detail of a machete's cut.
inline constexpr uint32_t kMachete = 0x5BEA92E0;
// The detail of the sound of the player's steps.
inline constexpr uint32_t kFootSteps = 0x9CC67D84;
// The tag a soldier's health is set with when the animation of the machete's finishing move kills him.
inline constexpr uint32_t kFinishedOff = 0xB02E7EC6;

// Health of a soldier's counters component, or of a vehicle's physics component.
float SoldierHealth(const void* counters);
float VehicleHealth(const void* physics);

// A counter's value and its most, the component it is a part of, and the counters component whose health it is, or null when it is something else.
float CounterValue(const void* counter);
float CounterMax(const void* counter);
void* OwnerOf(const void* counter);
void* HealthOwner(const void* counter);

using UpdateFn = void(__fastcall*)(void* game, void* unused);
using StimFn = void(__fastcall*)(void* component, void* unused, const void* stim);
using DamageFn = void(__fastcall*)(void* physics, void* unused, float damage);
using SetCounterFn = void(__fastcall*)(void* counter, void* unused, float value, uint32_t idLow, uint32_t idHigh,
                                       const uint32_t* tag);
// Whether a hit leaves a soldier wounded on the ground instead of killing him.
using MayGoDownFn = bool(__fastcall*)(void* counters, void* unused, const void* stim, float damage);
using GivePickupFn = void(__fastcall*)(uint8_t* pickup, void* unused, void* holder);

extern FCSE::Relocation<UpdateFn> Update;                // CXGame::Update
extern FCSE::Relocation<StimFn> SoldierDamage;           // CFCXCountersComponentAI::DamageHealth
extern FCSE::Relocation<MayGoDownFn> MayGoDown;          // CFCXCountersComponentAI::CanHealthFailureOccur
extern FCSE::Relocation<SetCounterFn> SetCounter;        // CCounter's setter: every change of any health
extern FCSE::Relocation<StimFn> VehicleStim;             // CVehiclePhysComponent::ApplyStimToParts
extern FCSE::Relocation<DamageFn> VehicleDamage;         // CVehiclePhysComponent::ApplyHealthDamage
extern FCSE::Relocation<uint8_t*> MissionCompleted;      // (std::string id)
extern FCSE::Relocation<uint8_t*> BuddyFavourDone;       // inside CBuddiesManager::SetSidequestMissionState, on success
extern FCSE::Relocation<uint8_t*> DiamondCaseOpened;     // PushDiamondPicked, 8 bytes of arguments
extern FCSE::Relocation<GivePickupFn> GiveDiamonds;       // CPickupDiamond::GivePickup, to whoever is held
extern FCSE::Relocation<uint8_t*> OutpostScouted;        // PushPGPUnlocked(icon, count, seconds)
extern FCSE::Relocation<uint8_t*> UnlockSafeHouse;       // (bool)

inline constexpr ptrdiff_t kSafeHouseLocked = 0x11;
inline constexpr ptrdiff_t kCaseDiamonds = 0x150;  // a byte

// Whether the calls the readers above make are all known on this build.
bool Ready();

}
