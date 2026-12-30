#include "art.h"

#include <iterator>

namespace SkillTree::Art {

namespace {
    constexpr const char* kPaths[] = {
        "ui/textures/hud/notebook.xbt",         "ui/textures/common/paper_folded.xbt",
        "ui/textures/common/postit.xbt",        "ui/textures/common/clip.xbt",
        "ui/textures/common/red_line.xbt",      "ui/textures/common/brush_stroke.xbt",
        "ui/textures/common/halftone_splatter.xbt", "ui/textures/hud/hud_text_box.xbt",
        "ui/textures/cursor.xbt",               "ui/textures/common/clouds.xbt",
        "ui/textures/common/frame_color_scratch.xbt",
    };
    static_assert(std::size(kPaths) == kPieceCount);
    Image g_pieces[kPieceCount];
    bool g_loaded = false;
}

bool Load(const std::filesystem::path& dataFolder) {
    const auto files = GameFiles::Read(dataFolder, {std::begin(kPaths), std::end(kPaths)});
    g_loaded = true;
    for (int piece = 0; piece < kPieceCount; ++piece) {
        g_pieces[piece] = GameFiles::Decode(files[piece]);
        g_loaded = g_loaded && !g_pieces[piece].pixels.empty();
    }
    return g_loaded;
}

bool Loaded() { return g_loaded; }

const Image& Of(Piece piece) { return g_pieces[piece]; }

}
