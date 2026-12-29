// PadAnalog.h - how the left stick becomes the four direction bits.
//
// Port-added. Every pad backend (WinMM and XInput in MarniInput.cpp /
// MarniXInput.cpp, SDL in platform/linux/input.cpp) turns the stick into the
// axis bits of the Marni pad mask (1 UP, 2 DOWN, 4 LEFT, 8 RIGHT); this is the
// one place the three [Input] AnalogStick modes (Globals.h PAD_ANALOG_*) are
// decided:
//
//   CLASSIC    the backend's own gate, what the port always did (XInput / SDL:
//              10000 of 32767 on both axes; WinMM: the original's 0x3000 /
//              0xC000 of 0..0xFFFF)
//   DUALSHOCK  the Director's Cut - Dual Shock Ver.'s gate. Its pad update
//              (0x8003baf8, SLUS_007.47) reads the stick only in analog mode
//              (pad type 7) and raises a direction from the raw 0..255 bytes:
//                 LY < 0x30 -> UP,    LY > 0xD0 -> DOWN
//                 LX < 0x50 -> LEFT,  LX > 0xB0 -> RIGHT
//              so walking needs 5/8 of the travel and turning only 3/8. It
//              also computes a turn speed from LX (table 0x800952c0), but
//              overrides it with the d-pad speeds whenever a turn bit is set,
//              so turning stays at the digital rate: tank controls as before.
//   OFF        the stick moves nothing: the PS1's digital mode, d-pad only.
#pragma once

#define PAD_ANALOG_CLASSIC    0   // the backend's own dead zone (default)
#define PAD_ANALOG_DUALSHOCK  1   // the Dual Shock Ver.'s per-axis thresholds
#define PAD_ANALOG_OFF        2   // d-pad only, the PS1's digital mode
#define PAD_ANALOG_MODE_COUNT 3

extern int g_iPadAnalogMode;   // [Input] AnalogStick, Globals.cpp

// The Dual Shock gate. `x`, `y` in the PS1's byte convention: 0..255, 0 =
// full left / full up, 0x80 = centre.
static inline unsigned int PadAnalog_DualShockBits(int x, int y)
{
    unsigned int bits = 0;
    if (y < 0x30) bits |= 1;
    if (y > 0xD0) bits |= 2;
    if (x < 0x50) bits |= 4;
    if (x > 0xB0) bits |= 8;
    return bits;
}

// A signed axis (-32768..32767) as the PS1 byte. `invert` for an axis whose
// positive end is the PS1's 0 end (XInput's Y, which is positive up).
static inline int PadAnalog_SignedToByte(int v, int invert)
{
    int b = (v >> 8) + 0x80;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return invert ? 255 - b : b;
}
