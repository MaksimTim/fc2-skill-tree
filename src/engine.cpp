#include "engine.h"

#include <windows.h>

#include <cmath>
#include <cstdio>

namespace SkillTree::Engine {

namespace {
    using GetTerminalFn = void*(__cdecl*)();
    using LockFn = void(__fastcall*)(void* entity);
    using GetComponentFn = void*(__fastcall*)(void* entity, void* unused, const uint32_t* classId);
    using CurrentVehicleFn = void*(__cdecl*)(void* pawn);
    using HierarchyFn = const uint8_t*(__cdecl*)();
    using AsAgentFn = void*(__cdecl*)(void* aiObject);

    FCSE::Relocation<GetTerminalFn> g_getTerminal{FCSE::Uplay(0x00831870)};
    FCSE::Relocation<LockFn> g_lock{FCSE::Uplay(0x004DD4F0)};
    FCSE::Relocation<GetComponentFn> g_getComponent{FCSE::Uplay(0x004E2CC0)};
    FCSE::Relocation<CurrentVehicleFn> g_currentVehicle{FCSE::Uplay(0x000E7330)};
    FCSE::Relocation<HierarchyFn> g_pawnHierarchy{FCSE::Uplay(0x00040A80)};
    FCSE::Relocation<HierarchyFn> g_aiHierarchy{FCSE::Uplay(0x0010F170)};
    FCSE::Relocation<const void**> g_environment{FCSE::Uplay(0x01606418)};
    FCSE::Relocation<AsAgentFn> g_asAgent{FCSE::Uplay(0x00153B00)};  // null for what is not a CPawnAgent

    constexpr ptrdiff_t kHolderEntity = 0x0C;
    constexpr ptrdiff_t kComponentHolder = 0x08;
    constexpr ptrdiff_t kEntityId = 0x08;
    constexpr ptrdiff_t kEntityName = 0x10;
    constexpr uintptr_t kCodeEnd = 0xD7A000;
    constexpr ptrdiff_t kTerminalPlayer = 0x04;
    constexpr ptrdiff_t kPlayerHolder = 0x08;
    constexpr ptrdiff_t kHierarchyPawnId = 0x14;
    constexpr ptrdiff_t kHierarchyAiId = 0x10;
    constexpr ptrdiff_t kAiObject = 0x14;
    constexpr ptrdiff_t kAgentArmy = 0x26C;

    // In the pawn's data: the flags and the stance it is in, and among its skills whether it slides or swims.
    constexpr ptrdiff_t kPawnData = 0x10;
    constexpr ptrdiff_t kPawnFlags = 0x2D0 + 0x04;
    constexpr uint8_t kSprints = 0x40;
    constexpr ptrdiff_t kPawnStance = 0x2D0 + 0xA4;
    constexpr int kCrouched = 1;
    constexpr ptrdiff_t kPawnSlides = 0xD8 + 0x53;
    constexpr ptrdiff_t kPawnSwims = 0xD8 + 0x50;
    constexpr ptrdiff_t kPawnDives = 0xD8 + 0x51;

    constexpr ptrdiff_t kStimSender = 0x3C;
    constexpr ptrdiff_t kStimInstigator = 0x40;
    constexpr ptrdiff_t kStimDetail = 0x44;
    constexpr ptrdiff_t kStimType = 0x48;
    constexpr ptrdiff_t kStimBodyParts = 0x5C;
    constexpr uint32_t kTorso = 0x003;
    constexpr uint32_t kHead = 0x040;

    constexpr ptrdiff_t kCountersHealth = 0x44;
    constexpr ptrdiff_t kCounterOwner = 0x04;
    constexpr ptrdiff_t kCounterValue = 0x10;
    constexpr ptrdiff_t kCounterMax = 0x14;
    constexpr ptrdiff_t kVehicleHealth = 0x8C;

