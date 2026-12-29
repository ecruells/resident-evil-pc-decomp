// LocaleTextCodec.h - Port-added: locale text <-> message-stream glyph bytes
//
// Free of the game and the filesystem, so the Decomp Launcher (which writes the
// locale JSON) and tests/test_locale_codec.cpp build the same file. The string
// format is docs/LOCALIZATION.md §3; LocaleText.cpp has the summary.
#pragma once
#include <map>
#include <string>
#include <vector>

struct LtCharmap {
    // Japanese layout: FONT.TIM's glyph table (JpnFontTable.h); else the USA
    // fontus.tim one (STR()'s encodeChar).
    bool japanese = false;
    // The laboratory's kanji page (JpnFontTable.h `lab`): the Japanese text of
    // the rooms LtRoomIsLab names. Set it to read or write one of them.
    bool lab = false;
    // A locale's own glyphs (data/font.json), code point -> bytes. Checked first.
    std::map<unsigned, std::vector<unsigned char> > custom;
};

enum LtKind {
    LT_MESSAGE,   // ends with 01 N (or a yes/no post-action block)
    LT_NAME,      // an item name: ends with 07 (then 01)
};

// Does a room's Japanese text use the laboratory's kanji page? `mode` is
// "standard", "dc" or "saturn", `stage` and `room` the folder and file names
// ("stage5", "room5000"), lower case.
bool LtRoomIsLab(const std::string& mode, const std::string& stage, const std::string& room);
// The same for a global message: the two laboratory doors'.
bool LtGlobalIsLab(int index);

// UTF-8 text -> bytes, with the kind's tail and two zero bytes of padding.
// False (with `error` set) on a malformed tag.
bool LtEncode(const std::string& text, LtKind kind, const LtCharmap& map,
              std::vector<unsigned char>& out, std::string* error = 0);

// Bytes -> UTF-8 text, reading at most `avail` bytes; `*used` gets the bytes
// the string covers (its tail included). Inverse of LtEncode for those bytes.
std::string LtDecode(const unsigned char* p, size_t avail, LtKind kind, const LtCharmap& map,
                     size_t* used);
