// Outfits.cpp - the outfit folders. See Outfits.h.
#include "Outfits.h"

#include "../Globals.h"
#include "../DebugPrint.h"
#include "../platform/platform.h"
#include "../system/AssetPath.h"
#include "../system/Json.h"
#include "Bonus.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Outfit {
    std::string id;             // folder name; "default" for entry 0
    std::string name;
    std::string shortName;
    int         order;
    int         unlock;         // BONUS_OUTFIT_*, 0 = free
    OutfitModel model;
};

const char* const kCharacterNames[OUTFIT_CHAR_COUNT] = { "CHRIS", "JILL", "REBECCA" };
const char* const kConfigKeys[OUTFIT_CHAR_COUNT] = { "Chris", "Jill", "Rebecca" };
const char* const kFolders[OUTFIT_CHAR_COUNT] = { "chris", "jill", "rebecca" };

#define OUTFIT_ROOT     "Enemy/outfits"
#define OUTFIT_NO_ORDER 1000

std::vector<Outfit> s_outfits[OUTFIT_CHAR_COUNT];
std::string         s_selected[OUTFIT_CHAR_COUNT];      // "" = never chosen
bool                s_scanned = false;
int                 s_preview = -1;

// The releases' own models, for a tree without an outfits folder.
struct StockOutfit {
    int         character;
    const char* id;
    const char* name;
    const char* shortName;
    int         unlock;
    const char* overlay;
    const char* file;
};
const StockOutfit kStock[] = {
    { OUTFIT_CHAR_CHRIS,   "classic",   "CLASSIC",        "CLASSIC",   0,                   "",       "Enemy/CHAR10.EMD" },
    { OUTFIT_CHAR_CHRIS,   "alternate", "ALTERNATE",      "ALTERNATE", BONUS_OUTFIT_ALT1,   "",       "Enemy/EM1030.EMD" },
    { OUTFIT_CHAR_CHRIS,   "pc",        "PC",             "PC",        BONUS_OUTFIT_PC,     "",       "Enemy/EM1032.EMD" },
    { OUTFIT_CHAR_CHRIS,   "dc",        "DIRECTOR'S CUT", "DIR. CUT",  BONUS_OUTFIT_DC,     "DC",     "Enemy/EM1032.EMD" },
    { OUTFIT_CHAR_CHRIS,   "saturn1",   "SATURN 1",       "SATURN 1",  BONUS_OUTFIT_SATURN, "SATURN", "Enemy/EM1060.EMD" },
    { OUTFIT_CHAR_CHRIS,   "saturn2",   "SATURN 2",       "SATURN 2",  BONUS_OUTFIT_SATURN, "SATURN", "Enemy/EM1061.EMD" },
    { OUTFIT_CHAR_JILL,    "classic",   "CLASSIC",        "CLASSIC",   0,                   "",       "Enemy/CHAR11.EMD" },
    { OUTFIT_CHAR_JILL,    "alternate", "ALTERNATE",      "ALTERNATE", BONUS_OUTFIT_ALT1,   "",       "Enemy/EM1031.EMD" },
    { OUTFIT_CHAR_JILL,    "pc",        "PC",             "PC",        BONUS_OUTFIT_PC,     "",       "Enemy/EM1033.EMD" },
    { OUTFIT_CHAR_JILL,    "dc",        "DIRECTOR'S CUT", "DIR. CUT",  BONUS_OUTFIT_DC,     "DC",     "Enemy/EM1033.EMD" },
    { OUTFIT_CHAR_JILL,    "saturn1",   "SATURN 1",       "SATURN 1",  BONUS_OUTFIT_SATURN, "SATURN", "Enemy/EM1160.EMD" },
    { OUTFIT_CHAR_JILL,    "saturn2",   "SATURN 2",       "SATURN 2",  BONUS_OUTFIT_SATURN, "SATURN", "Enemy/EM1161.EMD" },
    { OUTFIT_CHAR_REBECCA, "classic",   "CLASSIC",        "CLASSIC",   0,                   "",       "Enemy/CHAR13.EMD" },
    { OUTFIT_CHAR_REBECCA, "dc",        "DIRECTOR'S CUT", "DIR. CUT",  BONUS_OUTFIT_DC,     "DC",     "Enemy/EM1035.EMD" },
};

