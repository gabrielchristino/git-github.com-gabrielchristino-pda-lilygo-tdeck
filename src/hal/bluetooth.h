#pragma once
#include "pda/bluetooth.h"
namespace pda { namespace hal {
BluetoothRemote bluetoothRemote();
void bluetoothPoll();
void bluetoothReport();
// Nordic UART service for the phone, beside the keyboard. The bytes are not
// trusted: hal/phone.cpp encrypts them and accepts or drops the connection.
void phoneLinkEnable(bool on);
bool phoneConnected();
uint32_t phoneSession(); // Changes with every connection and disconnection.
void phoneAccept();
void phoneDrop();
void phoneRadio(int &rssi, int &interval); // dBm and ms, or zero.
void phoneHurry(bool on); // Short intervals while a system update arrives; they cost battery.
size_t phoneSend(const char *data, size_t size); // Bytes taken; try the rest later.
size_t phoneReceive(char *data, size_t size);
} }
