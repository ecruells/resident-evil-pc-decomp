// GameOptions.cpp - the title screen's OPTIONS menu. See GameOptions.h.
//
// Port-added; nothing here has an original address. The one piece of original
// machinery it leans on is the options-screen character renderer
// (options_render_entity, 0x004775b0) and the setup around it in options_menu
// (0x004761b0): camera, three lights, ambient, Joint_move, joint matrices. The
// BONUS page uses the same calls to show the outfit being chosen.
#include "GameOptions.h"

#include "../Globals.h"
#include "../DebugPrint.h"
#include "../marni/MarniSound.h"
#include "../platform/platform.h"
#include "../system/AssetPath.h"
#include "../system/Locale.h"
#include "../system/ConfigFile.h"
#include "../system/Controllers.h"
#include "../system/HdTextures.h"
#include "Bonus.h"
#include "Font8U.h"
#include "HdText.h"
#include "LocaleText.h"
#include "OptionsText.h"
#include "OptionsMenu.h"            // options_render_entity
#include "Outfits.h"
#include "SFXIds.h"
#include "saturn/SaturnBattle.h"
#include "TitleMenuFont.h"
#include "Vibration.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

extern void SetLightMatrix(MATRIX* m);

// ---------------------------------------------------------------------------
// Screen layout. 320x240, 8x8 font: 40 columns by 30 rows.
// ---------------------------------------------------------------------------
#define OPT_TITLE_X      16
#define OPT_TITLE_Y      12
#define OPT_RULE_Y       24
#define OPT_ROW_X        16
#define OPT_ROW_Y        40
#define OPT_ROW_PITCH    13
#define OPT_HELP_Y       212
#define OPT_HINT_Y       226
#define OPT_MAX_ROWS     14
// With HD textures and the HD 8x8 font (HdText.h), the menu's text is drawn at
// this fraction of the HD font's normal size; the pixel font is unchanged.
#define OPT_HD_TEXT_SIZE 0.8f

// PrintText8x8's colour byte: high nibble = brightness in 30ths (0 and 2 both
// mean full), low nibble = tint (0 white, 1 green, 2 red, 3 grey, else yellow).
#define COL_SELECTED     0x00    // white, full
#define COL_NORMAL       0xF0    // white at 15/30
#define COL_DISABLED     0x70    // white at 7/30
#define COL_DISABLED_SEL 0xC0    // a dim row under the cursor: 12/30, clear of the bar
#define COL_TITLE        0x04    // yellow
#define COL_GOOD         0x01    // green
#define COL_HELP         0xF0

// Raw pad word bits (function-named; see docs/GAMEPAD_INPUT.md).
#define OPT_PAD_UP           0x1000
#define OPT_PAD_DOWN         0x4000
#define OPT_PAD_LEFT         0x8000
#define OPT_PAD_RIGHT        0x2000
#define OPT_PAD_CONFIRM      0x0080
#define OPT_PAD_CANCEL       0x0040

// g_BgmNameTable's row 15 (0x004d0518): { "Bgm_31" }, channel 0, looping.
#define OPT_BGM_GROUP    15

#define NAV_UP           0x01
#define NAV_DOWN         0x02
#define NAV_LEFT         0x04
#define NAV_RIGHT        0x08
#define NAV_CONFIRM      0x10
#define NAV_CANCEL       0x20
#define NAV_DIRECTIONS   (NAV_UP | NAV_DOWN | NAV_LEFT | NAV_RIGHT)

enum {
    PAGE_ROOT = 0,
    PAGE_DISPLAY,
    PAGE_INPUT,
    PAGE_AUDIO,
    PAGE_GAME,
    PAGE_BONUS,
    PAGE_COUNT
};

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
static int s_page = PAGE_ROOT;
static int s_cursor[PAGE_COUNT];
static int s_done = 0;
static int s_confirmQuit = 0;         // EXIT GAME prompt: 0 off, 1 NO, 2 YES
static int s_quitting = 0;          // EXIT GAME was confirmed
static int s_wantTitle = 0;         // in game: BACK TO TITLE was confirmed

// Navigation: what was held last frame, and the auto-repeat counter.
static unsigned int s_navPrev = 0;
static int          s_navRepeat = 0;

// One row of the page being shown, rebuilt every frame.
struct OptRow {
    const char* label;
    char        value[28];
    int         enabled;      // 0 = drawn dim, the cursor still lands on it
    int         arrows;       // 1 = left/right change it
    const char* help;
};
static OptRow s_rows[OPT_MAX_ROWS];
static int    s_rowCount = 0;

// --- DISPLAY ---------------------------------------------------------------
struct OptRes { int w, h; };
// ConfigFile.cpp clamps the size to 3840x2160, so nothing larger belongs here.
// The launcher offers the same list (Game::resolutions, src/app/Game.cpp).
static const OptRes kResolutions[] = {
    {  640,  480 }, {  800,  600 }, {  960,  720 }, { 1024,  768 },
    { 1152,  864 }, { 1280,  720 }, { 1280,  800 }, { 1280,  960 },
    { 1366,  768 }, { 1400, 1050 }, { 1440, 1080 }, { 1600,  900 },
    { 1600, 1200 }, { 1680, 1050 }, { 1920, 1080 }, { 1920, 1200 },
    { 1920, 1440 }, { 2048, 1536 }, { 2560, 1080 }, { 2560, 1440 },
    { 2560, 1600 }, { 2560, 1920 }, { 2880, 2160 }, { 3200, 1800 },
    { 3440, 1440 }, { 3840, 1600 }, { 3840, 2160 },
};
#define RES_TABLE_COUNT ((int)(sizeof(kResolutions) / sizeof(kResolutions[0])))
static OptRes s_res[RES_TABLE_COUNT + 1];
static int    s_resCount = 0;
static int    s_dispFull = 0;
static int    s_dispRes = 0;
static int    s_dispVsync = 0;

// --- INPUT -----------------------------------------------------------------
struct OptFunction {
    const char*  label;
    unsigned int mask;        // the raw pad word value the binding produces
};
static const OptFunction kFunctions[] = {
    { "UP",        0x1000 },
    { "DOWN",      0x4000 },
    { "LEFT",      0x8000 },
    { "RIGHT",     0x2000 },
    { "ACTION",    0x0080 },
    { "RUN/CANCEL", 0x0040 },
    { "AIM",       0x0008 },
    { "INVENTORY", 0x0800 },
    { "OPTIONS",   0x0900 },
    // Port-added: one key slot each (ITEM_KEY_SLOT) and no pad word value.
    { "ITEM TURN RIGHT", 0 },
    { "ITEM TURN LEFT",  0 },
    { "ITEM ZOOM IN",    0 },
    { "ITEM ZOOM OUT",   0 },
};
#define FUNCTION_COUNT ((int)(sizeof(kFunctions) / sizeof(kFunctions[0])))
#define FIRST_ITEM_FUNCTION (FUNCTION_COUNT - ITEM_KEY_COUNT)

// The gamepad's, in padcfg::Function order (system/ControllerDefs.h). Moving is
// not in it: that is always the d-pad and the stick.
static const char* const kPadFunctions[padcfg::PAD_FUNCTION_COUNT] = {
    "ACTION", "RUN", "CANCEL", "AIM", "INVENTORY", "OPTIONS",
    "ITEM TURN RIGHT", "ITEM TURN LEFT", "ITEM ZOOM IN", "ITEM ZOOM OUT",
};

// The INPUT page is three tabs, switched with Q / E or L2 / R2.
enum { INPUT_TAB_GENERAL, INPUT_TAB_KEYBOARD, INPUT_TAB_GAMEPAD, INPUT_TAB_COUNT };
// GENERAL: the Dual Shock Ver.'s pad settings (port-added) and BACK.
#define INPUT_GEN_ANALOG      0
#define INPUT_GEN_VIBRATION   1
#define INPUT_GEN_BACK        2
#define INPUT_GEN_ROWS        3
// KEYBOARD / GAMEPAD: one row per function, then that device's reset and BACK.
#define INPUT_TOP             48      // first row, under the tab bar
#define INPUT_TAB_Y           30
#define INPUT_BIND_X          144     // binding column; 20 cells to the panel edge
#define INPUT_KEY_PITCH       10      // the keyboard tab has 15 rows

// The shipped keyboard layout (g_keyBindingData's initialiser, 0x004d4730).
static const unsigned char kDefaultKeys[32] = {
    0x26, 0x28, 0x25, 0x27, 0,    'V',  0,    0,
    0,    0,    'X',  'C',  0,    'Z',  'E',  'Q',
    'W',  'S',  0,    0,    0,    0,    0,    0,
    0,    0,    0,    'A',  0x11, 0x0D, 0x20, 0x1B,
};

// The keys a binding can be given: the original options screen's own watch
// list (g_abOptKeyScanTable, 0x004d46e8) plus Shift.
static const unsigned char kBindableKeys[] = {
    0x0d, 0x20, 0x11, 0x10,
    0x25, 0x26, 0x27, 0x28,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39,
    0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a,
    0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x52, 0x53, 0x54,
    0x55, 0x56, 0x57, 0x58, 0x59, 0x5a,
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,
    0x6e,
    0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xc0,
    0xdb, 0xdc, 0xdd, 0xde,
    0xe2,
};
#define BINDABLE_KEY_COUNT ((int)sizeof(kBindableKeys))

static int s_inputColumn = 0;         // the device being captured: 0 = keyboard, 1 = gamepad
static int s_inputTab = INPUT_TAB_GENERAL;
static int s_inputCursor[INPUT_TAB_COUNT];
static unsigned int s_tabPrev = ~0u;  // Q / E / L2 / R2 held last frame (bit 0 = previous, 1 = next)
static int s_padInUse = -1;           // the footer names the pad's buttons; -1 = not decided yet
static unsigned int s_devPadPrev = ~0u;
static int s_devKeyPrev = 1;
static int s_capture = 0;             // 0 = off, 1 = waiting for release, 2 = waiting for a press
static int s_captureTimer = 0;
static int s_swallowInput = 0;        // ignore navigation until everything is released
#define CAPTURE_TIMEOUT_FRAMES 360

// --- GAME ------------------------------------------------------------------
// Mode and region are what config.ini will say, not what is running: both are
// read once at start-up (the global textures, the font and the item sheet are
// loaded from whichever tree was active then), so a change takes effect on the
// next start. Initialised from the running game the first time the menu opens
// and kept for the rest of the session, so re-opening the menu shows the choice.
static int s_cfgInit = 0;
static int s_cfgMode = GAME_MODE_OG;
// The GAME page's language choice: the locale id, and whether it uses the
// Japanese layout.
static int s_cfgRegion = 0;
static char s_cfgLocale[32] = "en_us";
static const char* cfg_locale_id(void);
static void cfg_locale_init(void);
static int region_available(int jpn);
static int s_cfgHd = 1;               // [Textures] HdTextures, also read at start-up
static int s_restarting = 0;          // APPLY AND RESTART was confirmed

