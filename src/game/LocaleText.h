// LocaleText.h - Port-added: game text from the active locale's JSON files
//
// The locale folders (docs/LOCALIZATION.md) hold the text as UTF-8 with tags
// for the message-stream control codes. This turns it into the glyph bytes the
// message renderer reads (UpdateMessageDisplay 0x004557b0, message_render_chars
// 0x00456020), against the locale's font: the USA fontus.tim layout or the
// Japanese FONT.TIM one, optionally remapped by "<locale>/data/font.json".
//
// Every getter returns NULL when the locale has no text for that entry; the
// caller then uses its built-in table (or the RDT's own message), which is the
// stock game's text. So a tree without locales behaves exactly as before.
#pragma once
#include <stddef.h>

// The glyphs the locale's data/font.json adds or remaps: for each, the
// character and its glyph bytes (1 or 2). Fills up to `max`, returns the
// count. The HD 8x14 font (HdText.cpp) draws those cells as these characters.
int LocaleText_CustomGlyphs(unsigned* codepoints, unsigned char (*bytes)[2],
                            unsigned char* lengths, int max);

// Global message table, index = msg_id & 0x3F (globals/messages.json).
const unsigned char* LocaleText_GlobalMessage(int index);

// Item names, index = item id - 1, and the 16 "unknown item" names
// (items/names.json; items/dc/names.json in Director's Cut mode).
const unsigned char* LocaleText_ItemName(int index, int dcMode);
const unsigned char* LocaleText_UnknownItemName(int index, int dcMode);

// Item examine texts, index = item id - 1 (items/descriptions.json;
// items/dc/descriptions.json in Director's Cut mode).
const unsigned char* LocaleText_ItemDescription(int index, int dcMode);

// Called once per room load with the RDT path the game built: loads that
// room's messages from stages/<mode>/<stageN>/<roomXYYZ>.json (falling back to
// stages/standard/). `mode` is "standard", "dc" or "saturn".
void LocaleText_NoteRoom(const char* rdtPath, const char* mode);

// Room message `index` (msg_id & 0x3F) for the room last noted, or NULL.
// `msgBase` is the RDT's own message table, used to check that the JSON was
// written for a room with the same number of messages.
const unsigned char* LocaleText_RoomMessage(int index, const unsigned char* msgBase);

// ---------------------------------------------------------------------------
// UI strings: globals/<kind>.json, a flat object of "key": "text".
//
// kind      drawn by                                    see
// title     the title menu's option strips (A-Z face)    TitleScreen.cpp
// save      the save / load screen                       SaveLoadScreen.cpp
// prompts   F9 dialogs, message Yes/No, item box         MainLoop / Rendering / MainMenu
// options   the original key / pad configuration labels  OptionsMenu.cpp
//           + "menu": {English: text} for the port's OPTIONS screens (GameOptions.cpp)
// battle    the Battle Game's screens (Saturn font)      saturn/SaturnBattle.cpp
//
// Every getter returns NULL (or the fallback) when the locale has no entry, so
// the caller keeps its built-in text. The pointers stay valid until the locale
// changes, which restarts the game.
// ---------------------------------------------------------------------------

// The entry as glyph bytes for PrintFormattedText / PrintText8x14Glyphs,
// ending in 0x01.
const unsigned char* LocaleText_UiGlyphs(const char* kind, const char* key);

// The same in fixed two-byte cells (each glyph padded with 0xFB, as STR_CELL /
// STR_JP_CELL do), cut or blank-padded to exactly `cells` cells, then 0x01: for
// the save screen's tables, which are sliced by byte offset.
const unsigned char* LocaleText_UiCells(const char* kind, const char* key, int cells);

// The entry as plain text for the ASCII-only paths (the 8x8 font, the title
// typeface): accents folded (É -> E), anything else outside ASCII -> '?';
// `upper` also upper-cases it. `fallback` when absent.
const char* LocaleText_UiAscii(const char* kind, const char* key, const char* fallback,
                               int upper);

// The entry in capitals for the title typeface, which draws accented letters:
// Latin-1, one byte a letter; anything outside it as LocaleText_UiAscii has it.
// NULL when absent.
const char* LocaleText_UiLatin1(const char* kind, const char* key);

// `key` of the "<kind>.json" object `table` as the locale wrote it (UTF-8,
// nothing folded), for the 8x8 Unicode font (Font8U.h, PrintText8x8U); `text`,
// the English wording, when there is no entry. With [Debug] ExportLocale=1 a
// missing entry is added to "globals/<kind>.todo.json".
const char* LocaleText_TranslateUtf8(const char* kind, const char* table, const char* key,
                                     const char* text);

// `utf8` for the ASCII-only fonts: accents folded, anything else '?'.
void LocaleText_FoldAscii(const char* utf8, char* out, size_t outSize);

// What a module hands the exporter: its built-in UI strings for the running
// layout, by key. Bytes() takes the glyph bytes a PrintFormattedText table
// holds (0xFB pads are dropped; `overlay` is a second string drawn at the same
// spot, whose non-blank cells fill the first's blanks, as the save screen's
// "DO NOT" + "       SAVE" does). Print14() takes a PrintText8x14 buffer
// (glyph index + 36, '(' / ')' its two bracket glyphs). Text() takes plain
// ASCII.
// One line of a table of texts: its key in the JSON, its English wording.
struct LocaleUiText {
    const char* key;
    const char* text;
};

struct LocaleUiSink {
    virtual void Bytes(const char* key, const unsigned char* bytes,
                       const unsigned char* overlay = 0) = 0;
    virtual void Print14(const char* key, const char* buffer) = 0;
    virtual void Text(const char* key, const char* text) = 0;
    // An object of texts, `name` its key. English wording, so en_us only.
    virtual void Table(const char* name, const LocaleUiText* rows, int count) = 0;
    virtual ~LocaleUiSink() {}
};

// The modules' built-in strings, one per globals/<kind>.json.
void SaveScreen_ExportText(LocaleUiSink& sink);    // save      SaveLoadScreen.cpp
void Prompts_ExportText(LocaleUiSink& sink);       // prompts   MainLoop.cpp
void OptionsMenu_ExportText(LocaleUiSink& sink);   // options   OptionsMenu.cpp
void TitleMenu_ExportText(LocaleUiSink& sink);     // title     TitleScreen.cpp
void SaturnBattle_ExportText(LocaleUiSink& sink);  // battle    saturn/SaturnBattle.cpp

// [Debug] ExportLocale=1 (Locale.h): writes the built-in global messages,
// item names and descriptions of the running layout to
// "<tree>/locales/<en_us|ja_jp>/" (and the DC tables for en_us), plus
// locales.json, each entry checked by encoding it back. Never overwrites a
// file. Runs once; a no-op without the switch.
void LocaleText_ExportBuiltin(void);
