// LocaleText.cpp - Port-added: game text from the active locale (see LocaleText.h).
//
// The string format (docs/LOCALIZATION.md §3):
//
//   text           each character -> glyph byte(s) through the locale charmap
//   "\n" / {br}    0x02 line break
//   {page:N}       0x03 N  page break; N = 0 waits for a button, else frames
//   {speed:N}      0x04 N  character delay
//   {color:N}      0x05 N  text CLUT row
//   {name:N}       0x06 N  item-name call (0 = the selected item)
//   {item}         05 01 06 00 05 00 - the selected item's name, highlighted
//                  (what the STR() "\i" escape writes)
//   {ret}          0x07   return from an item name
//   {yesno}        0x08   Yes/No prompt; what follows it is the post-action
//                  block handle_message_post_action reads, written as {x:..}
//   {end:N}        0x01 N  explicit terminator
//   {x:HH HH ..}   raw bytes
//
// A message string gets "01 00" appended unless it holds {end} or {yesno}
// (those carry their own tail). An item name gets "07 01" unless it has {ret}.

#include "LocaleText.h"
#include "LocaleTextCodec.h"
#include "../system/Locale.h"
#include "../system/Json.h"
#include "../DebugPrint.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

namespace {

typedef std::vector<unsigned char> Bytes;

enum Kind { KIND_MESSAGE, KIND_NAME };

// ---------------------------------------------------------------------------
// Charmap: the layout's built-in glyph table plus data/font.json
// ---------------------------------------------------------------------------
std::string s_charmapLocale;
LtCharmap s_charmap;

const LtCharmap& Charmap()
{
    if (s_charmapLocale == Locale_Id()) return s_charmap;
    s_charmapLocale = Locale_Id();
    s_charmap = LtCharmap();
    s_charmap.japanese = Locale_IsJapanese() != 0;

    char path[300];
    JsonValue root;
    if (Locale_FilePath("data/font.json", path, sizeof(path)) == NULL ||
        !Json_ParseFile(path, root)) {
        return s_charmap;
    }
    // {"glyphs": {"Ä": 120, "ß": [248, 30]}} - one character per key.
    const JsonValue& glyphs = root["glyphs"];
    for (std::map<std::string, JsonValue>::const_iterator it = glyphs.object.begin();
         it != glyphs.object.end(); ++it) {
        const unsigned char* k = (const unsigned char*)it->first.c_str();
        unsigned cp = 0;
        if (k[0] < 0x80) cp = k[0];
        else if ((k[0] & 0xE0) == 0xC0) cp = ((k[0] & 0x1Fu) << 6) | (k[1] & 0x3Fu);
        else if ((k[0] & 0xF0) == 0xE0)
            cp = ((k[0] & 0x0Fu) << 12) | ((k[1] & 0x3Fu) << 6) | (k[2] & 0x3Fu);
        else if ((k[0] & 0xF8) == 0xF0)
            cp = ((k[0] & 0x07u) << 18) | ((k[1] & 0x3Fu) << 12) | ((k[2] & 0x3Fu) << 6) |
                 (k[3] & 0x3Fu);
        Bytes b;
        if (it->second.IsNumber()) {
            b.push_back((unsigned char)it->second.number);
        } else {
            for (size_t i = 0; i < it->second.array.size(); i++) {
                b.push_back((unsigned char)it->second.array[i].number);
            }
        }
        if (!b.empty()) s_charmap.custom[cp] = b;
    }
    dbg_printf("[locale] %s: %d custom glyph(s)\n", path, (int)s_charmap.custom.size());
    return s_charmap;
}

bool Encode(const std::string& text, Kind kind, Bytes& out, const char* where, bool lab = false)
{
    LtCharmap labMap;
    if (lab) {
        labMap = Charmap();
        labMap.lab = true;
    }
    std::string err;
    if (LtEncode(text, kind == KIND_NAME ? LT_NAME : LT_MESSAGE, lab ? labMap : Charmap(), out,
                 &err)) {
        return true;
    }
    dbg_printf("[locale] %s: %s\n", where, err.c_str());
    return false;
}

// ---------------------------------------------------------------------------
// Tables
// ---------------------------------------------------------------------------
struct Table {
    std::vector<Bytes> entries;
    std::vector<bool> present;