// --- BONUS -----------------------------------------------------------------
static int s_bonusWeapons[BONUS_WEAPON_COUNT];
static int s_bonusWeaponCount = 0;
static int s_previewChar = -1;        // what the model on screen is
static int s_previewOutfit = -1;
static int s_previewWeaponItem = 0;   // item id held aimed, 0 = none
static int s_previewReady = 0;
static int s_previewDirty = 0;        // a bonus switch or outfit changed

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
// The text is placed in 8-pixel cells; `anchor` says how the caller aligned it
// (HD_TEXT_ANCHOR_*), which is what the smaller HD text is drawn towards.
//
// Every line goes through the locale's globals/options.json "menu" table
// through opt_tr, which finds its key by the English wording (OptionsText.h): a
// "%s" line by its argument, any other by its format string. A translated
// format is used only when it has the same conversions in the same order, so a
// slip in a locale file cannot read the wrong argument.
static const char* opt_tr(const char* english)
{
    for (int i = 0; i < kOptionsTextCount; i++) {
        if (strcmp(kOptionsText[i].text, english) == 0) {
            return LocaleText_TranslateUtf8("options", "menu", kOptionsText[i].key, english);
        }
    }
    return english;
}

static void opt_conversions(const char* f, char* out, size_t outSize)
{
    size_t n = 0;
    for (; *f != '\0'; f++) {
        if (*f != '%') continue;
        f++;
        if (*f == '%') continue;
        while (*f != '\0' && strchr("-+ #0123456789.lh", *f) != NULL) f++;
        if (*f == '\0') break;
        if (n + 1 < outSize) out[n++] = *f;
    }
    out[n] = '\0';
}

static const char* opt_tr_format(const char* fmt)
{
    const char* tr = opt_tr(fmt);
    if (tr == fmt) return fmt;
    char a[32], b[32];
    opt_conversions(fmt, a, sizeof(a));
    opt_conversions(tr, b, sizeof(b));
    return strcmp(a, b) == 0 ? tr : fmt;
}

// Characters of a UTF-8 line, one 8-pixel cell each.
static int opt_cells(const char* utf8)
{
    int n = 0;
    for (const unsigned char* p = (const unsigned char*)utf8; *p != 0; p++) {
        if ((*p & 0xC0) != 0x80) n++;
    }
    return n;
}

static void opt_vtext(int anchor, int x, int y, unsigned char colour, const char* fmt,
                      va_list args)
{
    // A translation with characters beyond ASCII is drawn as written, from the
    // 8x8 Unicode font (Font8U.h); everything else goes through the original
    // 8x8 sheet, folded to ASCII, as before.
    // The caller placed the English line (x .. x + its length * 8); a
    // right-aligned or centred translation keeps that end / centre.
    int left = x;
    {
        char line[256];
        if (strcmp(fmt, "%s") == 0) {
            va_list copy;
            va_copy(copy, args);
            const char* s = va_arg(copy, const char*);
            va_end(copy);
            snprintf(line, sizeof(line), "%s", opt_tr(s));
        } else {
            va_list copy;
            va_copy(copy, args);
            vsnprintf(line, sizeof(line), opt_tr_format(fmt), copy);
            va_end(copy);
        }
        char english[256];
        va_list copy;
        va_copy(copy, args);
        vsnprintf(english, sizeof(english), fmt, copy);
        va_end(copy);
        const int shift = opt_cells(english) - opt_cells(line);
        if (anchor == HD_TEXT_ANCHOR_RIGHT) left = x + shift * 8;
        else if (anchor == HD_TEXT_ANCHOR_CENTRE) left = x + shift * 4;
        if (Font8U_NeedsUnicode(line) && Font8U_Available()) {
            PrintText8x8U((short)left, (short)y, colour, 0, line);
            return;
        }
        LocaleText_FoldAscii(line, PRINT_TEXT_BUFFER, sizeof(PRINT_TEXT_BUFFER));
    }
    HdText_SetPrint8x8Size(OPT_HD_TEXT_SIZE, anchor);
    PrintText8x8((short)left, (short)y, colour, 0);
    HdText_SetPrint8x8Size(1.0f, HD_TEXT_ANCHOR_LEFT);
}

static void opt_text(int x, int y, unsigned char colour, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    opt_vtext(HD_TEXT_ANCHOR_LEFT, x, y, colour, fmt, args);
    va_end(args);
}

// The same for text the caller right-aligns (it ends at x + strlen * 8) ...
static void opt_text_right(int x, int y, unsigned char colour, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    opt_vtext(HD_TEXT_ANCHOR_RIGHT, x, y, colour, fmt, args);
    va_end(args);
}

// ... and centres (on x + strlen * 4).
static void opt_text_centre(int x, int y, unsigned char colour, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    opt_vtext(HD_TEXT_ANCHOR_CENTRE, x, y, colour, fmt, args);
    va_end(args);
}

// A filled rectangle in screen coordinates (top-left origin). `blend` is
// draw_rect's ordering key with flags = 1: depth = blend * 16 + 500, and
// anything at 0x400 or more is drawn before the 3D pass - i.e. behind the model
// and behind every glyph.
static void opt_rect(int x, int y, int w, int h, unsigned char level, int blend)
{
    RectDrawDesc d;
    d.textureId = 0;                       // variant 0: opaque, literal colour
    d.x = (short)(x - g_ScreenOffsetX);
    d.y = (short)(y - g_ScreenOffsetY);
    d.w = (short)w;
    d.h = (short)h;
    d.r = level;
    d.g = level;
    d.b = level;
    draw_rect(&d, blend, 1);
}

// The menu's own sounds: sound\cursor / decide / cancel (.wav, or the .ogg the
// launcher writes beside it), loaded when the state starts and freed when it
// ends. The call sites keep the title bank's ids (TYPE01 = move / change a
// value, TYPE02 = confirm, CANCEL = back); this maps them to the three files.
// A file that is missing leaves that sound on the title bank's own.
enum { OPT_SND_CURSOR, OPT_SND_DECIDE, OPT_SND_CANCEL, OPT_SND_COUNT };
static const char* const kOptSndName[OPT_SND_COUNT] = { "cursor", "decide", "cancel" };
static int s_optSnd[OPT_SND_COUNT];

static void opt_sfx_load(void)
{
    for (int i = 0; i < OPT_SND_COUNT; i++) {
        char path[260];
        sprintf(path, GAME_DATA_ROOT "sound\\%s.wav", kOptSndName[i]);
        s_optSnd[i] = loadSndBankFromWav(path);
        if (s_optSnd[i] != 0) {
            pan_set(s_optSnd[i], 0);
            set_volume(s_optSnd[i], g_SfxVolume);
        }
    }
}

static void opt_sfx_free(void)
{
    for (int i = 0; i < OPT_SND_COUNT; i++) {
        if (s_optSnd[i] != 0) destroySndBank(s_optSnd[i]);
        s_optSnd[i] = 0;
    }
}

static void opt_sfx(int id)
{
    const int which = id == SFX_TITLE_CANCEL ? OPT_SND_CANCEL
                    : id == SFX_TITLE_TYPE02 ? OPT_SND_DECIDE
                                             : OPT_SND_CURSOR;
    if (s_optSnd[which] != 0) SetSndSlot(s_optSnd[which], 0);
    else play_sfx(SFX_BANKS, id);
}

// ---------------------------------------------------------------------------
// Navigation input.
//
// Two sources, ORed: the game's own bound controls (g_RawPadHeld, keyboard and
// gamepad both, function-level) and four fixed keys - the arrows, Enter and
// Esc. The fixed keys are what make it safe to rebind anything on the INPUT
// page: no layout can lock the player out of this menu.
// ---------------------------------------------------------------------------
static unsigned int opt_nav_held(void)
{
    unsigned int held = 0;
    const unsigned int pad = g_RawPadHeld;
    if (pad & OPT_PAD_UP)      held |= NAV_UP;
    if (pad & OPT_PAD_DOWN)    held |= NAV_DOWN;
    if (pad & OPT_PAD_LEFT)    held |= NAV_LEFT;
    if (pad & OPT_PAD_RIGHT)   held |= NAV_RIGHT;
    if (pad & OPT_PAD_CONFIRM) held |= NAV_CONFIRM;
    if ((pad & OPT_PAD_CANCEL) && !g_padRunOnly) held |= NAV_CANCEL;

    if (plat_key_state(VK_UP)     & 0x8000) held |= NAV_UP;
    if (plat_key_state(VK_DOWN)   & 0x8000) held |= NAV_DOWN;
    if (plat_key_state(VK_LEFT)   & 0x8000) held |= NAV_LEFT;
    if (plat_key_state(VK_RIGHT)  & 0x8000) held |= NAV_RIGHT;
    if (plat_key_state(VK_RETURN) & 0x8000) held |= NAV_CONFIRM;
    if (plat_key_state(VK_ESCAPE) & 0x8000) held |= NAV_CANCEL;
    return held;
}

// Presses this frame: a rising edge on anything, plus auto-repeat on a held
// direction (after 18 frames, then every 4).
static unsigned int opt_nav_read(void)
{
    const unsigned int held = opt_nav_held();
    unsigned int pressed = held & ~s_navPrev;

    if ((held & NAV_DIRECTIONS) != 0 && (held & NAV_DIRECTIONS) == (s_navPrev & NAV_DIRECTIONS)) {
        s_navRepeat++;
        if (s_navRepeat >= 18 && ((s_navRepeat - 18) % 4) == 0) {
            pressed |= held & NAV_DIRECTIONS;
        }
    } else {
        s_navRepeat = 0;
    }
    s_navPrev = held;

    if (s_swallowInput) {
        if (held == 0) s_swallowInput = 0;
        return 0;
    }
    return pressed;
}

// ---------------------------------------------------------------------------
// Rows
// ---------------------------------------------------------------------------
static OptRow* opt_row(const char* label, const char* help)
{
    if (s_rowCount >= OPT_MAX_ROWS) return &s_rows[OPT_MAX_ROWS - 1];
    OptRow* r = &s_rows[s_rowCount++];
    r->label = label;
    r->value[0] = '\0';
    r->enabled = 1;
    r->arrows = 0;
    r->help = help;
    return r;
}

static void opt_row_value(OptRow* r, const char* value, int arrows)
{
    snprintf(r->value, sizeof(r->value), "%s", value);
    r->arrows = arrows;
}

static void opt_draw_frame_hint(const char* title, const char* hint)
{
    opt_text(OPT_TITLE_X, OPT_TITLE_Y, COL_TITLE, "%s", title);
    opt_rect(OPT_TITLE_X - 4, OPT_RULE_Y, 320 - 2 * (OPT_TITLE_X - 4), 1, 0x60, 60);
    opt_text(OPT_ROW_X, OPT_HINT_Y, COL_DISABLED, "%s", hint);
}

static void opt_draw_frame(const char* title)
{
    opt_draw_frame_hint(title, "ENTER/ACTION:SELECT   ESC/CANCEL:BACK");
}

// Help text: the 8x8 text is 36 cells wide inside the 288 px panel, so it is
// wrapped on word boundaries, the last line sitting on OPT_HELP_Y. The text is
// translated whole, then wrapped: its lines break where the language's do.
static void opt_draw_help(const char* help)
{
    if (help == NULL) return;
    help = opt_tr(help);
    char lines[4][36 * 3 + 1];
    int n = 0;
    while (*help != '\0' && n < 4) {
        // `len` bytes hold the first 36 characters, or up to the last blank.
        int len = 0, blank = 0;
        for (int cells = 0; help[len] != '\0' && cells < 36; cells++) {
            if (help[len] == ' ') blank = len;
            do len++; while (((unsigned char)help[len] & 0xC0) == 0x80);
        }
        if (help[len] != '\0' && help[len] != ' ' && blank > 0) len = blank;
        if (len > (int)sizeof(lines[0]) - 1) len = (int)sizeof(lines[0]) - 1;
        memcpy(lines[n], help, len);
        lines[n][len] = '\0';
        n++;
        help += len;
        while (*help == ' ') help++;
    }
    for (int i = 0; i < n; i++) {
        opt_text(OPT_ROW_X, OPT_HELP_Y - (n - 1 - i) * 10, COL_HELP, "%s", lines[i]);
    }
}

