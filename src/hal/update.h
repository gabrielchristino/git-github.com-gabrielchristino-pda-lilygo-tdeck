#pragma once
#include "pda/assets.h"
#include "pda/update.h"
namespace pda { namespace hal {
// Map and emoji, mapped from their partition. False without a usable file.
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
