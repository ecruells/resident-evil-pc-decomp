// Outfits.h - the outfits a player can put on Chris, Jill and Rebecca.
//
// Port-added (no original address). Outfits are files, not code: every folder
//
//   <base tree>/Enemy/outfits/<chris|jill|rebecca>/<id>/
//       outfit.json     what it is called (below)
//       MODEL.EMD       a player model: CHAR10.EMD's skeleton (15 joints) and
//                       animations, 16 mesh objects, an 8 bpp TIM
//
// is one outfit. The Decomp Launcher puts every imported release's there, the
// stock ones included ("Classic"), and players add their own. outfit.json:
//
//   {
//     "name":   "Director's Cut",      shown in the menus; default: the folder's name
//     "short":  "DIR. CUT",            optional, for the options page's narrow column
//     "model":  "MODEL.EMD",           optional, this is the default
//     "order":  40,                    optional, position in the list (default 1000)
//     "unlock": "dc",                  optional: the bonus (Bonus.h) that has to be
//                                      earned first: alternate, pc, dc or saturn
//     "hd":     "DC/Enemy/EM1032"      optional, the HD skin's name (HdTextures.h);
//                                      default: the model's own path
//   }
//
// Entry 0 of every character is DEFAULT: no override, so each release's own
// costume logic decides - the arrange outfit of the Director's Cut's ADVANCED,
// whatever the wardrobe was last used for, the stock model otherwise.
//
// A tree without an Enemy/outfits folder (a GOG or retail install) offers the
// releases' own models from where they are.
#pragma once

// Playable characters, in the order the menus list them.
#define OUTFIT_CHAR_CHRIS    0
#define OUTFIT_CHAR_JILL     1
#define OUTFIT_CHAR_REBECCA  2
#define OUTFIT_CHAR_COUNT    3

#define OUTFIT_DEFAULT       0

// What LoadEntityEMD needs to load an outfit. `overlay` is the tree to read it
// from ("" = the base tree): the load has to name it, because in DC mode
// "Enemy/em1032.emd" would otherwise be the DC's model when the PC's was asked for.
struct OutfitModel {
    char         file[160];     // relative to the tree
    char         overlay[16];
    char         hdKey[96];     // "" = named after `file`
    unsigned int size;          // of the file, bytes
};

// Read the folders again. The first use of anything below does it too.
void outfits_refresh(void);

const char* outfit_character_name(int character);
int         outfit_count(int character);                // DEFAULT included
const char* outfit_name(int character, int outfit);     // upper case, UTF-8
const char* outfit_short_name(int character, int outfit);
int         outfit_unlocked(int character, int outfit);

// The choice, kept as the outfit's folder name in config.ini [Outfits] so that
// adding or removing others does not change it. One that is missing or still
// locked counts as DEFAULT but is not forgotten.
int         outfit_get(int character);
void        outfit_set(int character, int outfit);
const char* outfit_config_key(int character);           // "Chris", "Jill", "Rebecca"
const char* outfit_config_value(int character);
void        outfit_configure(int character, const char* id);

// What LoadEntityEMD asks: the override for player model id 0 (Chris), 1 (Jill)
// or 3 (Rebecca). 0 = no override, the game's own costume logic applies.
int  outfit_player_model(unsigned char playerModelId, OutfitModel* out);
// The same choice for the cutscene NPC that is one of those characters, by
// model-table index (entity id + 4): 0x24 Chris, 0x25 Jill, 0x27 and 0x30
// Rebecca - the four the DC's ADVANCED remap dresses (dc/EntityModels.cpp).
// LoadEntityEMD puts the outfit's mesh and texture on the NPC's own skeleton
// and animations. 0 = no override.
int  outfit_npc_model(unsigned char modelIndex, OutfitModel* out);

// A one-shot override for the options page: while set, outfit_player_model()
// answers with this entry for every character instead of the saved choice, and
// OUTFIT_DEFAULT is the stock model whatever costume flags an earlier game left
// behind. -1 clears it.
void outfit_preview(int outfit);
int  outfit_preview_active(void);