int UnlockFromName(const char* name)
{
    static const struct { const char* name; int bonus; } kUnlocks[] = {
        { "alternate", BONUS_OUTFIT_ALT1 }, { "pc", BONUS_OUTFIT_PC },
        { "dc", BONUS_OUTFIT_DC },          { "saturn", BONUS_OUTFIT_SATURN },
    };
    for (size_t i = 0; i < sizeof(kUnlocks) / sizeof(kUnlocks[0]); i++) {
        if (strcmp(name, kUnlocks[i].name) == 0) return kUnlocks[i].bonus;
    }
    return 0;
}

std::string UpperAscii(std::string s)
{
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] >= 'a' && s[i] <= 'z') s[i] = (char)(s[i] - 32);
    }
    return s;
}

// The full path of a file of `overlay` ("" = the base tree).
std::string TreePath(const char* overlay, const char* rel)
{
    char raw[300];
    char norm[300];
    if (overlay[0] != '\0') {
        if (AssetSiblingPath(overlay, rel, raw, sizeof(raw)) == NULL) return std::string();
    } else if (snprintf(raw, sizeof(raw), "%s%s", GetAssetRoot(), rel) >= (int)sizeof(raw)) {
        return std::string();
    }
    return plat_normalize_path(raw, norm, sizeof(norm));
}

// Whether the file is a player model the engine can take: LoadEntityEMD and
// everything after it trust the offsets and counts in it. Returns its size, 0
// when it is not one.
unsigned int CheckPlayerModel(const std::string& path, const char** why)
{
    *why = "cannot be read";
    FILE* f = path.empty() ? NULL : fopen(path.c_str(), "rb");
    if (f == NULL) return 0;
    std::vector<unsigned char> d;
    unsigned char chunk[4096];
    size_t n;
    while (d.size() <= PLAYER_MODEL_MAX_FILE && (n = fread(chunk, 1, sizeof(chunk), f)) > 0) {
        d.insert(d.end(), chunk, chunk + n);
    }
    fclose(f);
    if (d.size() > PLAYER_MODEL_MAX_FILE) { *why = "is too large"; return 0; }

    *why = "is not a player model";
    const unsigned int end = (unsigned int)(d.size() & ~(size_t)3);
    if (end < 0x40) return 0;
    const unsigned int* dir = (const unsigned int*)(&d[0] + end - 0x14);
    const unsigned int skel = dir[1] & ~3u, anim = dir[2] & ~3u, mesh = dir[3] & ~3u,
                       tim = dir[4] & ~3u;
    if (!(skel < anim && anim < mesh && mesh < tim && tim + 0x20 < end - 0x14)) return 0;
    if (skel + 8 > anim || anim + 4 > mesh || mesh + 12 > tim) return 0;

    // Skeleton: +4 joints, +6 bytes a frame. Animations: a table of {frames,
    // offset} words that ends where its first entry's frames start.
    if (*(const unsigned short*)&d[skel + 4] != PLAYER_MODEL_JOINTS ||
        *(const unsigned short*)&d[skel + 6] != 12 + PLAYER_MODEL_JOINTS * 6 + 2 ||
        *(const unsigned short*)&d[anim + 2] / 4 < PLAYER_MODEL_ANIMS) return 0;

    // Mesh: a TMD of at least one object per joint plus the magazine a reload drops
    // (joint 15), every packet a textured gouraud triangle whose vertices and normals exist.
    const unsigned int objects = *(const unsigned int*)&d[mesh + 8];
    const unsigned int room = tim - mesh - 12;
    if (objects < PLAYER_MODEL_JOINTS + 1 || objects > 64 || objects * 28 > room) return 0;
    for (unsigned int i = 0; i < objects; i++) {
        const unsigned int* o = (const unsigned int*)&d[mesh + 12 + i * 28];
        if (o[1] > room / 8 || o[3] > room / 8 || o[5] > room / 28 ||
            o[0] > room - o[1] * 8 || o[2] > room - o[3] * 8 || o[4] > room - o[5] * 28 ||
            ((o[0] | o[2] | o[4]) & 3) != 0) return 0;
        const unsigned int* p = (const unsigned int*)&d[mesh + 12 + o[4]];
        for (unsigned int k = 0; k < o[5]; k++, p += 7) {
            if (p[0] != 0x34000609) return 0;
            for (int c = 4; c < 7; c++) {
                if ((p[c] >> 16) >= o[1] || (p[c] & 0xFFFF) >= o[3]) return 0;
            }
        }
    }

    // Texture: 8 bpp with a 256-colour CLUT, 256 texels wide.
    const unsigned int* t = (const unsigned int*)&d[tim];
    const unsigned int timRoom = end - 0x14 - tim;
    if (t[0] != 0x10 || t[1] != 9 || t[2] < 12 + 512 || t[2] > timRoom - 20) return 0;
    const unsigned short* clut = (const unsigned short*)&d[tim + 16];
    if (clut[0] != 256 || clut[1] < 1 || 12u + 512u * clut[1] > t[2]) return 0;
    if ((t[2] & 3) != 0) return 0;
    const unsigned short* image = (const unsigned short*)&d[tim + 8 + t[2] + 8];
    if (image[0] != 128 || image[1] < 256 ||
        256u * image[1] > timRoom - 8 - t[2] - 12) return 0;

    // The skeleton, animations and mesh stay in g_entityModelBuffer, with the
    // joint structures written over the texture behind them.
    if (tim + (PLAYER_MODEL_JOINTS + 1) * sizeof(JointStruct) > sizeof(g_entityModelBuffer)) {
        *why = "has too large a mesh";
        return 0;
    }
    return (unsigned int)d.size();
}

