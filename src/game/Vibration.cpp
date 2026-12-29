// Vibration.cpp - the Director's Cut - Dual Shock Ver.'s rumble.
// Addresses are SLUS_007.47 (the Dual Shock Ver. PS1 executable); see
// Vibration.h for the effect layout and docs/DUALSHOCK_VERSION.md for every
// call site and where the port makes the same call.
#include "Vibration.h"
#include "../Globals.h"
#include "../platform/platform.h"
#include "../system/AssetPath.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <set>
#include <string>

namespace {

struct VibSlot {
    unsigned char  active;   // +0
    unsigned char  level;    // +1
    short          delay;    // +2
    short          duration; // +4
    short          step;     // +6
    unsigned short acc;      // +8  level << 7 while ramping
};

#define VIB_SLOTS 32

VibSlot s_small[VIB_SLOTS + 1];   // 0x800be640 (0x21 slots are cleared)
VibSlot s_large[VIB_SLOTS + 1];   // 0x800be790
int     s_lastSmall = -1;
int     s_lastLarge = -1;

// 0x8003c758: live effects in a channel.
int Vib_Count(const VibSlot* ch)
{
    int n = 0;
    for (int i = 0; i < VIB_SLOTS; i++) {
        if (ch[i].active) n++;
    }
    return n;
}

// 0x8003c72c: the first free slot. With all 32 taken it is the 33rd, which
// is why the clear (0x8003c5f4) covers 0x21 - and why every caller checks
// the count first.
VibSlot* Vib_Free(VibSlot* ch)
{
    for (int i = 0; i < VIB_SLOTS; i++) {
        if (!ch[i].active) return &ch[i];
    }
    return &ch[VIB_SLOTS];
}

// 0x8003c65c: one frame of a channel; the loudest level among the effects
// past their delay. An effect still counts on the frame its duration ends.
int Vib_Tick(VibSlot* ch)
{
    int loudest = 0;
    for (int i = 0; i < VIB_SLOTS; i++) {
        VibSlot& s = ch[i];
        if (!s.active) continue;
        if (s.delay == 0) {
            s.duration = (short)(s.duration - 1);
            if (s.duration == 0) s.active = 0;
            if (s.step != 0) {
                const unsigned int acc = (unsigned int)s.acc + (unsigned int)(int)s.step;
                s.acc = (unsigned short)acc;
                s.level = (unsigned char)(acc >> 7);
            }
            if (loudest < s.level) loudest = s.level;
        } else {
            s.delay = (short)(s.delay - 1);
        }
    }
    return loudest;
}

void Vib_Send(int small, int large)
{
    if (small == s_lastSmall && large == s_lastLarge) return;
    s_lastSmall = small;
    s_lastLarge = large;
    plat_pad_set_rumble(small, large);
}

}  // namespace

void Vib_Small(int duration, int delay)
{
    if (Vib_Count(s_small) >= VIB_SLOTS || duration == 0) return;
    VibSlot* s = Vib_Free(s_small);
    s->active = 1;
    s->level = 1;                    // the small motor is on/off
    s->duration = (short)duration;
    s->delay = (short)delay;
    s->step = 0;
}

void Vib_Large(int duration, int level, int delay)
{
    if (Vib_Count(s_large) >= VIB_SLOTS || duration == 0) return;
    VibSlot* s = Vib_Free(s_large);
    s->active = 1;
    s->level = (unsigned char)level;
    s->duration = (short)duration;
    s->delay = (short)delay;
    s->step = 0;
}

void Vib_LargeRamp(int duration, int from, int to, int delay)
{
    if (Vib_Count(s_large) >= VIB_SLOTS || duration == 0) return;
    VibSlot* s = Vib_Free(s_large);
    s->active = 1;
    s->duration = (short)duration;
    s->delay = (short)delay;
    s->acc = (unsigned short)(from << 7);
    s->step = (short)(((to - from) * 0x80) / duration);
    // The original leaves +1 as the slot's previous effect had it; the first
    // tick overwrites it, except for a flat ramp (to == from, step 0), which
    // would keep the stale level. Starting at `from` is what that ramp means.
    s->level = (unsigned char)from;
}

void Vib_Reset(void)
{
    memset(s_small, 0, sizeof(s_small));
    memset(s_large, 0, sizeof(s_large));
    Vib_Send(0, 0);
}

