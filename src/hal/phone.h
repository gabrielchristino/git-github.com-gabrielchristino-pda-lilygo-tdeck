#pragma once
#include "pda/companion.h"
#include "pda/phone_control.h"
namespace pda { namespace hal {
// Joins the UART service, the encryption and the Companion.
void phoneBegin(Companion &companion);
void phonePoll(int batteryPercent);
PhoneControl phoneControl();
void phoneReport(); // Diagnostics, with a check of the encryption.
} }
