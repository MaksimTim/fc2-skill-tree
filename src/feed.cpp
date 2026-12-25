#include "feed.h"

#include <algorithm>
#include <cwchar>

namespace SkillTree {

void Feed::Add(const wchar_t* label, int xp, uint64_t now) {
    Forget(now);
    if (!m_entries.empty() && std::wcscmp(m_entries.front().line.label, label) == 0) {
        Entry& newest = m_entries.front();
        newest.line.xp += xp;
        ++newest.line.count;
        newest.at = now;
        return;
    }
    m_entries.insert(m_entries.begin(), {{label, xp, 1}, now});
    if (m_entries.size() > kFeedLines) {
        m_entries.pop_back();
    }
}

void Feed::Forget(uint64_t now) {
    std::erase_if(m_entries, [&](const Entry& each) { return now - each.at >= kShownMs; });
}

std::vector<FeedLine> Feed::Lines() const {
    std::vector<FeedLine> lines;
    for (const Entry& each : m_entries) {
        lines.push_back(each.line);
    }
    return lines;
}

std::vector<float> Feed::Alphas(uint64_t now) const {
    std::vector<float> alphas;
    for (const Entry& each : m_entries) {
        const uint64_t age = std::min(now - each.at, kShownMs);
        alphas.push_back(std::min(1.0f, static_cast<float>(kShownMs - age) / kFadeMs));
    }
    return alphas;
}

}
