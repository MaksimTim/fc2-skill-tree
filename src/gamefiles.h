// Reads the player's own copy of the game: its archives, and the textures in them. No engine code.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace SkillTree {

// Premultiplied BGRA, row by row from the top.
struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels;
};

namespace GameFiles {

using Bytes = std::vector<uint8_t>;

// What an archive calls a file: the CRC32 of its path, in lower case and with backslashes.
uint32_t PathKey(std::string_view path);
// Unpacks LZO1X into exactly `size` bytes; empty if the data is not that.
Bytes Unpack(const Bytes& packed, size_t size);
// A file for each path, from patch.dat or else common.dat in `folder`; empty if it is in neither.
std::vector<Bytes> Read(const std::filesystem::path& folder, const std::vector<std::string_view>& paths);
// The largest level of an .xbt texture in DXT1 or DXT5; an empty image if it is neither.
Image Decode(const Bytes& xbt);

}
}