    const unsigned char* Get(int i) const
    {
        if (i < 0 || i >= (int)entries.size() || !present[(size_t)i]) return NULL;
        return entries[(size_t)i].data();
    }
};

// Fills `t` from array `list`; null / missing entries stay absent. `lab`: text
// drawn with the laboratory's kanji page (LtCharmap).
void FillTable(Table& t, const JsonValue& list, Kind kind, const char* where, bool lab = false)
{
    t.entries.assign(list.array.size(), Bytes());
    t.present.assign(list.array.size(), false);
    for (size_t i = 0; i < list.array.size(); i++) {
        if (!list.array[i].IsString()) continue;
        char w[200];
        snprintf(w, sizeof(w), "%s[%d]", where, (int)i);
        if (Encode(list.array[i].string, kind, t.entries[i], w, lab)) t.present[i] = true;
    }
}

struct LocaleTables {
    std::string locale;
    Table messages;
    Table names, unknown, descriptions;
    Table dcNames, dcUnknown, dcDescriptions;
    bool hasDcNames = false, hasDcDescriptions = false;
};

LocaleTables s_tables;

bool LoadJson(const char* rel, JsonValue& out)
{
    char path[300];
    return Locale_FilePath(rel, path, sizeof(path)) != NULL && Json_ParseFile(path, out);
}

LocaleTables& Tables()
{
    if (s_tables.locale == Locale_Id()) return s_tables;
    s_tables = LocaleTables();
    s_tables.locale = Locale_Id();

    JsonValue v;
    if (LoadJson("globals/messages.json", v)) {
        FillTable(s_tables.messages, v["messages"], KIND_MESSAGE, "globals/messages.json");
    }
    if (LoadJson("items/names.json", v)) {
        FillTable(s_tables.names, v["names"], KIND_NAME, "items/names.json names");
        FillTable(s_tables.unknown, v["unexamined"], KIND_NAME, "items/names.json unexamined");
    }
    if (LoadJson("items/descriptions.json", v)) {
        FillTable(s_tables.descriptions, v["descriptions"], KIND_MESSAGE,
                  "items/descriptions.json");
    }
    if (LoadJson("items/dc/names.json", v)) {
        s_tables.hasDcNames = true;
        FillTable(s_tables.dcNames, v["names"], KIND_NAME, "items/dc/names.json names");
        FillTable(s_tables.dcUnknown, v["unexamined"], KIND_NAME, "items/dc/names.json unexamined");
    }
    if (LoadJson("items/dc/descriptions.json", v)) {
        s_tables.hasDcDescriptions = true;
        FillTable(s_tables.dcDescriptions, v["descriptions"], KIND_MESSAGE,
                  "items/dc/descriptions.json");
    }
    dbg_printf("[locale] %s: %d messages, %d names, %d descriptions%s\n", Locale_Id(),
               (int)s_tables.messages.entries.size(), (int)s_tables.names.entries.size(),
               (int)s_tables.descriptions.entries.size(),
               (s_tables.hasDcNames || s_tables.hasDcDescriptions) ? " (+DC)" : "");
    return s_tables;
}

// A locale without a DC table of its own gets the DC's edits applied to its
// standard one - the same relocations Rendering.cpp / RoomInit.cpp make for
// DC + Japanese, which hold for any language because the tables share their
// layout: item 0x04 takes BERETTA (0x02), 0x0D LOCKPICK (0x31) and the two
// crest halves MOON CREST (0x2C); their descriptions take 0x02's and the
// "nothing important" text (0x1D).
int DcNameSource(int index)
{
    switch (index + 1) {
    case 0x04: return 0x02 - 1;
    case 0x0D: return 0x31 - 1;
    case 0x31: return 0x2C - 1;
    case 0x32: return 0x2C - 1;
    default:   return index;
    }
}

int DcDescriptionSource(int index)
{
    switch (index + 1) {
    case 0x04: return 0x02 - 1;
    case 0x31: return 0x1D - 1;
    case 0x32: return 0x1D - 1;
    default:   return index;
    }
}

// ---------------------------------------------------------------------------
// Rooms
// ---------------------------------------------------------------------------
struct RoomText {
    std::string key;      // "<mode>/<stage>/<room>" it was loaded for
    std::string source;   // the file it came from
    Table messages;
    int checked = 0;      // 0 = not yet, 1 = matches the RDT, -1 = rejected
};

RoomText s_room;

// The last two components of `path` ("stage1", "room1000"), the extension
// dropped and lower-cased.
bool RoomKey(const char* path, std::string& stage, std::string& room)
{
    const char* end = path + strlen(path);
    const char* dot = strrchr(path, '.');
    if (dot == NULL) dot = end;
    const char* nameStart = dot;
    while (nameStart > path && nameStart[-1] != '\\' && nameStart[-1] != '/') nameStart--;
    if (nameStart == path) return false;
    const char* stageEnd = nameStart - 1;
    const char* stageStart = stageEnd;
    while (stageStart > path && stageStart[-1] != '\\' && stageStart[-1] != '/') stageStart--;
    room.assign(nameStart, (size_t)(dot - nameStart));
    stage.assign(stageStart, (size_t)(stageEnd - stageStart));
    for (size_t i = 0; i < room.size(); i++) room[i] = (char)tolower((unsigned char)room[i]);
    for (size_t i = 0; i < stage.size(); i++) stage[i] = (char)tolower((unsigned char)stage[i]);
    return !room.empty() && !stage.empty();
}

}  // namespace

int LocaleText_CustomGlyphs(unsigned* codepoints, unsigned char (*bytes)[2],
                            unsigned char* lengths, int max)
{
    const LtCharmap& map = Charmap();
    int n = 0;
    for (std::map<unsigned, std::vector<unsigned char> >::const_iterator it = map.custom.begin();
         it != map.custom.end() && n < max; ++it) {
        if (it->second.empty() || it->second.size() > 2) continue;
        codepoints[n] = it->first;
        bytes[n][0] = it->second[0];
        bytes[n][1] = it->second.size() > 1 ? it->second[1] : 0;
        lengths[n] = (unsigned char)it->second.size();
        n++;
    }
    return n;
}

