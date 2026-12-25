#include "tally.h"

#include "fcse_api.h"
#include "skills.h"
#include "verbose.h"

#include <array>
#include <atomic>
#include <string>

namespace SkillTree::Tally {

namespace {
    constexpr uint64_t kSummaryEveryMs = 60'000;

    std::array<std::atomic<uint32_t>, kSkillCount> g_times{};
    std::array<bool, kSkillCount> g_told{};

    // "SkillTree.Vitality" without what is before the point.
    std::string NameOf(int skill) {
        const std::string key = InfoOf(skill).key;
        return key.substr(key.find('.') + 1);
    }
}

void Worked(int skill) { g_times[skill].fetch_add(1, std::memory_order_relaxed); }

void Tell(uint64_t now) {
    static uint64_t toldAt = now;
    if (!g_verbose) {
        return;
    }
    for (int skill = 0; skill < kSkillCount; ++skill) {
        if (!g_told[skill] && g_times[skill] > 0) {
            g_told[skill] = true;
            FCSE::Logf("SKILL WORKS: %s", NameOf(skill).c_str());
        }
    }
    if (now - toldAt < kSummaryEveryMs) {
        return;
    }
    toldAt = now;
    std::string worked;
    std::string idle;
    for (int skill = 0; skill < kSkillCount; ++skill) {
        if (const uint32_t times = g_times[skill]; times > 0) {
            worked += " " + NameOf(skill) + "=" + std::to_string(times);
        } else {
            idle += " " + NameOf(skill);
        }
    }
    FCSE::Logf("skills at work:%s", worked.empty() ? " none" : worked.c_str());
    FCSE::Logf("skills not at work yet:%s", idle.empty() ? " none" : idle.c_str());
}

}
