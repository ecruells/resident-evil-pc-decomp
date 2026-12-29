// TitleMenuFont.cpp - the title menu's text in the original option typeface.
// See TitleMenuFont.h. The font file layout is documented in
// the launcher's src/core/TitleFont.h.
#include "TitleMenuFont.h"

#include "../Globals.h"
#include "../DebugPrint.h"
#include "FileLoader.h"
#include "../system/AssetPath.h"
#include "../system/HdTextures.h"
#include "../platform/platform.h"
#include "HdText.h"
#include "LocaleText.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

// ---------------------------------------------------------------------------
// The font
// ---------------------------------------------------------------------------
#define FONT_FILE_MAX     16384        // TITLEFNT.BIN is ~3 KB
#define FONT_MAX_GLYPH    256         // ASCII and Latin-1

struct TitleGlyph {
    const unsigned char* levels;       // width * height, 0 clear / 1 half / 2 full
    int width;
    unsigned char mark;                // MARK_*, drawn in the rows above
};

static unsigned char s_fontFile[FONT_FILE_MAX];
static TitleGlyph    s_glyphs[FONT_MAX_GLYPH];
static int           s_fontHeight = 0;
static int           s_fontSpacing = 0;
static int           s_fontSpaceAdvance = 0;
static int           s_fontState = 0;     // 0 = not tried, 1 = loaded, -1 = unusable

// LoadFile reports a missing file as (size_t)-1; anything outside the buffer is
// refused the same way.
static int font_read(void)
{
    // Probe first: LoadFile on a missing file is an error path the rest of the
    // engine does not expect to take quietly.
    if (!AssetBaseHasFile(-1, "Data/TITLEFNT.BIN")) return 0;
    const size_t n = LoadFile(GAME_DATA_ROOT "data\\titlefnt.bin", s_fontFile, 0x20);
    return (n != (size_t)-1 && n >= 8 && n <= FONT_FILE_MAX) ? (int)n : 0;
}

// ---------------------------------------------------------------------------
// Accented capitals and the narrow face (port-only). The font file has A-Z. The
// French and German discs' accented letters are those with a mark in the rows
// above: two rows of ink, one clear.
// ---------------------------------------------------------------------------
enum { MARK_NONE, MARK_GRAVE, MARK_ACUTE, MARK_HAT, MARK_DOTS };

struct AccentedCapital {
    unsigned char code;               // Latin-1
    char base;
    unsigned char mark;
};
static const AccentedCapital kAccented[] = {
    { 0xC0, 'A', MARK_GRAVE }, { 0xC1, 'A', MARK_ACUTE }, { 0xC2, 'A', MARK_HAT }, { 0xC4, 'A', MARK_DOTS },
    { 0xC7, 'C', MARK_NONE },         // no room for a cedilla
    { 0xC8, 'E', MARK_GRAVE }, { 0xC9, 'E', MARK_ACUTE }, { 0xCA, 'E', MARK_HAT }, { 0xCB, 'E', MARK_DOTS },
    { 0xCC, 'I', MARK_GRAVE }, { 0xCD, 'I', MARK_ACUTE }, { 0xCE, 'I', MARK_HAT }, { 0xCF, 'I', MARK_DOTS },
    { 0xD1, 'N', MARK_HAT },
    { 0xD2, 'O', MARK_GRAVE }, { 0xD3, 'O', MARK_ACUTE }, { 0xD4, 'O', MARK_HAT }, { 0xD6, 'O', MARK_DOTS },
    { 0xD9, 'U', MARK_GRAVE }, { 0xDA, 'U', MARK_ACUTE }, { 0xDB, 'U', MARK_HAT }, { 0xDC, 'U', MARK_DOTS },
};

static void build_accented(void)
{
    for (size_t i = 0; i < sizeof(kAccented) / sizeof(kAccented[0]); i++) {
        s_glyphs[kAccented[i].code] = s_glyphs[(unsigned char)kAccented[i].base];
        s_glyphs[kAccented[i].code].mark = kAccented[i].mark;
    }
}

// The press-a-button line is set narrower than the menu on every disc, and in
// the menu's letters the German one would not fit the sheet. Its letters are
// the menu's with columns taken out, those most like the one beside them.
#define NARROW_DROP      3
#define NARROW_MAX_W     16
static unsigned char s_narrowPixels[26][NARROW_MAX_W * TITLE_FONT_STRIP_H];
static TitleGlyph    s_narrow[FONT_MAX_GLYPH];

static const TitleGlyph* narrow_face(void) { return s_narrow; }

