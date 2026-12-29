// LogosScreen.cpp - Logos/opening state
// Decompiled from Ghidra with original addresses
#include "../Globals.h"
#include "../marni/MarniSystem.h"
#include "../system/AssetPath.h"
#include "FileLoader.h"
#include <string.h>

// Forward declarations for helpers defined in other files
extern void Object_DeleteAll(int a);            // ObjectManager.cpp
extern void SetVideoResolution(int w, int h);   // 0x00497f30 VideoPlayback.cpp
extern void setSomeColor(int r, int g, int b);  // 0x00470a50
extern void title_state(void);                  // TitleScreen.cpp

// ============================================================================
// dualshock_warning_screen - port-added, after Boot_WarningScreen
// (0x80032c40, SLUS_007.47 - the Director's Cut - Dual Shock Ver.).
//
// That release opens on a full-screen notice, "This game contains scenes of
// explicit violence and gore", before the Capcom logo. Boot_Main (0x80032944)
// queues it as the first task, once per boot; it is never shown again when the
// game returns to the logos. Its sequence, in game frames (30 Hz):
//   LoadFileFromCD(0x0C = DATA/GWARNIN1.TIM)   320x240 16 bpp, no CLUT
//   Fade_Start(type 2, 0xE000)   from black, 0x2000 a frame: 4 frames
//   wait 4, then hold 0x78 = 120 frames (4 s); no button skips it
//   Fade_Start(type 2, 0x2000)   to black: 4 frames
// The port's fade machinery is the same: type 2 is the black fade, and a
// negative counter starts it full and runs it down.
//
// The Decomp Launcher copies the file from the Dual Shock disc into the base
// tree's Data folder; without it this does nothing, in any mode.
// ============================================================================
static void dualshock_warning_screen(void)
{
    static int s_shown = 0;
    if (s_shown) return;
    s_shown = 1;

    if (!AssetBaseHasFile(-1, "Data/GWARNIN1.TIM") &&
        !AssetBaseHasFile(-1, "Data/GWARNIN1.webp")) return;
    const size_t size = LoadFile(GAME_DATA_ROOT "data\\gwarnin1.tim", g_TimImageBuffer, 0x20);
    // A TIM: id 0x10, flags 2 (16 bpp, no CLUT), then the image block - its
    // length, the VRAM x/y and the 320x240 size - and the pixels at +20.
    const unsigned int* hdr = (const unsigned int*)g_TimImageBuffer;
    const unsigned short* rect = (const unsigned short*)(g_TimImageBuffer + 12);
    if (size == (size_t)-1 || size < 20 + 320 * 240 * 2 || hdr[0] != 0x10 ||
        (hdr[1] & 0x0F) != 2 || rect[2] != 320 || rect[3] != 240) {
        dbg_printf("[warning] Data/GWARNIN1.TIM is not a 320x240 16 bpp TIM, skipped\n");
        return;
    }

    // game_init leaves MSF_SCREEN_STANDALONE set when it chains here, and
    // OT_InsertPrimitive drops the display-image quad while it is set (menus
    // draw their own graphics) - the picture would be created but never drawn.
    // Clear the bit for the length of the warning and put it back after.
    const unsigned int savedScreenMode = g_main_state_flags & MSF_SCREEN_STANDALONE;
    g_main_state_flags &= ~MSF_SCREEN_STANDALONE;

    display_image(0, g_TimImageBuffer__bitmap, 320, 240);

    // Fade in from black: Fade_Start(2, 0xE000).
    g_fade_type_id = 2;
    g_fading_counter = (short)0xE000;
    fade_update();
    Task_sleep(4);
    Task_sleep(0x78);

    // Fade out to black: Fade_Start(2, 0x2000), then wait for it to finish.
    g_fade_type_id = 2;
    g_fading_counter = 0x2000;
    fade_update();
    for (int guard = 0; g_fading_state >= 0 && guard < 60; guard++) {
        Task_sleep(1);
    }

    // The fade ends by switching itself off, which would show the picture
    // again for the frames before the logo starts: put a black one in its place.
    memset(g_TimImageBuffer__bitmap, 0, 320 * 240 * 2);
    display_image(0, g_TimImageBuffer__bitmap, 320, 240);
    Task_sleep(1);

    g_main_state_flags |= savedScreenMode;
}

// ============================================================================
// logos_state (0x00442bb0)
// Logos/opening state: plays intro videos then chains to title_state.
// NOTE: the original also calls logos_draw_tile_grid (0x00442ee0) from inside
// this state - it lays out six 256x256 texture quads at fixed screen offsets
// via display_texture as the video backdrop. The port's FMV path renders
// full-screen through MarniDX, so the tile grid has no equivalent here.
// ============================================================================
void logos_state(void)
{
    g_playingGameFlag = 0;
    g_fmvPlayCount = 0;
    g_demoIdleTimer1 = 1;

    clear_textures();
    // 0x00470a30: empty in the original (single RET) - call dropped
    Object_DeleteAll(1);

    SetVideoResolution(640, 480);
    g_demoIdleTimer1 = 0;
    SetVideoResolution(320, 240);

    setSomeColor(128, 128, 128);

    // Port-added: the Dual Shock Ver.'s content warning, once per boot.
    dualshock_warning_screen();

    // if (g_bIsSoftwareRendering == FALSE) {
        // g_CurrentFMVID = 28;
        // g_FmvCharacterId = 0;
        // g_main_state_flags |= 0x40000;
    // } else {
    //     QueueVideoPlayback(29, 0);
    // }

    Task_sleep(3);

    // if (g_bIsSoftwareRendering == FALSE) {
        g_selectedFmvId = 23;
        // g_CurrentFMVID = 23;
        g_FmvCharacterId = 0;
        g_main_state_flags |= MSF_FMV_REQUEST;
    // } else {
    //     QueueVideoPlayback(29, 0);
    // }

    Task_sleep(1);

    // Task_chain((void*)game_start); // debug only, to go directly to game
    Task_chain((void*)title_state);
}
