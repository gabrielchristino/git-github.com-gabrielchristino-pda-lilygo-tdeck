#pragma once
#include "pda/system.h"
namespace pda { namespace hal {
StorageBackend &storage();
Platform &platform();
void beginStorage();
// The assistant's small file, apart from the records and never synchronized.
std::string readRequests();
bool writeRequests(const std::string &text);
void activity();
void powerTick();
bool wakeScreen();
} }
