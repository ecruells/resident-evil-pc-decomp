# Director's Cut - Dual Shock Ver. (SLUS_007.47)

The 1998 re-release of the PS1 Director's Cut. It is the same game as
`SLUS_005.51` with a new soundtrack, re-scored FMVs, a content warning before
the logos, a STEREO / MONAURAL option, analog movement and vibration. This port
supports all of it on top of the existing DC mode; everything it adds works in
**every** mode (OG, DC, Saturn) and is off by default, so the USA build is
unchanged until the player switches it on.

Addresses below are `SLUS_007.47` unless noted. The executable was imported
into the Ghidra project as `/SLUS_007.47` (PSX loader); 337 functions were named
from `SLUS_005.51` with `tools/psx_align.py`, and the ones below by hand.

## What the disc changes

Measured by listing both discs (`tools/saturn_iso.py --track <bin> list`; the
DS root folder is `PSXUSA/`, the DC's `PSX/`):

| DS file | vs the DC | What it is |
|---|---|---|
| `SOUND/SEP00..37.HSB` | different | the new soundtrack. Same three tracks per file, in the same slots, so the PS1 audio manifest's `(group, track) -> Bgm_xx` table applies unchanged |
| `ZMOVIE/*.STR` | replaces `MOVIE/` | the FMVs with the new score. `ED1/2/4/5/6/7` and `DMB/DMC` are longer; ED2/ED4/ED5 tag their video sectors as *data* (submode `0x48`), not video |
| `ZMOVIE/STFR.STR` | replaces `STFC`/`STFJ` | one staff roll for both characters, credits drawn over it from `DATA/STAFFDS.STF` |
| `DATA/GWARNIN1.TIM` | new | the content warning, 320x240 16 bpp |
| `DATA/OPTION1.PIX`, `OPTION2.PIX`, `TMOJI.TIM` | new | the DS options screen's art (not used: the port has its own OPTIONS menu) |
| `DATA/FONT.TIM` | smaller | same CLUT as the DC's, so the DC overlay's font step is unaffected |
| `STAGE*/ROOM*.RDT` | ~120 rooms a few bytes longer | the vibration script opcodes below |
| `ITEM_M2/FILEI*`, `FILEM_*` | new | per-page file art (not used) |
| Track 2 (CD audio, 3:32) | new | not analysed |

## Import

The launcher takes the DS disc as a Director's Cut source, building `DC/` from it
as from the DC (with **`DC/DUALSHOCK.TXT`**, the marker that the overlay's rooms
are the DS build's), and imports what only it has (`importDualShock`,
`src/core/Import.cpp`):

- **Soundtrack** -> `<tree>/Sound/alt/DUALSHOCK/BGM_xx`, with an `AUDIO.TXT`.
  `[Sound] Soundtrack=DUALSHOCK` plays it. (`Sound/alt/SATURN` is the Saturn's.)
- **Movies** -> `<tree>/Movie/DUALSHOCK/<PC name>.mp4`. STFR has no PC slot and is
  skipped.
- **Warning screen** -> `<tree>/Data/GWARNIN1.webp` (or `.TIM`).
- **Vibration** in the base tree's rooms (`src/core/Vibration.cpp`): the commands
  below are grafted into the PC's own event scripts by a three-way merge, and the
  patched rooms listed in `<tree>/VIBRATION.TXT`. 53 rooms take 530 of the
  disc's 540 commands; the rest sit in scripts the PC release rewrote. Stripping
  the commands out again gives the PC's scripts back exactly. A `DC/` built from
  the plain Director's Cut gets the disc's rooms instead.

## Game

### Content warning - `Boot_WarningScreen` (0x80032c40)

`Boot_Main` (0x80032944) queues it as the first task, once per boot. It loads
file 0x0C (`GWARNIN1.TIM`, file table at 0x80096e54), fades in from black
(`Fade_Start` type 2, counter 0xE000: 4 frames), waits 4 + 120 frames, fades out
(0x2000: 4 frames). No button skips it. A parallel task loads the fonts.

Port: `dualshock_warning_screen` in `src/game/LogosScreen.cpp`, before the
Capcom logo, when `<tree>/Data/GWARNIN1.TIM` exists.

### Music and movies

`[Sound] DualShockMusic` / `DualShockMovies` make `ResolveAssetRoot`
(`src/system/AssetPath.cpp`, `SetAssetDualShock`) take `Sound/DUALSHOCK/<file>`
and `Movie/DUALSHOCK/<file>` ahead of the overlay and the tree's own file. A
missing file resolves as before. A DS movie also outranks an HD-pack movie,
which has the original score. The music switch takes effect at once:
`bgm_reload_soundtrack` (`SoundSystem.cpp`) reloads the loaded BGM channels whose
file changed and restarts the ones that were playing;
the 44.1 kHz mix (from `Sound/DUALSHOCK/AUDIO.TXT`) from the next start.

### Audio options

`[Sound] Mono`, `BgmVolume`, `SeVolume` (0..10, 3 dB a step).
`Sound_SetBankIsBgm` marks the room BGM channels (`bgm_load_group`); everything
else, voices included, is SE. Windows applies the gain per XAudio2 voice and
folds stereo sources with an output matrix (FMV audio, played by Media
Foundation, is not folded); Linux applies both in its software mixer, movie
audio included.

### Analog stick - pad update 0x8003baf8

In analog mode (pad type 7) the left stick's raw bytes become d-pad bits:
`LY < 0x30` up, `LY > 0xD0` down, `LX < 0x50` left, `LX > 0xB0` right. A turn
speed from LX (table 0x800952c0) is computed but replaced by the d-pad speeds
whenever a turn bit is set, so turning stays digital. (It also maps R3 to
START, and clears the raw left/right bits short of full deflection so menus
ignore a half-pushed stick - neither is ported.)

Port: `[Input] AnalogStick` = CLASSIC (the port's old dead zone, default) /
DUALSHOCK / OFF, decided in `src/marni/PadAnalog.h` for the XInput, WinMM and SDL
backends.

### Vibration

Two channels of 32 effects: small motor 0x800be640 (on/off), large motor
0x800be790 (0..255). Slot = `{active, level, u16 delay, u16 duration, u16 step,
u16 acc}`.

| DS | Port | |
|---|---|---|
| 0x8003c3dc | `Vib_Small(dur, delay)` | |
| 0x8003c474 | `Vib_Large(dur, level, delay)` | |
| 0x8003c518 | `Vib_LargeRamp(dur, from, to, delay)` | |
| 0x8003c5f4 | `Vib_Reset()` | |
| 0x8003c65c | tick: loudest live level | |

Each frame the pad update ticks both channels and sends the motors (PadSetAct,
0x8008d17c); option bit `0x800c889c & 0x20` (VIBRATION OFF) zeroes the output.
Port: `src/game/Vibration.cpp`, ticked from `PlayerPad_Update`, silent in the
attract demo, with the debug menu open, and stopped when the window loses
focus. `[Input] Vibration` (default 0). XInput and SDL pads only.

Call sites in the main executable (all ported):

| DS | Event | Port |
|---|---|---|
| 0x80041500 | every shot, per-weapon table 0x800953ec | `player_fire_vib` (gun hold input) |
| 0x800422cc | flamethrower stream, every 15 frames | `player_behavior_14_autoaim_holdfire` |
| (none - PC-only) | Ingram / Minimi burst, every 2 frames: large 3 frames (Ingram 160, Minimi 230) + small 1 frame | `player_behavior_14_autoaim_holdfire`, special-weapon branch |
| 0x80043708 | knife hit | `player_behavior_14_knife_swing` |
| 0x8003db1c / e228 / e608 | footsteps in an effect zone (walk / run / fast run) | `player_footstep_vib` |
| 0x8003eeac | landing off a ladder/ledge | `player_behavior_0b_ladder` frame 0x18 |
| 0x80040438 | start of a push | `player_behavior_10_push` |
| 0x80043c44 | the billboard death | `player_anim_dispatch_4c2ac8` |
| 0x80011c40 | a spit splash hits the player | `effect_projectile_hit_check` |
| 0x80060298 / 0x80060570 | Web Spinner thread / swing | `WebSpinner.cpp` |
| 0x8003b39c | VIBRATION switched on in the options | `Vib_OptionFeedback` |

### Enemy and boss rumble (stage overlays)

**The enemies' attack rumble is in the seven `STAGEn_DS.EXE` overlays, and a scan
for `jal 0x8003c3dc` finds none of it.** The overlays never call the main
executable directly: they load a function pointer from a resident table below
`0x80200000` (`lui v,0x8020 ; lw v,off(v) ; jalr v`). Slot `s` holds entry
`3 + (s - 0x801fe908) / 4` of the 183-entry export table at `0x800945b8` in
`SLUS_007.47` (Vib_Small / Vib_Large / Vib_LargeRamp are entries 176-178; the
ramp is the slot whose callers set four arguments). The main executable's own
`jal`s only cover the player, the spit splash and the Web Spinner's thread.

`tools/ds_overlay_vib.py` lists all 94 overlay functions that start a rumble,
with the sounds and health writes used to find the same code in the port. Every
enemy that bites, claws or grabs has it; the port-side placement (STAGE n =
the overlay the address was read from; the other overlays carry the same code):

| Enemy | Event | Port |
|---|---|---|
| Zombie | grab (S 15, L 6x250), each bite (every 19 frames: L 6x250, S 12), standing release (L 3x250) | `zombie_attack` cases 0 / 3 / 4 |
| Cerberus | ordinary bite; the pin (two ramps); the maul on frames 0x2A / 0x28 / 0x5E / 0x66 | `cerberus_bite_player`, `cerberus_beh_maul` |
| Crow | glancing dive; latch on; each peck (every 20 player frames) | `crow_state_run`, `crow_anim_grab` (latch and peck) |
| Monster Plant | seize; drain end; bite on frame 6; struggle pulse | `mp_step_01 / 03 / 06`, `player_plant_hold_01` |
| Hunter | claw, pounce bite, lunge | `hunter_atk_swing`, `hunter_pounce_bite`, the table-driven swipe |
| Black Tiger / Adder / Web Spinner body / Wasp | the maul / strike / bite / sting, and the player crunching a downed wasp | one or two pulses each, in `BlackTiger.cpp`, `Adder.cpp`, `WebSpinner.cpp`, `Wasp.cpp` |
| Plant 42 | vine sweep; seize (three pulses); hold pulse every 20 frames; wither; death; body fall; SCD flinch | `Plant42.cpp` |
| Plant 42, player side | fall, wall, grabbed, thrown, head-off (slots 27 / 46) | `player_anim_knockdown_recover / grabbed / thrown`, `player_anim_dispatch_4ba360` |
| Neptune | the jaws close (ten effects), clamp, seize, each chomp, fling | `Neptune.cpp` devour / bite |
| Chimera | swipe, grab (+ bite on frame 0x22), acid, claw; player side of the grab (slot 28) | `Chimera.cpp`, `player_anim_dispatch_4c10b0` |
| Yawn | bite, jaws close, swallow (frames 0x43 / 0x4A), emerge, head burst | `Yawn.cpp` |
| Tyrant | stagger / backhand / knock-back reactions (player side), the impaling grip (slot 50), glass break, rocket death, SCD animation 10 | `Tyrant.cpp`, `player_anim_enemy_interact` |

Deliberately **not** ported: the overlay copies of the player's death fall (slot
44, Stages 3 / 6 / 7: `0x8011aea4` and its two clones - another shape from the
main executable's `0x80043c44`, which the port keeps in every stage), the Stage 4
`0x8011901c` light stagger (one `Vib_Small(3)` that the wasp and web already
start themselves) and `0x80127668` (a room-script falling-object effect). Stage 5's
`0x80122868` / `0x80126810` / `0x801289e8` are copies of Stage 3's Tyrant code above.

### Room script opcodes 0x4F-0x52

The DS SCD table (0x80095fe4) has 0x53 entries, the DC's 0x4F:

| Op | Bytes | Handler | Call |
|---|---|---|---|
| 0x4F | `op, -, u16 dur, u16 delay` | 0x80049084 | `Vib_Small` |
| 0x50 | `op, level, u16 dur, u16 delay` | 0x800490e4 | `Vib_Large` |
| 0x51 | `op, reset, from, to, u16 dur, u16 delay` | 0x80049148 | `Vib_LargeRamp` (reset != 0 clears first) |
| 0x52 | `op, -` | 0x800491dc | `Vib_Reset` |

Where they are: 73 room files (43 rooms, most in both character variants)
use them, **all in event scripts** (RDT+0x68: `run_scd` / `exec_scd` blocks
of the cutscene VM); no init (+0x60) or per-frame (+0x64) script has one. A
full decode of all 335 DS rooms with these widths has no desync. Stage 1:
00, 05, 08, 0D, 0E, 0F, 15, 17; stage 2: 02, 05, 0E; stage 3: 01, 03, 06,
07, 0B, 0F, 10; stage 4: 09, 0A, 0F, 11; stage 5: 04, 07, 0C, 0D, 15;
stage 6: 0D, 0E, 15; stage 7: 00, 05, 0C, 17; arrange stages 8: 01, 0D;
9: 02, 12; A: 0F; C: 04, 07; D: 0D; E: 18. The heaviest are ROOM30B/30F/A0F
(50+ commands each) and ROOM20E (44). Event scripts reach the commands
through `scd_dispatch` like every other SCD command, so the gate below
covers them.

The PC release has its costume commands at 0x4F/0x50, so `scd_dispatch`
(`RoomEvents.cpp`) runs these only for a room file read from the DC overlay
while `DC/DUALSHOCK.TXT` exists, or a base-tree room listed in
`VIBRATION.TXT` (`Vib_NoteRoomFile`, `RoomInit.cpp`).
`tools/mine_room_scd.py` and `tools/rdt_event_editor.html` do not know them.

## Not done

- The DS options screen itself (`OPTION1/2.PIX`, `TMOJI.TIM`): the port's own
  OPTIONS menu carries the settings instead (AUDIO page, INPUT page rows).
- The DS staff roll (`STFR.STR` + `STAFFDS.STF`) in the PS1 credits overlay.
- CD audio track 2.
- Rumble on WinMM / HID pads (a DualShock 4 without Steam Input / DS4Windows).
