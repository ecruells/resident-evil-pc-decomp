// Locale.cpp - Port-added: which language the game runs in (see Locale.h).

#include "Locale.h"
#include "AssetPath.h"
#include "Json.h"
#include "../platform/types.h"      // sprintf_s
#include "../platform/platform.h"   // plat_normalize_path
#include "../DebugPrint.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace {

struct LocaleEntry {
    std::string id;
    std::string name;
    bool japanese;
    bool builtin;
};

char s_configured[32] = "";
char s_active[32] = "en_us";
std::vector<LocaleEntry> s_entries;
bool s_registryLoaded = false;

void CopyId(char* dst, size_t size, const char* id)
{
    size_t n = 0;
    if (id != NULL) {
        for (; id[n] != '\0' && n + 1 < size; n++) {
            char c = id[n];
            if (c >= 'A' && c <= 'Z') c = (char)(c + 32);   // ids are folder names, lower case
            if (c == '-') c = '_';                           // "ja-JP" reads as ja_jp
            dst[n] = c;
        }
    }
    dst[n] = '\0';
}

bool BuiltinRuleJapanese(const char* id)
{
    return id != NULL && (id[0] == 'j' || id[0] == 'J') && (id[1] == 'a' || id[1] == 'A') &&
           (id[2] == '_' || id[2] == '-' || id[2] == '\0');
}

const LocaleEntry* Find(const char* id)
{
    char norm[32];
    CopyId(norm, sizeof(norm), id);
    for (size_t i = 0; i < s_entries.size(); i++) {
        if (s_entries[i].id == norm) return &s_entries[i];
    }
    return NULL;
}

// "<tree>/locales/<rel>", normalized.
bool LocalesPath(const char* rel, char* out, size_t outSize)
{
    char raw[300];
    if (sprintf_s(raw, sizeof(raw), "%slocales/%s", GetAssetRoot(), rel) < 0) return false;
    plat_normalize_path(raw, out, outSize);
    return out[0] != '\0';
}

bool FileThere(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (f == NULL) return false;
    fclose(f);
    return true;
}

void LoadRegistry()
{
    s_entries.clear();
    LocaleEntry en = { "en_us", "ENGLISH", false, true };
    LocaleEntry ja = { "ja_jp", "JAPANESE", true, true };
    s_entries.push_back(en);
    s_entries.push_back(ja);
    s_registryLoaded = true;

    char path[300];
    JsonValue root;
    if (!LocalesPath("locales.json", path, sizeof(path)) || !Json_ParseFile(path, root)) return;
    const JsonValue& list = root["locales"];
    for (size_t i = 0; i < list.array.size(); i++) {
        const JsonValue& e = list.array[i];
        char id[32];
        CopyId(id, sizeof(id), e["id"].str());
        if (id[0] == '\0') continue;
        LocaleEntry entry;
        entry.id = id;
        entry.name = e["name"].str(id);
        const char* layout = e["layout"].str("");
        entry.japanese = layout[0] != '\0' ? _stricmp(layout, "japanese") == 0
                                           : BuiltinRuleJapanese(id);
        entry.builtin = false;
        bool replaced = false;
        for (size_t k = 0; k < s_entries.size(); k++) {
            if (s_entries[k].id == entry.id) {
                entry.builtin = s_entries[k].builtin;
                s_entries[k] = entry;
                replaced = true;
            }
        }
        if (!replaced) s_entries.push_back(entry);
    }
    dbg_printf("[locale] %s lists %d locale(s)\n", path, (int)list.array.size());
}

void EnsureRegistry()
{
    if (!s_registryLoaded) LoadRegistry();
}

// The locales a session can pick: usable ones only.
std::vector<const LocaleEntry*> Selectable()
{
    EnsureRegistry();
    std::vector<const LocaleEntry*> v;
    for (size_t i = 0; i < s_entries.size(); i++) {
        if (Locale_Usable(s_entries[i].id.c_str())) v.push_back(&s_entries[i]);
    }
    return v;
}

}  // namespace

void Locale_Configure(const char* id)
{
    CopyId(s_configured, sizeof(s_configured), id);
}

const char* Locale_ConfiguredId(void)
{
    return s_configured;
}

const char* Locale_Id(void)
{
    return s_active;
}