static void build_narrow(int height)
{
    memcpy(s_narrow, s_glyphs, sizeof(s_narrow));
    for (int c = 'A'; c <= 'Z'; c++) {
        const TitleGlyph& g = s_glyphs[c];
        if (g.levels == NULL || g.width <= 2 * NARROW_DROP || g.width > NARROW_MAX_W) continue;
        int drop[NARROW_MAX_W] = { 0 };
        for (int n = 0; n < NARROW_DROP; n++) {
            int best = 1, bestCost = 1 << 30;
            for (int x = 1; x < g.width - 1; x++) {
                if (drop[x]) continue;
                int cost = 0;
                for (int y = 0; y < height; y++) {
                    cost += 2 * abs((int)g.levels[y * g.width + x] - (int)g.levels[y * g.width + x - 1]);
                }
                // Spread them, so no stem loses more than the others.
                if (drop[x - 1] || drop[x + 1]) cost += 8;
                if (cost < bestCost) {
                    best = x;
                    bestCost = cost;
                }
            }
            drop[best] = 1;
        }
        unsigned char* out = s_narrowPixels[c - 'A'];
        const int w = g.width - NARROW_DROP;
        for (int y = 0; y < height; y++) {
            int to = 0;
            for (int x = 0; x < g.width; x++) {
                if (!drop[x]) out[y * w + to++] = g.levels[y * g.width + x];
            }
        }
        s_narrow[c].levels = out;
        s_narrow[c].width = w;
    }
    for (size_t i = 0; i < sizeof(kAccented) / sizeof(kAccented[0]); i++) {
        s_narrow[kAccented[i].code] = s_narrow[(unsigned char)kAccented[i].base];
        s_narrow[kAccented[i].code].mark = kAccented[i].mark;
    }
}

void title_font_forget(void)
{
    s_fontState = 0;
    // The HD fonts are named after the tree's files too.
    HdFont_ForgetAll();
}

int title_font_load(void)
{
    if (s_fontState != 0) return s_fontState > 0;
    s_fontState = -1;

    // The base tree's copy, read with no overlay in the way so every mode gets
    // the same file.
    char savedOverlay[16];
    strncpy(savedOverlay, GetAssetModeName(), sizeof(savedOverlay) - 1);
    savedOverlay[sizeof(savedOverlay) - 1] = '\0';
    SetAssetMode("");
    int n = font_read();
    // A tree migrated before the font moved has it in the SATURN overlay only.
    if (n == 0 && AssetOverlayHasFile("SATURN", "Data/TITLEFNT.BIN")) {
        SetAssetMode("SATURN");
        const size_t got = LoadFile(GAME_DATA_ROOT "data\\titlefnt.bin", s_fontFile, 0x20);
        n = (got != (size_t)-1 && got >= 8 && got <= FONT_FILE_MAX) ? (int)got : 0;
    }
    SetAssetMode(savedOverlay);

    if (n == 0) {
        dbg_printf("[TITLE] titlefnt.bin not available - the title keeps its own rows "
                   "and has no OPTIONS item (install the base game with the launcher)\n");
        return 0;
    }
    if (memcmp(s_fontFile, "TFNT", 4) != 0) return 0;

    const int height = s_fontFile[4];
    const int count = s_fontFile[7];
    if (height <= 0 || height > TITLE_FONT_STRIP_H || count <= 0) return 0;

    memset(s_glyphs, 0, sizeof(s_glyphs));
    size_t pos = 8;
    for (int i = 0; i < count; i++) {
        if (pos + 2 > (size_t)n) return 0;
        const unsigned char ch = s_fontFile[pos];
        const int w = s_fontFile[pos + 1];
        if (w == 0 || pos + 2 + (size_t)w * height > (size_t)n) return 0;
        if (ch < FONT_MAX_GLYPH) {
            s_glyphs[ch].levels = s_fontFile + pos + 2;
            s_glyphs[ch].width = w;
        }
        pos += 2 + (size_t)w * height;
    }
    if (pos != (size_t)n) return 0;

    build_accented();
    build_narrow(height);
    s_fontHeight = height;
    s_fontSpacing = s_fontFile[5];
    s_fontSpaceAdvance = s_fontFile[6];
    s_fontState = 1;
    return 1;
}

#define SHEET_W       256
#define SHEET_FIT     248      // the widest line, a little clear of the edges

static int text_width_at(const char* text, int tight, const TitleGlyph* face)
{
    int w = 0;
    for (int i = 0; text[i] != '\0'; i++) {
        const unsigned char c = (unsigned char)text[i];
        if (c == ' ' || face[c].levels == NULL) {
            w += s_fontSpaceAdvance - 3 * tight;
        } else {
            w += face[c].width + s_fontSpacing - tight;
        }
    }
    return w > 0 ? w - (s_fontSpacing - tight) : 0;
}


// How much closer a line's letters stand than the menu's: 0 when it fits as it
// is, 1 at least in the narrow face, as on the discs.
static int text_tight(const char* text, const TitleGlyph* face = s_glyphs)
{
    int tight = (face == narrow_face()) ? 1 : 0;
    while (tight < s_fontSpacing - 1 && 3 * (tight + 1) < s_fontSpaceAdvance &&
           text_width_at(text, tight, face) > SHEET_FIT) {
        tight++;
    }
    return tight;
}

static int text_width(const char* text, const TitleGlyph* face = s_glyphs)
{
    return text_width_at(text, text_tight(text, face), face);
}

// ---------------------------------------------------------------------------
// Drawing into a 256-wide 4bpp sheet (128 bytes per row, left pixel in the low
// nibble). `bright` text is palette index 1 with index 2 on its half-tone
// corners; dim text is index 2 alone.
// ---------------------------------------------------------------------------
#define SHEET_STRIDE  128
#define SHEET_H       256

// The items the last sheet was built from (title_font_build_strips), for its
// HD picture. The callers' tables are static.
static const char* const* s_stripItems = NULL;
static int                s_stripCount = 0;

static void put_pixel(unsigned char* pix, int x, int y, int index)
{
    unsigned char* b = pix + y * SHEET_STRIDE + (x >> 1);
    if (x & 1) *b = (unsigned char)((*b & 0x0F) | (index << 4));
    else       *b = (unsigned char)((*b & 0xF0) | index);
}

