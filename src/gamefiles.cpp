#include "gamefiles.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>

namespace SkillTree::GameFiles {

namespace {
    constexpr uint32_t kFat2 = 0x46415432;
    constexpr uint32_t kFatVersion = 5;
    constexpr uint32_t kLargestFile = 32u << 20;  // far past any texture of the interface
    constexpr uint32_t kLargestSide = 4096;

    template <class T>
    T At(const Bytes& bytes, size_t offset) {
        if (offset > bytes.size() || bytes.size() - offset < sizeof(T)) {
            throw std::out_of_range("cut short");
        }
        T value;
        std::memcpy(&value, bytes.data() + offset, sizeof value);
        return value;
    }

    struct Entry {
        uint32_t size;    // unpacked; 0 when the file is stored as it is
        uint32_t scheme;  // 1 is LZO
        uint64_t offset;
        uint32_t packed;
    };

    class Archive {
    public:
        Archive(const std::filesystem::path& folder, const wchar_t* name)
            : data_(folder / (std::wstring(name) + L".dat"), std::ios::binary) {
            std::ifstream index(folder / (std::wstring(name) + L".fat"), std::ios::binary);
            const Bytes bytes{std::istreambuf_iterator<char>(index), std::istreambuf_iterator<char>()};
            if (bytes.size() < 16 || At<uint32_t>(bytes, 0) != kFat2 || At<uint32_t>(bytes, 4) != kFatVersion) {
                return;
            }
            const size_t count = std::min<size_t>(At<uint32_t>(bytes, 12), (bytes.size() - 16) / 16);
            for (size_t i = 0; i < count; ++i) {
                const auto word = [&](size_t n) { return At<uint32_t>(bytes, 16 + i * 16 + n * 4); };
                entries_[word(0)] = {word(1) >> 2, word(1) & 3, uint64_t{word(3)} << 2 | word(2) >> 30,
                                     word(2) & 0x3FFFFFFF};
            }
        }

        Bytes Read(uint32_t key) {
            const auto found = entries_.find(key);
            if (found == entries_.end() || found->second.packed > kLargestFile || found->second.size > kLargestFile) {
                return {};
            }
            const Entry& entry = found->second;
            Bytes bytes(entry.packed);
            data_.clear();
            data_.seekg(static_cast<std::streamoff>(entry.offset));
            if (!data_.read(reinterpret_cast<char*>(bytes.data()), entry.packed)) {
                return {};
            }
            if (entry.size == 0) {
                return bytes;
            }
            return entry.scheme == 1 ? Unpack(bytes, entry.size) : Bytes{};
        }

    private:
        std::map<uint32_t, Entry> entries_;
        std::ifstream data_;
    };

    uint32_t Pack(uint32_t red, uint32_t green, uint32_t blue, uint32_t alpha) {
        const auto by = [&](uint32_t colour) { return (colour * alpha + 127) / 255; };
        return alpha << 24 | by(red) << 16 | by(green) << 8 | by(blue);
    }

    struct Colour {
        uint32_t red, green, blue;
        explicit Colour(uint16_t packed)
            : red((packed >> 11) * 255u / 31), green((packed >> 5 & 63) * 255u / 63), blue((packed & 31) * 255u / 31) {}
        Colour(const Colour& a, const Colour& b, uint32_t ofA, uint32_t ofB)
            : red((a.red * ofA + b.red * ofB) / (ofA + ofB)), green((a.green * ofA + b.green * ofB) / (ofA + ofB)),
              blue((a.blue * ofA + b.blue * ofB) / (ofA + ofB)) {}
    };

    // One 4 x 4 block of DXT1, or of DXT5 when `soft`.
    std::array<uint32_t, 16> Block(const Bytes& bytes, size_t offset, bool soft) {
        uint32_t alphas[8]{};
        uint64_t alphaBits = 0;
        if (soft) {
            const uint64_t block = At<uint64_t>(bytes, offset);
            const uint32_t a = block & 0xFF;
            const uint32_t b = block >> 8 & 0xFF;
            alphas[0] = a;
            alphas[1] = b;
            const uint32_t steps = a > b ? 7 : 5;
            for (uint32_t i = 1; i < steps; ++i) {
                alphas[i + 1] = ((steps - i) * a + i * b) / steps;
            }
            if (a <= b) {
                alphas[6] = 0;
                alphas[7] = 255;
            }
            alphaBits = block >> 16;
            offset += 8;
        }
        const auto first = At<uint16_t>(bytes, offset);
        const auto second = At<uint16_t>(bytes, offset + 2);
        const auto bits = At<uint32_t>(bytes, offset + 4);
        const Colour a(first);
        const Colour b(second);
        const bool four = soft || first > second;
        const Colour colours[] = {a, b, four ? Colour(a, b, 2, 1) : Colour(a, b, 1, 1), Colour(a, b, 1, 2)};
        std::array<uint32_t, 16> texels;
        for (uint32_t i = 0; i < 16; ++i) {
            const uint32_t which = bits >> 2 * i & 3;
            const uint32_t alpha = soft ? alphas[alphaBits >> 3 * i & 7] : !four && which == 3 ? 0 : 255;
            texels[i] = Pack(colours[which].red, colours[which].green, colours[which].blue, alpha);
        }
        return texels;
    }