// The generic page: label on the left, value right-aligned to `valueRight`,
// a bar behind the row the cursor is on. The first row sits on `top`.
static void opt_draw_rows_at(int cursor, int width, int top)
{
    for (int i = 0; i < s_rowCount; i++) {
        const OptRow* r = &s_rows[i];
        const int y = top + i * OPT_ROW_PITCH;
        unsigned char colour = COL_NORMAL;
        if (!r->enabled) colour = (i == cursor) ? COL_DISABLED_SEL : COL_DISABLED;
        else if (i == cursor) colour = COL_SELECTED;

        if (i == cursor) {
            opt_rect(OPT_ROW_X - 4, y - 2, width + 8, 12, 0x30, 50);
        }
        opt_text(OPT_ROW_X, y, colour, "%s", r->label);
        if (r->value[0] != '\0') {
            const char* value = opt_tr(r->value);
            const int len = opt_cells(value);
            const int right = OPT_ROW_X + width;
            if (r->arrows && r->enabled && i == cursor) {
                opt_text_right(right - (len + 4) * 8, y, colour, "< %s >", value);
            } else {
                opt_text_right(right - (len + 2) * 8, y, colour, "%s", value);
            }
        }
    }
    if (cursor >= 0 && cursor < s_rowCount) {
        opt_draw_help(s_rows[cursor].help);
    }
}

static void opt_draw_rows(int cursor, int width)
{
    opt_draw_rows_at(cursor, width, OPT_ROW_Y);
}

static void opt_move_cursor(int* cursor, unsigned int nav)
{
    if (s_rowCount <= 0) return;
    if (nav & NAV_UP) {
        *cursor = (*cursor + s_rowCount - 1) % s_rowCount;
        opt_sfx(SFX_TITLE_TYPE01);
    }
    if (nav & NAV_DOWN) {
        *cursor = (*cursor + 1) % s_rowCount;
        opt_sfx(SFX_TITLE_TYPE01);
    }
    if (*cursor >= s_rowCount) *cursor = s_rowCount - 1;
}

static void opt_goto(int page)
{
    s_page = page;
    opt_sfx(page == PAGE_ROOT ? SFX_TITLE_CANCEL : SFX_TITLE_TYPE02);
}

// ---------------------------------------------------------------------------
// ROOT
// ---------------------------------------------------------------------------
static void page_root(unsigned int nav)
{
    s_rowCount = 0;
    opt_row("DISPLAY", "WINDOW MODE, RESOLUTION, VSYNC");
    opt_row("INPUT",   "KEYBOARD AND GAMEPAD CONTROLS");
    opt_row("AUDIO",   "OUTPUT, VOLUMES, DUAL SHOCK MUSIC");
    opt_row("GAME",    "GAME MODE, LANGUAGE AND RULES");
    opt_row("BONUS",   "OUTFITS AND BONUS WEAPONS");
    opt_row("EXIT GAME", "QUIT TO THE DESKTOP");
    opt_row("BACK",    "RETURN TO THE TITLE SCREEN");

    int* cursor = &s_cursor[PAGE_ROOT];
    if (!s_confirmQuit && !s_quitting) opt_move_cursor(cursor, nav);
    if (s_quitting) {
        // The window is closing: nothing may change now.
    } else if (s_confirmQuit) {
        // YES / NO prompt; the cursor starts on NO.
        if (nav & (NAV_LEFT | NAV_RIGHT | NAV_UP | NAV_DOWN)) {
            s_confirmQuit = (s_confirmQuit == 1) ? 2 : 1;
            opt_sfx(SFX_TITLE_TYPE01);
        }
        if (nav & NAV_CANCEL) {
            s_confirmQuit = 0;
            opt_sfx(SFX_TITLE_CANCEL);
        } else if (nav & NAV_CONFIRM) {
            if (s_confirmQuit == 2) {
                // Same as leaving the menu: what the pages changed goes to
                // disk first, since the exit-time save does not write mode
                // or region.
                ConfigFile_SaveGameSettings(s_cfgMode, cfg_locale_id());
                if (s_previewDirty) bonus_save();
                s_quitting = 1;
                opt_sfx(SFX_TITLE_TYPE02);
                plat_request_quit();
            } else {
                s_confirmQuit = 0;
                opt_sfx(SFX_TITLE_CANCEL);
            }
        }
    } else if (nav & NAV_CANCEL) {
        s_done = 1;
        opt_sfx(SFX_TITLE_CANCEL);
    } else if (nav & NAV_CONFIRM) {
        if (*cursor == 5) {
            s_confirmQuit = 1;          // 1 = NO selected, 2 = YES selected
            opt_sfx(SFX_TITLE_TYPE02);
        } else if (*cursor == 6) {
            s_done = 1;
            opt_sfx(SFX_TITLE_CANCEL);
        } else {
            opt_goto(PAGE_DISPLAY + *cursor);
        }
    }

    opt_draw_frame("OPTIONS");
    opt_draw_rows(*cursor, 288);
    if (s_quitting) {
        opt_text(OPT_ROW_X, OPT_HELP_Y - 14, COL_GOOD, "CLOSING...");
    } else if (s_confirmQuit) {
        const int y = OPT_ROW_Y + 7 * OPT_ROW_PITCH + 8;
        opt_rect(OPT_ROW_X - 4, y - 4, 288 + 8, 40, 0x30, 40);
        opt_text(OPT_ROW_X + 8, y, COL_SELECTED, "EXIT TO THE DESKTOP?");
        opt_text(OPT_ROW_X + 8,   y + 16, s_confirmQuit == 1 ? COL_SELECTED : COL_NORMAL,
                 "%s%s", s_confirmQuit == 1 ? "> " : "  ", opt_tr("NO"));
        opt_text(OPT_ROW_X + 80,  y + 16, s_confirmQuit == 2 ? COL_SELECTED : COL_NORMAL,
                 "%s%s", s_confirmQuit == 2 ? "> " : "  ", opt_tr("YES"));
    }
}

// The game being played, for the in-game ROOT: information only, never a row.
// It reads the running session (g_GameMode, the region, g_DcDifficulty and
// western_difficulty()), not what the GAME page would write to config.ini.
static const char* ingame_mode_name(void)
{
    if (g_bSaturnMode && g_saturnBattleActive) return "SATURN BATTLE GAME";
    if (g_bSaturnMode) return "SATURN";
    if (g_bDcMode) return "DIRECTOR'S CUT";
    return "ORIGINAL";
}

static const char* ingame_rules_name(void)
{
    if (g_bDcMode) {
        switch (g_DcDifficulty) {
        case DC_DIFFICULTY_TRAINING:    return "TRAINING";
        case DC_DIFFICULTY_ADVANCED:    return "ADVANCED";
        case DC_DIFFICULTY_ADVANCED_HOLD: return "ADVANCED*";
        default:                        return "STANDARD";
        }
    }
    // The Japanese Saturn keeps the PC's rules (Globals.h western_difficulty).
    return western_difficulty() ? "WESTERN" : "ORIGINAL";
}

static void ingame_draw_session_info(void)
{
    const int y = OPT_HELP_Y - 3 * OPT_ROW_PITCH;
    const int right = OPT_ROW_X + 288;
    char value[40];

    opt_rect(OPT_ROW_X - 4, y - 6, 288 + 8, 1, 0x40, 60);
    const int li = Locale_IndexOf(Locale_Id());
    snprintf(value, sizeof(value), "%s (%s)", ingame_mode_name(),
             li >= 0 ? Locale_NameAt(li) : (Locale_IsJapanese() ? "JAPANESE" : "ENGLISH"));
    opt_text(OPT_ROW_X, y, COL_DISABLED, "PLAYING");
    opt_text_right(right - ((int)strlen(value) + 2) * 8, y, COL_NORMAL, "%s", value);

    if (g_bDcMode && western_difficulty()) {
        snprintf(value, sizeof(value), "%s + WESTERN", ingame_rules_name());
    } else {
        snprintf(value, sizeof(value), "%s", ingame_rules_name());
    }
    opt_text(OPT_ROW_X, y + OPT_ROW_PITCH, COL_DISABLED, "DIFFICULTY");
    opt_text_right(right - ((int)strlen(value) + 2) * 8, y + OPT_ROW_PITCH, COL_NORMAL,
                   "%s", value);
}

// ROOT, as the in-game menu shows it: DISPLAY, INPUT and the way back to the
// title. The cancel key closes the menu and the game goes on. Below the rows,
// the mode and difficulty being played (information only).
static void page_root_ingame(unsigned int nav)
{
    s_rowCount = 0;
    opt_row("DISPLAY", "WINDOW MODE, RESOLUTION, VSYNC");
    opt_row("INPUT",   "KEYBOARD AND GAMEPAD CONTROLS");
    opt_row("AUDIO",   "OUTPUT, VOLUMES, DUAL SHOCK MUSIC");
    opt_row("BACK TO TITLE", "UNSAVED PROGRESS IS LOST");
    opt_row("BACK", "RETURN TO THE GAME");

    int* cursor = &s_cursor[PAGE_ROOT];
    if (!s_confirmQuit) opt_move_cursor(cursor, nav);
    if (s_confirmQuit) {
        // YES / NO prompt; the cursor starts on NO.
        if (nav & (NAV_LEFT | NAV_RIGHT | NAV_UP | NAV_DOWN)) {
            s_confirmQuit = (s_confirmQuit == 1) ? 2 : 1;
            opt_sfx(SFX_TITLE_TYPE01);
        }
        if (nav & NAV_CANCEL) {
            s_confirmQuit = 0;
            opt_sfx(SFX_TITLE_CANCEL);
        } else if (nav & NAV_CONFIRM) {
            if (s_confirmQuit == 2) {
                s_wantTitle = 1;
                s_done = 1;
                opt_sfx(SFX_TITLE_TYPE02);
            } else {
                s_confirmQuit = 0;
                opt_sfx(SFX_TITLE_CANCEL);
            }
        }
    } else if (nav & NAV_CANCEL) {
        s_done = 1;
        opt_sfx(SFX_TITLE_CANCEL);
    } else if (nav & NAV_CONFIRM) {
        if (*cursor == 3) {
            s_confirmQuit = 1;
            opt_sfx(SFX_TITLE_TYPE02);
        } else if (*cursor == 4) {
            s_done = 1;
            opt_sfx(SFX_TITLE_CANCEL);
        } else {
            opt_goto(PAGE_DISPLAY + *cursor);       // DISPLAY, INPUT, AUDIO
        }
    }

    opt_draw_frame("OPTIONS");
    opt_draw_rows(*cursor, 288);
    ingame_draw_session_info();
    if (s_confirmQuit) {
        const int y = OPT_ROW_Y + 5 * OPT_ROW_PITCH + 8;
        opt_rect(OPT_ROW_X - 4, y - 4, 288 + 8, 40, 0x30, 40);
        opt_text(OPT_ROW_X + 8, y, COL_SELECTED, "RETURN TO THE TITLE SCREEN?");
        opt_text(OPT_ROW_X + 8,   y + 16, s_confirmQuit == 1 ? COL_SELECTED : COL_NORMAL,
                 "%s%s", s_confirmQuit == 1 ? "> " : "  ", opt_tr("NO"));
        opt_text(OPT_ROW_X + 80,  y + 16, s_confirmQuit == 2 ? COL_SELECTED : COL_NORMAL,
                 "%s%s", s_confirmQuit == 2 ? "> " : "  ", opt_tr("YES"));
    }
}

