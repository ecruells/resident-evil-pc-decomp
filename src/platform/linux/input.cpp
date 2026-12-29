// input.cpp - Linux input backend (Phase 5).
//
// Counterpart of src/marni/MarniInput.cpp + MarniXInput.cpp. Reproduces the
// mask contract exactly (docs/GAMEPAD_INPUT.md): a 32-bit word where
//   bits 0-3  = axis directions (up, down, left, right)
//   bits 4-7  = POV hat - deliberately unused, g_JoyRemapTbl[1] zeroes them
//   bits 8-19 = buttons (MARNI_XI_BTN_*)
// published into joysticks[0] with the same prev/curr/newPress transitions as
// the WinMM path, so nothing downstream can tell the backends apart.
//
// There is no WinMM on Linux, so the device sweep is SDL's game-controller API
// instead of joyGetPosEx; the bit assignments are identical.
#include "Globals.h"
#include "platform/platform.h"
#include "marni/MarniInput.h"
#include "marni/MarniXInput.h"
#include "marni/PadAnalog.h"
#include "system/Controllers.h"

#include <SDL2/SDL.h>

// ---------------------------------------------------------------------------
// Pad state
// ---------------------------------------------------------------------------

static SDL_GameController* s_pad = NULL;
static Uint32 s_nextRescan = 0;

static const int kDeadzone = 10000;                 // MARNI_XI_DEFAULT_DEADZONE
static const int kTriggerThreshold = 3855;          // XInput's 30/255, scaled

// What SDL takes the pad for, when its ids are not in ControllerDefs.h (clones).
static int SdlPadType(void)
{
    switch (SDL_GameControllerGetType(s_pad)) {
    case SDL_CONTROLLER_TYPE_XBOX360:
    case SDL_CONTROLLER_TYPE_XBOXONE: return padcfg::XBOX;
    case SDL_CONTROLLER_TYPE_PS3:     return padcfg::DUALSHOCK3;
    case SDL_CONTROLLER_TYPE_PS4:     return padcfg::DUALSHOCK4;
    case SDL_CONTROLLER_TYPE_PS5:     return padcfg::DUALSENSE;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: return padcfg::SWITCH_PRO;
    default: return padcfg::GENERIC;
    }
}

static void TryOpenPad(void)
{
    if (s_pad != NULL) {
        if (SDL_GameControllerGetAttached(s_pad)) return;
        SDL_GameControllerClose(s_pad);     // unplugged: look for another
        s_pad = NULL;
    }

    // Throttled rescan, like the Windows backend's one-second throttle, so a
    // pad plugged in mid-session is picked up without polling every frame.
    Uint32 now = SDL_GetTicks();
    if (now < s_nextRescan) return;
    s_nextRescan = now + 1000;

    int n = SDL_NumJoysticks();
    for (int i = 0; i < n; ++i) {
        if (SDL_IsGameController(i)) {
            s_pad = SDL_GameControllerOpen(i);
            if (s_pad != NULL) {
                fprintf(stderr, "[PAD] opened: %s\n", SDL_GameControllerName(s_pad));
                Controllers_SetDevice(SDL_GameControllerGetVendor(s_pad),
                                      SDL_GameControllerGetProduct(s_pad), SdlPadType());
                break;
            }
        }
    }
}

// SDL controller -> Marni mask. Mirrors MarniXInput::BuildMask bit for bit.
static DWORD BuildPadMask(void)
{
    if (s_pad == NULL) return 0;

    DWORD mask = 0;

    Sint16 lx = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_LEFTX);
    Sint16 ly = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_LEFTY);

    // D-pad and left stick both drive the AXIS bits. SDL's Y axis is positive
    // downwards, the opposite of XInput's sThumbLY, hence the sign flip.
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_UP))    mask |= 1;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN))  mask |= 2;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  mask |= 4;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) mask |= 8;
    // [Input] AnalogStick (marni/PadAnalog.h). SDL's Y is already the PS1's
    // way round, positive down.
    if (g_iPadAnalogMode == PAD_ANALOG_DUALSHOCK) {
        mask |= PadAnalog_DualShockBits(PadAnalog_SignedToByte(lx, 0),
                                        PadAnalog_SignedToByte(ly, 0));
    } else if (g_iPadAnalogMode != PAD_ANALOG_OFF) {
        if (ly < -kDeadzone) mask |= 1;
        if (ly >  kDeadzone) mask |= 2;
        if (lx < -kDeadzone) mask |= 4;
        if (lx >  kDeadzone) mask |= 8;
    }

    // Opposite directions cannot be held at once; UP beats DOWN, LEFT beats
    // RIGHT, matching PlayerPad_Update's own post-pass.
    if (mask & 1) mask &= ~2u;
    if (mask & 4) mask &= ~8u;

    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_A))             mask |= MARNI_XI_BTN_A;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_B))             mask |= MARNI_XI_BTN_B;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_X))             mask |= MARNI_XI_BTN_X;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_Y))             mask |= MARNI_XI_BTN_Y;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))  mask |= MARNI_XI_BTN_LB;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) mask |= MARNI_XI_BTN_RB;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_BACK))          mask |= MARNI_XI_BTN_BACK;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_START))         mask |= MARNI_XI_BTN_START;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_LEFTSTICK))     mask |= MARNI_XI_BTN_LTHUMB;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK))    mask |= MARNI_XI_BTN_RTHUMB;

    // Triggers are analogue; the game has no analogue consumer, so report them
    // as digital past the XInput threshold.
    if (SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT)  > kTriggerThreshold) mask |= MARNI_XI_BTN_LTRIGGER;
    if (SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > kTriggerThreshold) mask |= MARNI_XI_BTN_RTRIGGER;

    return mask;
}

