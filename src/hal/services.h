#pragma once
#include "pda/system.h"
namespace pda { namespace hal {
StorageBackend &storage();
Platform &platform();
void beginStorage();
// The assistant's small file, apart from the records and never synchronized.
// Small text files beside the main data: NAME.txt.
std::string readSmall(const char *name);
bool writeSmall(const char *name, const std::string &text);
void activity();
void powerTick();
bool wakeScreen();
} }