bool AddOutfit(int character, Outfit& o, const char* overlay, const char* file, const char* hd)
{
    memset(&o.model, 0, sizeof(o.model));
    if (snprintf(o.model.file, sizeof(o.model.file), "%s", file) >= (int)sizeof(o.model.file) ||
        snprintf(o.model.hdKey, sizeof(o.model.hdKey), "%s", hd) >= (int)sizeof(o.model.hdKey)) {
        return false;
    }
    snprintf(o.model.overlay, sizeof(o.model.overlay), "%s", overlay);
    const char* why = "";
    o.model.size = CheckPlayerModel(TreePath(overlay, file), &why);
    if (o.model.size == 0) {
        dbg_printf("[outfit] %s %s: %s %s\n", kFolders[character], o.id.c_str(), file, why);
        return false;
    }
    s_outfits[character].push_back(o);
    return true;
}

void CollectFolder(const char* name, BOOL isDirectory, void* user)
{
    if (isDirectory) ((std::vector<std::string>*)user)->push_back(name);
}

void IgnoreEntry(const char*, BOOL, void*) {}

bool ListedBefore(const Outfit& a, const Outfit& b)
{
    if (a.order != b.order) return a.order < b.order;
    return a.name < b.name;
}

void ScanCharacter(int character)
{
    const std::string rel = std::string(OUTFIT_ROOT "/") + kFolders[character];
    std::vector<std::string> folders;
    plat_dir_list(TreePath("", rel.c_str()).c_str(), CollectFolder, &folders);

    for (size_t i = 0; i < folders.size(); i++) {
        const std::string dir = rel + "/" + folders[i] + "/";
        Outfit o;
        o.id = folders[i];
        o.name = folders[i];
        o.order = OUTFIT_NO_ORDER;
        o.unlock = 0;

        JsonValue json;
        const std::string info = TreePath("", (dir + "outfit.json").c_str());
        Json_ParseFile(info.c_str(), json);
        const char* name = json["name"].str();
        if (name[0] != '\0') o.name = name;
        o.name = UpperAscii(o.name);
        o.shortName = UpperAscii(json["short"].str(o.name.c_str()));
        if (json["order"].IsNumber()) o.order = (int)json["order"].number;
        o.unlock = UnlockFromName(json["unlock"].str());
        AddOutfit(character, o, "", (dir + json["model"].str("MODEL.EMD")).c_str(),
                  json["hd"].str());
    }
    std::stable_sort(s_outfits[character].begin() + 1, s_outfits[character].end(), ListedBefore);
}

void Scan(void)
{
    s_scanned = true;
    for (int c = 0; c < OUTFIT_CHAR_COUNT; c++) {
        s_outfits[c].clear();
        Outfit stock;
        stock.id = "default";
        stock.name = "DEFAULT";
        stock.shortName = "DEFAULT";
        stock.order = 0;
        stock.unlock = 0;
        memset(&stock.model, 0, sizeof(stock.model));
        s_outfits[c].push_back(stock);
    }
    if (plat_dir_list(TreePath("", OUTFIT_ROOT).c_str(), IgnoreEntry, NULL)) {
        for (int c = 0; c < OUTFIT_CHAR_COUNT; c++) ScanCharacter(c);
    } else {
        for (size_t i = 0; i < sizeof(kStock) / sizeof(kStock[0]); i++) {
            const StockOutfit& s = kStock[i];
            if (!(s.overlay[0] != '\0' ? AssetOverlayHasFile(s.overlay, s.file)
                                       : AssetBaseHasFile(-1, s.file))) continue;
            Outfit o;
            o.id = s.id;
            o.name = s.name;
            o.shortName = s.shortName;
            o.order = 0;
            o.unlock = s.unlock;
            AddOutfit(s.character, o, s.overlay, s.file, "");
        }
    }
    for (int c = 0; c < OUTFIT_CHAR_COUNT; c++) {
        // bonus.dat held the choice, by number, before outfits were folders.
        if (s_selected[c].empty()) s_selected[c] = bonus_legacy_outfit(c);
        dbg_printf("[outfit] %s: %d outfit(s), \"%s\" chosen\n", kFolders[c],
                   (int)s_outfits[c].size() - 1, s_selected[c].c_str());
    }
}