// ---------------------------------------------------------------------------
// Gamepad rumble (port-added, game/Vibration.h). SDL stops a rumble after the
// duration it is given, so the level is re-sent every frame from
// UpdateAllInputStates with a short timeout: a stalled game cannot leave a
// motor running.
// ---------------------------------------------------------------------------
static Uint16 s_rumbleLow = 0;    // low frequency (the Dual Shock's large motor)
static Uint16 s_rumbleHigh = 0;   // high frequency (its small motor)

void plat_pad_set_rumble(int small, int large)
{
    if (small < 0) small = 0;
    if (small > 255) small = 255;
    if (large < 0) large = 0;
    if (large > 255) large = 255;
    s_rumbleLow = (Uint16)(large * 257);
    s_rumbleHigh = (Uint16)(small * 257);
    if (s_pad != NULL) SDL_GameControllerRumble(s_pad, s_rumbleLow, s_rumbleHigh, 150);
}

static void RefreshRumble(void)
{
    if (s_pad != NULL && (s_rumbleLow | s_rumbleHigh) != 0) {
        SDL_GameControllerRumble(s_pad, s_rumbleLow, s_rumbleHigh, 150);
    }
}

// ---------------------------------------------------------------------------
// CMarniDirectInput
// ---------------------------------------------------------------------------

void CMarniDirectInput::UpdateKeyboardInputState(MasterInputState* pState)
{
    // 0x004202f0: zero keyboardCurr, then test all 32 mapped keys.
    pState->keyboardCurr = 0;
    for (int i = 0; i < 32; i++) {
        if (plat_key_state(pState->keyMap[i]) & 0x8000) {
            pState->keyboardCurr |= (1u << i);
        }
    }
}

void CMarniDirectInput::UpdateAllInputStates(MasterInputState* pState)
{
    // 0x0042057a-0x004206e7: keyboard state transitions.
    UpdateKeyboardInputState(pState);

    DWORD oldPrev = pState->keyboardPrev;
    pState->keyboardRepeat   = oldPrev;
    pState->keyboardPrev     = pState->keyboardCurr;
    pState->frameFlag        = 1;
    pState->keyboardNewPress = (~oldPrev) & pState->keyboardCurr;

    // --- Pad publishes into joysticks[0] ---
    TryOpenPad();

    JoystickEntry* pJoy = &pState->joysticks[0];
    DWORD padMask = BuildPadMask();
    RefreshRumble();

    if (padMask != 0 || s_pad != NULL) {
        pJoy->enabled   = 1;
        pJoy->prevPress = pJoy->currPress;
        pJoy->currPress = padMask;
        pJoy->newPress  = (~pJoy->prevPress) & padMask;
    } else {
        // No pad: release the slot and clear any latched press state.
        pJoy->enabled   = 0;
        pJoy->prevPress = 0;
        pJoy->currPress = 0;
        pJoy->newPress  = 0;
    }
}

void CMarniDirectInput::InitJoysticks(MasterInputState* pState)
{
    // Buttons by position on every pad: SDL otherwise swaps A/B and X/Y on
    // Nintendo's to follow what is printed on them.
    SDL_SetHint("SDL_GAMECONTROLLER_USE_BUTTON_LABELS", "0");
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    TryOpenPad();
    pState->joystickCount = (s_pad != NULL) ? 1u : 0u;
}

// ---------------------------------------------------------------------------
// Capability queries used by InputUpdate
// ---------------------------------------------------------------------------

bool MarniPadIsConnected(void)
{
    return s_pad != NULL;
}

namespace MarniXInput {
bool IsConnected() { return s_pad != NULL; }
}