int Locale_IdIsJapanese(const char* id)
{
    EnsureRegistry();
    const LocaleEntry* e = Find(id);
    if (e != NULL) return e->japanese ? 1 : 0;
    return BuiltinRuleJapanese(id) ? 1 : 0;
}

int Locale_IsJapanese(void)
{
    return Locale_IdIsJapanese(s_active);
}

int Locale_Usable(const char* id)
{
    if (id == NULL || id[0] == '\0') return 0;
    EnsureRegistry();
    const LocaleEntry* e = Find(id);
    if (e == NULL) return 0;
    // A locale folder of its own, unless it is one of the two the PC
    // releases' text is built in for.
    if (!e->builtin) {
        // A listed locale must have its folder.
        char path[300];
        struct Ignore { static void Visit(const char*, BOOL, void*) {} };
        if (!LocalesPath(e->id.c_str(), path, sizeof(path)) ||
            !plat_dir_list(path, Ignore::Visit, NULL)) {
            return 0;
        }
    }
    // Until locales carry their own font (phase 3), each layout needs the font
    // sheet its text is encoded against.
    return AssetBaseHasFile(-1, e->japanese ? "Data/FONT.TIM" : "Data/fontus.tim");
}

void Locale_Set(const char* id)
{
    char next[32];
    CopyId(next, sizeof(next), id);
    if (next[0] == '\0') return;
    if (strcmp(next, s_active) == 0) return;
    memcpy(s_active, next, sizeof(s_active));
    AssetPath_LocaleChanged();
}

void Locale_Resolve(void)
{
    // The tree may have changed since the last look: read its list again.
    LoadRegistry();

    const char* pick;
    switch (GetAssetTree()) {
    case ASSET_TREE_JPN:
        pick = "ja_jp";
        break;
    case ASSET_TREE_USA:
        pick = "en_us";
        break;
    default:
        if (s_configured[0] != '\0' && Locale_Usable(s_configured)) {
            pick = s_configured;
        } else if (Locale_Usable("en_us")) {
            pick = "en_us";
        } else if (Locale_Usable("ja_jp")) {
            pick = "ja_jp";
        } else {
            pick = "en_us";
        }
        break;
    }
    Locale_Set(pick);
    dbg_printf("[locale] tree=%s configured=%s -> %s\n", GetAssetTreeName(),
               s_configured[0] ? s_configured : "(default)", s_active);
}

int Locale_Count(void)
{
    return (int)Selectable().size();
}

const char* Locale_IdAt(int index)
{
    std::vector<const LocaleEntry*> v = Selectable();
    return (index >= 0 && index < (int)v.size()) ? v[(size_t)index]->id.c_str() : "";
}

const char* Locale_NameAt(int index)
{
    std::vector<const LocaleEntry*> v = Selectable();
    return (index >= 0 && index < (int)v.size()) ? v[(size_t)index]->name.c_str() : "";
}

int Locale_IndexOf(const char* id)
{
    char norm[32];
    CopyId(norm, sizeof(norm), id);
    std::vector<const LocaleEntry*> v = Selectable();
    for (size_t i = 0; i < v.size(); i++) {
        if (v[i]->id == norm) return (int)i;
    }
    return -1;
}

static int s_exportRequested = 0;

void Locale_SetExportRequested(int on)
{
    s_exportRequested = on ? 1 : 0;
}

int Locale_ExportRequested(void)
{
    return s_exportRequested;
}

int Locale_HasFolder(const char* rel)
{
    if (rel == NULL) return 0;
    char sub[260];
    if (sprintf_s(sub, sizeof(sub), "%s/%s", s_active, rel) < 0) return 0;
    char path[300];
    struct Ignore { static void Visit(const char*, BOOL, void*) {} };
    return LocalesPath(sub, path, sizeof(path)) && plat_dir_list(path, Ignore::Visit, NULL);
}

const char* Locale_FilePath(const char* rel, char* out, size_t outSize)
{
    if (rel == NULL || out == NULL || outSize == 0) return NULL;
    char sub[260];
    if (sprintf_s(sub, sizeof(sub), "%s/%s", s_active, rel) < 0) return NULL;
    char path[300];
    if (!LocalesPath(sub, path, sizeof(path)) || !FileThere(path)) return NULL;
    if (strlen(path) >= outSize) return NULL;
    memcpy(out, path, strlen(path) + 1);
    return out;
}
