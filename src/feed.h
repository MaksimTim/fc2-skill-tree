// The short list of what has just brought experience. No engine code, no Direct3D.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace SkillTree {

inline constexpr size_t kFeedLines = 5;

struct FeedLine {
    const wchar_t* label = L"";  // a literal
    int xp = 0;
    int count = 1;
    bool operator==(const FeedLine&) const = default;
};

class Feed {
public:
    static constexpr uint64_t kShownMs = 4'000;
    static constexpr uint64_t kFadeMs = 700;  // the last part of it

    // The same deed again while its line is the newest adds to that line.
    void Add(const wchar_t* label, int xp, uint64_t now);
    void Forget(uint64_t now);
    void Clear() { m_entries.clear(); }

    // Newest first, and how solid each is, from 0 to 1.
    std::vector<FeedLine> Lines() const;
    std::vector<float> Alphas(uint64_t now) const;

private:
    struct Entry {
        FeedLine line;
        uint64_t at;
    };
    std::vector<Entry> m_entries;
};

}
