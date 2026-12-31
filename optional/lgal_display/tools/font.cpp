// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

// Makes a font for LVGL out of a font file:
//   font <file> <size in px> <name> <copyright> <characters> [<font for all others>] > <name>.c
// tools/fonts.sh calls it for all fonts of the display. A file can hold several fonts, file#2 is the third one.
// The outlines are drawn with the stb_truetype that comes with LVGL, 16 shades per pixel. All digits get the width
// of the widest one, so that a value does not jump while it changes.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype_htcw.h"

namespace {

struct Glyph {
    unsigned code;
    int index;
    double advance;  // px
    int w, h, x, y;  // of the box; y: from the baseline up to its lower edge
    std::vector<unsigned char> shades;
};

std::vector<unsigned> characters(const std::string& text) {
    std::vector<unsigned> out;
    for (size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        const int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        unsigned code = more == 0 ? c : c & (0x3F >> more);
        for (int k = 1; k <= more; ++k) code = code << 6 | (static_cast<unsigned char>(text.at(i + k)) & 0x3F);
        out.push_back(code);
        i += 1 + more;
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 6 && argc != 7) {
        return std::fprintf(stderr, "font <file> <size in px> <name> <copyright> <characters> [<font for all others>]\n"), 2;
    }
    const std::string what = argv[1], path = what.substr(0, what.find('#')), others = argc == 7 ? argv[6] : "";
    const int which = path == what ? 0 : std::atoi(what.c_str() + path.size() + 1);
    std::ifstream in(path, std::ios::binary);
    const std::vector<unsigned char> file{std::istreambuf_iterator<char>(in), {}};
    stbtt_fontinfo font;
    if (file.empty() || !stbtt_InitFont(&font, file.data(), stbtt_GetFontOffsetForIndex(file.data(), which))) {
        return std::fprintf(stderr, "%s: no font\n", argv[1]), 1;
    }
    const double size = std::atof(argv[2]);
    const float scale = stbtt_ScaleForMappingEmToPixels(&font, static_cast<float>(size));
    const std::string name = argv[3];

    std::vector<Glyph> glyphs;
    for (unsigned code : characters(argv[5])) {
        Glyph g{code, stbtt_FindGlyphIndex(&font, static_cast<int>(code)), 0, 0, 0, 0, 0, {}};
        if (!g.index) return std::fprintf(stderr, "%s has no U+%04X\n", argv[1], code), 1;
        int advance, bearing;
        stbtt_GetGlyphHMetrics(&font, g.index, &advance, &bearing);
        g.advance = advance * scale;
        glyphs.push_back(std::move(g));
    }
    double widest = 0;
    for (const Glyph& g : glyphs) {
        if (g.code >= '0' && g.code <= '9') widest = std::max(widest, g.advance);
    }
    int top = 0, bottom = 0, caps = 0, small = 0;
    for (Glyph& g : glyphs) {
        double shift = 0;
        if (g.code >= '0' && g.code <= '9') {
            widest = std::round(widest);  // whole pixels, so that every digit looks the same at every place
            shift = (widest - g.advance) / 2;
            g.advance = widest;
        }
        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBoxSubpixel(&font, g.index, scale, scale, static_cast<float>(shift), 0, &x0, &y0, &x1, &y1);
        g.w = x1 - x0, g.h = y1 - y0, g.x = x0, g.y = -y1;
        g.shades.assign(static_cast<size_t>(g.w) * g.h, 0);
        if (g.w && g.h) {
            stbtt_MakeGlyphBitmapSubpixel(&font, g.shades.data(), g.w, g.h, g.w, scale, scale, static_cast<float>(shift), 0,
                                          g.index);
        }
        if (g.w > 255 || g.h > 255 || g.advance >= 256) return std::fprintf(stderr, "too large\n"), 1;
        top = std::max(top, -y0), bottom = std::max(bottom, y1);
        if (g.code == 'H' || (g.code == '0' && !caps)) caps = -y0;
        if (g.code == 'x') small = -y0;
    }

    std::printf("// SPDX-FileCopyrightText: %s\n"
                "// SPDX-License-Identifier: OFL-1.1\n\n"
                "// Made by tools/fonts.sh, do not edit: %s, %g px\n\n#include \"lvgl.h\"\n\n",
                argv[4], path.substr(path.rfind('/') + 1).c_str(), size);
    if (!others.empty()) std::printf("LV_FONT_DECLARE(%s);\n\n", others.c_str());

    std::vector<int> at;
    int bytes = 0;
    std::printf("static const uint8_t bitmaps[] = {");
    for (const Glyph& g : glyphs) {
        at.push_back(bytes);
        for (size_t i = 0; i < g.shades.size(); i += 2) {
            const auto shade = [&](size_t k) { return k < g.shades.size() ? (g.shades[k] * 15 + 127) / 255 : 0; };
            std::printf("%s0x%02x,", bytes++ % 24 ? "" : "\n    ", shade(i) << 4 | shade(i + 1));
        }
    }
    std::printf("\n};\n\nstatic const lv_font_fmt_txt_glyph_dsc_t glyphs[] = {\n    {0},\n");
    for (size_t i = 0; i < glyphs.size(); ++i) {
        const Glyph& g = glyphs[i];
        std::printf("    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d},\n", at[i],
                    static_cast<int>(std::lround(g.advance * 16)), g.w, g.h, g.x, g.y);
    }
    std::printf("};\n\n");

    // runs of characters that follow each other, and one list for all the others
    struct Run {
        size_t first, count;
    };
    std::vector<Run> runs;
    size_t rest = 0;
    while (rest < glyphs.size()) {
        size_t n = 1;
        while (rest + n < glyphs.size() && glyphs[rest + n].code == glyphs[rest].code + n) ++n;
        if (n < 8 && !runs.empty()) break;
        runs.push_back({rest, n});
        rest += n;
    }
    if (rest < glyphs.size()) {
        std::printf("static const uint16_t others[] = {");
        for (size_t i = rest; i < glyphs.size(); ++i) {
            std::printf("%s%u,", (i - rest) % 20 ? "" : "\n    ", glyphs[i].code - glyphs[rest].code);
        }
        std::printf("\n};\n\n");
    }
    std::printf("static const lv_font_fmt_txt_cmap_t cmaps[] = {\n");
    for (const Run& r : runs) {
        std::printf("    {.range_start = %u, .range_length = %zu, .glyph_id_start = %zu, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY},\n",
                    glyphs[r.first].code, r.count, r.first + 1);
    }
    if (rest < glyphs.size()) {
        std::printf("    {.range_start = %u, .range_length = %u, .glyph_id_start = %zu, .unicode_list = others,\n"
                    "     .list_length = %zu, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY},\n",
                    glyphs[rest].code, glyphs.back().code - glyphs[rest].code + 1, rest + 1, glyphs.size() - rest);
    }
    std::printf("};\n\n");

    std::printf("static const lv_font_fmt_txt_dsc_t font = {\n"
                "    .glyph_bitmap = bitmaps, .glyph_dsc = glyphs, .cmaps = cmaps, .cmap_num = %zu, .bpp = 4,\n"
                "    .bitmap_format = LV_FONT_FMT_TXT_PLAIN,\n};\n\n",
                runs.size() + (rest < glyphs.size()));
    std::printf("const lv_font_t %s = {\n"
                "    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt, .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,\n"
                "    .line_height = %d, .base_line = %d, .cap_height = %d, .x_height = %d,\n"
                "    .static_bitmap = 1, .dsc = &font, .fallback = %s,\n};\n",
                name.c_str(), top + bottom, bottom, caps, small, others.empty() ? "NULL" : ("&" + others).c_str());
    std::fprintf(stderr, "%-18s %4zu characters, %6d bytes, line %d\n", name.c_str(), glyphs.size(), bytes, top + bottom);
    return 0;
}
