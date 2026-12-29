// Bonus.h - the bonuses a player has earned, kept across every save and mode.
//
// Port-added (no original address). The original keeps its rewards inside the
// next-cycle save: the special key, the infinite rocket launcher flag, the
// sub-4-hour machine gun. That ties each reward to one save file and one
// release. This module records them once, in <save folder>/bonus.dat, so that
// an outfit unlocked in one mode can be worn in another and a bonus weapon can
// be switched on or off from the title screen's OPTIONS > BONUS page.
//
// What unlocks what (the events are raised by ending_state, EndingScreen.cpp).
// The outfits themselves are files (Outfits.h); an outfit.json names the bonus
// it waits for:
//
//   "alternate"      getting the special key, in any mode
//   "pc"             getting the special key in OG mode
//   "dc"             clearing the DC's ADVANCED (arrange)
//   "saturn"         getting the special key in Saturn mode
//
//   rocket launcher  the ending grants it, any mode
//   Colt Python      the DC's ADVANCED best ending grants it
//   Ingram / Minimi  the ending grants it in OG mode (Jill / Chris)
#pragma once

// Outfit bonuses: bits of bonus.dat's unlock byte.
#define BONUS_OUTFIT_ALT1     1
#define BONUS_OUTFIT_PC       2
#define BONUS_OUTFIT_DC       3
#define BONUS_OUTFIT_SATURN   4

#define BONUS_WEAPON_ROCKET   0
#define BONUS_WEAPON_PYTHON   1
#define BONUS_WEAPON_INGRAM   2
#define BONUS_WEAPON_MINIMI   3
#define BONUS_WEAPON_COUNT    4

// Reads bonus.dat. Idempotent; every other call below does it on first use.
void bonus_load(void);
void bonus_save(void);

// --- outfits ---------------------------------------------------------------
int bonus_outfit_unlocked(int bonus);
// The outfit bonus.dat has selected for a character (OUTFIT_CHAR_*), as an
// outfit folder's name; "" for none. Only files from before the choice moved to
// config.ini [Outfits] have one.
const char* bonus_legacy_outfit(int character);

// --- weapons ---------------------------------------------------------------
const char* bonus_weapon_name(int weapon);
int  bonus_weapon_unlocked(int weapon);
int  bonus_weapon_enabled(int weapon);      // unlocked AND switched on
// enabled AND not inside a Battle Game run: what the game itself should obey.
int  bonus_weapon_active(int weapon);
void bonus_weapon_set_enabled(int weapon, int on);
// InitializeGame, new game only: put every enabled weapon the character can
// use into the item box. The start inventory is not touched.
void bonus_grant_start_weapons(void);

// --- unlock events ---------------------------------------------------------
// ending_state reports what the completed run earned. Each argument is what
// the original itself decided; the mode rules above are applied here.
void bonus_on_ending(int gotSpecialKey, int gotRocketLauncher,
                     int gotTimeWeapon, int gotColtPython);
