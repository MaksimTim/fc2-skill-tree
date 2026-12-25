// Who gets the credit for a death the engine does not blame on the player: a car set alight burns
// for half a minute before it explodes, and that explosion has no shooter. No engine code here.
#pragma once

#include <cstdint>
#include <string_view>
#include <unordered_map>

namespace SkillTree {

// Whether killing a character of this army is a deed: 0 and 1 are the two factions, 2 the buddies and the
// Underground, 3 the civilians and the dealers. An army that could not be read (-1) counts, and so does
// whoever the player is sent to assassinate.
bool IsEnemy(int army, std::string_view name);

class Attribution {
public:
    // The engine's cars burn 30 s and explode 5 s later; the rest is margin.
    static constexpr uint64_t kVehicleCreditMs = 60'000;
    static constexpr uint64_t kSoldierCreditMs = 30'000;
    static constexpr uint64_t kForgetMs = 300'000;

    void PlayerHitSoldier(uint64_t soldier, uint64_t now);
    void PlayerHitVehicle(uint64_t vehicle, uint64_t now);

    // Whether the player is to blame for a soldier dying now. `vehicle` is the one he is in, or 0.
    bool CreditsDeath(uint64_t soldier, uint64_t vehicle, bool blamedOnPlayer, uint64_t now) const;

    // Whether the player has hit this vehicle lately, so that its fire and its explosion are his doing.
    bool IsPlayersWork(uint64_t vehicle, uint64_t now) const;

    // Both return true once per vehicle: when the player has wrecked it and a soldier died in it,
    // in whichever order the two happened.
    bool SoldierDiedIn(uint64_t vehicle, uint64_t now);
    bool VehicleDestroyed(uint64_t vehicle, uint64_t now);

    void Forget(uint64_t now);
    void Clear();

private:
    struct Vehicle {
        uint64_t playerHit = 0;
        uint64_t wrecked = 0;      // by the player
        uint64_t soldierDied = 0;
        uint64_t touched = 0;
        bool rewarded = false;
    };

    static bool Within(uint64_t then, uint64_t now, uint64_t span) {
        return then != 0 && now - then <= span;
    }
    bool Reward(Vehicle& vehicle, uint64_t now);

    std::unordered_map<uint64_t, Vehicle> m_vehicles;
    std::unordered_map<uint64_t, uint64_t> m_soldiers;
};

}
