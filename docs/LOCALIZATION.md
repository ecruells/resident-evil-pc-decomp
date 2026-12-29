# Unified BIO tree and localization

Port-added; nothing here has an original address. The goal is one base data
tree, `BIO/`, holding any release's data, with every piece of language-bound
content (text, and the pictures that carry text) in per-language folders under
`BIO/locales/`. The USA and JPN PC trees keep working as they are.

Status: **phases 1-3 done** (tree selection, tree/language split, locale
registry, JSON text for global messages, item names / descriptions, room
messages and the UI strings, and the locale's pictures); **phase 4** (the
launcher writes BIO and its locales, section 5) awaits a play-test.

## 1. Trees and languages (phase 1)

### Tree selection (`src/system/AssetPath.cpp`)

| Priority | Tree | When |
|---|---|---|
| 1 | `<base>/BIO/` | its `Data/` folder can be listed |
| 2 | `<base>/JPN/` | no BIO, `[Assets] Version=JPN` |
| 3 | `<base>/USA/` | no BIO, otherwise |

`<base>` is `[Assets] Path`; without it the compile-time forms are used
(`.\bio\` in retail, `.\assets\BIO\` in a Debug build, `./assets/BIO/` on
Linux, which are also recognised root forms in `ResolveAssetRoot`). The mode
overlays (`DC/`, `SATURN/`) still sit beside the tree and are
still searched first.

`GetAssetTree()` / `GetAssetTreeName()` give the tree; the tree name is the
first part of every HD key (`BIO/Stage1/RC1000A`). A `BIO/...` key with no
`HD/BIO/` picture falls back to `HD/USA/` (or `HD/JPN/` with a Japanese
locale), so HD packs imported before BIO keep working.

### Language selection (`src/system/Locale.{h,cpp}`)

`GetAssetVersion()` is gone. It answered "is this the JPN tree?", and about
40 call sites used that to mean "is the text Japanese?": the font sheet, the text
tables, the 14-pixel glyph advance, the message box / save screen / F9 prompt
layouts, the credits table, the title voice bank, the file reader and the
Saturn results screen. Those now ask `Locale_IsJapanese()`.

| Tree | Locale |
|---|---|
| USA | always `en_us`: the stock GOG / retail game |
| JPN | always `ja_jp`: the stock Biohazard game |
| BIO | `[Assets] Locale` when the tree can draw it (`Locale_Usable`), else `en_us`, else `ja_jp` |

A locale can be drawn when the tree has the font sheet of its layout
(`Data/FONTUS.TIM` for a western locale, `Data/FONT.TIM` for a Japanese one);
a locale's `data/font.webp` replaces that sheet's upload, it does not stand in
for the file. A BIO tree built from both PC releases holds both, since the
names differ.

The few things that really belong to the tree stay with it:

- **FMV names** (`OU`/`OJ`, `EU4`/`ED4`, `_r`/`_b`): a USA/JPN tree uses its
  own table; BIO starts from the language's table and falls back to the other
  release's name when the file is missing (`FmvAlternateFile`).
- **`SATURN/`** holds every region's Saturn content. Its rooms carry the text of
  the disc they came from; every other language comes from `stages/saturn/`.
- **Western difficulty in Saturn mode** follows it too: on for the USA Saturn,
  off for the Japanese one.

### config.ini

```
[Assets]
Path=
Version=USA     ; only without BIO/
Locale=         ; en_us, ja_jp, ... ; empty = the tree's default
```

OPTIONS > GAME > LANGUAGE writes both `Locale` and the `Version` a legacy
install would need for that language, then restarts.

## 2. Locale folder layout (phases 2-4)

```
BIO/locales/
  locales.json
  en_us/
    data/      text-bearing pictures, all .webp, all optional
    globals/   one JSON per kind of UI text
    items/     names.json, descriptions.json
    maps/      MAP00.webp MAP0C.webp MAP0D.webp MAP0E.webp
    files/     FILEM_<x><page>.webp, one picture per document page
    stages/
      standard/stage1/ROOM1000.json ...
      dc/       (optional) only rooms whose text differs from standard
      saturn/   (optional) the same for the Saturn
  ja_jp/
  ...
```

### locales.json

```json
{
  "default": "en_us",
  "locales": [
    { "id": "en_us", "name": "ENGLISH",  "layout": "western"  },
    { "id": "ja_jp", "name": "JAPANESE", "layout": "japanese" }
  ]
}
```

`name` is what OPTIONS > GAME > LANGUAGE shows, so it has to be drawable by
the menu font (A-Z, digits, punctuation). `layout` replaces the built-in
"`ja_` means Japanese" rule: it picks the glyph advance, screen positions and
text encoding (section 3).

### data/, maps/, files/ (phase 3)

All optional; a missing picture keeps the tree's own. A picture replaces the
texture the game builds from the file of the same name, at any resolution: the
game keeps the texture's logical size, so the picture only has to keep the
original's layout and aspect ratio. `[Textures] DumpTextures=1` writes every
one of those textures as `HD/dump/<TREE>/<path>.png`: the template to
translate.

The mechanism is the HD layer's replacement by file name
(`docs/HD_TEXTURES.md`, `NamedPath` in `src/system/HdTextures.cpp`): an
upload named after a base-tree file looks in the locale first.

| Upload named after | Locale picture |
|---|---|
| `<TREE>/Data/<name>` | `data/<name>.webp`; `fontus` / `FONT` -> `data/font.webp` |
| `<TREE>/Item_m2/MAP<..>` | `maps/MAP<..>.webp` |
| `<TREE>/Item_m2/FILEM_<x>0/<NN>` (a file reader page) | `files/FILEM_<x>0<N>.webp`, the page number unpadded: `FILEM_N0.PIX` page 0 = `files/FILEM_N00.webp` |
| `<TREE>/Item_m2/FILE<..>` (the Japanese reader's backdrops) | `files/FILE<..>.webp` |
| `SATURN*/data/battle`, `SATURN*/data/wapon3`, `DC/data/gwarnin1` | `data/battle.webp`, `data/wapon3.webp`, `data/GWARNIN1.webp`: the only mode files that are nothing but language |

`<TREE>` is `BIO`, `USA` or `JPN`; any other mode file is that mode's art and
is left alone. So the user's list is covered as: `DIED EN05 EN07 JOPT06 OPT11
OPTKEY03 STATUS t_press t_start umb00 umb01 umbrella title GWARNIN1` (the
loaders name them by buffer), `BIO` and `STAFF` / `STAFF2` (the PS1 credits'
logo and name atlas, named in `Ps1EndingCredits.cpp`: the `STAFF` picture is
the whole atlas as dumped), `battle` (the Battle Game's font and Japanese
prompt page) and `wapon3` (its item label page, whichever file holds it),
named in `SaturnBattle.cpp`.

HD art for a locale picture goes in `HD/locales/<id>/<same path>` or, mirroring
the tree, `HD/<TREE>/locales/<id>/<same path>` (e.g.
`HD/BIO/locales/ja_jp/data/STATUS.webp`; this one is looked at first). The
locale needs no SD picture of its own for it to be used. With HD textures on, a
picture is the first of these that exists (`NamedPath`, `HdTextures.cpp`):

1. the locale's HD art;
2. the tree's HD art, `HD/<TREE>/...`;
3. the locale's SD picture, `locales/<id>/...`;
4. the tree's own file.

So a picture whose words a pack has only in English shows them in English until
the locale has HD art for it. The font page (`data/font.webp`) and the HD
typefaces below are the exception: the locale's own go before the tree's HD
ones, which may lack its letters. With HD textures off or no HD folder, only 3
and 4 apply. A locale picture that is exactly the tree's file is passed over
(`HdTextures_NoteLocalePicture`), so that it does not hide what the game draws in
HD itself, such as the title's text.

**The font.** `data/font.webp` replaces the whole font sheet (`fontus.tim`,
256x256: the 8x8 ASCII font, the 8x14 game text and the 14x14 buttons, at
their places; `FONT.TIM` for a Japanese layout), and `data/font.json` maps
characters to its cells (section 3). The sheet's grey levels are tinted by the
draw's colour, as the TIM's are. With HD fonts on (`HD/<tree>/Data/
FONTUS_14.TTF`) the 8x14 text is drawn from the TTF instead; the cells
`font.json` remaps are drawn as its characters there too (`hd14_locale_cells`,
`HdText.cpp`). A locale still needs the tree's font TIM of its layout to be
selectable: the game loads it, and the picture replaces its upload.

**HD typefaces.** The HD text's faces are the language's too: a script the
default faces lack (Cyrillic, Greek, Hangul, Han...) needs its own. A locale
supplies them next to its pictures, in `HD/<TREE>/locales/<id>/data/`,
`HD/locales/<id>/data/` or its own `locales/<id>/data/` (first found wins,
ahead of `HD/<TREE>/Data/`):

| File | Replaces | Draws |
|---|---|---|
| `font.ttf` | `FONTUS.TTF` / `FONT.TTF` | the 8x8 text, the title's copyright line |
| `font_14.ttf` | `FONTUS_14.TTF` / `FONT_14.TTF` | the 8x14 game text |
| `titlefnt.ttf` | `TITLEFNT.TTF` | the title menu, PRESS START, the DC's level names |

They are used only with HD textures on, like every HD font. The 8x14 face is
asked for the characters the locale's `font.json` maps (and the layout's
built-in cells); the 8x8 font draws ASCII only. A language change takes effect
on the next start, so a loaded face is never swapped while running.

**Jimaku.** `data/jimaku00.webp`, `jimaku01.webp`, `jimaku02.webp` (the
prologue's three subtitle tracks, in the order of the Japanese PNG set) are
drawn over the prologue FMV whenever the locale has them, whatever
`[Game] Ps1FmvSubtitles` says: other releases (German, for one) subtitle the
same way. 320 wide or a multiple, one line every 18 rows at that scale.
The timing is `data/jimaku.json`: `{"movies": [{"frames": 3158, "tracks":
[[[start, duration, line, lines, x, y], ...], ...]}, ...]}`, one entry per cut of
the prologue (3158 frames censored, about 3400 uncut); the one nearest the movie
that plays is used, the Japanese disc's built-in table without the file. With alpha the
picture is drawn as it is; without, its first channel is the level (0 =
clear), as in the PNG set.

### globals/

One JSON per kind: `messages.json` (the 64-entry global message table, see
section 3) and the UI strings below. A missing file or key falls back to the
built-in text of the locale's layout, so a file only needs the entries it
changes.

Each UI file is a flat object, `"key": "text"`, in the section 3 text format
(the tags are only useful in `messages.json`; UI lines are plain text). The
keys are the ones `[Debug] ExportLocale=1` writes for the running layout
(western and Japanese have different keys where the two screens differ).

| File | Drawn by | Keys | Notes |
|---|---|---|---|
| `save.json` | save / load screen (`SaveLoadScreen.cpp`) | `name_chris` `name_jill`, `loc_mansion_room_1f` `loc_mansion_hall_1f` `loc_courtyard_room_b1` `loc_guardhouse_1f` `loc_laboratory_b3` `loc_mansion_storeroom_1f` `loc_courtyard_path_b1`, `exit_save` `exit_load`, `header_save` `header_load`, `empty_slot`, `overwrite`, `yes_no`, `no_space_1` `no_space_2` | names and locations are cut / blank-padded to the release's cell counts (5 / 19 western, 3 / 8 Japanese), because the save reveal slices them by byte; an exit or header line replaces the release's two overlaid strings, and the header is centred on its own width; columns, slot separators and the Yes/No cursor stride stay the release's |
| `prompts.json` | F9 dialogs (`MainLoop.cpp`), message Yes/No (`Rendering.cpp`), item box empty row (`MainMenu.cpp`) | western `return_title_1..3`, `exit_game_1..4`; Japanese `return_title`, `exit_game`, `f9`, `cancel`; both `yes_no`, `nothing` | drawn by `PrintText8x14Glyphs` (PrintText8x14's look over glyph bytes); `yes_no` must keep its second answer five glyphs after the first, where the cursor is |
| `options.json` | the original key / pad configuration screens (`OptionsMenu.cpp`) | `action_select` `dash_cancel` `get_ready` `fwd_u_attack` `back_l_attack` `r_turn` `l_turn` `sub_screen` `option`, `pad_action` `pad_dash` `pad_get_ready` `pad_menu` `pad_option` `pad_not_used` | |
| `options.json` `"menu"` | the port's OPTIONS screens (`GameOptions.cpp`) | one short key per line, listed with its English text in `src/game/OptionsText.h`: `{"menu": {"back": "RETOUR", "vsync_help": "..."}}`; the `en_us` export has them all | a line with characters beyond ASCII is drawn as written by `PrintText8x8U` from the 8x8 Unicode font (`src/game/Font8U.h`: `<locale>/data/font8u.webp` + `font8u.json`, else `<tree>/Data/FONT8U.WEBP` + `FONT8U.JSON`; a 32-column atlas of square cells, any cell size, alpha = coverage, brightness = shade of the text colour, and `{"columns": 32, "rows": ["ABC...", ...]}` naming each cell's character; 1269 glyphs, Latin / Greek / Cyrillic / symbols / kana, built by `tools/gen_font8u.py`), right-aligned and centred lines kept on the English line's end / centre; without the font the original 8x8 sheet draws it with accents folded (É → E) and anything else as `?`; a line with no key (a number, a resolution, an outfit a player added) is drawn as it is; `tests/check_options_text.py` checks the list; with ExportLocale every untranslated line met in game is added to `globals/options.todo.json` (same shape) |
| `title.json` | the title menu strips (`TitleScreen.cpp`) and the release's title sheets (`TitleMenuFont.cpp`, `localise_sheet`) | `new_game` `load_game` `extra` `options` `battle_game` `back`, `press_start` `press_any`, `standard` `training` `advanced` (the Director's Cut's levels) | capitals, Latin-1 accents included: the mark goes in the three rows above the letter, as on the French and German discs. The words are drawn into the sheet itself, so they show with HD on or off and in every mode; `press_*` use a narrow face. Without a key the sheet keeps its art (or `data/t_start.webp`) |
| `battle.json` | the Battle Game (`saturn/SaturnBattle.cpp`) | `score` `ranking` `name_chris` `name_jill` `life` `clear_time` `rank` `save_question` `continue_question` `yes` `no`, `stage_clear` | the Saturn font is upper-case ASCII (folded); the Japanese results screen draws its prompts from art; `stage_clear` is 8x14 text, centred on its width |

### stages/

One JSON per RDT, holding that room's message table in room order. On import
the DC and Saturn rooms are only written when their text differs from the
standard room of the same name. Load order: the mode's folder, then
`standard/`, then the RDT's own messages.

## 3. Text in JSON (phase 2)

Code: `src/game/LocaleTextCodec.{h,cpp}` (encode + decode, no game or file
dependencies, so the launcher can build it), `src/game/LocaleText.cpp` (the
tables and hooks), `src/system/Json.{h,cpp}`, `src/system/Locale.cpp` (the
registry).

Strings are UTF-8 with tags for the message-stream control codes. The bytes
were read from the port of the renderer (`UpdateMessageDisplay` 0x004557b0,
`message_render_chars` 0x00456020, `handle_message_post_action` 0x00455fb0):

| Text | Bytes | Meaning |
|---|---|---|
| a character | glyph byte(s) | through the locale charmap |
| `"\n"` (or `{br}`) | `02` | line break |
| `{page}` / `{page:N}` | `03 N` | page break; 0 waits for a button, else N frames |
| `{speed:N}` | `04 N` | character delay |
| `{color:N}` | `05 N` | text CLUT row |
| `{name}` / `{name:N}` | `06 N` | item name N (0 = the selected item) |
| `{item}` | `05 01 06 00 05 00` | the selected item, highlighted (STR()'s `\i`) |
| `{ret}` | `07` | return from an item name |
| `{yesno}` | `08` | Yes/No prompt, then the post-action block as `{x:..}` |
| `{end:N}` | `01 N` | explicit terminator (auto-dismiss after N frames) |
| `{x:HH HH}` | raw | anything with no character |

Tails, so the files stay readable:

- a message gets `01 00` (wait for a button) unless it has `{end}` or
  `{yesno}`;
- an item name gets `07 01` unless it has `{ret}`;
- after `08` the bytes are not text: `handle_message_post_action` reads
  `[count][yes action, arg] ... [no action, arg]` at `+1+count`, so `3+count`
  bytes are kept raw. In a yes/no message the "terminator" `01 00` is really
  the No action.

The codec is lossless on every shipped room: 13,049 messages across the USA,
JPN, DC, SATURN and BIO trees decode to text and encode back to
the original bytes (`tests/test_locale_codec.cpp`).

Each character becomes glyph bytes through the locale's charmap: the built-in
table of its layout (`STR()`'s `encodeChar` for western, `JpnFontTable.h` for
Japanese; western also maps “ ” ’ to the font's quote glyphs and maps · + = to its own, and fullwidth Ｓ Ｔ Ａ Ｒ to its special STARS letters, 0x74-0x77), overridden by
`data/font.json` when present:

```json
{ "glyphs": { "Ä": 120, "ß": [248, 30] } }
```

A character with no glyph becomes `?` (0x1B), as in `STR()`.

### Files and fallbacks

| File | Shape | Used by |
|---|---|---|
| `globals/messages.json` | `{"messages": [64]}` | `set_message_display`, bit 6 set |
| `items/names.json` | `{"names": [128], "unexamined": [16]}` | `message_item_name_lookup` |
| `items/descriptions.json` | `{"descriptions": [79]}` | `set_item_description_message` |
| `items/dc/names.json`, `items/dc/descriptions.json` | the same | Director's Cut mode |
| `stages/<mode>/<stageN>/<roomXYYZ>.json` | `{"messages": [n]}` | `set_message_display`, room text |

The Saturn's Battle Game rooms (`stages/saturn/stage8`) are exported for `ja_jp`
only: even on the USA disc they still hold the campaign rooms' Japanese text, and none
of their scripts ever shows it.

The Japanese laboratory (`stage5`, the Director's Cut's `stagec`, the Battle
Game's rooms 80C-80F) draws with a second kanji page (TEXT_ENCODING.md §8.1), so
its files can use characters the other rooms cannot, and the other way round;
one the room's page lacks becomes `?`. Everywhere in Japanese, fullwidth Ｓ Ｔ Ａ Ｒ
are the font's `S.T.A.R.S.` letters and `――` (two U+2015) its long dash. `LtRoomIsLab` (`LocaleTextCodec.cpp`)
decides which rooms those are.

A `null` or missing entry falls back to the built-in table of the locale's
layout, or to the RDT's own message. Without `items/dc/`, DC mode applies the
DC's own relocations to the standard tables (item 0x04 = BERETTA, 0x0D =
LOCKPICK, the crest halves = MOON CREST / "nothing important"), which is what
the DC + Japanese build has always done. A room file is used only when its
message count equals the RDT's (`offset[0] / 2`); otherwise the mismatch is
logged and the messages both have are used, each only when its Yes/No block is
the RDT's too. Releases only append messages (the Director's Cut's dining room
105 has 29 where the original has 28), so the shared ones line up. Room lookup: `stages/<mode>/`, then
`stages/standard/`. `<mode>` is `standard`, `dc` or `saturn`. The step to
`standard/` is taken only when the locale has a `stages/<mode>/` folder at
all: that folder lists just the rooms that differ, so a room missing from it
means "as standard". A locale with no such folder never covered that mode
(there is no Japanese DC to take `ja_jp` from), and a standard room with the
same message count can still say something else, so the RDT's own text is
kept.

### Exporting the built-in text

`[Debug] ExportLocale=1` writes, at startup, into
`<tree>/locales/<en_us|ja_jp>/` (picked by the running layout):

- `globals/messages.json` and `items/*.json` from the built-in tables (plus
  `items/dc/` for en_us). Each entry is encoded back and compared, and any
  mismatch is logged.
- `stages/standard/` from the tree's RDTs, and `stages/dc/` / `stages/saturn/`
  from those overlays for the rooms whose text differs from standard. An
  overlay is exported only into the locale its text is written in: `DC/` (the
  USA PS1 discs) and `SATURN/` into `en_us`.
- `globals/save.json`, `prompts.json`, `options.json`, `title.json` and
  `battle.json` from each module's built-in strings (`<Module>_ExportText`,
  declared in `LocaleText.h`), round-trip checked like the tables.
- `locales.json`.

Existing files are never overwritten. This is the reference the launcher's
exporter is checked against in phase 4.

## 4. Phases

1. **Done.** BIO tree with priority; tree/language split; `[Assets] Locale`;
   LANGUAGE option; HD and FMV fallbacks.
2. **Done.** Locale loader: `locales.json`, JSON reader, the UTF-8 to glyph
   codec, `globals/messages.json` and `items/` overriding the built-in tables,
   `stages/` overriding RDT messages, LANGUAGE listing every locale, and the
   UI strings: `globals/save|prompts|options|title|battle.json`.
3. **Done.** Picture overrides: `data/` (including `font.webp`, with the
   charmap carried into the HD 8x14 font), `maps/`, `files/` and jimaku for
   any locale, through the HD layer's file names. Not done: one file reader
   for every release (the USA reader draws page pictures, the Japanese one
   draws text over `FILEI` backdrops; a locale follows its layout's reader).
4. **Done (awaiting play-test).** The Decomp Launcher writes the BIO tree; see
   section 5.

## 5. The launcher (phase 4)

The [launcher](https://github.com/ecruells/resident-evil-decomp-launcher) builds
the BIO tree and its locales (`src/core/Import.cpp`, `LocaleExport.cpp`,
`Language.cpp`), with this repository's `LocaleTextCodec.cpp` compiled in.

- The first PC release imported becomes `BIO/`; a later one of another language
  only adds what the tree lacks. A `.pak` / `.webp`, `.wav` / `.ogg`, `.avi` /
  `.mp4` or full-screen `.pix` / `.tim` / `.webp` of the same name counts as there.
- **Every import adds the locale of its release**, told from the room text itself:
  `en_us` (all western PC, Saturn and English PS1 discs share one text), `ja_jp`,
  `fr_fr`, `de_de`. `importLanguage` adds only that, from any release.
- **French and German** use the USA font sheet, which already has their letters;
  `data/font.json` maps them. Their messages, item names and descriptions are read
  out of the PS1 executable (`Ps1Text.cpp`): the only runs of exactly 77, 62 and
  126 string pointers. The PC inserted message 32 and names 110 / 111. A German
  PC release has them in its `RESIDENTEVIL.EXE` (128 names, 63 messages, 79
  descriptions) and its documents as `.GPX`.
- **Their interface text** (`globals/title|save|prompts|options|battle.json`, the
  PC-only message 32 and the two sub machine guns) is written in the launcher's
  `LanguageText.cpp`, in the discs' words where they have them. An existing file
  is completed with the keys and `null` entries it lacks, never changed
  (`JsonMerge.cpp`).
- **PAL discs** count page times in 50 Hz frames; they are written x 6/5.
- **Documents**: PS1 `FILEM_<x><k>.PIX` is 512x192 4 bpp, pages 2k and 2k+1. The
  Director's Cut has the same 46 files in one `FILEM.PIX`, 25 sectors each, in the
  order L..Z, 0.
- A language known only from a Director's Cut or Saturn disc gets its stages 1-7
  as `standard/` with a `STANDIN.TXT`; an original release replaces them. They are
  fitted to the base tree's rooms: extra messages cut, `ROOMxxx1` filled from
  `ROOMxxx0`, the wardrobe's PC-only question from its first one.
- **The Russian PC release is in English**: its installer is Russian, but rooms,
  executable tables, font sheet, documents and maps are the English
  release's. The launcher says so.
- `stages/<mode>/` is created, even empty, for every locale the overlay is not
  written in, so shared rooms take their standard text instead of the overlay's.
  The Saturn wardrobe's three extra messages are added per locale.

Existing locale files are never overwritten: once a locale is there it is the
translator's, and a later run only fills in what is missing.

**Known gaps.** Rooms only an overlay has, in a language no imported disc covers, show the
overlay's own text. Japanese has no translation of the port's OPTIONS pages.
