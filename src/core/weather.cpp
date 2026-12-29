#include "pda/weather.h"
#include <algorithm>
namespace pda {
std::string printable(const std::string &text);
namespace {
constexpr size_t maxHours = 48, maxDays = 10;
constexpr int64_t freshSeconds = 3600;
int limit(int64_t value, int low, int high) { return int(std::max<int64_t>(low, std::min<int64_t>(high, value))); }
int degrees(int64_t value) { return limit(value, -99, 99); }
}
bool Forecast::read(const json::Value &m) {
    if (!m.has("temp") || !m.has("at") || !m.has("days")) return false;
    Forecast f; f.valid = true; f.at = m.integer("at"); f.place = printable(m.text("loc"));
    f.temp = degrees(m.integer("temp")); f.feels = degrees(m.integer("feels", f.temp)); f.code = limit(m.integer("code"), 0, 9999);
    f.humidity = limit(m.integer("hum"), 0, 100); f.wind = limit(m.integer("wind"), 0, 999); f.direction = limit(m.integer("dir"), 0, 360);
    for (const auto &x : m["hours"].items) {
        if (x.size() < 4 || f.hours.size() == maxHours) break;
        Hour h; h.at = x.at(0).integer(); h.temp = degrees(x.at(1).integer()); h.code = limit(x.at(2).integer(), 0, 9999); h.rain = limit(x.at(3).integer(), 0, 100);
        if (f.hours.empty() || h.at > f.hours.back().at) f.hours.push_back(h);
    }
    for (const auto &x : m["days"].items) {
        if (x.size() < 8 || f.days.size() == maxDays) break;
        Day d; d.noon = x.at(0).integer(); d.high = degrees(x.at(1).integer()); d.low = degrees(x.at(2).integer()); d.code = limit(x.at(3).integer(), 0, 9999);
        d.rain = limit(x.at(4).integer(), 0, 100); d.sunrise = x.at(5).integer(); d.sunset = x.at(6).integer(); d.uv = limit(x.at(7).integer(), 0, 20);
        if (f.days.empty() || d.noon > f.days.back().noon) f.days.push_back(d);
    }
    if (f.days.empty()) return false;
    *this = f; return true;
}
std::string Forecast::encode() const {
    if (!valid) return "";
    auto row = [](std::initializer_list<int64_t> values) {
        std::string out = "["; for (const auto v : values) out += (out.size() > 1 ? "," : "") + std::to_string((long long)v);
        return out + "]";
    };
    std::string h = "[", d = "[";
    for (const auto &x : hours) h += (h.size() > 1 ? "," : "") + row({x.at, x.temp, x.code, x.rain});
    for (const auto &x : days) d += (d.size() > 1 ? "," : "") + row({x.noon, x.high, x.low, x.code, x.rain, x.sunrise, x.sunset, x.uv});
    return json::Object().put("t", "forecast").put("at", at).put("loc", place).put("temp", temp).put("feels", feels).put("code", code)
        .put("hum", humidity).put("wind", wind).put("dir", direction).raw("hours", h + "]").raw("days", d + "]").str();
}
bool Forecast::now(int64_t utc, Now &out) const {
    if (!valid) return false;
    if (utc < at + freshSeconds) { out.temp = temp; out.code = code; out.measured = true; return true; }
    for (const auto &h : hours) if (utc >= h.at && utc < h.at + 3600) { out.temp = h.temp; out.code = h.code; out.measured = false; return true; }
    return false;
}
const Forecast::Day *Forecast::day(uint32_t key, int offset) const {
    for (const auto &d : days) if (dateKey(fromUtc(d.noon, offset)) == key) return &d;
    return nullptr;
}
bool Forecast::night(int64_t time, int offset) const {
    const auto local = fromUtc(time, offset); const auto *d = day(dateKey(local), offset);
    if (d && d->sunrise && d->sunset) return time < d->sunrise || time >= d->sunset;
    return local.hour < 6 || local.hour >= 18;
}
int Forecast::rainAhead(int64_t utc, int offset) const {
    const auto today = dateKey(fromUtc(utc, offset)); int most = -1;
    for (const auto &h : hours) if (h.at + 3600 > utc && dateKey(fromUtc(h.at, offset)) == today) most = std::max(most, h.rain);
    if (most < 0) { const auto *d = day(today, offset); if (d) most = d->rain; }
    return most;
}
// OpenWeatherMap codes, the ones the phone uses for every provider.
WeatherIcon weatherIcon(int code, bool night) {
    if (code >= 200 && code < 300) return WeatherIcon::Storm;
    if (code >= 300 && code < 600) return WeatherIcon::Rain;
    if (code >= 600 && code < 700) return WeatherIcon::Snow;
    if (code >= 700 && code < 800) return WeatherIcon::Fog;
    if (code == 800) return night ? WeatherIcon::Moon : WeatherIcon::Sun;
    if (code == 801 || code == 802) return night ? WeatherIcon::PartlyNight : WeatherIcon::PartlyDay;
    return WeatherIcon::Cloud;
}
const char *weatherText(int code) {
    if (code >= 200 && code < 300) return "Tempestade";
    if (code >= 300 && code < 400) return "Garoa";
    if (code == 500) return "Chuva fraca";
    if (code == 501) return "Chuva";
    if (code == 511) return "Chuva congelante";
    if (code > 501 && code < 511) return "Chuva forte";
    if (code >= 520 && code < 600) return "Pancadas de chuva";
    if (code >= 600 && code < 700) return "Neve";
    if (code >= 700 && code < 800) return "Neblina";
    if (code == 800) return "Céu limpo";
    if (code == 801) return "Poucas nuvens";
    if (code == 802) return "Parcialmente nublado";
    if (code == 803 || code == 804) return "Nublado";
    return "Sem descrição";
}
const char *windName(int degrees) {
    static const char *const names[] = {"N", "NE", "L", "SE", "S", "SO", "O", "NO"};
    return names[((degrees % 360 + 360) % 360 * 2 + 45) / 90 % 8];
}
}