// ---------------------------------------------------------------------------
// DISPLAY
// ---------------------------------------------------------------------------
static void display_build_resolutions(void)
{
    int deskW = 0, deskH = 0;
    plat_display_desktop_size(&deskW, &deskH);

    s_resCount = 0;
    int current = -1;
    for (int i = 0; i < RES_TABLE_COUNT; i++) {
        const int isCurrent = kResolutions[i].w == (int)g_dwScreenWidth &&
                              kResolutions[i].h == (int)g_dwScreenHeight;
        // A window larger than the desktop cannot be shown whole. The size
        // config.ini already holds is always listed.
        if (!isCurrent && deskW > 0 && deskH > 0 &&
            (kResolutions[i].w > deskW || kResolutions[i].h > deskH)) {
            continue;
        }
        if (isCurrent) current = s_resCount;
        s_res[s_resCount++] = kResolutions[i];
    }
    if (current < 0) {
        current = s_resCount;
        s_res[s_resCount].w = (int)g_dwScreenWidth;
        s_res[s_resCount].h = (int)g_dwScreenHeight;
        s_resCount++;
    }
    s_dispRes = current;
    s_dispFull = g_bFullScreen ? 1 : 0;
    s_dispVsync = g_bVSync ? 1 : 0;
}

static int display_is_dirty(void)
{
    return s_dispFull != (g_bFullScreen ? 1 : 0) ||
           s_dispVsync != (g_bVSync ? 1 : 0) ||
           s_res[s_dispRes].w != (int)g_dwScreenWidth ||
           s_res[s_dispRes].h != (int)g_dwScreenHeight;
}

static void display_apply(void)
{
    if (!display_is_dirty()) return;
    g_bFullScreen = s_dispFull ? TRUE : FALSE;
    g_bVSync = s_dispVsync ? TRUE : FALSE;
    g_dwScreenWidth = (DWORD)s_res[s_dispRes].w;
    g_dwScreenHeight = (DWORD)s_res[s_dispRes].h;
    plat_display_request_apply();
}

static void page_display(unsigned int nav)
{
    char buf[28];
    s_rowCount = 0;

    OptRow* r = opt_row("WINDOW MODE", "BORDERLESS FULLSCREEN, 4:3 PICTURE");
    opt_row_value(r, s_dispFull ? "FULLSCREEN" : "WINDOWED", 1);

    r = opt_row("RESOLUTION", s_dispFull ? "FULLSCREEN USES THE DESKTOP SIZE"
                                         : "WIDE SIZES KEEP A 4:3 PICTURE");
    snprintf(buf, sizeof(buf), "%dx%d", s_res[s_dispRes].w, s_res[s_dispRes].h);
    opt_row_value(r, buf, 1);

    r = opt_row("VSYNC", "WAIT FOR THE DISPLAY ON EVERY FRAME");
    opt_row_value(r, s_dispVsync ? "ON" : "OFF", 1);

    r = opt_row("APPLY", display_is_dirty() ? "APPLY THE CHANGES NOW" : "NOTHING TO APPLY");
    r->enabled = display_is_dirty();
    opt_row("BACK", "CHANGES ARE APPLIED WHEN YOU LEAVE");

    int* cursor = &s_cursor[PAGE_DISPLAY];
    opt_move_cursor(cursor, nav);

    const int step = (nav & NAV_RIGHT) ? 1 : (nav & NAV_LEFT) ? -1 : 0;
    const int toggle = step != 0 || (nav & NAV_CONFIRM) != 0;
    switch (*cursor) {
    case 0:
        if (toggle) { s_dispFull = !s_dispFull; opt_sfx(SFX_TITLE_TYPE01); }
        break;
    case 1:
        if (toggle) {
            const int d = (step != 0) ? step : 1;
            s_dispRes = (s_dispRes + s_resCount + d) % s_resCount;
            opt_sfx(SFX_TITLE_TYPE01);
        }
        break;
    case 2:
        if (toggle) { s_dispVsync = !s_dispVsync; opt_sfx(SFX_TITLE_TYPE01); }
        break;
    case 3:
        if ((nav & NAV_CONFIRM) && display_is_dirty()) {
            display_apply();
            opt_sfx(SFX_TITLE_TYPE02);
        }
        break;
    case 4:
        if (nav & NAV_CONFIRM) { display_apply(); opt_goto(PAGE_ROOT); return; }
        break;
    }
    if (nav & NAV_CANCEL) { display_apply(); opt_goto(PAGE_ROOT); return; }

    opt_draw_frame("OPTIONS - DISPLAY");
    opt_draw_rows(*cursor, 288);
}

// ---------------------------------------------------------------------------
// INPUT
// ---------------------------------------------------------------------------
static const char* key_name(unsigned char vk, char* buf, size_t size)
{
    switch (vk) {
    case 0x0D: return "ENTER";
    case 0x20: return "SPACE";
    case 0x11: return "CTRL";
    case 0x10: return "SHIFT";
    case 0x1B: return "ESC";
    case 0x25: return "LEFT";
    case 0x26: return "UP";
    case 0x27: return "RIGHT";
    case 0x28: return "DOWN";
    case 0x6E: return "NUM.";
    case 0xBA: return ";";
    case 0xBB: return "=";
    case 0xBC: return ",";
    case 0xBD: return "-";
    case 0xBE: return ".";
    case 0xBF: return "/";
    case 0xC0: return "`";
    case 0xDB: return "[";
    case 0xDC: return "BSLASH";
    case 0xDD: return "]";
    case 0xDE: return "'";
    default: break;
    }
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
        snprintf(buf, size, "%c", vk);
    } else if (vk >= 0x60 && vk <= 0x69) {
        snprintf(buf, size, "NUM%d", vk - 0x60);
    } else {
        snprintf(buf, size, "K%02X", vk);
    }
    return buf;
}

static void upper_copy(const char* text, char* buf, size_t size)
{
    size_t i = 0;
    for (; text[i] != '\0' && i + 1 < size; i++) {
        buf[i] = (text[i] >= 'a' && text[i] <= 'z') ? (char)(text[i] - 32) : text[i];
    }
    buf[i] = '\0';
}

// Pad mask bit -> what the connected pad has printed on that button.
static const char* pad_name(int bit, char* buf, size_t size)
{
    upper_copy(padcfg::buttonLabel(Controllers_Type(), bit), buf, size);
    return buf;
}

// Rows of the tab being shown that bind something.
static int input_function_count(void)
{
    return s_inputTab == INPUT_TAB_GAMEPAD ? (int)padcfg::PAD_FUNCTION_COUNT : FUNCTION_COUNT;
}

// Key slot `slot` belongs to keyboard function `function`.
static int key_slot_does(int slot, int function)
{
    if (function >= FIRST_ITEM_FUNCTION) return slot == ITEM_KEY_SLOT + function - FIRST_ITEM_FUNCTION;
    return g_JoyRemapTbl[0][slot] == kFunctions[function].mask;
}

// Every binding of one function in one column, space separated, cut to fit.
static void binding_list(int function, int column, char* out, size_t size)
{
    const unsigned int buttons = column == 0 ? 0 : Controllers_Buttons(function);
    char name[12];
    out[0] = '\0';
    for (int i = 0; i < 32; i++) {
        const char* n = NULL;
        if (column == 0) {
            if (key_slot_does(i, function) && g_keyBindingData[i] != 0) {
                n = key_name(g_keyBindingData[i], name, sizeof(name));
            }
        } else if (buttons & (1u << i)) {
            n = pad_name(i, name, sizeof(name));
        }
        if (n == NULL) continue;
        const size_t used = strlen(out);
        if (used + strlen(n) + 2 > size) break;
        if (used != 0) strcat(out, " ");
        strcat(out, n);
    }
    if (out[0] == '\0') snprintf(out, size, "-");
}

// Give `function` the key `vk`. The function's first slot takes it; if another
// slot already had that key it gets the first slot's old key, so no function
// loses its only binding and no key ends up on two functions. The item keys are a
// set of their own, as on the pad.
static void bind_key(int function, unsigned char vk)
{
    const int isItem = function >= FIRST_ITEM_FUNCTION;
    int primary = -1;
    for (int i = 0; i < 32; i++) {
        if (key_slot_does(i, function)) { primary = i; break; }
    }
    if (primary < 0) return;
    for (int i = 0; i < 32; i++) {
        if (i == primary || g_keyBindingData[i] != vk) continue;
        if ((i >= ITEM_KEY_SLOT && i < ITEM_KEY_SLOT + ITEM_KEY_COUNT) != (isItem != 0)) continue;
        if (key_slot_does(i, function)) return;       // already bound to it
        g_keyBindingData[i] = g_keyBindingData[primary];
    }
    g_keyBindingData[primary] = vk;
    InitInputKeyBindings();
}

static int capture_any_key_down(void)
{
    for (int i = 0; i < BINDABLE_KEY_COUNT; i++) {
        if (plat_key_state(kBindableKeys[i]) & 0x8000) return kBindableKeys[i];
    }
    return 0;
}

// Runs while a binding is being captured. Returns 1 while it owns the frame.
static int input_capture(int function)
{
    if (s_capture == 0) return 0;

    const int escape = (plat_key_state(VK_ESCAPE) & 0x8000) != 0;
    const int key = capture_any_key_down();
    // Not the directions: they always move.
    const unsigned int buttons =
        g_bPadConnected ? (unsigned int)read_sidewinder_pad() & padcfg::kButtonMask : 0;

    if (s_capture == 1) {
        // The confirm press that started the capture may still be down. Only
        // the device being captured is waited on.
        const int busy = (s_inputColumn == 0) ? (key != 0) : (buttons != 0);
        if (!busy && !escape) {
            s_capture = 2;
            s_captureTimer = CAPTURE_TIMEOUT_FRAMES;
        }
        return 1;
    }

    int finished = 0;
    if (escape || --s_captureTimer <= 0) {
        finished = 1;
        opt_sfx(SFX_TITLE_CANCEL);
    } else if (s_inputColumn == 0 && key != 0) {
        bind_key(function, (unsigned char)key);
        finished = 1;
        opt_sfx(SFX_TITLE_TYPE02);
    } else if (s_inputColumn == 1 && buttons != 0) {
        int bit = 0;
        while ((buttons & (1u << bit)) == 0) bit++;
        Controllers_Bind(function, bit);
        finished = 1;
        opt_sfx(SFX_TITLE_TYPE02);
    }
    if (finished) {
        s_capture = 0;
        s_swallowInput = 1;     // the captured key must not also move the cursor
    }
    return 1;
}

// Which device the player is using, for the footer: the last one to see a new
// press. A pad resting off-centre does not count, only a bit that just rose.
static void input_track_device(void)
{
    const unsigned int pad = g_bPadConnected ? (unsigned int)read_sidewinder_pad() : 0;
    const int key = capture_any_key_down() != 0
                 || (plat_key_state(VK_ESCAPE) & 0x8000) != 0;
    if (s_padInUse < 0) s_padInUse = g_bPadConnected ? 1 : 0;
    if ((pad & ~s_devPadPrev) != 0) s_padInUse = 1;
    else if (key && !s_devKeyPrev)  s_padInUse = 0;
    if (!g_bPadConnected) s_padInUse = 0;
    s_devPadPrev = pad;
    s_devKeyPrev = key;
}

