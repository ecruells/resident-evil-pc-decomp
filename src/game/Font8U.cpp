// Font8U.cpp - Port-added: the 8x8 Unicode font. See Font8U.h.

#include "Font8U.h"

#include "../Globals.h"
#include "HdText.h"
#include "SpriteRenderer.h"
#include "../DebugPrint.h"
#include "../marni/MarniDX.h"
#include "../marni/MarniSystem.h"
#include "../platform/platform.h"
#include "../system/AssetPath.h"
#include "../system/Json.h"
#include "../system/Locale.h"
#include "../system/WebpImage.h"

#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

namespace {

struct Font {
    int state = 0;                        // 0 = not loaded, 1 = ready, -1 = none
    std::map<unsigned, int> cells;        // code point -> cell index
    std::vector<unsigned char> coverage;  // one byte per atlas pixel
    std::vector<unsigned char> shade;     // and its brightness: 0xFF = the glyph colour
    int width = 0, height = 0;            // the atlas, in its own pixels
    int columns = 0, cell = 0;            // cells a row, cell size in pixels
    MarniHandle tex = MARNI_NULL_HANDLE;
    unsigned colour = 0;                  // the glyph colour the texture is in
};
Font s_font;

// The next code point of `s` (advancing it); a malformed byte is itself.
unsigned NextCodepoint(const unsigned char*& s)
{
    const unsigned c = *s++;
    int extra = 0;
    unsigned cp = c;
    if (c >= 0xF0 && c < 0xF8) { extra = 3; cp = c & 0x07; }
    else if (c >= 0xE0 && c < 0xF0) { extra = 2; cp = c & 0x0F; }
    else if (c >= 0xC0 && c < 0xE0) { extra = 1; cp = c & 0x1F; }
    for (int i = 0; i < extra; i++) {
        if ((*s & 0xC0) != 0x80) return c;
        cp = (cp << 6) | (*s++ & 0x3F);
    }
    return cp;
}

// FONT8U.JSON + FONT8U.WEBP (the launcher's tools/gen_font8u.py): `columns` square cells a
// row, the JSON's row strings naming the characters cell by cell.
bool LoadPair(const char* jsonPath, const char* webpPath)
{
    JsonValue root;
    if (!Json_ParseFile(jsonPath, root)) return false;
    const int columns = (int)root["columns"].number;
    const JsonValue& rows = root["rows"];
    if (columns <= 0 || !rows.IsArray()) {
        dbg_printf("[font8u] %s: no \"columns\" / \"rows\" - ignored\n", jsonPath);
        return false;
    }
    size_t size = 0;
    unsigned char* file = (unsigned char*)plat_file_read_all(webpPath, &size);
    if (file == NULL) return false;
    std::vector<unsigned char> rgba;
    int w = 0, h = 0;
    const bool decoded = WebpDecodeRGBA(file, size, &rgba, &w, &h);
    free(file);
    if (!decoded || w <= 0 || w % columns != 0) {
        dbg_printf("[font8u] %s does not decode as a %d-column atlas - ignored\n", webpPath,
                   columns);
        return false;
    }
    const int cell = w / columns;
    const int rowCount = h / cell;

    Font f;
    f.columns = columns;
    f.cell = cell;
    f.width = w;
    f.height = h;
    // Coverage is the alpha; a picture with no transparency at all is read by
    // its brightness instead (white glyphs on black).
    bool anyAlpha = false;
    for (size_t i = 3; i < rgba.size(); i += 4) {
        if (rgba[i] != 0xFF) { anyAlpha = true; break; }
    }
    // The brightness of a transparent atlas is the glyph's shading: the greys
    // that soften the strokes, which the 8x8 sheet has as darker palette entries
    // (drawn opaque, so not as a lower coverage).
    f.coverage.resize((size_t)w * h);
    f.shade.resize((size_t)w * h);
    for (size_t i = 0; i < f.coverage.size(); i++) {
        const unsigned char* p = &rgba[i * 4];
        const unsigned char bright = p[0] > p[1] ? (p[0] > p[2] ? p[0] : p[2])
                                                 : (p[1] > p[2] ? p[1] : p[2]);
        f.coverage[i] = anyAlpha ? p[3] : bright;
        f.shade[i] = anyAlpha ? bright : 0xFF;
    }
    for (size_t r = 0; r < rows.array.size() && (int)r < rowCount; r++) {
        const unsigned char* s = (const unsigned char*)rows.array[r].str();
        for (int c = 0; *s != 0 && c < columns; c++) {
            const unsigned cp = NextCodepoint(s);
            if (f.cells.find(cp) == f.cells.end()) f.cells[cp] = (int)r * columns + c;
        }
    }
    if (f.cells.empty()) return false;
    f.state = 1;
    s_font = f;
    dbg_printf("[font8u] %s: %u characters, %dx%d cells\n", webpPath,
               (unsigned)s_font.cells.size(), cell, cell);
    return true;
}

// The locale's font (data/font8u.webp + .json), else the base tree's.
bool Load()
{
    char json[300], webp[300];
    if (Locale_FilePath("data/font8u.json", json, sizeof(json)) != NULL &&
        Locale_FilePath("data/font8u.webp", webp, sizeof(webp)) != NULL && LoadPair(json, webp)) {
        return true;
    }
    char resolved[300];
    const char* p = ResolveAssetRoot(GAME_DATA_ROOT "data\\FONT8U.JSON", resolved, sizeof(resolved));
    plat_normalize_path(p, json, sizeof(json));
    p = ResolveAssetRoot(GAME_DATA_ROOT "data\\FONT8U.WEBP", resolved, sizeof(resolved));
    plat_normalize_path(p, webp, sizeof(webp));
    return LoadPair(json, webp);
}

// The atlas texture in the 8x8 sheet's glyph colour (HdText.cpp reads it off
// the font page): the colour byte's CLUT row then tints it as it tints the
// sheet.
bool Ready()
{
    if (s_font.state == 0 && !Load()) s_font.state = -1;
    if (s_font.state < 0) return false;
    const unsigned colour = HdText_Sheet8x8Colour() & 0x00FFFFFFu;
    if (s_font.tex == MARNI_NULL_HANDLE || s_font.colour != colour) {
        std::vector<unsigned> rgba(s_font.coverage.size());
        for (size_t i = 0; i < rgba.size(); i++) {
            const unsigned shade = s_font.shade[i];
            unsigned c = 0;
            for (int bit = 0; bit < 24; bit += 8) {
                c |= (((colour >> bit) & 0xFF) * shade / 255) << bit;
            }
            rgba[i] = c | ((unsigned)s_font.coverage[i] << 24);
        }
        MarniHandle tex = MARNI_NULL_HANDLE;
        if (!MarniCreateTextureRaw(s_font.width, s_font.height, rgba.data(), &tex)) return false;
        // A new colour (the font page was read): the old texture just stays
        // unused; it is one small texture.
        s_font.tex = tex;
        s_font.colour = colour;
    }
    return true;
}

}  // namespace