const unsigned char* LocaleText_GlobalMessage(int index)
{
    return Tables().messages.Get(index);
}

const unsigned char* LocaleText_ItemName(int index, int dcMode)
{
    LocaleTables& t = Tables();
    if (dcMode) {
        if (t.hasDcNames) return t.dcNames.Get(index);
        return t.names.Get(DcNameSource(index));
    }
    return t.names.Get(index);
}

const unsigned char* LocaleText_UnknownItemName(int index, int dcMode)
{
    LocaleTables& t = Tables();
    if (dcMode && t.hasDcNames) return t.dcUnknown.Get(index);
    return t.unknown.Get(index);
}

const unsigned char* LocaleText_ItemDescription(int index, int dcMode)
{
    LocaleTables& t = Tables();
    if (dcMode) {
        if (t.hasDcDescriptions) return t.dcDescriptions.Get(index);
        return t.descriptions.Get(DcDescriptionSource(index));
    }
    return t.descriptions.Get(index);
}

void LocaleText_NoteRoom(const char* rdtPath, const char* mode)
{
    std::string stage, room;
    if (rdtPath == NULL || mode == NULL || !RoomKey(rdtPath, stage, room)) {
        s_room = RoomText();
        return;
    }
    const std::string key = std::string(Locale_Id()) + ":" + mode + "/" + stage + "/" + room;
    if (s_room.key == key) {
        s_room.checked = 0;   // same room again: re-check against the fresh RDT
        return;
    }
    s_room = RoomText();
    s_room.key = key;

    // A mode room falls back to standard/ only when the locale has a folder
    // for that mode: stages/dc/ holds just the rooms whose text differs, so a
    // missing room there means "as standard". Without the folder the locale
    // never covered the mode (ja_jp has no Japanese DC to take it from), and
    // a standard room with the same message count may still say something
    // else, so the RDT's own text is kept, as before locales.
    char modeDir[64];
    snprintf(modeDir, sizeof(modeDir), "stages/%s", mode);
    const bool standardFallback =
        strcmp(mode, "standard") != 0 && Locale_HasFolder(modeDir) != 0;
    const char* modes[2] = { mode, "standard" };
    for (int m = 0; m < 2; m++) {
        if (m == 1 && !standardFallback) break;
        char rel[200];
        snprintf(rel, sizeof(rel), "stages/%s/%s/%s.json", modes[m], stage.c_str(), room.c_str());
        JsonValue v;
        if (!LoadJson(rel, v)) continue;
        s_room.source = rel;
        FillTable(s_room.messages, v["messages"], KIND_MESSAGE, rel,
                  LtRoomIsLab(mode, stage, room));
        break;
    }
}

// The Yes/No prompt and the post-action block behind it, "" without one.
static std::string YesNoBlock(const unsigned char* bytes)
{
    const std::string text = LtDecode(bytes, 1024, LT_MESSAGE, Charmap(), NULL);
    const size_t at = text.find("{yesno}");
    return at == std::string::npos ? std::string() : text.substr(at);
}

const unsigned char* LocaleText_RoomMessage(int index, const unsigned char* msgBase)
{
    if (s_room.messages.entries.empty()) return NULL;
    if (s_room.checked == 0) {
        // The offset table comes first, so its first entry / 2 is the count.
        const int count = (msgBase != NULL) ? (*(const unsigned short*)msgBase) / 2 : -1;
        if (count == (int)s_room.messages.entries.size()) {
            s_room.checked = 1;
        } else {
            s_room.checked = -1;
            dbg_printf("[locale] %s has %d messages, the room has %d - using those both have\n",
                       s_room.source.c_str(), (int)s_room.messages.entries.size(), count);
        }
    }
    const unsigned char* text = s_room.messages.Get(index);
    if (s_room.checked > 0 || text == NULL) return text;
    // Releases only append messages to a room (the Director's Cut's dining room
    // has one more than the original's, the Japanese ROOM3050 two more than the
    // USA one), so the ones both have are the same - except that a Yes/No
    // message must keep the actions the room's script expects.
    if (msgBase == NULL) return NULL;
    const unsigned short* offsets = (const unsigned short*)msgBase;
    if (index < 0 || index >= offsets[0] / 2) return NULL;
    return YesNoBlock(text) == YesNoBlock(msgBase + offsets[index]) ? text : NULL;
}

// ---------------------------------------------------------------------------
// [Debug] ExportLocale=1: the built-in tables as locale JSON
// ---------------------------------------------------------------------------
#include "../Globals.h"
#include "../system/AssetPath.h"
#include "../platform/platform.h"
#include "dc/ItemNames.h"
#include "dc/ItemDescriptions.h"

namespace {

// Every parent of `path` (a file path), created in turn.
void MakeParents(const char* path)
{
    std::string p(path);
    for (size_t i = 1; i < p.size(); i++) {
        if (p[i] == '/' || p[i] == '\\') {
            const std::string dir = p.substr(0, i);
            if (dir.size() > 2 || dir[dir.size() - 1] != ':') plat_mkdir(dir.c_str());
        }
    }
}

struct Exporter {
    std::string dir;   // "<tree>/locales/<id>/"
    LtCharmap map;
    int written = 0, skipped = 0, entries = 0, mismatches = 0;

