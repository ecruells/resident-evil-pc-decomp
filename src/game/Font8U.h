// Font8U.h - Port-added: the 8x8 Unicode bitmap font (no original address).
//
// The original 8x8 text (PrintText8x8, Globals.h) draws the ASCII cells of the
// font sheet and stays as it is. Translated 8x8 text - a locale's line for the
// port's OPTIONS pages - can hold any character, so it is drawn with
// PrintText8x8U from its own font instead: 1269 8x8 glyphs (Latin, Greek,
// Cyrillic, symbols, kana; the launcher's tools/gen_font8u.py) in the style of the sheet's
// ASCII cells, which it repeats pixel for pixel, in the same 8-pixel
// cells, the same colour byte and the same tint as PrintText8x8.
//
// The font is a picture and its character list: FONT8U.WEBP (square cells,
// `columns` a row, alpha = coverage, brightness = shade of the text
// colour, any cell size) and FONT8U.JSON
// ({"columns": 32, "rows": ["ABC...", ...]}). Read from the locale
// (<locale>/data/font8u.webp + font8u.json), else from the base tree
// (Data/FONT8U.WEBP + FONT8U.JSON, which the Decomp Launcher writes). Format in
// its tools/gen_font8u.py.
#pragma once

// Whether the font could be loaded (it is loaded on the first call).
int Font8U_Available(void);

// Whether `utf8` holds a character beyond ASCII, i.e. one PrintText8x8 cannot
// draw.
int Font8U_NeedsUnicode(const char* utf8);

// PrintText8x8's colour byte and shadow flag over UTF-8 text: one 8-pixel cell
// per character, a character the font lacks drawn as '?'. Draws nothing when
// the font is not available.
void PrintText8x8U(short x, short y, unsigned char color, char shadow, const char* utf8);
