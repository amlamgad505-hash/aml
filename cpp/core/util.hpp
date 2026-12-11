// =====================================================================
//  util.hpp — small helpers the C++ core needs for the web surface:
//  base64 (post images / profile pictures travel as data URLs) and
//  email validation. No application logic lives here.
// =====================================================================
#pragma once

#include "prelude.hpp"

#include <string>

namespace socialy {

inline const char* b64Table() {
    return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
}

inline std::string base64Encode(const std::string& in) {
    const char* T = b64Table();
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < in.size()) {
        unsigned int n = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8) |
                         (unsigned char)in[i + 2];
        out += T[(n >> 18) & 63];
        out += T[(n >> 12) & 63];
        out += T[(n >> 6) & 63];
        out += T[n & 63];
        i += 3;
    }
    if (i + 1 == in.size()) {
        unsigned int n = ((unsigned char)in[i] << 16);
        out += T[(n >> 18) & 63];
        out += T[(n >> 12) & 63];
        out += "==";
    } else if (i + 2 == in.size()) {
        unsigned int n = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8);
        out += T[(n >> 18) & 63];
        out += T[(n >> 12) & 63];
        out += T[(n >> 6) & 63];
        out += '=';
    }
    return out;
}

inline bool base64Decode(const std::string& in, std::string& out) {
    out.clear();
    if (in.empty()) return false;
    const std::string T = b64Table();
    int buf = 0, bits = 0;
    for (size_t i = 0; i < in.size(); i++) {
        char c = in[i];
        if (c == '=' ) break;
        if (c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
        size_t v = T.find(c);
        if (v == std::string::npos) return false;
        buf = (buf << 6) | (int)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += (char)((buf >> bits) & 0xFF);
        }
    }
    return !out.empty();
}

// "data:image/png;base64,AAAA" -> ("image/png", "AAAA")
inline bool splitDataUrl(const std::string& url, std::string& mime, std::string& b64) {
    if (url.size() < 24) return false;
    if (url.compare(0, 5, "data:") != 0) return false;
    size_t semi = url.find(";base64,");
    if (semi == std::string::npos) return false;
    mime = url.substr(5, semi - 5);
    b64 = url.substr(semi + 8);
    if (mime != "image/png" && mime != "image/jpeg" && mime != "image/webp" &&
        mime != "image/gif")
        return false;
    return !b64.empty() && b64.size() <= 4000000;
}

}  // namespace socialy
