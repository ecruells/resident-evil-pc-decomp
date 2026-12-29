// Controllers.cpp - see Controllers.h.
#include "Controllers.h"

#include "../Globals.h"
#include "../DebugPrint.h"
#include "ConfigFile.h"

#include <stdio.h>
#include <stdlib.h>

static padcfg::Config s_config;
static int  s_type = padcfg::GENERIC;
static bool s_layoutDirty[padcfg::TYPE_COUNT];

static std::string FilePath(void)
{
    // Wherever config.ini is, or would be created.
    const std::string config = ConfigFile_Find();
    const size_t slash = config.find_last_of("/\\");
    return (slash == std::string::npos ? std::string() : config.substr(0, slash + 1)) + "controller.ini";
}

static bool ReadText(const std::string& path, std::string* text)
{
    text->clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (f == NULL) return false;
    char part[1024];
    size_t n;
    while ((n = fread(part, 1, sizeof(part), f)) > 0) text->append(part, n);
    fclose(f);
    return true;
}

static void WriteText(const std::string& path, const std::string& text)
{
    FILE* f = fopen(path.c_str(), "wb");
    if (f == NULL) {
        dbg_printf("[PAD] could not write %s\n", path.c_str());
        return;
    }
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

void Controllers_Load(void)
{
    const std::string path = FilePath();
    std::string text;
    ReadText(path, &text);
    s_config = padcfg::parse(text);
    // A new file, or one missing a section this build knows.
    const std::string full = padcfg::update(text, s_config);
    if (full != text) WriteText(path, full);
}

void Controllers_Save(void)
{
    bool any = false;
    for (int t = 0; t < padcfg::TYPE_COUNT; ++t) any = any || s_layoutDirty[t];
    if (!any) return;

    // On top of the file as it is now: the launcher may have written it since.
    const std::string path = FilePath();
    std::string text;
    ReadText(path, &text);
    padcfg::Config disk = padcfg::parse(text);
    for (int t = 0; t < padcfg::TYPE_COUNT; ++t) {
        if (s_layoutDirty[t]) memcpy(disk.buttons[t], s_config.buttons[t], sizeof(disk.buttons[t]));
        s_layoutDirty[t] = false;
    }
    WriteText(path, padcfg::update(text, disk));
}

// Steam gives the Deck's own controls to a game as a virtual pad.
static bool OnSteamDeck(void)
{
#ifdef __linux__
    const char* env = getenv("SteamDeck");
    if (env != NULL && env[0] == '1') return true;
    std::string product;
    return ReadText("/sys/devices/virtual/dmi/id/product_name", &product) &&
           (product.find("Jupiter") == 0 || product.find("Galileo") == 0);
#else
    return false;
#endif
}

void Controllers_SetDevice(unsigned vid, unsigned pid, int fallback)
{
    s_type = s_config.resolve(vid, pid, fallback, OnSteamDeck());
    dbg_printf("[PAD] %04X:%04X is %s\n", vid, pid, padcfg::typeInfo(s_type).id);

    if (s_config.note(vid, pid, s_type)) {
        const std::string path = FilePath();
        std::string text;
        ReadText(path, &text);
        padcfg::Config disk = padcfg::parse(text);
        if (disk.note(vid, pid, s_type)) WriteText(path, padcfg::update(text, disk));
    }
    Controllers_Apply();
}

int Controllers_Type(void) { return s_type; }

void Controllers_Apply(void)
{
    // Stick or d-pad (bits 0-3) and POV hat (4-7): up, down, left, right.
    static const DWORD kMove[4] = { 0x1000, 0x4000, 0x8000, 0x2000 };
    // The raw pad word each function produces, in padcfg::Function order. RUN and
    // CANCEL are one bit there; PlayerPad_Update tells them apart. The examine
    // functions have none: the item viewer asks Controllers_Held.
    static const DWORD kRaw[padcfg::TURN_RIGHT] = { 0x0080, 0x0040, 0x0040, 0x0008, 0x0800, 0x0900 };

    DWORD table[32] = { 0 };
    for (int i = 0; i < 8; i++) table[i] = kMove[i & 3];
    for (int f = 0; f < padcfg::TURN_RIGHT; f++) {
        for (int bit = padcfg::kFirstButton; bit < padcfg::BUTTON_END; bit++) {
            if (s_config.buttons[s_type][f] & (1u << bit)) table[bit] |= kRaw[f];
        }
    }
    memcpy(g_JoyRemapTbl[1], table, sizeof(table));
}

unsigned Controllers_Buttons(int function)
{
    return s_config.buttons[s_type][function];
}

BOOL Controllers_Held(int function)
{
    return g_bPadConnected && ((unsigned)read_sidewinder_pad() & Controllers_Buttons(function)) != 0;
}

void Controllers_Bind(int function, int bit)
{
    s_config.bind(s_type, function, bit);
    s_layoutDirty[s_type] = true;
    Controllers_Apply();
}

void Controllers_Reset(void)
{
    s_config.reset(s_type);
    s_layoutDirty[s_type] = true;
    Controllers_Apply();
}