// Q / E or L2 / R2 this frame: -1 previous tab, +1 next, 0 none.
static int input_tab_step(void)
{
    const unsigned int pad = g_bPadConnected ? (unsigned int)read_sidewinder_pad() : 0;
    unsigned int held = 0;
    if ((plat_key_state('Q') & 0x8000) || (pad & (1u << padcfg::L2))) held |= 1;
    if ((plat_key_state('E') & 0x8000) || (pad & (1u << padcfg::R2))) held |= 2;
    const unsigned int pressed = held & ~s_tabPrev;
    s_tabPrev = held;
    if (pressed == 1) return -1;
    if (pressed == 2) return 1;
    return 0;
}

static void input_draw_tabs(void)
{
    static const char* const kTabName[INPUT_TAB_COUNT] = { "GENERAL", "KEYBOARD", "GAMEPAD" };
    const int pad = s_padInUse > 0;
    // The two switch buttons sit at the ends of the bar.
    char left[12] = "Q", right[12] = "E";
    if (pad) {
        pad_name(padcfg::L2, left, sizeof(left));
        pad_name(padcfg::R2, right, sizeof(right));
    }
    opt_text(OPT_ROW_X, INPUT_TAB_Y, COL_DISABLED, "%s", left);
    opt_text_right(OPT_ROW_X + 288 - (int)strlen(right) * 8, INPUT_TAB_Y, COL_DISABLED, "%s", right);
    for (int i = 0; i < INPUT_TAB_COUNT; i++) {
        const int centre = 80 + i * 80;
        const int len = (int)strlen(kTabName[i]);
        const int here = (i == s_inputTab);
        if (here) opt_rect(centre - 40, INPUT_TAB_Y - 2, 80, 12, 0x30, 50);
        opt_text_centre(centre - len * 4, INPUT_TAB_Y, here ? COL_SELECTED : COL_NORMAL,
                        "%s", kTabName[i]);
    }
}

// GENERAL: the analog stick mode and vibration (both change with left / right
// as well as select), and BACK.
static void input_tab_general(unsigned int nav)
{
    static const char* const kAnalogName[PAD_ANALOG_MODE_COUNT] = {
        "CLASSIC", "DUAL SHOCK", "OFF"
    };
    static const char* const kAnalogHelp[PAD_ANALOG_MODE_COUNT] = {
        "A DIRECTION PAST A THIRD OF THE STICK",
        "TURN PAST 3/8, WALK PAST 5/8 OF THE STICK",
        "THE STICK IS IGNORED: D-PAD ONLY",
    };
    int* cursor = &s_inputCursor[INPUT_TAB_GENERAL];

    s_rowCount = 0;
    const int mode = g_iPadAnalogMode % PAD_ANALOG_MODE_COUNT;
    opt_row_value(opt_row("ANALOG STICK", kAnalogHelp[mode]), kAnalogName[mode], 1);
    opt_row_value(opt_row("VIBRATION", "RUMBLE AS THE DUAL SHOCK VER. (XINPUT PADS)"),
                  g_bVibration ? "ON" : "OFF", 1);
    opt_row("BACK", "RETURN TO THE OPTIONS MENU");

    opt_move_cursor(cursor, nav);
    const int step = (nav & NAV_RIGHT) ? 1 : (nav & NAV_LEFT) ? -1 : 0;
    if (*cursor == INPUT_GEN_ANALOG && (step != 0 || (nav & NAV_CONFIRM))) {
        const int d = step != 0 ? step : 1;
        g_iPadAnalogMode = (g_iPadAnalogMode + PAD_ANALOG_MODE_COUNT + d) % PAD_ANALOG_MODE_COUNT;
        opt_sfx(SFX_TITLE_TYPE01);
        nav &= ~NAV_CONFIRM;
    }
    if (*cursor == INPUT_GEN_VIBRATION && (step != 0 || (nav & NAV_CONFIRM))) {
        g_bVibration = !g_bVibration;
        opt_sfx(SFX_TITLE_TYPE01);
        // The Dual Shock's options screen shakes the pad when it is
        // switched on (0x8003b39c).
        if (g_bVibration) Vib_OptionFeedback();
        nav &= ~NAV_CONFIRM;
    }
    if ((nav & NAV_CANCEL) || (*cursor == INPUT_GEN_BACK && (nav & NAV_CONFIRM))) {
        opt_goto(PAGE_ROOT);
        return;
    }

    // The values are rebuilt after the change so this frame shows it.
    snprintf(s_rows[INPUT_GEN_ANALOG].value, sizeof(s_rows[0].value), "%s",
             kAnalogName[g_iPadAnalogMode % PAD_ANALOG_MODE_COUNT]);
    s_rows[INPUT_GEN_ANALOG].help = kAnalogHelp[g_iPadAnalogMode % PAD_ANALOG_MODE_COUNT];
    snprintf(s_rows[INPUT_GEN_VIBRATION].value, sizeof(s_rows[0].value), "%s",
             g_bVibration ? "ON" : "OFF");
    opt_draw_rows_at(*cursor, 288, INPUT_TOP);
}

// KEYBOARD / GAMEPAD: the functions with every binding of this device,
// then the device's reset and BACK.
static void input_tab_bindings(unsigned int nav, int capturing)
{
    const int column = (s_inputTab == INPUT_TAB_GAMEPAD) ? 1 : 0;
    const int functions = input_function_count();
    const int resetRow = functions, backRow = functions + 1;
    int* cursor = &s_inputCursor[s_inputTab];
    s_rowCount = functions + 2;

    if (!capturing) {
        opt_move_cursor(cursor, nav);
        if (nav & NAV_CANCEL) { opt_goto(PAGE_ROOT); return; }
        if (nav & NAV_CONFIRM) {
            if (*cursor < functions) {
                if (column == 0 || g_bPadConnected) {
                    s_inputColumn = column;
                    s_capture = 1;
                    opt_sfx(SFX_TITLE_TYPE02);
                } else {
                    opt_sfx(SFX_TITLE_CANCEL);
                }
            } else if (*cursor == resetRow) {
                if (column == 0) {
                    memcpy(g_keyBindingData, kDefaultKeys, sizeof(kDefaultKeys));
                    InitInputKeyBindings();
                } else {
                    Controllers_Reset();
                }
                opt_sfx(SFX_TITLE_TYPE02);
            } else {
                opt_goto(PAGE_ROOT);
                return;
            }
        }
    }

    // Whose buttons these are.
    if (column == 1 && g_bPadConnected) {
        char name[24];
        upper_copy(padcfg::typeInfo(Controllers_Type()).name, name, sizeof(name));
        opt_text_right(OPT_ROW_X + 288 - (int)strlen(name) * 8, OPT_TITLE_Y, COL_DISABLED, "%s", name);
    }

    const int pitch = column == 0 ? INPUT_KEY_PITCH : OPT_ROW_PITCH;
    char list[21];
    for (int row = 0; row < s_rowCount; row++) {
        // A small gap sets the reset and BACK apart from the functions.
        const int y = INPUT_TOP + row * pitch + (row >= functions ? 4 : 0);
        const int here = (row == *cursor);
        const unsigned char colour = here ? COL_SELECTED : COL_NORMAL;
        if (here) opt_rect(OPT_ROW_X - 4, y - 2, 288 + 8, 12, 0x30, 50);
        if (row == resetRow) {
            opt_text(OPT_ROW_X, y, colour, column == 0 ? "RESET KEYBOARD" : "RESET GAMEPAD");
            continue;
        }
        if (row == backRow) {
            opt_text(OPT_ROW_X, y, colour, "BACK");
            continue;
        }
        opt_text(OPT_ROW_X, y, colour, "%s", column == 0 ? kFunctions[row].label : kPadFunctions[row]);
        if (here && s_capture != 0) {
            opt_text(INPUT_BIND_X, y, COL_GOOD, column == 0 ? "PRESS A KEY" : "PRESS A BUTTON");
        } else if (column == 1 && !g_bPadConnected) {
            opt_text(INPUT_BIND_X, y, COL_DISABLED, "NO GAMEPAD");
        } else {
            binding_list(row, column, list, sizeof(list));
            opt_text(INPUT_BIND_X, y, colour, "%s", list);
        }
    }

    const char* help = NULL;
    if (s_capture != 0) {
        help = column == 0 ? "PRESS THE NEW KEY. ESC CANCELS"
                           : "PRESS THE NEW BUTTON. ESC CANCELS";
    } else if (*cursor < functions) {
        help = (column == 1 && !g_bPadConnected) ? "CONNECT A GAMEPAD TO REBIND IT"
                                                 : "SELECT TO REBIND THIS FUNCTION";
    } else if (*cursor == resetRow) {
        help = column == 0 ? "RESTORE THE DEFAULT KEYS" : "RESTORE THE DEFAULT GAMEPAD LAYOUT";
    } else {
        help = "RETURN TO THE OPTIONS MENU";
    }
    opt_draw_help(help);
}

static void page_input(unsigned int nav)
{
    input_track_device();

    const int bindTab = s_inputTab != INPUT_TAB_GENERAL;
    const int capturing = (bindTab && s_inputCursor[s_inputTab] < input_function_count())
                        ? input_capture(s_inputCursor[s_inputTab]) : 0;
    // Tab buttons are read every frame so a button still held when a capture
    // ends (L2 bound as a function) does not also switch the tab.
    const int tabStep = input_tab_step();
    if (capturing) {
        nav = 0;
    } else if (tabStep != 0) {
        s_inputTab = (s_inputTab + INPUT_TAB_COUNT + tabStep) % INPUT_TAB_COUNT;
        opt_sfx(SFX_TITLE_TYPE01);
        nav = 0;    // Q / E may also be a bound function
    }

    opt_draw_frame_hint("OPTIONS - INPUT",
                        s_padInUse > 0 ? "ACTION:SELECT   CANCEL:BACK"
                                       : "Q/E:TAB  ENTER:SELECT  ESC:BACK");
    input_draw_tabs();

    if (s_inputTab == INPUT_TAB_GENERAL) input_tab_general(nav);
    else                                 input_tab_bindings(nav, capturing);
}

// ---------------------------------------------------------------------------
// AUDIO (port-added: the Director's Cut - Dual Shock Ver. options screen's
// STEREO / MONAURAL, the music and sound volumes, and the Dual Shock Ver.'s
// soundtrack and movies, which the Decomp Launcher imports from that disc)
// ---------------------------------------------------------------------------
static int soundtrack_available(int soundtrack)
{
    if (soundtrack == SOUNDTRACK_ORIGINAL) return 1;
    char list[64];
    snprintf(list, sizeof(list), "Sound/alt/%s/AUDIO.TXT", g_soundtrackNames[soundtrack]);
    return AssetBaseHasFile(-1, list);
}

static int dualshock_movies_available(void)
{
    return AssetBaseHasFile(-1, "Movie/DUALSHOCK/CAPCOM.mp4");
}

static void audio_apply(void)
{
    Sound_ApplyMix();
    SetAssetAlternates(g_iSoundtrack != SOUNDTRACK_ORIGINAL ? g_soundtrackNames[g_iSoundtrack] : "",
                       g_bDualShockMovies ? 1 : 0);
}

