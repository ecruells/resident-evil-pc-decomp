// Bonus.cpp - persistent bonuses (outfits, bonus weapons). See Bonus.h.
#include "Bonus.h"

#include "../Globals.h"
#include "../DebugPrint.h"
#include "../platform/platform.h"
#include "../system/AssetPath.h"
#include "Outfits.h"          // OUTFIT_CHAR_COUNT
#include "saturn/SaturnBattle.h" // saturn_mode_is_borrowed

#include <cstdio>
#include <cstring>

extern void Flg_on(int baseAddr, unsigned int bitIndex);   // 0x00473ef0, CmdFunctions.cpp

// ---------------------------------------------------------------------------
// bonus.dat, 32 bytes, little-endian:
//   +0   'R','E','1','B'
//   +4   u8  version (1)
//   +5   u8  outfit unlock bits   (1 << BONUS_OUTFIT_*)
//   +6   u8  weapon unlock bits   (1 << BONUS_WEAPON_*)
//   +7   u8  weapon enable bits
//   +8   u8  selected outfit, one per OUTFIT_CHAR_*: superseded by config.ini
//            [Outfits] (Outfits.h), kept as it was found
//   +11  zero to the end
// A file that is missing, short or has another magic reads as "nothing
// unlocked" and is rewritten on the next unlock or change.
// ---------------------------------------------------------------------------
#define BONUS_FILE_NAME   "bonus.dat"
#define BONUS_FILE_SIZE   32
#define BONUS_VERSION     1

static int           s_loaded = 0;
static unsigned char s_outfitUnlocked = 0;
static unsigned char s_weaponUnlocked = 0;
static unsigned char s_weaponEnabled = 0;
static unsigned char s_legacyOutfit[OUTFIT_CHAR_COUNT] = { 0, 0, 0 };

static void bonus_path(char* out, size_t size)
{
    snprintf(out, size, "%s%s", GetSaveRoot(), BONUS_FILE_NAME);
}

void bonus_load(void)
{
    if (s_loaded) return;
    s_loaded = 1;

    char path[300];
    bonus_path(path, sizeof(path));
    FILE* f = fopen(path, "rb");
    if (f == NULL) return;
    unsigned char buf[BONUS_FILE_SIZE];
    const size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if (n < 11 || memcmp(buf, "RE1B", 4) != 0 || buf[4] != BONUS_VERSION) {
        dbg_printf("[bonus] %s is not a version-%d bonus file - ignored\n", path, BONUS_VERSION);
        return;
    }
    s_outfitUnlocked = buf[5];
    s_weaponUnlocked = buf[6];
    s_weaponEnabled  = buf[7];
    for (int c = 0; c < OUTFIT_CHAR_COUNT; c++) s_legacyOutfit[c] = buf[8 + c];
}

void bonus_save(void)
{
    bonus_load();

    char path[300];
    bonus_path(path, sizeof(path));

    // The save folder may not exist yet (no game saved so far).
    char dir[300];
    snprintf(dir, sizeof(dir), "%s", GetSaveRoot());
    size_t len = strlen(dir);
    while (len > 1 && (dir[len - 1] == '/' || dir[len - 1] == '\\')) dir[--len] = '\0';
    plat_mkdir(dir);

    unsigned char buf[BONUS_FILE_SIZE];
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "RE1B", 4);
    buf[4] = BONUS_VERSION;
    buf[5] = s_outfitUnlocked;
    buf[6] = s_weaponUnlocked;
    buf[7] = s_weaponEnabled;
    for (int c = 0; c < OUTFIT_CHAR_COUNT; c++) buf[8 + c] = s_legacyOutfit[c];
    if (!plat_file_write(path, buf, sizeof(buf))) {
        dbg_printf("[bonus] could not write %s\n", path);
    }
}

// ---------------------------------------------------------------------------
// Outfits
// ---------------------------------------------------------------------------
int bonus_outfit_unlocked(int bonus)
{
    bonus_load();
    return (s_outfitUnlocked & (1 << bonus)) != 0;
}

const char* bonus_legacy_outfit(int character)
{
    static const char* const kIds[] = { "", "alternate", "pc", "dc", "saturn2" };
    bonus_load();
    const unsigned char n = s_legacyOutfit[character];
    return n < sizeof(kIds) / sizeof(kIds[0]) ? kIds[n] : "";
}

// ---------------------------------------------------------------------------
// Weapons
// ---------------------------------------------------------------------------
static const char* const kWeaponNames[BONUS_WEAPON_COUNT] = {
    "ROCKET LAUNCHER", "COLT PYTHON", "INGRAM", "MINIMI",
};

const char* bonus_weapon_name(int weapon)
{
    if (weapon < 0 || weapon >= BONUS_WEAPON_COUNT) return "";
    return kWeaponNames[weapon];
}

int bonus_weapon_unlocked(int weapon)
{
    bonus_load();
    if (weapon < 0 || weapon >= BONUS_WEAPON_COUNT) return 0;
    return (s_weaponUnlocked & (1 << weapon)) != 0;
}

int bonus_weapon_enabled(int weapon)
{
    return bonus_weapon_unlocked(weapon) && (s_weaponEnabled & (1 << weapon)) != 0;
}

