#pragma once
#include "pda/json.h"
#include "pda/datetime.h"
namespace pda {
// The forecast the phone sends: now, the next hours and the next days, in Celsius.
// It goes on useful without the phone, so the current reading ages into the hours.
struct Forecast {
    struct Hour { int64_t at = 0; int temp = 0, code = 0, rain = 0; };
    struct Day { int64_t noon = 0; int high = 0, low = 0, code = 0, rain = 0; int64_t sunrise = 0, sunset = 0; int uv = 0; };
    struct Now { int temp = 0, code = 0; bool measured = true; }; // Not measured: taken from the hours.
    bool valid = false;
    int64_t at = 0;
    std::string place;
    int temp = 0, feels = 0, code = 0, humidity = 0, wind = 0, direction = 0;
    std::vector<Hour> hours; std::vector<Day> days;
    bool read(const json::Value &m); // Unchanged when the message is not a whole forecast.
    std::string encode() const;      // The same message, to be kept.
    bool now(int64_t utc, Now &out) const; // False when everything in it is past.
    const Day *day(uint32_t key, int offsetMinutes) const;
    bool night(int64_t at, int offsetMinutes) const;
    // Highest chance of rain in the hours left of today.
    int rainAhead(int64_t utc, int offsetMinutes) const;
};
enum class WeatherIcon : uint8_t { Sun, Moon, PartlyDay, PartlyNight, Cloud, Rain, Storm, Snow, Fog };
WeatherIcon weatherIcon(int code, bool night);
const char *weatherText(int code);
const char *windName(int degrees);
}