static void page_audio(unsigned int nav)
{
    char buf[16];
    s_rowCount = 0;

    OptRow* r = opt_row("OUTPUT", "MONO FOLDS THE MUSIC TO THE CENTRE");
    opt_row_value(r, g_bAudioMono ? "MONO" : "STEREO", 1);

    r = opt_row("MUSIC VOLUME", "THE ROOM MUSIC");
    snprintf(buf, sizeof(buf), "%d", g_iBgmVolume);
    opt_row_value(r, buf, 1);

    r = opt_row("SOUND VOLUME", "EFFECTS AND VOICES");
    snprintf(buf, sizeof(buf), "%d", g_iSeVolume);
    opt_row_value(r, buf, 1);

    static const char* const kSoundtrackLabel[SOUNDTRACK_COUNT] = { "ORIGINAL", "DUAL SHOCK",
                                                                    "SATURN" };
    int music = g_iSoundtrack != SOUNDTRACK_ORIGINAL;
    for (int i = 1; i < SOUNDTRACK_COUNT; i++) music |= soundtrack_available(i);
    r = opt_row("SOUNDTRACK", music ? "THE MUSIC OF ANOTHER RELEASE"
                                    : "INSTALL ANOTHER SOUNDTRACK WITH THE LAUNCHER");
    opt_row_value(r, kSoundtrackLabel[g_iSoundtrack], 1);
    r->enabled = music;

    const int movies = dualshock_movies_available();
    r = opt_row("DUAL SHOCK MOVIES", movies ? "THE DUAL SHOCK VER. MOVIES, WITH ITS SCORE"
                                            : "INSTALL THE DUAL SHOCK MOVIES (LAUNCHER)");
    opt_row_value(r, g_bDualShockMovies ? "ON" : "OFF", 1);
    r->enabled = movies || g_bDualShockMovies;

    opt_row("BACK", "CHANGES APPLY AT ONCE");

    int* cursor = &s_cursor[PAGE_AUDIO];
    opt_move_cursor(cursor, nav);

    const int step = (nav & NAV_RIGHT) ? 1 : (nav & NAV_LEFT) ? -1 : 0;
    const int toggle = step != 0 || (nav & NAV_CONFIRM) != 0;
    switch (*cursor) {
    case 0:
        if (toggle) { g_bAudioMono = !g_bAudioMono; audio_apply(); opt_sfx(SFX_TITLE_TYPE01); }
        break;
    case 1:
    case 2:
        if (step != 0) {
            int* v = (*cursor == 1) ? &g_iBgmVolume : &g_iSeVolume;
            const int nv = *v + step;
            if (nv >= 0 && nv <= AUDIO_VOLUME_MAX) {
                *v = nv;
                audio_apply();
                opt_sfx(SFX_TITLE_TYPE01);   // at the new SE level
            }
        }
        break;
    case 3:
        if (toggle && music) {
            const int dir = step < 0 ? SOUNDTRACK_COUNT - 1 : 1;
            do {
                g_iSoundtrack = (g_iSoundtrack + dir) % SOUNDTRACK_COUNT;
            } while (!soundtrack_available(g_iSoundtrack));
            audio_apply();
            bgm_reload_soundtrack();     // the music playing now, not the next room's
            opt_sfx(SFX_TITLE_TYPE01);
        }
        break;
    case 4:
        if (toggle && (movies || g_bDualShockMovies)) {
            g_bDualShockMovies = !g_bDualShockMovies;
            audio_apply();
            opt_sfx(SFX_TITLE_TYPE01);
        }
        break;
    case 5:
        if (nav & NAV_CONFIRM) { opt_goto(PAGE_ROOT); return; }
        break;
    }
    if (nav & NAV_CANCEL) { opt_goto(PAGE_ROOT); return; }

    opt_draw_frame("OPTIONS - AUDIO");
    opt_draw_rows(*cursor, 288);
}

// ---------------------------------------------------------------------------
// GAME
// ---------------------------------------------------------------------------
// A probe against what language `jpn` would run on, whatever is running:
// AssetBaseHasFile picks that language's tree.
static int probe_in_region(int jpn, const char* overlay, const char* rel)
{
    const int running = Locale_IsJapanese();
    char saved[32];
    snprintf(saved, sizeof(saved), "%s", Locale_Id());
    if (running != jpn) Locale_Set(jpn ? "ja_jp" : "en_us");
    const int present = (overlay != NULL) ? AssetOverlayHasFile(overlay, rel)
                                          : AssetBaseHasFile(jpn, rel);
    if (running != jpn) Locale_Set(saved);
    return present;
}

// The locale id the GAME page writes for its language choice: the one running
// when the choice is unchanged (a BIO tree may run any locale it carries).
static const char* cfg_locale_id(void)
{
    return s_cfgLocale;
}

static void cfg_locale_set(const char* id)
{
    snprintf(s_cfgLocale, sizeof(s_cfgLocale), "%s", id);
    s_cfgRegion = Locale_IdIsJapanese(id) ? 1 : 0;
}

static void cfg_locale_init(void)
{
    cfg_locale_set(Locale_Id());
}

// The label of the language picked on the GAME page.
static const char* cfg_locale_name(void)
{
    const int i = Locale_IndexOf(s_cfgLocale);
    if (i >= 0) return Locale_NameAt(i);
    return s_cfgRegion ? "JAPANESE" : "ENGLISH";
}

// Step the GAME page's language. A BIO tree runs every locale it lists; a
// USA / JPN tree runs only its own, so there the choice is the other PC tree
// (the stock English / Japanese switch). Returns 0 when nothing else is there.
static int cfg_locale_step(int d)
{
    if (GetAssetTree() != ASSET_TREE_BIO) {
        if (!region_available(!s_cfgRegion)) return 0;
        cfg_locale_set(s_cfgRegion ? "en_us" : "ja_jp");
        return 1;
    }
    const int n = Locale_Count();
    if (n < 2) return 0;
    int i = Locale_IndexOf(s_cfgLocale);
    i = (i < 0) ? 0 : (i + n + d) % n;
    cfg_locale_set(Locale_IdAt(i));
    return 1;
}

static int region_available(int jpn)
{
    return AssetBaseHasFile(jpn, jpn ? "Data/FONT.TIM" : "Data/fontus.tim");
}

static int mode_available(int mode, int jpn)
{
    switch (mode) {
    case GAME_MODE_OG:     return 1;
    case GAME_MODE_DC:     return probe_in_region(jpn, "DC", "Data/BT367OAB.TIM");
    // The Battle Game's arenas are the one thing only the Saturn overlay has
    // (saturn_battle_assets_present checks all fifteen; one is enough here).
    case GAME_MODE_SATURN: return probe_in_region(jpn, "SATURN", "Stage8/ROOM8010.RDT");
    default:               return 0;
    }
}

static const char* mode_label(int mode)
{
    switch (mode) {
    case GAME_MODE_DC:     return "DIRECTOR'S CUT";
    case GAME_MODE_SATURN: return "SATURN";
    default:               return "ORIGINAL";
    }
}

// The PS1 staff credits need their text and one of the two credit movies.
static int ps1_credits_available(void)
{
    return AssetBaseHasFile(-1, "Data/STAFF.STF") &&
           (AssetBaseHasFile(-1, "Movie/STFC.mp4") || AssetBaseHasFile(-1, "Movie/STFJ.mp4"));
}

static int ps1_subtitles_available(void)
{
    return AssetBaseHasFile(1, "Data/jimaku00.png");
}

static void page_game(unsigned int nav)
{
    // The settings are on disk and the window is closing: nothing may change now.
    if (s_restarting) nav = 0;

    s_rowCount = 0;
    const int restart = (s_cfgMode != g_GameMode) || (strcmp(s_cfgLocale, Locale_Id()) != 0) ||
                        (s_cfgHd != (HdTextures_ReplaceEnabled() ? 1 : 0));

    OptRow* r = opt_row("GAME MODE", "WHICH RELEASE TO PLAY. NEEDS RESTART");
    opt_row_value(r, mode_label(s_cfgMode), 1);

    r = opt_row("LANGUAGE", "TEXT LANGUAGE. NEEDS A RESTART");
    opt_row_value(r, cfg_locale_name(), 1);

    const int creditsOk = ps1_credits_available();
    r = opt_row("PS1 ENDING CREDITS", g_bDcMode ? "ALWAYS ON IN THE DIRECTOR'S CUT"
                                      : creditsOk ? "PS1 STAFF CREDITS OVER THE ENDING"
                                                  : "PS1 CREDIT ASSETS ARE NOT INSTALLED");
    opt_row_value(r, (g_bDcMode || g_bPs1EndingCredits) ? "ON" : "OFF", 1);
    r->enabled = !g_bDcMode && creditsOk;

    const int subsOk = ps1_subtitles_available();
    r = opt_row("PS1 FMV SUBTITLES", subsOk ? "JAPANESE SUBTITLES OVER THE PROLOGUE"
                                            : "SUBTITLE ASSETS ARE NOT INSTALLED");
    opt_row_value(r, g_bPs1FmvSubtitles ? "ON" : "OFF", 1);
    r->enabled = subsOk;

    r = opt_row("SKIP ANY FMV", "LET EVERY MOVIE BE SKIPPED");
    opt_row_value(r, g_bSkipUnskippableFmv ? "ON" : "OFF", 1);

    const int battleOk = saturn_battle_assets_present();
    r = opt_row("BATTLE GAME", battleOk ? "OFFER THE SATURN BATTLE GAME (EXTRA)"
                                        : "SATURN ASSETS ARE NOT INSTALLED");
    opt_row_value(r, g_bSaturnBattleGame ? "ON" : "OFF", 1);
    r->enabled = battleOk;

    r = opt_row("WESTERN DIFFICULTY", "PS1 USA RULES IN OG AND DC (NOT TRAINING)");
    opt_row_value(r, g_bWesternDifficultyOption ? "ON" : "OFF", 1);

    r = opt_row("HD MODE", "HD BACKGROUNDS, TEXTURES AND FONTS. NEEDS RESTART");
    opt_row_value(r, s_cfgHd ? "ON" : "OFF", 1);

    r = opt_row("APPLY AND RESTART", restart ? "RESTART THE GAME NOW WITH THE NEW SETTINGS"
                                             : "MODE, LANGUAGE AND HD MODE ARE UNCHANGED");
    r->enabled = restart;
    opt_row("BACK", NULL);

    int* cursor = &s_cursor[PAGE_GAME];
    opt_move_cursor(cursor, nav);

    const int step = (nav & NAV_RIGHT) ? 1 : (nav & NAV_LEFT) ? -1 : 0;
    const int toggle = step != 0 || (nav & NAV_CONFIRM) != 0;
    const int enabled = s_rows[*cursor].enabled;
    if (toggle && !enabled) {
        opt_sfx(SFX_TITLE_CANCEL);
    } else if (toggle) {
        switch (*cursor) {
        case 0: {
            // Step to the next mode whose folder is installed.
            const int d = (step != 0) ? step : 1;
            int mode = s_cfgMode;
            for (int i = 0; i < 3; i++) {
                mode = (mode + 3 + d) % 3;
                if (mode_available(mode, s_cfgRegion)) break;
            }
            if (mode != s_cfgMode) { s_cfgMode = mode; opt_sfx(SFX_TITLE_TYPE01); }
            else opt_sfx(SFX_TITLE_CANCEL);
            break;
        }
        case 1:
            if (cfg_locale_step((step != 0) ? step : 1)) {
                // The mode's overlay may not exist for the other region.
                if (!mode_available(s_cfgMode, s_cfgRegion)) s_cfgMode = GAME_MODE_OG;
                opt_sfx(SFX_TITLE_TYPE01);
            } else {
                opt_sfx(SFX_TITLE_CANCEL);
            }
            break;
        case 2: g_bPs1EndingCredits = !g_bPs1EndingCredits; opt_sfx(SFX_TITLE_TYPE01); break;
        case 3: g_bPs1FmvSubtitles = !g_bPs1FmvSubtitles; opt_sfx(SFX_TITLE_TYPE01); break;
        case 4: g_bSkipUnskippableFmv = !g_bSkipUnskippableFmv; opt_sfx(SFX_TITLE_TYPE01); break;
        case 5: g_bSaturnBattleGame = !g_bSaturnBattleGame; opt_sfx(SFX_TITLE_TYPE01); break;
        case 6: g_bWesternDifficultyOption = !g_bWesternDifficultyOption; opt_sfx(SFX_TITLE_TYPE01); break;
        case 7:
            s_cfgHd = !s_cfgHd;
            ConfigFile_SetHdTextures(s_cfgHd);
            opt_sfx(SFX_TITLE_TYPE01);
            break;
        case 8:
            // Everything the new process reads has to be on disk before the
            // restart is asked for: the exit-time save does not write the
            // mode or the region (ConfigFile.h).
            if ((nav & NAV_CONFIRM) && !s_restarting) {
                ConfigFile_SaveGameSettings(s_cfgMode, cfg_locale_id());
                if (s_previewDirty) bonus_save();
                s_restarting = 1;
                opt_sfx(SFX_TITLE_TYPE02);
                plat_request_restart();
            }
            break;
        case 9:
            if (nav & NAV_CONFIRM) { opt_goto(PAGE_ROOT); return; }
            break;
        }
    }
    if ((nav & NAV_CANCEL) && !s_restarting) { opt_goto(PAGE_ROOT); return; }

    opt_draw_frame("OPTIONS - GAME");
    opt_draw_rows(*cursor, 288);
    if (s_restarting) {
        opt_text(OPT_ROW_X, OPT_HELP_Y - 14, COL_GOOD, "RESTARTING...");
    } else if (restart) {
        opt_text(OPT_ROW_X, OPT_HELP_Y - 14, COL_GOOD, "THIS CHANGE NEEDS A RESTART");
    }
}

