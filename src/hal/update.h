#pragma once
#include "pda/assets.h"
#include "pda/update.h"
namespace pda { namespace hal {
// Puts in place the map that came from the phone before the last restart. Before
// assetsBegin(); progress is called only when there is one.
void mapInstall(void (*progress)(int percent));
// The map, read straight from its partition. False without a usable file.
bool assetsBegin();
const Assets &assets();
// First thing in setup: a new version that does not get to updateConfirm()
// goes back to the one before, even when it hangs.
void updateBegin(Updater &updater);
void updateConfirm(); // The phone is talking to this version: it stays.
bool updateExpired(); // Time to give up on this version: save and updateRollback().
void updateRollback();
void updateReport();
} }