    // One entry as JSON text, checked by encoding it back.
    void Entry(std::string& json, const unsigned char* bytes, LtKind kind, const char* where, int i)
    {
        if (bytes == NULL) {
            json += "null";
            return;
        }
        size_t used = 0;
        // The static strings are zero padded; 1 KB covers the longest.
        const std::string text = LtDecode(bytes, 1024, kind, map, &used);
        Bytes back;
        entries++;
        if (!LtEncode(text, kind, map, back) || back.size() < used ||
            memcmp(back.data(), bytes, used) != 0) {
            mismatches++;
            dbg_printf("[locale] export %s[%d] does not round-trip\n", where, i);
        }
        Json_AppendString(json, text);
    }

    void Array(std::string& json, const char* key, const unsigned char* const* table, int count,
               LtKind kind, const char* where)
    {
        json += "  ";
        Json_AppendString(json, key);
        json += ": [\n";
        for (int i = 0; i < count; i++) {
            json += "    ";
            map.lab = strcmp(where, "messages") == 0 && LtGlobalIsLab(i);
            Entry(json, table[i], kind, where, i);
            map.lab = false;
            json += (i + 1 < count) ? ",\n" : "\n";
        }
        json += "  ]";
    }

    void Write(const char* rel, const std::string& json)
    {
        char raw[400];
        char path[400];
        snprintf(raw, sizeof(raw), "%s%s", dir.c_str(), rel);
        plat_normalize_path(raw, path, sizeof(path));
        FILE* f = fopen(path, "rb");
        if (f != NULL) {
            fclose(f);
            skipped++;
            dbg_printf("[locale] export: %s exists, left alone\n", path);
            return;
        }
        MakeParents(path);
        if (plat_file_write(path, json.data(), json.size())) {
            written++;
        } else {
            dbg_printf("[locale] export: could not write %s\n", path);
        }
    }
};

// One room's messages as JSON text entries; false when the RDT has none.
bool RoomTexts(const char* path, const LtCharmap& map, std::vector<std::string>& out)
{
    size_t size = 0;
    unsigned char* d = (unsigned char*)plat_file_read_all(path, &size);
    if (d == NULL) return false;
    out.clear();
    bool ok = false;
    if (size >= 0x78) {
        const unsigned base = (unsigned)(d[0x74] | (d[0x75] << 8) | (d[0x76] << 16) |
                                         ((unsigned)d[0x77] << 24));
        if (base != 0 && base + 2 <= size) {
            const unsigned count = (unsigned)(d[base] | (d[base + 1] << 8)) / 2;
            if (count > 0 && count <= 64 && base + count * 2 <= size) {
                std::vector<size_t> starts;
                for (unsigned k = 0; k < count; k++) {
                    starts.push_back(base + (size_t)(d[base + k * 2] | (d[base + k * 2 + 1] << 8)));
                }
                for (unsigned k = 0; k < count; k++) {
                    const size_t at = starts[k];
                    if (at >= size) { out.push_back(""); continue; }
                    size_t limit = size;
                    for (size_t j = 0; j < starts.size(); j++) {
                        if (starts[j] > at && starts[j] < limit) limit = starts[j];
                    }
                    out.push_back(LtDecode(d + at, limit - at, LT_MESSAGE, map, NULL));
                }
                ok = true;
            }
        }
    }
    free(d);
    return ok;
}

struct DirList {
    std::vector<std::string> names;
    bool dirs;
    static void Visit(const char* name, BOOL isDir, void* user)
    {
        DirList* l = (DirList*)user;
        if ((isDir != 0) == l->dirs) l->names.push_back(name);
    }
};

bool StartsWithNoCase(const std::string& s, const char* prefix)
{
    for (size_t i = 0; prefix[i] != '\0'; i++) {
        if (i >= s.size() || tolower((unsigned char)s[i]) != prefix[i]) return false;
    }
    return true;
}

std::string Lower(std::string s)
{
    for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]);
    return s;
}

