#pragma once
#include <string>
#include <cstdlib>

namespace CloudUtil {

inline bool isNullBody(const std::string& body) {
    size_t start = body.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return true;
    return body.compare(start, 4, "null") == 0;
}

inline bool findValueStart(const std::string& json, const char* key, size_t& pos) {
    std::string needle = std::string("\"") + key + "\"";
    size_t k = json.find(needle);
    if (k == std::string::npos) return false;
    size_t colon = json.find(':', k + needle.size());
    if (colon == std::string::npos) return false;
    size_t v = json.find_first_not_of(" \t\r\n", colon + 1);
    if (v == std::string::npos) return false;
    pos = v;
    return true;
}

inline bool jsonGetString(const std::string& json, const char* key, std::string& out) {
    size_t pos;
    if (!findValueStart(json, key, pos) || json[pos] != '"') return false;
    std::string result;
    for (size_t i = pos + 1; i < json.size(); i++) {
        char c = json[i];
        if (c == '\\' && i + 1 < json.size()) {
            result += json[++i];
        } else if (c == '"') {
            out = result;
            return true;
        } else {
            result += c;
        }
    }
    return false;
}

inline bool jsonGetNumber(const std::string& json, const char* key, long long& out) {
    size_t pos;
    if (!findValueStart(json, key, pos)) return false;
    const char* start = json.c_str() + pos;
    char* end = nullptr;
    long long value = strtoll(start, &end, 10);
    if (end == start) return false;
    out = value;
    return true;
}

// ISO/IEC 27001:2022 A.8.28 Codificacion segura: rechaza comandos antiguos o sin hora valida (anti repeticion).
inline bool commandIsFresh(long long pendingSinceMs, long long nowMs, long long ttlMs) {
    long long age = nowMs - pendingSinceMs;
    return age >= -60000LL && age <= ttlMs;
}

// ISO/IEC 27001:2022 A.8.28 Codificacion segura: escapa comillas y barras para que un nombre no rompa el JSON.
inline std::string jsonEscape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n' || c == '\r') continue;
        out += c;
    }
    return out;
}

}
