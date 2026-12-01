// savedata.h: settings, high scores and the level checkpoint in the
// cartridge EEPROM (console build, CONSOLE_UI; src/savedata.c).
// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SAVEDATA_H
#define SAVEDATA_H

#define SAVEDATA_NAMELEN 8      // high-score name characters kept

// Startup: settings (into the given sound modes and the globals) and high
// scores; leaves the defaults on a blank or corrupt EEPROM.
void    SaveData_Load(SDMode *sd, SMMode *sm, SDSMode *sds);
// Write settings and high scores (only changed words).
void    SaveData_Commit(void);
// At the start of a level: remember gamestate and the level ratios.
void    SaveData_Checkpoint(void);
void    SaveData_ClearCheckpoint(void);
boolean SaveData_HasCheckpoint(void);
// "Continue": gamestate from the checkpoint, ready for GameLoop.
boolean SaveData_Continue(void);

#endif
