#include "gamma.h"

#include <cstdlib>

namespace SkillTree::Gamma {

Table Undo(const Ramp& ramp) {
    Table table{};
    for (size_t channel = 0; channel < ramp.size(); ++channel) {
        const auto& out = ramp[channel];
        const bool usable = out[255] > out[0];
        int level = 0;
        for (int wanted = 0; wanted < 256; ++wanted) {
            const int target = wanted * 257;
            // The ramp only rises, so the nearest level does too.
            while (level < 255 && std::abs(out[level + 1] - target) <= std::abs(out[level] - target)) {
                ++level;
            }
            table[channel][wanted] = static_cast<uint8_t>(usable ? level : wanted);
        }
    }
    return table;
}

void Apply(std::vector<uint32_t>& pixels, const Table& table) {
    // Most of a picture is runs of one colour.
    uint32_t last = 0;
    uint32_t mapped = 0;
    for (uint32_t& pixel : pixels) {
        if (pixel != last) {
            last = pixel;
            const uint32_t alpha = pixel >> 24;
            mapped = pixel & 0xFF000000;
            for (int channel = 0; alpha != 0 && channel < 3; ++channel) {
                const int shift = 16 - 8 * channel;
                const uint32_t wanted = (((pixel >> shift) & 0xFF) * 255 + alpha / 2) / alpha;
                const uint32_t level = table[channel][wanted < 255 ? wanted : 255];
                mapped |= (level * alpha + 127) / 255 << shift;
            }
        }
        pixel = mapped;
    }
}

}
