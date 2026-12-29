// AssetPath.h - Compile-time asset root
//
// The original hardcodes GAME_DATA_ROOT in front of every asset path. This project keeps
// the same tree under ".\assets\USA\" for development, so the only thing that
// differs is the root.
//
// That substitution is done at COMPILE TIME, with GAME_DATA_ROOT standing in for
// the original's GAME_DATA_ROOT literal. An earlier revision instead rewrote paths at
// runtime (ResolveAssetPath, which scanned for a "\usa\" component and spliced in
// "\assets\USA\"). That was worse in two ways:
//
//   1. It was a behavioural divergence with no counterpart in the original - a
//      string transform sitting between the game and the filesystem.
//   2. It was not idempotent, and nothing stopped it running twice. Once the sound
//      loaders resolved a path and handed the result to CreateSound, which resolved
//      again, ".\assets\USA\voice\V001_00.wav" matched its own "\USA\" component
//      and became ".\assets\assets\USA\voice\V001_00.wav".
//
// A macro cannot double-apply, and it keeps the path literals in the decompiled
// code reading the way the original's do.
#pragma once
#include <stddef.h>

#if !defined(_WIN32)
// Non-Windows: the shipped asset tree lives at ./assets/<REGION>/ and the
// filesystem wants '/' separators. Per-component case is fixed up at open time
// by plat_normalize_path.
#define GAME_DATA_ROOT      "./assets/USA/"
#elif defined(_DEBUG)
#define GAME_DATA_ROOT      ".\\assets\\USA\\"
#else
#define GAME_DATA_ROOT      ".\\usa\\"
#endif

// Japanese (Biohazard) data root. Like GAME_DATA_ROOT it is substituted at
// compile time, so JPN path literals (e.g. the FMV table) initialized statically
// read as the JPN tree instead of the retail ".\usa\" form that ResolveAssetRoot
// would otherwise have to swap. Debug/Release lengths match GAME_DATA_ROOT.
#if !defined(_WIN32)
#define GAME_DATA_ROOT_JPN  "./assets/JPN/"
#elif defined(_DEBUG)
#define GAME_DATA_ROOT_JPN  ".\\assets\\JPN\\"
#else
#define GAME_DATA_ROOT_JPN  ".\\jpn\\"
#endif

// Save directory root. The original builds save paths as "%ssavedat%d.dat"
// with the literal "SAVE\\". This is only the compile-time fallback now - the
// live value comes from GetSaveRoot() (config.ini [Save] Path, else
// <assets base>/SAVE).
#if !defined(_WIN32)
#define GAME_SAVE_ROOT      "./assets/SAVE/"
#elif defined(_DEBUG)
#define GAME_SAVE_ROOT      ".\\assets\\SAVE\\"
#else
#define GAME_SAVE_ROOT      "SAVE\\"
#endif

// Length of the root, excluding the terminator.
#define GAME_DATA_ROOT_LEN  (sizeof(GAME_DATA_ROOT) - 1)

// Byte offset of a character in a path built as GAME_DATA_ROOT followed by the
// original's template body. Needed only by paths that are fixed-layout templates
// patched by character index (g_bgPathTemplate). `originalIndex` is the index the
// original used, which is relative to its own 6-character GAME_DATA_ROOT root.
#define GAME_DATA_PATH_IDX(originalIndex) (GAME_DATA_ROOT_LEN + (originalIndex) - 6)

