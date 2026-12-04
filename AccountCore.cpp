#include "AccountCore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace accountcore {

namespace {

// ---------------------------------------------------------------- SHA-256
struct Sha256 {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t buf[64] = {};
    size_t used = 0;
    uint64_t total = 0;

    static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void block(uint8_t const* p) {
        static uint32_t const K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
            0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
            0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
            0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
            0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t(p[i * 4]) << 24) | (uint32_t(p[i * 4 + 1]) << 16) | (uint32_t(p[i * 4 + 2]) << 8) | uint32_t(p[i * 4 + 3]);
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            hh = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
        h[5] += f;
        h[6] += g;
        h[7] += hh;
    }

    void add(uint8_t const* p, size_t n) {
        total += n;
        while (n > 0) {
            size_t take = std::min(n, size_t(64) - used);
            std::memcpy(buf + used, p, take);
            used += take;
            p += take;
            n -= take;
            if (used == 64) {
                block(buf);
                used = 0;
            }
        }
    }

    void finish(uint8_t out[32]) {
        uint64_t bits = total * 8;
        uint8_t one = 0x80, zero = 0;
        add(&one, 1);
        while (used != 56) add(&zero, 1);
        uint8_t len[8];
        for (int i = 0; i < 8; i++) len[i] = uint8_t(bits >> (56 - 8 * i));
        add(len, 8);
        for (int i = 0; i < 8; i++) {
            out[i * 4] = uint8_t(h[i] >> 24);
            out[i * 4 + 1] = uint8_t(h[i] >> 16);
            out[i * 4 + 2] = uint8_t(h[i] >> 8);
            out[i * 4 + 3] = uint8_t(h[i]);
        }
    }
};

void sha256(uint8_t const* p, size_t n, uint8_t out[32]) {
    Sha256 s;
    s.add(p, n);
    s.finish(out);
}

// HMAC-SHA256 with the key already padded into ipad/opad states (so PBKDF2 doesn't redo it every round)
struct Hmac {
    Sha256 inner, outer;
    explicit Hmac(std::string const& key) {
        uint8_t k[64] = {};
        if (key.size() > 64) sha256(reinterpret_cast<uint8_t const*>(key.data()), key.size(), k);
        else std::memcpy(k, key.data(), key.size());
        uint8_t ip[64], op[64];
        for (int i = 0; i < 64; i++) {
            ip[i] = k[i] ^ 0x36;
            op[i] = k[i] ^ 0x5c;
        }
        inner.add(ip, 64);
        outer.add(op, 64);
    }
    void mac(uint8_t const* p, size_t n, uint8_t out[32]) const {
        Sha256 a = inner;
        a.add(p, n);
        uint8_t mid[32];
        a.finish(mid);
        Sha256 b = outer;
        b.add(mid, 32);
        b.finish(out);
    }
};

std::string hexOf(uint8_t const* p, size_t n) {
    static char const* d = "0123456789abcdef";
    std::string s;
    s.reserve(n * 2);
    for (size_t i = 0; i < n; i++) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

}  // namespace

std::string sha256Hex(std::string const& data) {
    uint8_t out[32];
    sha256(reinterpret_cast<uint8_t const*>(data.data()), data.size(), out);
    return hexOf(out, 32);
}

std::string hmacSha256Hex(std::string const& key, std::string const& data) {
    uint8_t out[32];
    Hmac(key).mac(reinterpret_cast<uint8_t const*>(data.data()), data.size(), out);
    return hexOf(out, 32);
}