const Outfit* Get(int character, int outfit)
{
    if (character < 0 || character >= OUTFIT_CHAR_COUNT) return NULL;
    if (!s_scanned) Scan();
    if (outfit < 0 || outfit >= (int)s_outfits[character].size()) return NULL;
    return &s_outfits[character][outfit];
}

int Model(int character, int outfit, OutfitModel* out)
{
    const Outfit* o = Get(character, outfit);
    if (o == NULL || outfit == OUTFIT_DEFAULT) return 0;
    *out = o->model;
    return 1;
}

}  // namespace

void outfits_refresh(void)
{
    Scan();
}

const char* outfit_character_name(int character)
{
    return (character < 0 || character >= OUTFIT_CHAR_COUNT) ? "" : kCharacterNames[character];
}

int outfit_count(int character)
{
    return Get(character, 0) != NULL ? (int)s_outfits[character].size() : 0;
}

const char* outfit_name(int character, int outfit)
{
    const Outfit* o = Get(character, outfit);
    return o != NULL ? o->name.c_str() : "";
}

const char* outfit_short_name(int character, int outfit)
{
    const Outfit* o = Get(character, outfit);
    return o != NULL ? o->shortName.c_str() : "";
}

int outfit_unlocked(int character, int outfit)
{
    const Outfit* o = Get(character, outfit);
    return o != NULL && (o->unlock == 0 || bonus_outfit_unlocked(o->unlock));
}

int outfit_get(int character)
{
    const int n = outfit_count(character);
    for (int i = 0; i < n; i++) {
        if (_stricmp(s_outfits[character][i].id.c_str(), s_selected[character].c_str()) == 0) {
            return outfit_unlocked(character, i) ? i : OUTFIT_DEFAULT;
        }
    }
    return OUTFIT_DEFAULT;
}

void outfit_set(int character, int outfit)
{
    const Outfit* o = Get(character, outfit);
    if (o != NULL && outfit_unlocked(character, outfit)) s_selected[character] = o->id;
}

const char* outfit_config_key(int character)
{
    return (character < 0 || character >= OUTFIT_CHAR_COUNT) ? "" : kConfigKeys[character];
}

const char* outfit_config_value(int character)
{
    if (Get(character, 0) == NULL) return "";
    return s_selected[character].empty() ? "default" : s_selected[character].c_str();
}

void outfit_configure(int character, const char* id)
{
    if (character >= 0 && character < OUTFIT_CHAR_COUNT) s_selected[character] = id;
}

void outfit_preview(int outfit)
{
    s_preview = outfit;
}

int outfit_preview_active(void)
{
    return s_preview >= 0;
}

int outfit_player_model(unsigned char playerModelId, OutfitModel* out)
{
    int character;
    switch (playerModelId) {
    case CHAR_CHRIS:   character = OUTFIT_CHAR_CHRIS;   break;
    case CHAR_JILL:    character = OUTFIT_CHAR_JILL;    break;
    case CHAR_REBECCA: character = OUTFIT_CHAR_REBECCA; break;
    default:           return 0;
    }
    if (s_preview >= 0) return Model(character, s_preview, out);
    // The attract demos replay recorded input against the stock models.
    if ((g_main_state_flags2 & MSF2_ATTRACT_DEMO) != 0) return 0;
    return Model(character, outfit_get(character), out);
}

int outfit_npc_model(unsigned char modelIndex, OutfitModel* out)
{
    int character;
    switch (modelIndex) {
    case 0x24: character = OUTFIT_CHAR_CHRIS;   break;   // em1020
    case 0x25: character = OUTFIT_CHAR_JILL;    break;   // em1021
    case 0x27:                                           // em1023
    case 0x30: character = OUTFIT_CHAR_REBECCA; break;   // em102c, her cutscene variant
    default:   return 0;
    }
    // The options page previews player models only.
    if (s_preview >= 0) return 0;
    if ((g_main_state_flags2 & MSF2_ATTRACT_DEMO) != 0) return 0;
    return Model(character, outfit_get(character), out);
}