// ---------------------------------------------------------------------------
// BONUS
// ---------------------------------------------------------------------------
static const unsigned char kCharModelId[OUTFIT_CHAR_COUNT] = { CHAR_CHRIS, CHAR_JILL, CHAR_REBECCA };

// Who is shown aiming each bonus weapon, and the item id they hold (the same
// items bonus_grant_start_weapons gives).
static const int kWeaponOwner[BONUS_WEAPON_COUNT] = {
    OUTFIT_CHAR_CHRIS,   // rocket launcher
    OUTFIT_CHAR_JILL,    // Colt Python
    OUTFIT_CHAR_JILL,    // Ingram
    OUTFIT_CHAR_CHRIS,   // Minimi
};
static const int kWeaponItem[BONUS_WEAPON_COUNT] = {
    ITEM_ROCKET_LAUNCHER, ITEM_COLT_PYTHON_MAG, ITEM_INGRAM, ITEM_MINIMI,
};

// Camera for the outfit preview: on the +Z axis looking at the origin, which is
// the original options screen's own arrangement (its camera record is from
// (0, 0, 5000) to the origin, with the model at x 0x960, y 0x834), moved back
// with a longer lens so the figure is nearly flat.
//
// One world unit is PREVIEW_LENS / PREVIEW_CAMERA_Z = 0.0483 pixels there. A
// player model stands about 3020 units tall (measured on screen: 129 pixels at
// 0.0427), so it comes out about 146 pixels - feet at screen y 195, head near
// 49 - which fills the space between the name above it and the outfit below.
//
// The model is placed in WORLD space, with the projection centre left at the
// screen's (160, 120). Moving the centre instead (SetSubpixelOffset) shifts a
// model twice - the 3D pass uses it both as the projection centre and to lean
// the view - which is what put the first version half off the right edge.
// The camera's right axis is world -X, so a negative x is to the right.
#define PREVIEW_CAMERA_Z     10600
#define PREVIEW_LENS         0x200
#define PREVIEW_FLOOR_Y      1553    // (195 - 120) pixels below the centre
#define PREVIEW_MODEL_X      (-2130) // (263 - 160) pixels right of the centre
#define PREVIEW_CENTER_X     263     // the middle of the panel right of the rule (206..320)
#define PREVIEW_TURN_STEP    12      // of 4096 per frame

static void preview_scene_setup(void)
{
    // The options screen's three lights (0x004761b0): all a little to the
    // front of the model, which with this camera is the side being looked at.
    static int light0[4], light1[4], light2[4];
    light0[0] = 100;  light0[1] = 0x50; light0[2] = -780;
    light1[0] = -100; light1[1] = 0x50; light1[2] = -780;
    light2[0] = -100; light2[1] = 0;    light2[2] = -780;
    int* const lights[3] = { light0, light1, light2 };
    for (int i = 0; i < 3; i++) {
        unsigned char* rgb = (unsigned char*)&lights[i][3];
        rgb[0] = 0x80; rgb[1] = 0x80; rgb[2] = 0x80;
        FUN_0040ac80(i, lights[i]);
    }
    setBackColor(1024, 1024, 1024);

    // MatrixToCamera reads eight ints - from x/y/z, to x/y/z, roll - out of
    // whatever it is handed.
    static int camera[8];
    memset(camera, 0, sizeof(camera));
    camera[2] = PREVIEW_CAMERA_Z;
    set_scene_render_param(PREVIEW_LENS);
    MatrixToCamera((MATRIX*)camera);
    SetSubpixelOffset(160, 120);
}

// Load `character` wearing `outfit` into the player entity. The same call the
// game makes when it starts (SetupCharacterData, 0x00494fc0), with the outfit
// forced through Outfits.cpp's preview override instead of the saved choice.
// `weaponItem` is an item id to hold aimed (0 = empty-handed, standing).
static void preview_load(int character, int outfit, int weaponItem)
{
    if (s_previewReady && character == s_previewChar && outfit == s_previewOutfit
        && weaponItem == s_previewWeaponItem) return;

    // SetupCharacterData takes the weapon from the equipped item-box slot
    // (g_itemboxSlots[g_EquippedItemId + 47]); lend it slot 1 for the load.
    const unsigned char savedEquipped = g_EquippedItemId;
    const unsigned char savedSlotId = g_itemboxSlots[48].Id;
    g_EquippedItemId = weaponItem != 0 ? 1 : 0;
    if (weaponItem != 0) g_itemboxSlots[48].Id = (unsigned char)weaponItem;
    g_playerEntity.id = kCharModelId[character];
    outfit_preview(outfit);
    SetupCharacterData();
    outfit_preview(-1);
    g_itemboxSlots[48].Id = savedSlotId;
    g_EquippedItemId = savedEquipped;

    ENTITY = (Entity*)&g_playerEntity;
    g_playerEntity.unk_8c = 0;
    g_playerEntity.attackAnim = 0;              // the model's own animation 0: standing
    g_playerEntity.animation_frame_id = 0;
    g_playerEntity.unk_bf = 0;
    g_playerEntity.scaMatrixData.localMatrix.t[0] = PREVIEW_MODEL_X;
    g_playerEntity.scaMatrixData.localMatrix.t[1] = PREVIEW_FLOOR_Y;
    g_playerEntity.scaMatrixData.localMatrix.t[2] = 0;
    g_playerEntity.position.pad = 0;
    g_playerEntity.speed.x = 0;
    if (!s_previewReady) g_playerEntity.directionAngle = 0xce4;

    preview_scene_setup();
    s_previewChar = character;
    s_previewOutfit = outfit;
    s_previewWeaponItem = weaponItem;
    s_previewReady = 1;
}

static void preview_draw(void)
{
    if (!s_previewReady) return;
    // zoneFlags: the renderer only takes its unconditional path while the low
    // seven bits are set (see options_menu_render).
    g_playerEntity.zoneFlags = 1;
    ENTITY = (Entity*)&g_playerEntity;
    g_playerEntity.directionAngle =
        (short)((g_playerEntity.directionAngle + PREVIEW_TURN_STEP) & 0xFFF);
    if (s_previewWeaponItem == 0) {
        g_playerEntity.attackAnim = 0;
        Joint_move(0, g_playerEntity.animHeader, g_playerEntity.animBase, 0x400);
    } else {
        // The aimed pose is the last frame of the weapon file's raise motion
        // (player_behavior_13_gun_raise, PlayerAnimations.cpp): motion 7 for the
        // normal guns, motion 5 for the Ingram / Minimi (id > 0x6e) held at the
        // end of their frame window. The motion table is the last dword of the
        // file (see AdjustWeaponAnimationPositions); entry = {frame count, ...}.
        const int special = g_playerEntity.equippedWeaponId > 0x6e;
        const int motion = special ? 5 : 7;
        const unsigned int table = g_playerEntity.jointMoveData1;
        unsigned int frame = *(unsigned short*)(table + motion * 4) - 1;
        if (special) {
            const unsigned int end = g_weaponSpecialFrameWindows[
                ((g_playerEntity.id & 1) * 3 + ((motion - 1) & 3)) * 4 + 1];
            if (frame > end - 1) frame = end - 1;
        }
        g_playerEntity.attackAnim = (unsigned char)motion;
        g_playerEntity.animation_frame_id = (unsigned char)frame;
        g_playerEntity.unk_bf = 0;              // no frame wait
        g_playerEntity.unk_8c = 0;              // no blend: the pose, not the way there
        Joint_move(0, g_playerEntity.jointMoveData0, g_playerEntity.jointMoveData1, 0x400);
    }
    EntityComputeJointWorldMatrices(g_playerEntity.unk_ca);
    EntityApplyLookAtRotation();
    options_render_entity((int)&g_playerEntity);
}

static int outfit_step(int character, int outfit, int d)
{
    const int n = outfit_count(character);
    for (int i = 0; i < n; i++) {
        outfit = (outfit + n + d) % n;
        if (outfit_unlocked(character, outfit)) return outfit;
    }
    return OUTFIT_DEFAULT;
}

static int outfit_choices(int character)
{
    int n = 0;
    for (int o = 0; o < outfit_count(character); o++) {
        if (outfit_unlocked(character, o)) n++;
    }
    return n;
}

// `text` in at most `cells` characters, UTF-8 sequences kept whole.
static void opt_clip(const char* text, int cells, char* out, size_t outSize)
{
    size_t n = 0;
    int used = 0;
    while (text[n] != '\0' && n + 1 < outSize) {
        if ((text[n] & 0xC0) != 0x80 && used++ == cells) break;
        n++;
    }
    while (text[n] != '\0' && n > 0 && (text[n] & 0xC0) == 0x80) n--;
    memcpy(out, text, n);
    out[n] = '\0';
}

// An outfit's name under the preview, on two lines when it needs them.
static void draw_preview_label(const char* text)
{
    const int cells = 14;       // the panel right of the rule
    char line[2][64];
    const char* rest = text;
    line[1][0] = '\0';
    opt_clip(text, cells, line[0], sizeof(line[0]));
    if (strlen(line[0]) < strlen(text)) {
        char* space = strrchr(line[0], ' ');
        if (text[strlen(line[0])] != ' ' && space != NULL) *space = '\0';
        rest = text + strlen(line[0]);
        while (*rest == ' ') rest++;
        opt_clip(rest, cells, line[1], sizeof(line[1]));
    }
    for (int i = 0; i < 2; i++) {
        opt_text_centre(PREVIEW_CENTER_X - opt_cells(line[i]) * 4, 200 + i * 9, COL_DISABLED,
                        "%s", line[i]);
    }
}

