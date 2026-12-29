// Vibration.h - the Director's Cut - Dual Shock Ver.'s rumble (SLUS_007.47).
//
// Port-added: none of the PC, PS1 original or Director's Cut builds vibrates.
// The Dual Shock Ver. drives the pad's two motors from two channels of 32
// timed effects each - the small motor (0x800be640, on/off) and the large
// motor (0x800be790, level 0..255). Gameplay code starts an effect with one of
// three calls; every frame the pad update (0x8003baf8) ticks both channels and
// sends each one's loudest live effect to the motors (PadSetAct).
//
// Effect slot, 10 bytes (FUN_8003c3dc / c474 / c518 write it):
//   +0 active  +1 level  +2 delay (frames)  +4 duration (frames)
//   +6 step    +8 accumulator (level << 7, for the ramp)
//
// All of it runs whatever [Input] Vibration says - the Dual Shock ticks the
// channels with its option off too - and only the motor output is gated, so
// switching it on mid-effect behaves as there.
#pragma once

// 0x8003c3dc: the small motor on for `duration` frames after `delay`.
void Vib_Small(int duration, int delay);
// 0x8003c474: the large motor at `level` for `duration` frames after `delay`.
void Vib_Large(int duration, int level, int delay);
// 0x8003c518: the large motor ramping from `from` to `to` over `duration`
// frames, after `delay`.
void Vib_LargeRamp(int duration, int from, int to, int delay);
// 0x8003c5f4: every effect off, both motors stopped.
void Vib_Reset(void);

// Per game frame, from PlayerPad_Update: ticks both channels (0x8003c65c) and
// sends the motor levels to the pad - zero while [Input] Vibration is off,
// during the attract demo, or while `paused`.
void Vib_Update(int paused);

// --- Room scripts ----------------------------------------------------------
// The Dual Shock's rooms start effects from their SCD scripts with four
// opcodes of their own (its table at 0x80095fe4 has 0x53 entries, the
// Director's Cut's 0x4F):
//   0x4F [op, -, u16 duration, u16 delay]           Vib_Small     0x80049084
//   0x50 [op, level, u16 duration, u16 delay]       Vib_Large     0x800490e4
//   0x51 [op, reset, from, to, u16 duration, u16 delay]
//                                                   Vib_LargeRamp 0x80049148
//        (`reset` != 0 clears every effect first)
//   0x52 [op, -]                                    Vib_Reset     0x800491dc
// The PC release uses 0x4F/0x50 for its costume commands, so these apply only
// to a room read from a DC overlay the Decomp Launcher built from the Dual
// Shock disc (it leaves DC/DUALSHOCK.TXT there). The room loader reports each
// room file here.
void Vib_NoteRoomFile(const char* rdtPath);
// Whether opcode `op` is one of the four in the room now running.
int  Vib_ScdHandles(unsigned char op);
// Run it at g_ScdOpcodes and step past it; returns 1 (continue).
int  Vib_ScdCommand(void);

// The Dual Shock's options screen gives the player a taste when VIBRATION is
// switched on (0x8003b39c): small 9 frames, large full for 9, then a ramp from
// full to 60 over 4 frames.
void Vib_OptionFeedback(void);