// Every stageN/roomXYYZ.rdt under `root` into stages/<mode>/. For a mode
// other than standard a room whose text is the standard room's is skipped:
// the game falls back to standard/ for it (LocaleText_NoteRoom).
void ExportStages(Exporter& ex, const char* root, const char* mode,
                  std::map<std::string, std::vector<std::string> >& standard)
{
    char norm[300];
    plat_normalize_path(root, norm, sizeof(norm));
    DirList stages;
    stages.dirs = true;
    if (!plat_dir_list(norm, DirList::Visit, &stages)) return;
    int rooms = 0, same = 0;
    std::string base(norm);
    if (!base.empty() && base[base.size() - 1] != '/' && base[base.size() - 1] != '\\') {
        base += '/';
    }
    for (size_t s = 0; s < stages.names.size(); s++) {
        if (!StartsWithNoCase(stages.names[s], "stage")) continue;
        // The Saturn's Battle Game rooms keep the campaign's Japanese text even on
        // the USA disc, and nothing in them ever shows it: no western export.
        if (!ex.map.japanese && Lower(stages.names[s]) == "stage8") continue;
        const std::string stageDir = base + stages.names[s];
        DirList files;
        files.dirs = false;
        if (!plat_dir_list(stageDir.c_str(), DirList::Visit, &files)) continue;
        for (size_t f = 0; f < files.names.size(); f++) {
            const std::string name = Lower(files.names[f]);
            if (!StartsWithNoCase(name, "room") || name.size() < 5 ||
                name.compare(name.size() - 4, 4, ".rdt") != 0) {
                continue;
            }
            std::vector<std::string> texts;
            const std::string file = stageDir + "/" + files.names[f];
            const std::string room = name.substr(0, name.size() - 4);
            LtCharmap map = ex.map;
            map.lab = LtRoomIsLab(mode, Lower(stages.names[s]), room);
            if (!RoomTexts(file.c_str(), map, texts)) continue;
            const std::string key = Lower(stages.names[s]) + "/" + room;
            if (strcmp(mode, "standard") == 0) {
                standard[key] = texts;
            } else {
                std::map<std::string, std::vector<std::string> >::const_iterator it =
                    standard.find(key);
                if (it != standard.end() && it->second == texts) {
                    same++;
                    continue;
                }
            }
            std::string json = "{\n  \"messages\": [\n";
            for (size_t k = 0; k < texts.size(); k++) {
                json += "    ";
                Json_AppendString(json, texts[k]);
                json += (k + 1 < texts.size()) ? ",\n" : "\n";
            }
            json += "  ]\n}\n";
            ex.Write(("stages/" + std::string(mode) + "/" + key + ".json").c_str(), json);
            rooms++;
        }
    }
    dbg_printf("[locale] export stages/%s: %d room(s), %d same as standard\n", mode, rooms, same);
}

// The glyph cells of a PrintFormattedText string up to its 0x01 terminator:
// one byte each, or 0xF8/0xF9/0xFA and the byte after. 0xFB pads (which
// neither draw nor advance) are dropped.
void GlyphCells(const unsigned char* p, std::vector<Bytes>& out)
{
    out.clear();
    if (p == NULL) return;
    for (size_t i = 0; i < 1024 && p[i] != 0x01; i++) {
        const unsigned char b = p[i];
        if (b == 0xFB) continue;
        Bytes cell(1, b);
        if (b >= 0xF8 && b <= 0xFA && p[i + 1] != 0x01) cell.push_back(p[++i]);
        out.push_back(cell);
    }
}

// globals/<kind>.json from a module's LocaleUiSink calls.
struct UiExporter : LocaleUiSink {
    Exporter& ex;
    std::string json;
    int count = 0;

    explicit UiExporter(Exporter& e) : ex(e) {}

    void Begin()
    {
        json = "{\n";
        count = 0;
    }

    void End(const char* rel)
    {
        if (count == 0) return;
        json += "\n}\n";
        ex.Write(rel, json);
    }

    void Add(const char* key, const std::string& text)
    {
        if (count++ > 0) json += ",\n";
        json += "  ";
        Json_AppendString(json, key);
        json += ": ";
        Json_AppendString(json, text);
    }

    void Table(const char* name, const LocaleUiText* rows, int n)
    {
        if (ex.map.japanese) return;   // the texts are English
        if (count++ > 0) json += ",\n";
        json += "  ";
        Json_AppendString(json, name);
        json += ": {\n";
        for (int i = 0; i < n; i++) {
            json += "    ";
            Json_AppendString(json, rows[i].key);
            json += ": ";
            Json_AppendString(json, rows[i].text);
            json += (i + 1 < n) ? ",\n" : "\n";
        }
        json += "  }";
    }

    void Cells(const char* key, const std::vector<std::vector<unsigned char> >& cells)
    {
        std::vector<unsigned char> flat;
        for (size_t i = 0; i < cells.size(); i++) {
            flat.insert(flat.end(), cells[i].begin(), cells[i].end());
        }
        const size_t textBytes = flat.size();
        flat.push_back(0x01);
        flat.push_back(0x00);
        size_t used = 0;
        const std::string text = LtDecode(flat.data(), flat.size(), LT_MESSAGE, ex.map, &used);
        std::vector<unsigned char> back;
        ex.entries++;
        if (!LtEncode(text, LT_MESSAGE, ex.map, back) || back.size() < textBytes ||
            memcmp(back.data(), flat.data(), textBytes) != 0) {
            ex.mismatches++;
            dbg_printf("[locale] export %s does not round-trip\n", key);
        }
        Add(key, text);
    }

    void Bytes(const char* key, const unsigned char* bytes, const unsigned char* overlay) override
    {
        std::vector<std::vector<unsigned char> > cells, over;
        GlyphCells(bytes, cells);
        GlyphCells(overlay, over);
        for (size_t i = 0; i < over.size(); i++) {
            if (i >= cells.size()) cells.push_back(over[i]);
            else if (cells[i].size() == 1 && cells[i][0] == 0x00) cells[i] = over[i];
        }
        Cells(key, cells);
    }