    Image DecodeChecked(const Bytes& xbt) {
        if (xbt.size() < 12 || std::memcmp(xbt.data(), "TBX", 4) != 0) {
            return {};
        }
        const size_t dds = At<uint32_t>(xbt, 8);
        if (At<uint32_t>(xbt, dds) != 0x20534444) {  // "DDS "
            return {};
        }
        const auto height = At<uint32_t>(xbt, dds + 12);
        const auto width = At<uint32_t>(xbt, dds + 16);
        const auto format = At<uint32_t>(xbt, dds + 84);
        const bool soft = format == 0x35545844;            // "DXT5"
        if ((!soft && format != 0x31545844) ||             // "DXT1"
            width == 0 || height == 0 || width > kLargestSide || height > kLargestSide) {
            return {};
        }
        Image image{static_cast<int>(width), static_cast<int>(height), {}};
        image.pixels.resize(static_cast<size_t>(width) * height);
        size_t offset = dds + 128;
        for (uint32_t top = 0; top < height; top += 4) {
            for (uint32_t left = 0; left < width; left += 4, offset += soft ? 16 : 8) {
                const auto texels = Block(xbt, offset, soft);
                for (uint32_t y = 0; y < std::min(4u, height - top); ++y) {
                    for (uint32_t x = 0; x < std::min(4u, width - left); ++x) {
                        image.pixels[static_cast<size_t>(top + y) * width + left + x] = texels[y * 4 + x];
                    }
                }
            }
        }
        return image;
    }
}

uint32_t PathKey(std::string_view path) {
    uint32_t crc = 0xFFFFFFFF;
    for (char c : path) {
        c = c == '/' ? '\\' : c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        crc ^= static_cast<uint8_t>(c);
        for (int bit = 0; bit < 8; ++bit) {
            crc = crc >> 1 ^ (0xEDB88320 & (0 - (crc & 1)));
        }
    }
    return ~crc;
}

Bytes Unpack(const Bytes& packed, size_t size) {
    Bytes out;
    out.reserve(size);
    size_t at = 0;
    bool sound = true;
    // Past the end of the data these read zeros and mark it unsound.
    const auto next = [&]() -> size_t {
        if (at >= packed.size()) {
            sound = false;
            return 0;
        }
        return packed[at++];
    };
    const auto length = [&](size_t bits, size_t mask, size_t base) {
        size_t count = bits & mask;
        if (count != 0) {
            return count + base;
        }
        count = mask + base;
        size_t more = next();
        while (more == 0 && sound) {
            count += 255;
            more = next();
        }
        return count + more;
    };
    const auto literals = [&](size_t count) {
        if (!sound || count > packed.size() - at || count > size - out.size()) {
            sound = false;
            return;
        }
        out.insert(out.end(), packed.begin() + at, packed.begin() + at + count);
        at += count;
    };
    const auto match = [&](size_t distance, size_t count) {
        if (!sound || distance > out.size() || count > size - out.size()) {
            sound = false;
            return;
        }
        for (; count > 0; --count) {
            out.push_back(out[out.size() - distance]);
        }
    };

    // How many literals came just before: up to three after a match, or 4 for a run of them.
    size_t before = 0;
    if (!packed.empty() && packed[0] > 17) {
        const size_t count = next() - 17;
        literals(count);
        before = std::min<size_t>(count, 4);
    }
    while (sound) {
        const size_t code = next();
        size_t trailing = code & 3;
        if (code >= 64) {
            const size_t high = next();
            match((high << 3) + (code >> 2 & 7) + 1, (code >> 5) + 1);
        } else if (code >= 16) {
            const bool near = code >= 32;
            const size_t count = near ? length(code, 31, 2) : length(code, 7, 2);
            const size_t low = next();
            const size_t pair = low | next() << 8;
            const size_t distance = near ? (pair >> 2) + 1 : ((code & 8) << 11) + (pair >> 2);
            if (!near && distance == 0) {  // the end
                break;
            }
            match(near ? distance : distance + 0x4000, count);
            trailing = pair & 3;
        } else if (before == 0) {
            literals(length(code, 15, 3));
            before = 4;
            continue;
        } else {
            const size_t high = next();
            const size_t distance = (high << 2) + (code >> 2) + 1;
            before == 4 ? match(distance + 0x800, 3) : match(distance, 2);
        }
        literals(trailing);
        before = trailing;
    }
    return sound && out.size() == size ? out : Bytes{};
}

std::vector<Bytes> Read(const std::filesystem::path& folder, const std::vector<std::string_view>& paths) {
    std::vector<Bytes> files(paths.size());
    // The order the game looks in, so that a mod's texture is taken as the game takes it.
    for (const wchar_t* name : {L"patch", L"common"}) {
        Archive archive(folder, name);
        for (size_t i = 0; i < paths.size(); ++i) {
            if (files[i].empty()) {
                files[i] = archive.Read(PathKey(paths[i]));
            }
        }
    }
    return files;
}

Image Decode(const Bytes& xbt) {
    try {
        return DecodeChecked(xbt);
    } catch (const std::out_of_range&) {
        return {};
    }
}

}