    // The engine's std::string: an allocator word, the text (inline under 16 bytes), length, capacity.
    constexpr ptrdiff_t kEnvironmentLanguage = 0x34;
    constexpr ptrdiff_t kStringText = 0x04;
    constexpr ptrdiff_t kStringLength = 0x14;
    constexpr ptrdiff_t kStringCapacity = 0x18;
    constexpr uint32_t kInlineCapacity = 16;
    constexpr uint32_t kLongestName = 256;
}

FCSE::Relocation<UpdateFn> Update{FCSE::Uplay(0x0065AEA0)};
FCSE::Relocation<StimFn> SoldierDamage{FCSE::Uplay(0x0069C9C0)};
FCSE::Relocation<MayGoDownFn> MayGoDown{FCSE::Uplay(0x0069B8D0)};
FCSE::Relocation<SetCounterFn> SetCounter{FCSE::Uplay(0x00103F30)};
FCSE::Relocation<StimFn> VehicleStim{FCSE::Uplay(0x00071450)};
FCSE::Relocation<DamageFn> VehicleDamage{FCSE::Uplay(0x00067170)};
FCSE::Relocation<uint8_t*> MissionCompleted{FCSE::Retail(0x00745E50)};
FCSE::Relocation<uint8_t*> BuddyFavourDone{
    FCSE::Pattern("8B 46 58 D9 05 ?? ?? ?? ?? 83 80 9C 00 00 00 01 8B 56 58 51 8B 0D")};
FCSE::Relocation<uint8_t*> DiamondCaseOpened{FCSE::Retail(0x00679000)};
FCSE::Relocation<GivePickupFn> GiveDiamonds{FCSE::Uplay(0x006C7620)};
FCSE::Relocation<uint8_t*> OutpostScouted{FCSE::Uplay(0x00686E20)};
FCSE::Relocation<uint8_t*> UnlockSafeHouse{FCSE::Uplay(0x00698DA0)};

float DistanceBetween(void* one, void* other) {
    if (one == nullptr || other == nullptr) {
        return -1.0f;
    }
    float sum = 0.0f;
    for (ptrdiff_t axis = 0; axis < 3; ++axis) {
        const ptrdiff_t at = kEntityPosition + axis * static_cast<ptrdiff_t>(sizeof(float));
        const float apart = Read<float>(one, at) - Read<float>(other, at);
        sum += apart * apart;
    }
    return std::sqrt(sum);
}

std::string CallersInGame(const void* stackFrom) {
    const auto base = static_cast<uintptr_t>(FCSE::ApiPointer()->duniaBase);
    const auto* end = static_cast<const uintptr_t*>(reinterpret_cast<const NT_TIB*>(NtCurrentTeb())->StackBase);
    std::string callers;
    int found = 0;
    for (const auto* at = static_cast<const uintptr_t*>(stackFrom); at + 1 < end && found < 14; ++at) {
        const uintptr_t rva = *at - base;
        if (rva < 0x1010 || rva >= kCodeEnd) {
            continue;
        }
        // Only what a call would have pushed.
        const auto* code = reinterpret_cast<const uint8_t*>(*at);
        if (code[-5] == 0xE8 || (code[-2] == 0xFF && (code[-1] & 0xF8) == 0xD0) ||
            (code[-3] == 0xFF && (code[-2] & 0xF8) == 0x50) || (code[-6] == 0xFF && (code[-5] & 0xF8) == 0x90)) {
            char text[16];
            std::snprintf(text, sizeof text, " %X", static_cast<unsigned>(rva));
            callers += text;
            ++found;
        }
    }
    return callers;
}

bool Ready() {
    return g_getTerminal && g_lock && g_getComponent && g_currentVehicle && g_pawnHierarchy;
}

void* HeldEntity(const void* holder) {
    return holder != nullptr ? Read<void*>(holder, kHolderEntity) : nullptr;
}

void* EntityOf(const void* component) {
    return component != nullptr ? HeldEntity(Read<const void*>(component, kComponentHolder)) : nullptr;
}

uint64_t IdOf(const void* entity) { return entity != nullptr ? Read<uint64_t>(entity, kEntityId) : 0; }

void* PlayerEntity() {
    const void* terminal = g_getTerminal();
    const void* player = terminal != nullptr ? Read<const void*>(terminal, kTerminalPlayer) : nullptr;
    return player != nullptr ? HeldEntity(Read<const void*>(player, kPlayerHolder)) : nullptr;
}

std::string StringAt(uintptr_t address) {
    const auto* string = reinterpret_cast<const void*>(address);
    const auto length = Read<uint32_t>(string, kStringLength);
    const auto capacity = Read<uint32_t>(string, kStringCapacity);
    if (length > capacity || length > kLongestName) {
        return "";
    }
    const char* text = capacity < kInlineCapacity
                           ? reinterpret_cast<const char*>(address + kStringText)
                           : Read<const char*>(string, kStringText);
    return text != nullptr ? std::string(text, length) : "";
}

std::string GameLanguage() {
    const void* environment = g_environment ? *g_environment.get() : nullptr;
    return environment != nullptr ? StringAt(reinterpret_cast<uintptr_t>(environment) + kEnvironmentLanguage) : "";
}

std::string EntityName(void* entity) {
    if (entity == nullptr) {
        return "";
    }
    g_lock(entity);
    return StringAt(reinterpret_cast<uintptr_t>(entity) + kEntityName);
}

void* PawnOf(void* entity) {
    if (entity == nullptr) {
        return nullptr;
    }
    const auto pawnClass = Read<uint32_t>(g_pawnHierarchy(), kHierarchyPawnId);
    g_lock(entity);
    return g_getComponent(entity, nullptr, &pawnClass);
}

bool Slides(const void* pawn) {
    const void* data = pawn != nullptr ? Read<const void*>(pawn, kPawnData) : nullptr;
    return data != nullptr && Read<uint8_t>(data, kPawnSlides) != 0;
}

bool RunsOrSlides(const void* pawn) {
    const void* data = pawn != nullptr ? Read<const void*>(pawn, kPawnData) : nullptr;
    return data != nullptr && ((Read<uint8_t>(data, kPawnFlags) & kSprints) != 0 || Slides(pawn));
}

bool Crouches(const void* pawn) {
    const void* data = pawn != nullptr ? Read<const void*>(pawn, kPawnData) : nullptr;
    return data != nullptr && Read<int>(data, kPawnStance) == kCrouched;
}

bool Swims(const void* pawn) {
    const void* data = pawn != nullptr ? Read<const void*>(pawn, kPawnData) : nullptr;
    return data != nullptr && (Read<uint8_t>(data, kPawnSwims) != 0 || Read<uint8_t>(data, kPawnDives) != 0);
}

uint64_t VehicleOf(void* entity) {
    void* pawn = PawnOf(entity);
    return pawn != nullptr ? IdOf(EntityOf(g_currentVehicle(pawn))) : 0;
}

const void* AgentOf(void* entity) {
    if (entity == nullptr || !g_aiHierarchy || !g_asAgent) {
        return nullptr;
    }
    const auto aiClass = Read<uint32_t>(g_aiHierarchy(), kHierarchyAiId);
    g_lock(entity);
    const void* ai = g_getComponent(entity, nullptr, &aiClass);
    return ai != nullptr ? g_asAgent(Read<void*>(ai, kAiObject)) : nullptr;
}

int ArmyOf(void* entity) {
    const void* agent = AgentOf(entity);
    return agent != nullptr ? Read<int>(agent, kAgentArmy) : -1;
}

void* Instigator(const void* stim) { return HeldEntity(Read<const void*>(stim, kStimInstigator)); }

void* Sender(const void* stim) { return HeldEntity(Read<const void*>(stim, kStimSender)); }

uint32_t StimDetail(const void* stim) { return Read<uint32_t>(stim, kStimDetail); }

bool IsHeadshot(const void* stim) {
    const auto parts = Read<uint32_t>(stim, kStimBodyParts);
    return (parts & kHead) != 0 && (parts & kTorso) == 0;
}

int StimType(const void* stim) { return Read<int>(stim, kStimType); }

float SoldierHealth(const void* counters) {
    const void* health = Read<const void*>(counters, kCountersHealth);
    return health != nullptr ? Read<float>(health, kCounterValue) : 0.0f;
}

float VehicleHealth(const void* physics) { return Read<float>(physics, kVehicleHealth); }

float CounterValue(const void* counter) { return Read<float>(counter, kCounterValue); }

float CounterMax(const void* counter) { return Read<float>(counter, kCounterMax); }

void* OwnerOf(const void* counter) { return Read<void*>(counter, kCounterOwner); }

void* HealthOwner(const void* counter) {
    void* owner = OwnerOf(counter);
    return owner != nullptr && Read<const void*>(owner, kCountersHealth) == counter ? owner : nullptr;
}

}