    void Print14(const char* key, const char* buffer) override
    {
        std::vector<std::vector<unsigned char> > cells;
        for (size_t i = 0; buffer[i] != '\0'; i++) {
            const unsigned char c = (unsigned char)buffer[i];
            unsigned char g;
            if (c == ' ') g = 0x00;
            else if (c == '(') g = 0x37;
            else if (c == ')') g = 0x39;
            else g = (unsigned char)(c - 36);
            cells.push_back(std::vector<unsigned char>(1, g));
        }
        Cells(key, cells);
    }

    void Text(const char* key, const char* text) override
    {
        Add(key, text);
    }
};

}  // namespace

void LocaleText_ExportBuiltin(void)
{
    static int done = 0;
    if (done || !Locale_ExportRequested()) return;
    done = 1;

    const bool jpn = Locale_IsJapanese() != 0;
    const char* id = jpn ? "ja_jp" : "en_us";
    Exporter ex;
    ex.dir = std::string(GetAssetRoot()) + "locales/" + id + "/";
    ex.map.japanese = jpn;

    std::string json = "{\n";
    ex.Array(json, "messages",
             jpn ? (const unsigned char* const*)global_messages_jpn
                 : (const unsigned char* const*)global_messages,
             64, LT_MESSAGE, "messages");
    json += "\n}\n";
    ex.Write("globals/messages.json", json);

    json = "{\n";
    ex.Array(json, "names", jpn ? g_ItemNamePointersJpn : g_ItemNamePointers, 128, LT_NAME,
             "names");
    json += ",\n";
    ex.Array(json, "unexamined", jpn ? g_UnknownItemNamePointersJpn : g_UnknownItemNamePointers, 16,
             LT_NAME, "unexamined");
    json += "\n}\n";
    ex.Write("items/names.json", json);

    json = "{\n";
    ex.Array(json, "descriptions",
             jpn ? (const unsigned char* const*)g_ItemDescriptionsJpn
                 : (const unsigned char* const*)g_ItemDescriptions,
             79, LT_MESSAGE, "descriptions");
    json += "\n}\n";
    ex.Write("items/descriptions.json", json);

    // The Director's Cut has an English table of its own; the Japanese DC
    // text is the standard table relocated (LocaleText: DcNameSource), so
    // ja_jp gets no items/dc/. The port keeps the two PC sub machine guns in
    // DC mode, so those entries are the USA ones, as dc_usa_item_names /
    // dc_usa_item_descriptions build them.
    if (!jpn) {
        const unsigned char* names[DC_ITEM_NAME_COUNT];
        for (int i = 0; i < DC_ITEM_NAME_COUNT; i++) names[i] = g_dcItemNamePointers[i];
        names[ITEM_INGRAM - 1] = g_ItemNamePointers[ITEM_INGRAM - 1];
        names[ITEM_MINIMI - 1] = g_ItemNamePointers[ITEM_MINIMI - 1];
        json = "{\n";
        ex.Array(json, "names", names, DC_ITEM_NAME_COUNT, LT_NAME, "dc names");
        json += ",\n";
        ex.Array(json, "unexamined", g_UnknownItemNamePointers, 16, LT_NAME, "dc unexamined");
        json += "\n}\n";
        ex.Write("items/dc/names.json", json);

        const unsigned char* desc[DC_ITEM_DESCRIPTION_COUNT];
        for (int i = 0; i < DC_ITEM_DESCRIPTION_COUNT; i++) desc[i] = g_dcItemDescriptions[i];
        desc[0x4d] = g_ItemDescriptions[0x4d];
        desc[0x4e] = g_ItemDescriptions[0x4e];
        json = "{\n";
        ex.Array(json, "descriptions", desc, DC_ITEM_DESCRIPTION_COUNT, LT_MESSAGE,
                 "dc descriptions");
        json += "\n}\n";
        ex.Write("items/dc/descriptions.json", json);
    }

    // Room text: the tree's rooms, then each mode overlay's that differ. An
    // overlay is exported only into the locale its text is written in, or a
    // Japanese base tree would get the English DC's rooms as ja_jp:
    //   DC/      the USA PS1 discs (SLUS_005.51 / SLUS_007.47), western
    //   SATURN/  the USA Saturn, western
    std::map<std::string, std::vector<std::string> > standard;
    ExportStages(ex, GetAssetRoot(), "standard", standard);
    char overlay[300];
    if (!jpn && AssetSiblingPath("DC", "", overlay, sizeof(overlay)) != NULL) {
        ExportStages(ex, overlay, "dc", standard);
    }
    if (!jpn && AssetSiblingPath("SATURN", "", overlay, sizeof(overlay)) != NULL) {
        ExportStages(ex, overlay, "saturn", standard);
    }

    // The UI strings, one file per kind, from each module's built-in table.
    {
        UiExporter ui(ex);
        ui.Begin();  SaveScreen_ExportText(ui);      ui.End("globals/save.json");
        ui.Begin();  Prompts_ExportText(ui);         ui.End("globals/prompts.json");
        ui.Begin();  OptionsMenu_ExportText(ui);     ui.End("globals/options.json");
        ui.Begin();  TitleMenu_ExportText(ui);       ui.End("globals/title.json");
        ui.Begin();  SaturnBattle_ExportText(ui);    ui.End("globals/battle.json");
    }

    // The list, so the locale can be picked; never overwritten either.
    Exporter list;
    list.dir = std::string(GetAssetRoot()) + "locales/";
    list.Write("locales.json",
               "{\n"
               "  \"default\": \"en_us\",\n"
               "  \"locales\": [\n"
               "    { \"id\": \"en_us\", \"name\": \"ENGLISH\", \"layout\": \"western\" },\n"
               "    { \"id\": \"ja_jp\", \"name\": \"JAPANESE\", \"layout\": \"japanese\" }\n"
               "  ]\n"
               "}\n");

    dbg_printf("[locale] export %s: %d file(s) written, %d left alone, %d entries, "
               "%d not round-tripping\n",
               id, ex.written, ex.skipped, ex.entries, ex.mismatches);
}