std::string pbkdf2Hex(std::string const& password, std::string const& salt, int rounds) {
    Hmac h(password);
    std::string first = salt;
    first += std::string("\0\0\0\1", 4);  // block number 1 (32 bytes is one block)
    uint8_t u[32], t[32];
    h.mac(reinterpret_cast<uint8_t const*>(first.data()), first.size(), u);
    std::memcpy(t, u, 32);
    for (int i = 1; i < rounds; i++) {
        h.mac(u, 32, u);
        for (int j = 0; j < 32; j++) t[j] ^= u[j];
    }
    return hexOf(t, 32);
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

std::string passwordPre(std::string const& name, std::string const& password) {
    return pbkdf2Hex(password, "sketch|" + lower(name), 100000);
}

bool validName(std::string const& name) {
    if (name.size() < 3 || name.size() > 20) return false;
    for (char c : name) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool validPassword(std::string const& pass) { return pass.size() >= 6 && pass.size() <= 64; }

Role roleFromString(std::string const& s) {
    if (s == "creator") return Creator;
    if (s == "moderator") return Moderator;
    if (s == "sketcher") return Sketcher;
    return None;
}

char const* roleName(Role r) {
    switch (r) {
        case Creator: return "Creator";
        case Moderator: return "Moderator";
        case Sketcher: return "Sketcher";
        default: return "None";
    }
}

std::string roleProof(int role, std::string const& name, std::string const& token) {
    return hmacSha256Hex("sketch|role|" + token, std::to_string(role) + "|" + lower(name)).substr(0, 24);
}

// ---------------------------------------------------------------- JSON
namespace {

Json const& nullJson() {
    static Json const n;
    return n;
}

struct Parser {
    char const* p;
    char const* e;
    int depth = 0;

    void ws() {
        while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    }
    bool lit(char const* s) {
        size_t n = std::strlen(s);
        if (static_cast<size_t>(e - p) < n || std::strncmp(p, s, n) != 0) return false;
        p += n;
        return true;
    }
    static void utf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    bool hex4(uint32_t& v) {
        if (e - p < 4) return false;
        v = 0;
        for (int i = 0; i < 4; i++) {
            char c = *p++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool string(std::string& out) {
        if (p >= e || *p != '"') return false;
        p++;
        while (p < e && *p != '"') {
            char c = *p++;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (p >= e) return false;
            char x = *p++;
            switch (x) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                        p += 2;
                        uint32_t lo;
                        if (!hex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        if (p >= e) return false;
        p++;
        return true;
    }
    bool value(Json& v) {
        if (++depth > 64) return false;
        ws();
        if (p >= e) return false;
        bool ok = true;
        if (*p == '{') {
            v.kind = Json::Object;
            p++;
            ws();
            if (p < e && *p == '}') {
                p++;
            } else {
                for (;;) {
                    ws();
                    std::string k;
                    if (!string(k)) return false;
                    ws();
                    if (p >= e || *p != ':') return false;
                    p++;
                    Json child;
                    if (!value(child)) return false;
                    v.obj[k] = std::move(child);
                    ws();
                    if (p < e && *p == ',') {
                        p++;
                        continue;
                    }
                    if (p < e && *p == '}') {
                        p++;
                        break;
                    }
                    return false;
                }
            }
        } else if (*p == '[') {
            v.kind = Json::Array;
            p++;
            ws();
            if (p < e && *p == ']') {
                p++;
            } else {
                for (;;) {
                    Json child;
                    if (!value(child)) return false;
                    v.arr.push_back(std::move(child));
                    ws();
                    if (p < e && *p == ',') {
                        p++;
                        continue;
                    }
                    if (p < e && *p == ']') {
                        p++;
                        break;
                    }
                    return false;
                }
            }
        } else if (*p == '"') {
            v.kind = Json::String;
            ok = string(v.str);
        } else if (lit("true")) {
            v.kind = Json::Bool;
            v.b = true;
        } else if (lit("false")) {
            v.kind = Json::Bool;
        } else if (lit("null")) {
            v.kind = Json::Null;
        } else {
            char const* s = p;
            if (p < e && (*p == '-' || *p == '+')) p++;
            while (p < e && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' || *p == '-' || *p == '+')) p++;
            if (p == s) return false;
            v.kind = Json::Number;
            v.num = std::strtod(std::string(s, p).c_str(), nullptr);
        }
        depth--;
        return ok;
    }
};

}  // namespace

Json const& Json::operator[](char const* key) const {
    if (kind != Object) return nullJson();
    auto it = obj.find(key);
    return it == obj.end() ? nullJson() : it->second;
}

Json const& Json::at(size_t i) const {
    if (kind != Array || i >= arr.size()) return nullJson();
    return arr[i];
}

bool parseJson(std::string const& src, Json& out) {
    out = Json{};
    Parser ps{src.data(), src.data() + src.size()};
    if (!ps.value(out)) {
        out = Json{};
        return false;
    }
    ps.ws();
    if (ps.p != ps.e) {
        out = Json{};
        return false;
    }
    return true;
}

std::string jsonEscape(std::string const& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof(b), "\\u%04x", c);
                    o += b;
                } else {
                    o += static_cast<char>(c);
                }
        }
    }
    return o + "\"";
}

}  // namespace accountcore