static void draw_text(unsigned char* pix, int y, const char* text, int bright,
                      int brightIndex = 1, const TitleGlyph* face = s_glyphs)
{
    const int tight = text_tight(text, face);
    const int solid = bright ? brightIndex : 2;
    int x = (SHEET_W - text_width(text, face)) / 2;
    if (y < 0 || y + s_fontHeight > SHEET_H) return;
    for (int i = 0; text[i] != '\0'; i++) {
        const unsigned char c = (unsigned char)text[i];
        if (c == ' ' || face[c].levels == NULL) {
            x += s_fontSpaceAdvance - 3 * tight;
            continue;
        }
        const TitleGlyph& g = face[c];
        if (g.mark != MARK_NONE && y >= TITLE_FONT_LEAD) {
            // Column offsets from the letter's middle, on the two rows.
            static const signed char kMarks[][2][4] = {
                { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
                { { -3, -2, -1, -1 }, { -1, 0, 1, 1 } },     // grave
                { { 0, 1, 2, 2 }, { -2, -1, 0, 0 } },        // acute
                { { -1, 0, 0, 0 }, { -3, -2, 1, 2 } },       // hat
                { { -4, -3, 2, 3 }, { -4, -3, 2, 3 } },      // dots
            };
            for (int my = 0; my < 2; my++) {
                for (int k = 0; k < 4; k++) {
                    const int px = x + g.width / 2 + kMarks[g.mark][my][k];
                    if (px >= 0 && px < SHEET_W) put_pixel(pix, px, y - TITLE_FONT_LEAD + my, solid);
                }
            }
        }
        for (int gy = 0; gy < s_fontHeight; gy++) {
            for (int gx = 0; gx < g.width; gx++) {
                const int level = g.levels[gy * g.width + gx];
                if (level == 0) continue;
                int index;
                if (bright) index = (level == 2) ? brightIndex : 2;
                else        index = (level == 2) ? 2 : 0;
                if (index != 0 && x + gx >= 0 && x + gx < SHEET_W) {
                    put_pixel(pix, x + gx, y + gy, index);
                }
            }
        }
        x += g.width + s_fontSpacing - tight;
    }
}

unsigned int title_font_build_strips(unsigned char* out,
                                       const char* const* items, int count)
{
    if (out == NULL || items == NULL || s_fontState <= 0) return 0;
    if (count <= 0 || count > TITLE_FONT_STRIP_MAX) return 0;

    const unsigned int pixBytes = SHEET_STRIDE * SHEET_H;
    const unsigned int headerBytes = 0x40;
    memset(out, 0, headerBytes + pixBytes);

    unsigned char* p = out;
    *(unsigned int*)p = 0x10;                 p += 4;   // TIM magic
    *(unsigned int*)p = 0x08;                 p += 4;   // 4bpp + CLUT
    *(unsigned int*)p = 12 + 32;              p += 4;   // CLUT block length
    *(unsigned short*)p = 0;                  p += 2;   // clutX
    *(unsigned short*)p = 0x1E0;              p += 2;   // clutY, the row the title selects
    *(unsigned short*)p = 16;                 p += 2;
    *(unsigned short*)p = 1;                  p += 2;
    // The USA sheet's greys: 0 clear, 1 = (115,115,115), 2 = (57,57,57).
    for (int i = 0; i < 16; i++) {
        unsigned short c = 0;
        if (i == 1) c = 0x39CE;
        if (i == 2) c = 0x1CE7;
        *(unsigned short*)p = c;              p += 2;
    }
    *(unsigned int*)p = 12 + pixBytes;        p += 4;
    *(unsigned short*)p = 0;                  p += 2;
    *(unsigned short*)p = 0;                  p += 2;
    *(unsigned short*)p = SHEET_W / 4;        p += 2;
    *(unsigned short*)p = SHEET_H;            p += 2;

    for (int i = 0; i < count; i++) {
        const int y = i * TITLE_FONT_STRIP_PITCH;
        draw_text(p, y + TITLE_FONT_LEAD, items[i], 0);
        draw_text(p, y + TITLE_FONT_STRIP_H + TITLE_FONT_LEAD, items[i], 1);
    }
    s_stripItems = items;
    s_stripCount = count;
    return headerBytes + pixBytes;
}

// ---------------------------------------------------------------------------
// HD mode (port-only): the same sheet drawn in the HD font at a multiple of its
// size, handed to the HD texture layer as the picture for the 4bpp sheet's
// upload (HdTextures_BeginPicture). The strips, their texV and the logical
// 256x256 the title draws with are unchanged. Every letter sits in the bitmap
// letter's cell (hd_layout), so the HD line has the bitmap's spacing: Archivo
// Black's own is far tighter than the original option text's 3-pixel letter
// gaps and 15-pixel word gaps. The whole line is then drawn at
// TITLE_HD_TEXT_SIZE of the bitmap's size - letters, gaps and width alike -
// about its centre: at the bitmap's full 11-row cap height a smooth font reads
// larger than the pixel font does.
//
// The glyphs are anti-aliased at their sub-pixel positions (HdText.h). The
// colours are the 4bpp sheet's own (index 2 for the dim strips, index 1 for
// the bright ones) with the coverage as alpha; a clear texel keeps its strip's
// colour so a filtered edge does not darken.
// ---------------------------------------------------------------------------
#define TITLE_HD_MAX_CHARS 64
#define TITLE_HD_TEXT_SIZE 0.8f    // HD text size, a fraction of the bitmap's

// The HD title font, TITLEFNT.TTF, beside the base tree's TITLEFNT.BIN. The
// layout needs the bitmap's letter widths, so it needs the bitmap too.
static const HdFont* title_hd_font(void)
{
    if (s_fontState <= 0) return NULL;
    return HdFont_ForAsset(GAME_DATA_ROOT "data\\titlefnt.bin");
}

struct HdPlaced {
    int glyph;
    float x;                 // the glyph's origin, HD pixels from the sheet's left
};

// Places `text` as draw_text places it, centred on sheet column `centreX`, at
// `fs` HD pixels per font unit: each letter's ink centred on the bitmap
// letter's cell, so the line keeps the bitmap's letter and word spacing, the
// cells drawn together towards the line's centre by `size`
// (TITLE_HD_TEXT_SIZE). Returns the number of glyphs placed, -1 when the font
// lacks a letter the bitmap has or the line is too long. `top` / `bottom`
// receive the ink's extent in font units above the baseline (bottom < 0 for a
// descender).
static int hd_layout(const HdFont* font, const char* text, float centreX, float fs,
                     float size, int scale, HdPlaced* out, int* top, int* bottom)
{
    int n = 0;
    const int tight = text_tight(text);
    float x = centreX - (float)text_width(text) * 0.5f;
    const float centre = centreX * (float)scale;
    *top = 0;
    *bottom = 0;
    for (int i = 0; text[i] != '\0'; i++) {
        const unsigned char c = (unsigned char)text[i];
        if (c == ' ' || c >= FONT_MAX_GLYPH || s_glyphs[c].levels == NULL) {
            x += (float)(s_fontSpaceAdvance - 3 * tight);
            continue;
        }
        const int g = HdFont_Glyph(font, c);
        if (g == 0 || n >= TITLE_HD_MAX_CHARS) return -1;
        int x0, y0, x1, y1;
        if (HdFont_GlyphBox(font, g, &x0, &y0, &x1, &y1)) {
            const float cell = centre +
                ((x + (float)s_glyphs[c].width * 0.5f) * (float)scale - centre) * size;
            out[n].glyph = g;
            out[n].x = cell - (float)(x0 + x1) * 0.5f * fs;
            if (n == 0 || y1 > *top) *top = y1;
            if (n == 0 || y0 < *bottom) *bottom = y0;
            n++;
        }
        x += (float)(s_glyphs[c].width + s_fontSpacing - tight);
    }
    return n;
}

// Draws `text` in the title font into the HD sheet as alpha over `colour`: the
// line whose bitmap capitals stand TITLE_FONT_LEAD rows down a band of `rows`
// sheet rows from y (the lead has room for accents), centred on column `centreX`. `cov` is scratch for
// the band (sheetW * rows * scale bytes). The band is first cleared to `colour`
// (alpha 0); 0 leaves the sheet untouched.
static int hd_draw_text(const HdFont* font, unsigned int* sheet, int sheetW, int sheetH,
                        int y, int rows, float centreX, const char* text,
                        unsigned int colour, int scale, unsigned char* cov)
{
    const int capPx = s_fontHeight * scale;
    const int rowsPx = rows * scale;
    const float capHd = (float)capPx * TITLE_HD_TEXT_SIZE;
    const float fs = capHd / (float)HdFont_CapHeight(font);
    HdPlaced placed[TITLE_HD_MAX_CHARS];
    int top = 0, bottom = 0;
    const int n = hd_layout(font, text, centreX, fs, TITLE_HD_TEXT_SIZE, scale, placed,
                            &top, &bottom);
    if (n < 0) return 0;

    // The capitals sit centred on the bitmap's 11 rows. Round letters overshoot
    // the cap line (Archivo Black's O by a fifth of a row): a line whose ink
    // would leave the band drops down, as far as its descenders allow.
    const float centred = (float)(TITLE_FONT_LEAD * scale) + ((float)capPx + capHd) * 0.5f;
    float base = centred;
    const float ascent = (float)top * fs;
    const float descent = -(float)bottom * fs;
    if (ascent > base) {
        base = ascent;
        if (base + descent > (float)rowsPx) base = (float)rowsPx - descent;
        if (base < centred) base = centred;
    }

    memset(cov, 0, (size_t)sheetW * (size_t)rowsPx);
    for (int i = 0; i < n; i++) {
        if (!HdFont_AddGlyph(font, placed[i].glyph, fs, placed[i].x, base, cov, sheetW, rowsPx)) {
            return 0;
        }
    }
    for (int r = y * scale; r < y * scale + rowsPx && r < sheetH; r++) {
        unsigned int* dst = sheet + (size_t)r * (size_t)sheetW;
        for (int x = 0; x < sheetW; x++) dst[x] = colour & 0x00FFFFFFu;
    }
    HdText_Paint(cov, sheetW, rowsPx, colour, sheet, sheetW, sheetH, 0, y * scale);
    return 1;
}

void title_font_load_strips(void* tim, short texId, int slot)
{
    unsigned int* low = NULL;
    unsigned int* hd = NULL;
    unsigned char* cov = NULL;
    const HdFont* font = NULL;
    int scale = 0;
    int hdSide = 0;
    int w = 0, h = 0;

    if (tim != NULL && s_stripItems != NULL) font = title_hd_font();
    if (font != NULL) {
        scale = HdText_Scale();
        hdSide = SHEET_W * scale;
        low = (unsigned int*)malloc(sizeof(unsigned int) * SHEET_W * SHEET_H);
        hd = (unsigned int*)malloc(sizeof(unsigned int) * (size_t)hdSide * (size_t)hdSide);
        cov = (unsigned char*)malloc((size_t)hdSide * (size_t)(TITLE_FONT_STRIP_H * scale));
    }
    // The 4bpp sheet as the upload will see it, to match the upload by.
    int ok = (low != NULL && hd != NULL && cov != NULL) &&
             HdText_Tim4ToRgba(tim, low, SHEET_W * SHEET_H, &w, &h) &&
             w == SHEET_W && h == SHEET_H;
    if (ok) {
        // Clear; each strip's rows take its own colour as it is drawn.
        memset(hd, 0, sizeof(unsigned int) * (size_t)hdSide * (size_t)hdSide);
        const unsigned char* t = (const unsigned char*)tim;
        for (int i = 0; i < s_stripCount && ok; i++) {
            const int width = text_width(s_stripItems[i]);
            const float centreX = (float)((SHEET_W - width) / 2) + (float)width * 0.5f;
            for (int bright = 0; bright < 2 && ok; bright++) {
                const int y = i * TITLE_FONT_STRIP_PITCH + (bright ? TITLE_FONT_STRIP_H : 0);
                const int index = bright ? 1 : 2;
                const unsigned short clr = (unsigned short)(t[20 + index * 2] | (t[21 + index * 2] << 8));
                const unsigned int colour = (((clr >> 10) & 0x1F) * 255 / 31) << 16 |
                                            (((clr >> 5) & 0x1F) * 255 / 31) << 8 |
                                            ((clr & 0x1F) * 255 / 31);
                ok = hd_draw_text(font, hd, hdSide, hdSide, y, TITLE_FONT_STRIP_H, centreX,
                                  s_stripItems[i], colour, scale, cov);
            }
        }
    }
    if (ok) {
        dbg_printf("[TITLE] menu sheet drawn in the HD font at %dx%d\n", hdSide, hdSide);
        HdPictureScope picture(SHEET_W, SHEET_H, low, hdSide, hdSide, hd);
        LoadTexturePage(tim, texId, 0, slot, 0, 0, 0, 0);
    } else {
        LoadTexturePage(tim, texId, 0, slot, 0, 0, 0, 0);
    }
    free(cov);
    free(hd);
    free(low);
}

// ---------------------------------------------------------------------------
// The release's title sheets in HD (port-only)
//
// PRESS START BUTTON, the USA sheet's NEW GAME / LOAD GAME, the Director's
// Cut's STANDARD / TRAINING / ADVANCED and the copyright lines are pictures in
// the release's sheets, not text. With HD textures on, each sheet gets an HD
// picture (HdTextures_BeginPicture) in which every text line of the table
// below is drawn again: the option lines in the title font exactly as the menu
// draws its own (centred where the art centres the line, in its colour), the
// copyright lines in the HD 8x8 font (FONTUS.TTF), smaller than the art's
// (TITLE_SHEET_COPY_SIZE): the line spread to the art's width, then drawn
// together about its centre. Everything else is the sheet's own texels,
// enlarged.
//
// A sheet only gets the picture when its ink is where the table says - every
// inked row inside a listed line, every listed line inked - so a release whose
// art is laid out differently keeps its own. A line whose font is missing
// keeps its art.
// ---------------------------------------------------------------------------
#define TITLE_SHEET_COPY_ROWS  7.0f   // the copyright art's capitals: the line's first 7 rows
#define TITLE_SHEET_COPY_SIZE  0.7f   // its HD size: capitals, gaps and width alike

struct TitleSheetLine {
    unsigned char top;       // first sheet row of the line's art
    unsigned char rows;      // its rows, descenders included
    unsigned char narrow;    // 1 = the 8x8 font (copyright), 0 = the title font
    const char* text;        // Latin-1: 0xA9 is the copyright sign
    const char* key;         // the locale's words for it, in globals/title.json
};

static const char kCopyrightUsa[] = "\xA9" "CAPCOM CO.,LTD.1996,1997 ALL RIGHTS RESERVED.";
static const char kCopyrightTwo1[] = "\xA9" "CAPCOM CO.,LTD.1996,1997,";
static const char kCopyrightTwo2[] = "\xA9" "CAPCOM U.S.A.,INC.1996, 97 ALL RIGHTS RESERVED.";
static const char kCopyrightDc1[] = "\xA9" "CAPCOM CO.,LTD.1996,1997";
static const char kCopyrightDc2[] = "\xA9" "CAPCOM U.S.A.,INC.1996,1997 ALL RIGHTS RESERVED.";

// data\t_start.tim / data\t_press.tim: PRESS ..., then the NEW GAME and LOAD
// GAME frames, each with its copyright line.
static const TitleSheetLine kSheetUsaStart[] = {
    {   5, 11, 0, "PRESS START BUTTON", "press_start" }, {  32, 9, 1, kCopyrightUsa, NULL },
    {  84, 11, 0, "NEW GAME", "new_game" },  { 102, 11, 0, "LOAD GAME", "load_game" }, { 131, 9, 1, kCopyrightUsa, NULL },
    { 176, 11, 0, "NEW GAME", "new_game" },  { 194, 11, 0, "LOAD GAME", "load_game" }, { 223, 9, 1, kCopyrightUsa, NULL },
};
static const TitleSheetLine kSheetUsaPress[] = {
    {   5, 11, 0, "PRESS ANY BUTTON", "press_any" }, {  32, 9, 1, kCopyrightUsa, NULL },
    {  84, 11, 0, "NEW GAME", "new_game" },  { 102, 11, 0, "LOAD GAME", "load_game" }, { 131, 9, 1, kCopyrightUsa, NULL },
    { 176, 11, 0, "NEW GAME", "new_game" },  { 194, 11, 0, "LOAD GAME", "load_game" }, { 223, 9, 1, kCopyrightUsa, NULL },
};
// The same sheets of the releases that print the copyright on two lines.
static const TitleSheetLine kSheetTwoStart[] = {
    {   5, 11, 0, "PRESS START BUTTON", "press_start" }, {  32, 9, 1, kCopyrightTwo1, NULL }, {  44, 9, 1, kCopyrightTwo2, NULL },
    {  84, 11, 0, "NEW GAME", "new_game" },  { 102, 11, 0, "LOAD GAME", "load_game" },
    { 131, 9, 1, kCopyrightTwo1, NULL }, { 143, 9, 1, kCopyrightTwo2, NULL },
    { 176, 11, 0, "NEW GAME", "new_game" },  { 194, 11, 0, "LOAD GAME", "load_game" },
    { 223, 9, 1, kCopyrightTwo1, NULL }, { 235, 9, 1, kCopyrightTwo2, NULL },
};
static const TitleSheetLine kSheetTwoPress[] = {
    {   5, 11, 0, "PRESS ANY BUTTON", "press_any" }, {  32, 9, 1, kCopyrightTwo1, NULL }, {  44, 9, 1, kCopyrightTwo2, NULL },
    {  84, 11, 0, "NEW GAME", "new_game" },  { 102, 11, 0, "LOAD GAME", "load_game" },
    { 131, 9, 1, kCopyrightTwo1, NULL }, { 143, 9, 1, kCopyrightTwo2, NULL },
    { 176, 11, 0, "NEW GAME", "new_game" },  { 194, 11, 0, "LOAD GAME", "load_game" },
    { 223, 9, 1, kCopyrightTwo1, NULL }, { 235, 9, 1, kCopyrightTwo2, NULL },
};
// The Director's Cut's page A (TitleScreen.cpp dc_title_build_page): cells 0-2
// of data\bt367oab.tim, 80 rows each.
static const TitleSheetLine kSheetDcMain[] = {
    {  23, 11, 0, "PRESS ANY BUTTON", "press_any" }, {  52, 9, 1, kCopyrightDc1, NULL }, { 62, 9, 1, kCopyrightDc2, NULL },
    {  91, 11, 0, "NEW GAME", "new_game" },  { 109, 11, 0, "LOAD GAME", "load_game" },
    { 171, 11, 0, "NEW GAME", "new_game" },  { 189, 11, 0, "LOAD GAME", "load_game" },
};
// Its page B: cells 3-6, cropped to 64 rows - the difficulty submenu, one cell
// per highlighted entry (the last is ADVANCED held, in green).
static const TitleSheetLine kSheetDcDifficulty[] = {
    {   8, 11, 0, "STANDARD", "standard" }, {  24, 11, 0, "TRAINING", "training" }, {  40, 11, 0, "ADVANCED", "advanced" },
    {  72, 11, 0, "STANDARD", "standard" }, {  88, 11, 0, "TRAINING", "training" }, { 104, 11, 0, "ADVANCED", "advanced" },
    { 136, 11, 0, "STANDARD", "standard" }, { 152, 11, 0, "TRAINING", "training" }, { 168, 11, 0, "ADVANCED", "advanced" },
    { 200, 11, 0, "STANDARD", "standard" }, { 216, 11, 0, "TRAINING", "training" }, { 232, 11, 0, "ADVANCED", "advanced" },
};

struct TitleSheet {
    const TitleSheetLine* lines;
    int count;
    const TitleSheetLine* altLines;   // another release's layout, or NULL
    int altCount;
};

static const TitleSheet kTitleSheets[TITLE_FONT_SHEET_COUNT] = {
    { kSheetUsaStart,     (int)(sizeof(kSheetUsaStart) / sizeof(kSheetUsaStart[0])),
      kSheetTwoStart,     (int)(sizeof(kSheetTwoStart) / sizeof(kSheetTwoStart[0])) },
    { kSheetUsaPress,     (int)(sizeof(kSheetUsaPress) / sizeof(kSheetUsaPress[0])),
      kSheetTwoPress,     (int)(sizeof(kSheetTwoPress) / sizeof(kSheetTwoPress[0])) },
    { kSheetDcMain,       (int)(sizeof(kSheetDcMain) / sizeof(kSheetDcMain[0])), NULL, 0 },
    { kSheetDcDifficulty, (int)(sizeof(kSheetDcDifficulty) / sizeof(kSheetDcDifficulty[0])), NULL, 0 },
};

// The copyright line: `text` in the 8x8 HD font, laid out as the art's line -
// the letters at the font's own advances and kerning plus one even tracking
// that makes the ink span sheet columns inkL .. inkR - then the whole of it
// drawn at TITLE_SHEET_COPY_SIZE about its centre, its capitals centred on
// the art's 7 rows. Draws into `cov` (sheetW * rows * scale); 0 if a glyph is
// missing.
static int hd_draw_copyright(const HdFont* font, int sheetW, int rows, float inkL, float inkR,
                             const char* text, int scale, unsigned char* cov)
{
    const float cap = TITLE_SHEET_COPY_ROWS * TITLE_SHEET_COPY_SIZE;
    const float fs = cap * (float)scale / (float)HdFont_CapHeight(font);
    const int rowsPx = rows * scale;
    float pos[TITLE_HD_MAX_CHARS];
    int glyphs[TITLE_HD_MAX_CHARS];
    int n = 0;
    float pen = 0.0f, first = 0.0f, last = 0.0f;
    int prev = 0, inked = 0, chars = 0;
    const int space = HdFont_Glyph(font, ' ');
    for (int i = 0; text[i] != '\0'; i++) {
        const int c = (unsigned char)text[i];
        const int g = (c == ' ') ? space : HdFont_Glyph(font, c);
        if (g == 0) return 0;
        if (n >= TITLE_HD_MAX_CHARS) return 0;
        pen += (float)HdFont_Kern(font, prev, g) * fs;
        int x0, y0, x1, y1;
        if (HdFont_GlyphBox(font, g, &x0, &y0, &x1, &y1)) {
            if (!inked) first = pen + (float)x0 * fs;
            last = pen + (float)x1 * fs;
            inked = 1;
        }
        glyphs[n] = g;
        pos[n++] = pen;
        pen += (float)HdFont_Advance(font, g) * fs;
        prev = g;
        chars++;
    }
    if (!inked || chars < 2) return 0;
    const float target = (inkR - inkL) * (float)scale * TITLE_SHEET_COPY_SIZE;
    const float track = (target - (last - first)) / (float)(chars - 1);
    const float shift = (inkL + inkR) * 0.5f * (float)scale - target * 0.5f - first;
    const float base = ((TITLE_SHEET_COPY_ROWS - cap) * 0.5f + cap) * (float)scale;
    memset(cov, 0, (size_t)sheetW * (size_t)rowsPx);
    for (int i = 0; i < n; i++) {
        if (!HdFont_AddGlyph(font, glyphs[i], fs, shift + pos[i] + track * (float)i, base,
                             cov, sheetW, rowsPx)) {
            return 0;
        }
    }
    return 1;
}

// The words a sheet line shows: the locale's, else the release's.
static const char* sheet_line_text(const TitleSheetLine& line)
{
    const char* t = (line.key != NULL) ? LocaleText_UiLatin1("title", line.key) : NULL;
    return (t != NULL && t[0] != '\0') ? t : line.text;
}

// Port-only: the locale's words in place of the sheet's own, in its 4bpp pixels
// and in the original typeface, each line in the colour its art has. This is
// also what translates a sheet with HD off. Lines the locale lacks keep their
// art.
static void localise_sheet(const TitleSheet& def, void* tim)
{
    unsigned char* t = (unsigned char*)tim;
    if (s_fontState <= 0 || *(unsigned int*)t != 0x10 || *(unsigned int*)(t + 4) != 8) return;
    unsigned char* image = t + 8 + *(unsigned int*)(t + 8);
    const int w = *(unsigned short*)(image + 8) * 4;
    const int h = *(unsigned short*)(image + 10);
    unsigned char* pix = image + 12;
    if (w != SHEET_W) return;
    for (int k = 0; k < def.count; k++) {
        const TitleSheetLine& line = def.lines[k];
        const char* text = (line.key != NULL) ? LocaleText_UiLatin1("title", line.key) : NULL;
        if (text == NULL || text[0] == '\0' || line.top + s_fontHeight > h) continue;
        const TitleGlyph* face = strncmp(line.key, "press", 5) == 0 ? s_narrow : s_glyphs;
        if (text_width(text, face) > SHEET_W) {
            dbg_printf("[TITLE] globals/title.json %s is wider than the sheet\n", line.key);
            continue;
        }
        // Its colour is the index most of the ink has; a release's own accents
        // go with the line.
        int counts[16] = { 0 };
        const int first = line.top - TITLE_FONT_LEAD;
        for (int y = first; y < line.top + line.rows && y < h; y++) {
            for (int x = 0; x < SHEET_STRIDE; x++) {
                const unsigned char b = pix[y * SHEET_STRIDE + x];
                counts[b & 0xF]++;
                counts[b >> 4]++;
            }
            memset(pix + y * SHEET_STRIDE, 0, SHEET_STRIDE);
        }
        int colour = 1;
        for (int i = 2; i < 16; i++) {
            if (counts[i] > counts[colour]) colour = i;
        }
        draw_text(pix, line.top, text, colour != 2, colour, face);
    }
}

// Whether every inked row of the sheet is inside one of `lines`.
static int sheet_ink_listed(const unsigned int* low, int w, int h,
                            const TitleSheetLine* lines, int count)
{
    for (int y = 0; y < h; y++) {
        int inked = 0;
        for (int x = 0; x < w && !inked; x++) inked = (low[y * w + x] >> 24) != 0;
        if (!inked) continue;
        int listed = 0;
        for (int k = 0; k < count && !listed; k++) {
            listed = y >= lines[k].top - (lines[k].narrow ? 0 : TITLE_FONT_LEAD) &&
                     y < lines[k].top + lines[k].rows;
        }
        if (!listed) return 0;
    }
    return 1;
}

void title_font_load_sheet(int sheet, void* tim, short texId, short pageOffset,
                             int slot, int unused, short posX, short posY,
                             unsigned int flags)
{
    unsigned int* low = NULL;
    unsigned int* hd = NULL;
    unsigned char* cov = NULL;
    int w = 0, h = 0, scale = 0, drawn = 0;

    // Loaded here as well: the release's sheet goes up before the menu's.
    title_font_load();
    const HdFont* black = title_hd_font();
    const HdFont* narrow = HdFont_Text();
    const TitleSheet* def = (sheet >= 0 && sheet < TITLE_FONT_SHEET_COUNT) ? &kTitleSheets[sheet] : NULL;
    if (tim != NULL && def != NULL) localise_sheet(*def, tim);
    if (tim != NULL && def != NULL && (black != NULL || narrow != NULL)) {
        low = (unsigned int*)malloc(sizeof(unsigned int) * SHEET_W * SHEET_H);
    }
    if (low != NULL && HdText_Tim4ToRgba(tim, low, SHEET_W * SHEET_H, &w, &h) && w == SHEET_W) {
        // The ink must be where the table has it.
        const TitleSheetLine* lines = def->lines;
        int lineCount = def->count;
        int ok = sheet_ink_listed(low, w, h, lines, lineCount);
        if (!ok && def->altLines != NULL) {
            lines = def->altLines;
            lineCount = def->altCount;
            ok = sheet_ink_listed(low, w, h, lines, lineCount);
        }
        if (!ok) dbg_printf("[TITLE] sheet %d is not laid out as expected - it keeps its art\n", sheet);
        if (ok) {
            scale = HdText_Scale();
            hd = (unsigned int*)malloc(sizeof(unsigned int) * (size_t)(w * scale) * (size_t)(h * scale));
            cov = (unsigned char*)malloc((size_t)(w * scale) * (size_t)((12 + TITLE_FONT_LEAD) * scale));
        }
        if (hd != NULL && cov != NULL) {
            const int hdW = w * scale, hdH = h * scale;
            // The sheet's own texels, enlarged.
            for (int y = 0; y < hdH; y++) {
                const unsigned int* src = low + (y / scale) * w;
                unsigned int* dst = hd + (size_t)y * (size_t)hdW;
                for (int x = 0; x < hdW; x++) dst[x] = src[x / scale];
            }
            for (int k = 0; k < lineCount; k++) {
                const TitleSheetLine& line = lines[k];
                if (line.top + line.rows > h || line.rows > 12) continue;
                // Where the art inks the line, and in what colour (its most
                // common one; the rest are its half-tone edges).
                int inkL = w, inkR = -1;
                unsigned int colours[8];
                int counts[8], used = 0;
                for (int y = line.top; y < line.top + line.rows; y++) {
                    for (int x = 0; x < w; x++) {
                        const unsigned int p = low[y * w + x];
                        if ((p >> 24) == 0) continue;
                        if (x < inkL) inkL = x;
                        if (x > inkR) inkR = x;
                        int c = 0;
                        while (c < used && colours[c] != p) c++;
                        if (c == used) {
                            if (used == 8) continue;
                            colours[used] = p;
                            counts[used++] = 0;
                        }
                        counts[c]++;
                    }
                }
                if (inkR < 0) continue;
                int best = 0;
                for (int c = 1; c < used; c++) {
                    if (counts[c] > counts[best]) best = c;
                }
                const unsigned int colour = colours[best] & 0x00FFFFFFu;
                const HdFont* font = line.narrow ? narrow : black;
                if (font == NULL) continue;
                if (!line.narrow) {
                    if (hd_draw_text(font, hd, hdW, hdH, line.top - TITLE_FONT_LEAD,
                                     line.rows + TITLE_FONT_LEAD,
                                     (float)(inkL + inkR + 1) * 0.5f, sheet_line_text(line), colour, scale, cov)) {
                        drawn++;
                    }
                    continue;
                }
                if (!hd_draw_copyright(font, hdW, line.rows, (float)inkL, (float)(inkR + 1),
                                       line.text, scale, cov)) {
                    continue;
                }
                // The line's band: clear in its colour, then its text.
                for (int y = line.top * scale; y < (line.top + line.rows) * scale; y++) {
                    unsigned int* dst = hd + (size_t)y * (size_t)hdW;
                    for (int x = 0; x < hdW; x++) dst[x] = colour;
                }
                HdText_Paint(cov, hdW, line.rows * scale, colour, hd, hdW, hdH, 0, line.top * scale);
                drawn++;
            }
        }
    }
    if (drawn > 0) {
        dbg_printf("[TITLE] title sheet %d: %d lines drawn in the HD fonts at %dx%d\n",
                   sheet, drawn, w * scale, h * scale);
        HdPictureScope picture(w, h, low, w * scale, h * scale, hd);
        LoadTexturePage(tim, texId, pageOffset, slot, unused, posX, posY, flags);
    } else {
        LoadTexturePage(tim, texId, pageOffset, slot, unused, posX, posY, flags);
    }
    free(cov);
    free(hd);
    free(low);
}
