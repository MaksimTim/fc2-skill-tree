#include "attribution.h"

namespace SkillTree {

bool IsEnemy(int army, std::string_view name) {
    return army < 2 || name.find("Assassination_Target") != std::string_view::npos;
}

void Attribution::PlayerHitSoldier(uint64_t soldier, uint64_t now) {
    if (soldier != 0) {
        m_soldiers[soldier] = now;
    }
}

void Attribution::PlayerHitVehicle(uint64_t id, uint64_t now) {
    if (id != 0) {
        Vehicle& vehicle = m_vehicles[id];
        vehicle.playerHit = vehicle.touched = now;
    }
}

bool Attribution::CreditsDeath(uint64_t soldier, uint64_t vehicle, bool blamedOnPlayer,
                               uint64_t now) const {
    if (blamedOnPlayer) {
        return true;
    }
    const auto hit = m_soldiers.find(soldier);
    if (hit != m_soldiers.end() && Within(hit->second, now, kSoldierCreditMs)) {
        return true;
    }
    return IsPlayersWork(vehicle, now);
}

bool Attribution::IsPlayersWork(uint64_t id, uint64_t now) const {
    const auto vehicle = m_vehicles.find(id);
    return vehicle != m_vehicles.end() && Within(vehicle->second.playerHit, now, kVehicleCreditMs);
}

bool Attribution::SoldierDiedIn(uint64_t id, uint64_t now) {
    if (id == 0) {
        return false;
    }
    Vehicle& vehicle = m_vehicles[id];
    vehicle.soldierDied = vehicle.touched = now;
    return Reward(vehicle, now);
}

bool Attribution::VehicleDestroyed(uint64_t id, uint64_t now) {
    const auto found = m_vehicles.find(id);
    if (found == m_vehicles.end() || !Within(found->second.playerHit, now, kVehicleCreditMs)) {
        return false;
    }
    found->second.wrecked = found->second.touched = now;
    return Reward(found->second, now);
}

bool Attribution::Reward(Vehicle& vehicle, uint64_t now) {
    if (vehicle.rewarded || !Within(vehicle.wrecked, now, kVehicleCreditMs) ||
        !Within(vehicle.soldierDied, now, kVehicleCreditMs)) {
        return false;
    }
    vehicle.rewarded = true;
    return true;
}

void Attribution::Forget(uint64_t now) {
    std::erase_if(m_vehicles, [&](const auto& each) { return now - each.second.touched > kForgetMs; });
    std::erase_if(m_soldiers, [&](const auto& each) { return now - each.second > kForgetMs; });
}

void Attribution::Clear() {
    m_vehicles.clear();
    m_soldiers.clear();
}

}
