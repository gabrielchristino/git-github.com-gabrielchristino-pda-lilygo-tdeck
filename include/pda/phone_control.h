#pragma once
#include <stdint.h>
#include <string>
namespace pda {
enum class PhoneState : uint8_t { Off, Waiting, Checking, Connected };
// The phone link as the screens see it.
struct PhoneControl {
    PhoneState (*state)() = nullptr;
    void (*enable)(bool) = nullptr;
    std::string (*code)() = nullptr;
    void (*newCode)() = nullptr;
    bool (*wrongCode)() = nullptr; // The phone connected with another code.
};
}
