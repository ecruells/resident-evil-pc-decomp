// Locale.h - Port-added: which language the game runs in
//
// Before the unified BIO tree, "is this the Japanese release?" was answered
// by which tree was loaded (the old GetAssetVersion). That one flag decided
// the font sheet, every text table, the 8x14 glyph width, the message box and
// save screen layouts, the F9 prompts, the credits and the title voice bank.
// None of those belong to the tree: they belong to the language. This module
// owns that choice, so a BIO tree can run any language it carries.
//
// A locale is named by its folder under "<tree>/locales/" ("en_us", "ja_jp",
// "en_eu", ...). The two the PC releases shipped are built in, with the
// original text tables as their content, so a tree without a locales folder
// still runs exactly like the stock game:
//
//   USA tree  -> en_us, always (the GOG / retail layout)
//   JPN tree  -> ja_jp, always (the Biohazard layout)
//   BIO tree  -> [Assets] Locale, when the tree can draw it; otherwise the
//                language whose font the tree has (English first)
//
// See docs/LOCALIZATION.md.
#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// The id config.ini [Assets] Locale asked for ("" = the tree's default).
void        Locale_Configure(const char* id);
const char* Locale_ConfiguredId(void);

// Pick the locale actually used, once the asset tree is known. Called by
// ConfigFile after [Assets] is read; safe to call again.
void        Locale_Resolve(void);

// The locale in use ("en_us" before Locale_Resolve).
const char* Locale_Id(void);

// 1 when the locale draws with the Japanese text layout: data\FONT.TIM, the
// Biohazard.exe text tables and encoding, 14-pixel 8x14 glyph advance, and the
// Japanese screen positions. 0 for the western (USA) layout.
int         Locale_IsJapanese(void);

// 1 when `id` uses the Japanese layout (built-in rule: a "ja" language code).
int         Locale_IdIsJapanese(const char* id);

// 1 when the active tree can run `id` (its font is present).
int         Locale_Usable(const char* id);

// Switch the locale in use without touching the configured one. The options
// menu uses it to probe another language's files and switches back after.
void        Locale_Set(const char* id);

// The locales the active tree can run, for OPTIONS > GAME > LANGUAGE: the two
// built-in ones plus every usable entry of "<tree>/locales/locales.json"
// (whose `name` is the label shown). Index order is the file's order.
int         Locale_Count(void);
const char* Locale_IdAt(int index);
const char* Locale_NameAt(int index);
// Index of `id` in that list, -1 when it is not selectable.
int         Locale_IndexOf(const char* id);

// "<tree>/locales/<active id>/<rel>", normalized, into `out` when that file
// exists; NULL otherwise.
const char* Locale_FilePath(const char* rel, char* out, size_t outSize);

// Non-zero when "<tree>/locales/<active id>/<rel>" is a folder that can be listed.
int Locale_HasFolder(const char* rel);

// config.ini [Debug] ExportLocale=1: write the built-in text of the running
// layout as "<tree>/locales/<en_us|ja_jp>/" JSON at startup
// (LocaleText_ExportBuiltin). Existing files are never overwritten.
void        Locale_SetExportRequested(int on);
int         Locale_ExportRequested(void);

#ifdef __cplusplus
}
#endif