// ---------------------------------------------------------------------------
// UI strings: globals/<kind>.json
// ---------------------------------------------------------------------------
namespace {

struct UiFile {
    bool loaded = false;
    JsonValue root;
    std::map<std::string, Bytes> glyphs;        // key -> glyph bytes + 0x01
    std::map<std::string, Bytes> cells;         // "<cells>:key" -> cell bytes + 0x01
    std::map<std::string, std::string> ascii;   // "<table>\x1f<key>" -> folded text
    std::map<std::string, std::string> todo;    // [Debug] ExportLocale: missing menu text
};

std::string s_uiLocale;
std::map<std::string, UiFile> s_ui;

UiFile& Ui(const char* kind)
{
    if (s_uiLocale != Locale_Id()) {
        s_ui.clear();
        s_uiLocale = Locale_Id();
    }
    UiFile& f = s_ui[kind];
    if (!f.loaded) {
        f.loaded = true;
        const std::string rel = std::string("globals/") + kind + ".json";
        if (LoadJson(rel.c_str(), f.root)) {
            dbg_printf("[locale] %s: %d entr%s\n", rel.c_str(), (int)f.root.object.size(),
                       f.root.object.size() == 1 ? "y" : "ies");
        }
    }
    return f;
}

// One UTF-8 code point from `s` at `i`, `i` moved past it.
unsigned NextCodePoint(const std::string& s, size_t& i)
{
    const unsigned char c = (unsigned char)s[i++];
    int extra = 0;
    unsigned cp = c;
    if (c >= 0xF0) { cp = c & 0x07u; extra = 3; }
    else if (c >= 0xE0) { cp = c & 0x0Fu; extra = 2; }
    else if (c >= 0xC0) { cp = c & 0x1Fu; extra = 1; }
    while (extra-- > 0 && i < s.size()) cp = (cp << 6) | ((unsigned char)s[i++] & 0x3Fu);
    return cp;
}

// UTF-8 to what an ASCII-only font can draw: Latin-1 letters lose their
// accents, typographic quotes and dashes become ASCII, the rest '?'.
std::string FoldAscii(const std::string& s, bool upper)
{
    // U+00C0..U+00FF, one ASCII letter each ('?' = no fold).
    static const char kLatin1[] =
        "AAAAAAACEEEEIIIIDNOOOOO?OUUUUY?s"
        "aaaaaaaceeeeiiiidnooooo?ouuuuy?y";
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned cp = NextCodePoint(s, i);
        char c;
        if (cp < 0x80) c = (char)cp;
        else if (cp >= 0xC0 && cp <= 0xFF) c = kLatin1[cp - 0xC0];
        else if (cp == 0x2018 || cp == 0x2019) c = '\'';
        else if (cp == 0x201C || cp == 0x201D) c = '"';
        else if (cp == 0x2013 || cp == 0x2014) c = '-';
        else if (cp == 0xA0) c = ' ';
        else c = '?';
        if (cp == 0xDF) out += upper ? "SS" : "ss";
        else out += upper ? (char)toupper((unsigned char)c) : c;
    }
    return out;
}

void WriteTodo(const char* kind, UiFile& f)
{
    // The same shape as the real file, so it can be filled in and renamed.
    std::map<std::string, std::map<std::string, std::string> > tables;
    for (std::map<std::string, std::string>::const_iterator it = f.todo.begin();
         it != f.todo.end(); ++it) {
        const size_t sep = it->first.find('\x1f');
        tables[it->first.substr(0, sep)][it->first.substr(sep + 1)] = it->second;
    }
    std::string json = "{\n";
    for (std::map<std::string, std::map<std::string, std::string> >::const_iterator t =
             tables.begin();
         t != tables.end(); ++t) {
        if (t != tables.begin()) json += ",\n";
        json += "  ";
        Json_AppendString(json, t->first);
        json += ": {\n";
        for (std::map<std::string, std::string>::const_iterator e = t->second.begin();
             e != t->second.end(); ++e) {
            if (e != t->second.begin()) json += ",\n";
            json += "    ";
            Json_AppendString(json, e->first);
            json += ": ";
            Json_AppendString(json, e->second);
        }
        json += "\n  }";
    }
    json += "\n}\n";

    char raw[400], path[400];
    snprintf(raw, sizeof(raw), "%slocales/%s/globals/%s.todo.json", GetAssetRoot(), Locale_Id(),
             kind);
    plat_normalize_path(raw, path, sizeof(path));
    MakeParents(path);
    plat_file_write(path, json.data(), json.size());
}

}  // namespace