void Vib_Update(int paused)
{
    if (paused || (g_main_state_flags2 & MSF2_ATTRACT_DEMO) != 0) {
        // The Dual Shock neither ticks nor drives the motors in these states
        // (its gate at 0x8003bcb4); the effects resume afterwards.
        Vib_Send(0, 0);
        return;
    }
    const int small = Vib_Tick(s_small);
    const int large = Vib_Tick(s_large);
    // c889c bit 0x20, the options screen's VIBRATION OFF, zeroes the output
    // after the tick.
    if (!g_bVibration) {
        Vib_Send(0, 0);
        return;
    }
    Vib_Send(small != 0 ? 0xFF : 0, large);
}

// ---------------------------------------------------------------------------
// Room scripts
// ---------------------------------------------------------------------------
static int s_roomIsDualShock = 0;

// The base tree's rooms the launcher grafted the Dual Shock's vibration into,
// <tree>/VIBRATION.TXT: one file name without extension a line, ';' a comment.
static const std::set<std::string>& GraftedRooms(void)
{
    static std::set<std::string> s_rooms;
    static bool s_read = false;
    if (s_read) return s_rooms;
    s_read = true;
    char path[300];
    char norm[300];
    if (AssetSiblingPath(GetAssetTreeName(), "VIBRATION.TXT", path, sizeof(path)) == NULL) {
        return s_rooms;
    }
    size_t size = 0;
    char* text = (char*)plat_file_read_all(plat_normalize_path(path, norm, sizeof(norm)), &size);
    if (text == NULL) return s_rooms;
    std::string line;
    for (size_t i = 0; i <= size; ++i) {
        const char c = i < size ? text[i] : '\n';
        if (c != '\n') {
            if (!isspace((unsigned char)c)) line += (char)toupper((unsigned char)c);
            continue;
        }
        if (!line.empty() && line[0] != ';') s_rooms.insert(line);
        line.clear();
    }
    free(text);
    return s_rooms;
}

void Vib_NoteRoomFile(const char* rdtPath)
{
    // Whether the DC overlay came from the Dual Shock disc, probed once.
    static int s_overlayIsDualShock = -1;
    if (s_overlayIsDualShock < 0) {
        s_overlayIsDualShock = AssetOverlayHasFile("DC", "DUALSHOCK.TXT") ? 1 : 0;
    }
    s_roomIsDualShock = 0;
    char key[260];
    if (rdtPath == NULL || AssetSourceKey(rdtPath, key, sizeof(key)) == NULL) return;
    if (key[0] == 'D' && key[1] == 'C' && key[2] == '/') {
        s_roomIsDualShock = s_overlayIsDualShock;
    } else if (AssetKeyIsBaseTree(key)) {
        std::string name = strrchr(key, '/') + 1;
        for (size_t i = 0; i < name.size(); ++i) name[i] = (char)toupper((unsigned char)name[i]);
        s_roomIsDualShock = GraftedRooms().count(name) ? 1 : 0;
    }
}

int Vib_ScdHandles(unsigned char op)
{
    return s_roomIsDualShock && op >= 0x4F && op <= 0x52;
}

static unsigned int scd_u16(int offset)
{
    return (unsigned int)g_ScdOpcodes[offset] | ((unsigned int)g_ScdOpcodes[offset + 1] << 8);
}

int Vib_ScdCommand(void)
{
    switch (g_ScdOpcodes[0]) {
    case 0x4F:   // 0x80049084
        Vib_Small((int)scd_u16(2), (int)scd_u16(4));
        g_ScdOpcodes += 6;
        break;
    case 0x50:   // 0x800490e4
        Vib_Large((int)scd_u16(2), g_ScdOpcodes[1], (int)scd_u16(4));
        g_ScdOpcodes += 6;
        break;
    case 0x51:   // 0x80049148
        if (g_ScdOpcodes[1] != 0) Vib_Reset();
        Vib_LargeRamp((int)scd_u16(4), g_ScdOpcodes[2], g_ScdOpcodes[3], (int)scd_u16(6));
        g_ScdOpcodes += 8;
        break;
    default:     // 0x52, 0x800491dc
        Vib_Reset();
        g_ScdOpcodes += 2;
        break;
    }
    return 1;
}

void Vib_OptionFeedback(void)
{
    Vib_Small(9, 0);
    Vib_Large(9, 0xFF, 0);
    Vib_LargeRamp(4, 0xFF, 0x3C, 10);
}