// The bonus weapons belong to the campaign. A Battle Game run (also when it
// borrows Saturn mode from OG/DC) has its own loadout and rules.
int bonus_weapon_active(int weapon)
{
    return !g_saturnBattleActive && bonus_weapon_enabled(weapon);
}

void bonus_weapon_set_enabled(int weapon, int on)
{
    if (!bonus_weapon_unlocked(weapon)) return;
    if (on) s_weaponEnabled |= (unsigned char)(1 << weapon);
    else    s_weaponEnabled &= (unsigned char)~(1 << weapon);
}

// Put one item in the first free item-box slot. The start inventory is left
// as the game built it: a bonus weapon waits in the box until the player takes
// it out. Nothing happens when the item is already carried or already boxed.
static void give_item(unsigned char itemId, unsigned char qty)
{
    // 6 slots for Chris, 8 for Jill - the same bound SetInitialItems uses
    // (Jill's last two run into the Rebecca block, as in the original).
    const int capacity = ((g_playerEntity.id & 3) == CHAR_JILL) ? 8 : 6;
    for (int i = 0; i < capacity; i++) {
        if (g_ItemsSlots[i].Id == itemId) return;
    }
    for (int i = 0; i < 48; i++) {
        if (g_itemboxSlots[i].Id == itemId) return;
    }
    for (int i = 0; i < 48; i++) {
        if (g_itemboxSlots[i].Id == 0) {
            g_itemboxSlots[i].Id = itemId;
            g_itemboxSlots[i].qty = qty;
            return;
        }
    }
}

void bonus_grant_start_weapons(void)
{
    bonus_load();
    const int character = g_playerEntity.id & 3;

    if (bonus_weapon_active(BONUS_WEAPON_ROCKET)) {
        // The flag is what makes it the infinite one (MainMenu / the fire path
        // both test it), exactly as the ending's own grant raises it.
        Flg_on((int)g_ScenarioFlags, SCENARIO_FLAG_INF_R_LAUNCHER);
        give_item(ITEM_ROCKET_LAUNCHER, 1);
    }
    if (bonus_weapon_active(BONUS_WEAPON_PYTHON)) {
        // Same shape as the DC ending's grant; dc_is_infinite_colt_python()
        // honours the flag outside DC mode while this bonus is switched on.
        Flg_on((int)g_ScenarioFlags, DC_SCENARIO_FLAG_INF_COLT_PYTHON);
        give_item(ITEM_COLT_PYTHON_MAG, 6);
    }
    // The two machine guns are each one character's weapon, as the ending
    // hands them out (EndingScreen.cpp).
    if (bonus_weapon_active(BONUS_WEAPON_INGRAM) && character == CHAR_JILL) {
        give_item(ITEM_INGRAM, 1);
    }
    if (bonus_weapon_active(BONUS_WEAPON_MINIMI) && character == CHAR_CHRIS) {
        give_item(ITEM_MINIMI, 1);
    }
}

// ---------------------------------------------------------------------------
// Unlock events
// ---------------------------------------------------------------------------
void bonus_on_ending(int gotSpecialKey, int gotRocketLauncher,
                     int gotTimeWeapon, int gotColtPython)
{
    bonus_load();
    const unsigned char outfitsBefore = s_outfitUnlocked;
    const unsigned char weaponsBefore = s_weaponUnlocked;

    if (gotSpecialKey) {
        s_outfitUnlocked |= 1 << BONUS_OUTFIT_ALT1;
        if (g_GameMode == GAME_MODE_OG) s_outfitUnlocked |= 1 << BONUS_OUTFIT_PC;
        if (g_bSaturnMode && !saturn_mode_is_borrowed()) s_outfitUnlocked |= 1 << BONUS_OUTFIT_SATURN;
    }
    // The DC's arrange game: ADVANCED and ADVANCED* both, any ending.
    if (g_bDcMode && g_DcDifficulty >= DC_DIFFICULTY_ADVANCED) {
        s_outfitUnlocked |= 1 << BONUS_OUTFIT_DC;
    }

    if (gotRocketLauncher) s_weaponUnlocked |= 1 << BONUS_WEAPON_ROCKET;
    if (gotColtPython)     s_weaponUnlocked |= 1 << BONUS_WEAPON_PYTHON;
    if (gotTimeWeapon && g_GameMode == GAME_MODE_OG) {
        s_weaponUnlocked |= ((g_playerEntity.id & 3) != CHAR_CHRIS) ? (1 << BONUS_WEAPON_INGRAM)
                                                                    : (1 << BONUS_WEAPON_MINIMI);
    }

    // A newly unlocked weapon starts switched on: the run just earned it.
    s_weaponEnabled |= (unsigned char)(s_weaponUnlocked & ~weaponsBefore);

    if (s_outfitUnlocked != outfitsBefore || s_weaponUnlocked != weaponsBefore) {
        dbg_printf("[bonus] unlocked: outfits %02X -> %02X, weapons %02X -> %02X\n",
                   outfitsBefore, s_outfitUnlocked, weaponsBefore, s_weaponUnlocked);
        bonus_save();
    }
}
