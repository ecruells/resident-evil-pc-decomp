// Controllers.h - Port-added: the connected pad's layout, from controller.ini
// (beside config.ini; system/ControllerDefs.h has the format and the defaults).
//
// The backend says which pad it reads (Controllers_SetDevice), and that picks
// the section whose buttons go into g_JoyRemapTbl[1]. controller.ini is the only
// place a pad layout is kept: the ones inside save files are ignored.
#pragma once
#include "../platform/types.h"
#include "ControllerDefs.h"

// Read the file, writing it first when there is none.
void Controllers_Load(void);
// Write what the options menu changed; nothing when nothing did.
void Controllers_Save(void);

// The pad now being read. Ids 0 when the backend cannot tell; `fallback` is the
// type to use when the ids are not a known pad's.
void Controllers_SetDevice(unsigned vid, unsigned pid, int fallback);
int  Controllers_Type(void);

// Put the current pad's layout into g_JoyRemapTbl[1].
void Controllers_Apply(void);

unsigned Controllers_Buttons(int function);      // mask of the buttons bound to it
BOOL Controllers_Held(int function);             // one of them is down now
void Controllers_Bind(int function, int bit);
void Controllers_Reset(void);