const unsigned char* LocaleText_UiGlyphs(const char* kind, const char* key)
{
    if (kind == NULL || key == NULL) return NULL;
    UiFile& f = Ui(kind);
    std::map<std::string, Bytes>::const_iterator it = f.glyphs.find(key);
    if (it == f.glyphs.end()) {
        const JsonValue& v = f.root[key];
        Bytes b;
        if (v.IsString()) {
            char where[160];
            snprintf(where, sizeof(where), "globals/%s.json %s", kind, key);
            if (!Encode(v.string, KIND_MESSAGE, b, where)) b.clear();
        }
        it = f.glyphs.insert(std::make_pair(std::string(key), b)).first;
    }
    return it->second.empty() ? NULL : it->second.data();
}

const unsigned char* LocaleText_UiCells(const char* kind, const char* key, int cells)
{
    if (kind == NULL || key == NULL || cells <= 0) return NULL;
    const unsigned char* g = LocaleText_UiGlyphs(kind, key);
    if (g == NULL) return NULL;
    UiFile& f = Ui(kind);
    char ck[160];
    snprintf(ck, sizeof(ck), "%d:%s", cells, key);
    std::map<std::string, Bytes>::const_iterator it = f.cells.find(ck);
    if (it == f.cells.end()) {
        std::vector<Bytes> units;
        GlyphCells(g, units);
        Bytes b;
        for (int i = 0; i < cells; i++) {
            if (i < (int)units.size()) {
                // A one-byte glyph is padded to its two-byte cell; a two-byte
                // one fills it (the encoders in PrintText.h do the same).
                b.push_back(units[(size_t)i][0]);
                b.push_back(units[(size_t)i].size() > 1 ? units[(size_t)i][1] : 0xFB);
            } else {
                b.push_back(0x00);
                b.push_back(0xFB);
            }
        }
        if ((int)units.size() > cells) {
            dbg_printf("[locale] globals/%s.json %s: cut to %d cells\n", kind, key, cells);
        }
        b.push_back(0x01);
        b.push_back(0x00);
        it = f.cells.insert(std::make_pair(std::string(ck), b)).first;
    }
    return it->second.data();
}

const char* LocaleText_UiAscii(const char* kind, const char* key, const char* fallback, int upper)
{
    if (kind == NULL || key == NULL) return fallback;
    UiFile& f = Ui(kind);
    const std::string ck = std::string(upper ? "U" : "") + "\x1f" + key;
    std::map<std::string, std::string>::const_iterator it = f.ascii.find(ck);
    if (it == f.ascii.end()) {
        const JsonValue& v = f.root[key];
        if (!v.IsString()) return fallback;
        it = f.ascii.insert(std::make_pair(ck, FoldAscii(v.string, upper != 0))).first;
    }
    return it->second.c_str();
}

void LocaleText_FoldAscii(const char* utf8, char* out, size_t outSize)
{
    if (out == NULL || outSize == 0) return;
    snprintf(out, outSize, "%s", FoldAscii(utf8 != NULL ? utf8 : "", false).c_str());
}

const char* LocaleText_UiLatin1(const char* kind, const char* key)
{
    if (kind == NULL || key == NULL) return NULL;
    UiFile& f = Ui(kind);
    const std::string ck = std::string("\x1d") + key;
    std::map<std::string, std::string>::const_iterator it = f.ascii.find(ck);
    if (it == f.ascii.end()) {
        const JsonValue& v = f.root[key];
        if (!v.IsString()) return NULL;
        const std::string& s = v.string;
        std::string out;
        for (size_t i = 0; i < s.size();) {
            const size_t start = i;
            const unsigned cp = NextCodePoint(s, i);
            if (cp >= 0xC0 && cp <= 0xFF && cp != 0xDF && cp != 0xF7 && cp != 0xFF) {
                out += (char)(cp >= 0xE0 ? cp - 0x20 : cp);
            } else {
                out += FoldAscii(s.substr(start, i - start), true);
            }
        }
        it = f.ascii.insert(std::make_pair(ck, out)).first;
    }
    return it->second.c_str();
}

const char* LocaleText_TranslateUtf8(const char* kind, const char* table, const char* key,
                                     const char* text)
{
    if (kind == NULL || table == NULL || key == NULL || text == NULL) return text;
    UiFile& f = Ui(kind);
    const std::string ck = std::string(table) + "\x1f" + key;
    const std::string cacheKey = "\x1e" + ck;
    std::map<std::string, std::string>::const_iterator it = f.ascii.find(cacheKey);
    if (it != f.ascii.end()) return it->second.c_str();
    const JsonValue& v = f.root[table][key];
    if (v.IsString()) {
        it = f.ascii.insert(std::make_pair(cacheKey, v.string)).first;
        return it->second.c_str();
    }
    if (Locale_ExportRequested() && f.todo.find(ck) == f.todo.end()) {
        f.todo[ck] = text;
        WriteTodo(kind, f);
    }
    return text;
}