static void page_bonus(unsigned int nav)
{
    s_rowCount = 0;
    for (int c = 0; c < OUTFIT_CHAR_COUNT; c++) {
        const int choices = outfit_choices(c);
        OptRow* r = opt_row(outfit_character_name(c), choices > 1 ? NULL
                                                        : "NO OTHER OUTFIT UNLOCKED YET");
        char name[sizeof(r->value)];
        opt_clip(outfit_short_name(c, outfit_get(c)), 11, name, sizeof(name));
        opt_row_value(r, name, choices > 1);
    }
    s_bonusWeaponCount = 0;
    for (int w = 0; w < BONUS_WEAPON_COUNT; w++) {
        if (!bonus_weapon_unlocked(w)) continue;
        s_bonusWeapons[s_bonusWeaponCount++] = w;
        OptRow* r = opt_row(bonus_weapon_name(w), "PUT IN THE ITEM BOX ON A NEW GAME");
        opt_row_value(r, bonus_weapon_enabled(w) ? "ON" : "OFF", 1);
    }
    const int backRow = s_rowCount;
    opt_row("BACK", NULL);

    int* cursor = &s_cursor[PAGE_BONUS];
    opt_move_cursor(cursor, nav);

    const int step = (nav & NAV_RIGHT) ? 1 : (nav & NAV_LEFT) ? -1 : 0;
    const int toggle = step != 0 || (nav & NAV_CONFIRM) != 0;
    if (*cursor < OUTFIT_CHAR_COUNT) {
        if (toggle && s_rows[*cursor].arrows) {
            const int now = outfit_get(*cursor);
            const int next = outfit_step(*cursor, now, step != 0 ? step : 1);
            if (next != now) {
                outfit_set(*cursor, next);
                s_previewDirty = 1;
                opt_sfx(SFX_TITLE_TYPE01);
            }
        } else if (toggle) {
            opt_sfx(SFX_TITLE_CANCEL);
        }
    } else if (*cursor < backRow) {
        if (toggle) {
            const int w = s_bonusWeapons[*cursor - OUTFIT_CHAR_COUNT];
            bonus_weapon_set_enabled(w, !bonus_weapon_enabled(w));
            s_previewDirty = 1;
            opt_sfx(SFX_TITLE_TYPE01);
        }
    } else if (nav & NAV_CONFIRM) {
        opt_goto(PAGE_ROOT);
        return;
    }
    if (nav & NAV_CANCEL) { opt_goto(PAGE_ROOT); return; }

    // The model beside the list: the character the cursor is on, in the outfit
    // chosen for them. On a weapon row the last one shown stays.
    if (*cursor < OUTFIT_CHAR_COUNT) {
        preview_load(*cursor, outfit_get(*cursor), 0);
    } else if (*cursor < backRow) {
        // A weapon row: its owner, in their chosen outfit, aiming it.
        const int w = s_bonusWeapons[*cursor - OUTFIT_CHAR_COUNT];
        const int who = kWeaponOwner[w];
        preview_load(who, outfit_get(who), kWeaponItem[w]);
    } else if (!s_previewReady) {
        preview_load(OUTFIT_CHAR_CHRIS, outfit_get(OUTFIT_CHAR_CHRIS), 0);
    }

    opt_draw_frame("OPTIONS - BONUS");
    opt_text(OPT_ROW_X, OPT_ROW_Y - 12, COL_DISABLED, "OUTFITS / WEAPONS");
    opt_rect(206, OPT_ROW_Y - 12, 1, 176, 0x60, 60);
    opt_draw_rows(*cursor, 184);
    if (s_bonusWeaponCount == 0) {
        opt_text(OPT_ROW_X, OPT_ROW_Y + (backRow + 1) * OPT_ROW_PITCH + 4, COL_DISABLED,
                 "NO WEAPON UNLOCKED YET");
    }
    if (s_previewChar >= 0) {
        const char* who = outfit_character_name(s_previewChar);
        const char* what = outfit_name(s_previewChar, s_previewOutfit);
        if (s_previewWeaponItem != 0 && *cursor >= OUTFIT_CHAR_COUNT && *cursor < backRow) {
            what = bonus_weapon_name(s_bonusWeapons[*cursor - OUTFIT_CHAR_COUNT]);
        }
        opt_text_centre(PREVIEW_CENTER_X - (int)strlen(who) * 4, 30, COL_NORMAL, "%s", who);
        draw_preview_label(opt_tr(what));
    }
    preview_draw();
}

// ---------------------------------------------------------------------------
// The state
// ---------------------------------------------------------------------------
void game_options_state(void)
{
    // The title has already faded to black and released its sheets.
    g_bGameActive = 0;
    g_main_state_flags &= ~MSF_INTENSITY_RAMP;
    g_main_state_flags = (g_main_state_flags & ~MSF_SCREEN_MODE_MASK) | MSF_SCREEN_STANDALONE;
    g_fading_state = -1;
    g_fading_counter = 0;
    g_SpecialRoomLightState = (short)0xFFFF;
    g_menu_choice_id = 0;
    CenterScreenOrigin();

    bonus_load();
    outfits_refresh();
    if (!s_cfgInit) {
        s_cfgInit = 1;
        s_cfgMode = g_GameMode;
        cfg_locale_init();
        s_cfgHd = HdTextures_ReplaceEnabled() ? 1 : 0;
    }
    display_build_resolutions();

    s_page = PAGE_ROOT;
    s_done = 0;
    s_confirmQuit = 0;
    s_capture = 0;
    s_previewReady = 0;
    s_previewChar = -1;
    s_previewOutfit = -1;
    s_previewWeaponItem = 0;
    s_previewDirty = 0;
    // Whatever was held to get here must be released before it counts.
    s_navPrev = ~0u;
    s_tabPrev = ~0u;
    s_devPadPrev = ~0u;
    s_devKeyPrev = 1;
    s_navRepeat = 0;
    s_swallowInput = 1;

    opt_sfx_load();

    // The menu's music: Bgm_31, looping, until the menu is left.
    bgm_play_group_channel(OPT_BGM_GROUP, 0);

    Task_sleep(1);

    while (!s_done) {
        const unsigned int nav = opt_nav_read();
        switch (s_page) {
        case PAGE_DISPLAY: page_display(nav); break;
        case PAGE_INPUT:   page_input(nav);   break;
        case PAGE_AUDIO:   page_audio(nav);   break;
        case PAGE_GAME:    page_game(nav);    break;
        case PAGE_BONUS:   page_bonus(nav);   break;
        default:           page_root(nav);    break;
        }
        Task_sleep(1);
    }

    // Leaving: everything the pages changed is written now.
    bgm_stop_group();
    opt_sfx_free();
    display_apply();
    ConfigFile_SaveGameSettings(s_cfgMode, cfg_locale_id());
    if (s_previewDirty) bonus_save();
    outfit_preview(-1);

    // The title rebuilds its menu on entry; its EXTRA row depends on the
    // Battle Game toggle just edited.
    CenterScreenOrigin();
    set_scene_render_param(0xc0);
    title_resume_on_menu();
    Task_chain((void*)title_state);
}

// ---------------------------------------------------------------------------
// The in-game menu
// ---------------------------------------------------------------------------
// Opened by check_menus_state (GameLoop.cpp) where the original opens its
// options screen (options_menu, 0x004761b0: the OPTIONS chord). The entry and
// exit around the pages follow that function - the game task is suspended, the
// screen goes to the flat colour and fades in, and on the way out the room's
// lights, the camera cut and the menu flags are put back before the game task
// resumes. What it does NOT do is touch the sound: the room's BGM keeps playing
// under it, as it does under the original's screen.
void ingame_options_menu(void)
{
    Task_suspend(0);
    s_wantTitle = 0;

    // As the original: the screen border flag is lifted while the menu is up.
    g_controllerConfig = g_controllerConfig & 0xef;
    if ((g_main_state_flags2 & MSF2_SCREEN_BORDER) != 0) {
        g_controllerConfig = g_controllerConfig | 0x10;
        g_main_state_flags2 = g_main_state_flags2 & ~MSF2_SCREEN_BORDER;
    }

    g_main_state_flags = (g_main_state_flags & ~MSF_SCREEN_MODE_MASK) | MSF_SCREEN_STANDALONE;
    g_fade_type_id = 2;
    g_fading_counter = 0xf800;
    fade_update();

    if (!s_cfgInit) {
        s_cfgInit = 1;
        s_cfgMode = g_GameMode;
        cfg_locale_init();
        s_cfgHd = HdTextures_ReplaceEnabled() ? 1 : 0;
    }
    display_build_resolutions();

    s_page = PAGE_ROOT;
    s_cursor[PAGE_ROOT] = 0;
    s_done = 0;
    s_confirmQuit = 0;
    s_capture = 0;
    // The chord that opened the menu must be released before anything counts.
    s_navPrev = ~0u;
    s_tabPrev = ~0u;
    s_devPadPrev = ~0u;
    s_devKeyPrev = 1;
    s_navRepeat = 0;
    s_swallowInput = 1;

    opt_sfx_load();
    Task_sleep(1);

    // Wait for the fade-in (the original's state 0).
    while ((short)g_fading_state >= 0 && g_resetGameFlag == 0) {
        Task_sleep(1);
    }

    while (!s_done && g_resetGameFlag == 0) {
        const unsigned int nav = opt_nav_read();
        switch (s_page) {
        case PAGE_DISPLAY: page_display(nav);       break;
        case PAGE_INPUT:   page_input(nav);         break;
        case PAGE_AUDIO:   page_audio(nav);         break;
        default:           page_root_ingame(nav);   break;
        }
        Task_sleep(1);
    }

    // Leaving: the changes are applied, the screen fades out (the original's
    // options_menu_exit), then the game is put back.
    opt_sfx_free();
    display_apply();
    // Port-added: the AUDIO page and the pad rows; never [Game] Mode here.
    ConfigFile_SaveSoundSettings();
    StMask(0, 3);
    set_fading(2, 0x800);
    g_main_state_flags = (g_main_state_flags & ~MSF_SCREEN_MODE_MASK) | MSF_SCREEN_STANDALONE;
    while ((g_main_state_flags & MSF_FADE_ACTIVE) != 0) {
        Task_sleep(1);
    }

    g_main_state_flags = g_main_state_flags & ~MSF_MENU_BYTE;
    if ((g_controllerConfig & 0x10) != 0) {
        g_main_state_flags2 = g_main_state_flags2 | MSF2_SCREEN_BORDER;
        g_controllerConfig = g_controllerConfig & 0xef;
    }

    // The room's own lighting (the menu uses none, but the original puts it back).
    unsigned char lightIdx = 3;
    do {
        lightIdx--;
        FUN_0040ac80((int)lightIdx, &g_RdtPointer->lights[lightIdx]);
    } while (lightIdx != 0);
    setBackColor((unsigned short)g_RdtPointer->ambient_light_r,
                 (unsigned short)g_RdtPointer->ambient_light_g,
                 (unsigned short)g_RdtPointer->ambient_light_b);
    cut_set();
    g_loadSaveStateFlag = 0;

    // BACK TO TITLE is the soft reset (F9 twice): game_loop sees the flag on its
    // next frame and chains the title.
    if (s_wantTitle) g_resetGameFlag = 1;

    Task_Resume(0);
    Task_exit();    // does not return
}