int Font8U_Available(void)
{
    if (s_font.state == 0 && !Load()) s_font.state = -1;
    return s_font.state > 0;
}

int Font8U_NeedsUnicode(const char* utf8)
{
    if (utf8 == NULL) return 0;
    for (const unsigned char* p = (const unsigned char*)utf8; *p != 0; p++) {
        if (*p >= 0x80) return 1;
    }
    return 0;
}

void PrintText8x8U(short x, short y, unsigned char color, char shadow, const char* utf8)
{
    if (utf8 == NULL || !Ready()) return;

    // PrintText8x8's sprite set-up: the colour byte's brightness and CLUT row,
    // the shadow flag and row offset.
    unsigned char brightness = color >> 4;
    if (brightness == 0) brightness = 2;
    unsigned char clutIndex = color & 0xF;
    g_TextureDesc.flags = (unsigned int)(shadow != 0) * 0x40000000 + 0x40;
    g_TextureDesc.width = 8;
    g_TextureDesc.height = 8;
    g_TextureDesc.texturePage = 30;
    g_TextureDesc.screenX = x - g_ScreenOffsetX;
    g_TextureDesc.screenY = y - g_ScreenOffsetY;
    g_TextureDesc.colorMulR = 128;
    g_TextureDesc.colorMulG = 128;
    g_TextureDesc.colorMulB = 128;
    g_TextureDesc.pivotX = 0;
    g_TextureDesc.pivotY = 0;
    unk_00be1180 = 0;
    if (shadow != 0) clutIndex = clutIndex + 8;
    g_TextureDesc.clutX = 0x100;
    g_TextureDesc.clutY = clutIndex + 0x1E0;

    std::map<unsigned, int>::const_iterator unknown = s_font.cells.find('?');
    const float fw = (float)s_font.width;
    const float fh = (float)s_font.height;
    // A hair inside the cell, so a sample on its edge does not land in the
    // neighbour; more would shrink an 8x8 glyph off the pixel grid.
    const float inset = 1.0f / 64.0f;
    const float span = (float)s_font.cell;
    // AddTintSpriteRect takes screen coordinates; the TextureDesc's are centred.
    float cellX = (float)x;
    const float cellY = (float)y;
    const unsigned char* s = (const unsigned char*)utf8;
    while (*s != 0) {
        const unsigned cp = NextCodepoint(s);
        if (cp != ' ' && cp != 0x3000) {
            std::map<unsigned, int>::const_iterator it = s_font.cells.find(cp);
            if (it == s_font.cells.end()) it = unknown;
            if (it != s_font.cells.end()) {
                const float ox = (float)((it->second % s_font.columns) * s_font.cell);
                const float oy = (float)((it->second / s_font.columns) * s_font.cell);
                AddTintSpriteRect(&g_TextureDesc, brightness, cellX, cellY, 8.0f, 8.0f,
                                  (ox + inset) / fw, (oy + inset) / fh,
                                  (ox + span - inset) / fw, (oy + span - inset) / fh,
                                  s_font.tex);
            }
        }
        cellX += 8.0f;
    }
}