#ifdef __cplusplus
extern "C" {
#endif

// Runtime asset-root selector. Compile-time GAME_DATA_ROOT stays the USA default
// so static initializers (g_bgPathTemplate, the door table, g_maskPathTemplate)
// are still valid; SetAssetVersion() swaps the root the readers use at runtime,
// letting a single build run USA *or* JPN assets per config.ini [Assets].
//
// Where that root *is* comes from SetAssetBase(): the folder holding the USA/
// and JPN/ trees, which config.ini [Assets] Path sets (relative paths are
// resolved by the caller against the executable's directory). With no base
// configured the compile-time roots above stay in force.
//
// Port-added: the unified base tree. A "<base>/BIO/" folder (the Decomp
// Launcher's output, any release's data under one name) takes priority over
// both legacy trees; [Assets] Version only picks USA/ or JPN/ when there is no
// BIO/ - a retail install, or a PC tree copied in by hand. Which LANGUAGE runs
// is no longer the tree's business: see system/Locale.h.
enum { ASSET_TREE_USA = 0, ASSET_TREE_JPN = 1, ASSET_TREE_BIO = 2 };

void         SetAssetBase(const char* base);
const char*  GetAssetBase(void);
void         SetAssetVersion(const char* version);
// What [Assets] Version asked for (1 = JPN), whichever tree is in use.
int          GetAssetVersionSetting(void);
const char*  GetAssetRoot(void);
// The tree being read (ASSET_TREE_*) and its folder name ("BIO"/"USA"/"JPN"),
// which is also the tree part of every HD texture key.
int          GetAssetTree(void);
const char*  GetAssetTreeName(void);
// 1 when "<base>/<tree>/Data" exists.
int          AssetTreeIsPresent(int tree);
// Port-only: called by both platforms' main right after config.ini is read.
// Without game data the loaders fail one by one and the first unchecked one
// crashes minutes later (the player's model, at NEW GAME), so stop here with a
// message naming the folder instead. Does not return when the tree is missing.
void         AssetPath_RequireTree(void);
// 1 when an asset key (AssetSourceKey) names a base tree - "BIO/...",
// "USA/..." or "JPN/..." - rather than a mode overlay.
int          AssetKeyIsBaseTree(const char* key);
// Called by Locale_Set: the SATURN overlay folder follows the language.
void         AssetPath_LocaleChanged(void);

// Save folder (with a trailing separator), from config.ini [Save] Path or
// <asset base>/SAVE/ when that key is empty. Replaces GAME_SAVE_ROOT, which is
// now only the compile-time fallback. The result is case-resolved against the
// filesystem, so an existing SAVE/save/Save directory is found either way.
void         SetSaveRoot(const char* path);
const char*  GetSaveRoot(void);

// Content-mode overlay (config.ini [Game] Mode). The base tree selected above
// is always complete and is never written to; a non-OG mode ships only the
// files it changes or adds, in a sibling folder named after the mode
// ("<base>/DC/", and with no [Assets] Path the same shape as the base root -
// "./assets/DC/" in a dev build, ".\dc\" in retail).
//
// ResolveAssetRoot then searches OVERLAY FIRST, BASE SECOND: a file the overlay
// does not carry falls through to the base tree unchanged. That is what lets
// one install hold several releases at once, keeps OG byte-identical to today
// (with no overlay set the probe does not run at all), and means a mode only
// has to supply its diff rather than a whole duplicated tree.
//
// Pass NULL or "" for OG (no overlay). The name is used verbatim as the folder
// name; case does not matter, since Windows is case-insensitive and
// plat_normalize_path resolves components case-insensitively elsewhere.
void         SetAssetMode(const char* mode);
// The active overlay's folder name, "" when none (OG).
const char*  GetAssetModeName(void);
// Port-added: an alternative soundtrack ([Sound] Soundtrack) and the Dual Shock
// Ver.'s re-scored movies ([Sound] DualShockMovies). While `soundtrack` names a
// folder a "Sound/<file>" path resolves to "<tree>/Sound/alt/<soundtrack>/<file>"
// when that file exists; while `movies` is set "Movie/<file>" resolves to
// "<tree>/Movie/DUALSHOCK/<file>" - ahead of the mode overlay and the tree's
// own file, so they play in every mode. A missing file resolves as before.
// NULL or "" = the tree's own music.
void         SetAssetAlternates(const char* soundtrack, int movies);
// 1 when "<base>/<mode>/<relPath>" exists, whatever overlay is active. Lets a
// mode borrow another mode's content (the Battle Game in OG/DC) only after
// checking that mode's folder was actually imported.
int          AssetOverlayHasFile(const char* mode, const char* relPath);
// 1 when "<base>/<tree>/<relPath>" exists. `jpn` < 0 asks about the tree
// that is active now; 0 / 1 about the tree an English / Japanese session would
// read - BIO when it is present (it serves every language), else USA / JPN.
// The title-screen options menu uses the last two to tell whether a language
// can be selected at all. The path is case-resolved like every other asset
// path.
int          AssetBaseHasFile(int jpn, const char* relPath);

// Rewrites whichever known asset-root form a path was compiled with (debug
// ".\assets\USA\" or retail ".\usa\") to the current runtime root, writing the
// result into `out` (outSize bytes) and returning `out`. Returns `path`
// unchanged when no rewrite is needed (non-rooted path, or out of room). The
// rewrite is idempotent: the configured root never equals a recognized form, so
// running the resolved path through again is a no-op.
const char*  ResolveAssetRoot(const char* path, char* out, size_t outSize);

// Port-only: lets a file with another extension stand in for an asset - a room
// background stored as "rc1000.webp" where the game names "rc1000.pak". `path`
// is the asset-rooted path the game built and `altExt` the extension to try
// (with its dot). The search order is overlay alternate, overlay original, base
// alternate, base original, so a mode's own file always outranks the base
// tree's whatever its format. Returns 1 with the alternate's path in `out`
// (not normalized, like ResolveAssetRoot's result) when the alternate is the
// file to use, 0 when the original is - which the caller then loads as before.
// Unlike ResolveAssetRoot a miss is silent: no overlay ships alternates as a
// rule, so there is nothing to report.
int          ResolveAssetAlternate(const char* path, const char* altExt,
                                   char* out, size_t outSize);

// Path of `relPath` inside a folder that sits BESIDE the USA/JPN trees, where
// the mode overlays are ("<base>/<folder>/<relPath>", and with no [Assets]
// Path the same shape as the base root). Not normalized. Used for content that
// belongs to no release, such as the HD/ texture folder. NULL when it does not
// fit.
const char*  AssetSiblingPath(const char* folder, const char* relPath,
                              char* out, size_t outSize);

// Port-only: names an asset by the tree it is read from, for content that is
// looked up per source file (the HD model textures, system/HdTextures.h).
// `path` is the asset-rooted path the game built; the result is
// "<TREE>/<tail without extension>" with '/' separators, where TREE is the
// folder ResolveAssetRoot would read it from right now - the active overlay
// (DC, SATURN ...) when it carries the file, else USA or JPN.
// So call it with the same overlay set as the load. Returns `out`, or NULL
// when `path` is not asset-rooted or the name does not fit.
const char*  AssetSourceKey(const char* path, char* out, size_t outSize);
// The same for an asset that may also stand as `altExt` (a room background's
// ".webp"): the overlay is the source when it carries either file.
const char*  AssetSourceKeyAlt(const char* path, const char* altExt,
                               char* out, size_t outSize);

#ifdef __cplusplus
}
#endif
