#include "UnlockCore.hpp"

#include <cstdint>
#include <cstdio>

namespace unlockcore {

namespace {

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

std::string fnvHex(std::string const& text) {
    // FNV-1a: turns text into a short code
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : text) {
        h ^= c;
        h *= 1099511628211ull;
    }
    char out[24];
    std::snprintf(out, sizeof(out), "%016llx", static_cast<unsigned long long>(h));
    return out;
}

}  // namespace

std::string trimKey(std::string const& s) {
    size_t a = 0, b = s.size();
    while (a < b && isSpace(s[a])) a++;
    while (b > a && isSpace(s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::string normalizeCode(std::string const& s) {
    std::string out;
    for (char c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out += c;
    }
    return out;
}

std::string codeHash(std::string const& code) {
    // stirred a few thousand times so guessing codes is slow
    std::string h = "sketch|discord|" + normalizeCode(code);
    for (int i = 0; i < 4096; i++) h = fnvHex(h + "|" + std::to_string(i));
    return h;
}

bool codeMatches(std::string const& typed, char const* hash) {
    if (!hash || !*hash) return false;
    std::string n = normalizeCode(typed);
    return !n.empty() && codeHash(n) == hash;
}

std::string proofFor(std::string const& key) { return fnvHex("sketch|black-hole|" + key + "|1"); }

bool isUnlocked(char const* key, char const* proof) {
    if (!key || !proof || !*key || !*proof) return false;
    std::string k = trimKey(key);
    return !k.empty() && proofFor(k) == proof;
}

std::string riftDigits(std::string const& s) {
    std::string out;
    for (char ch : s)
        if (ch >= '0' && ch <= '9') out += ch;
    return out;
}

std::string deviceTag(std::string const& raw) {
    if (raw.empty()) return {};
    return fnvHex("sketch|pc|" + raw) + fnvHex(raw + "|pc|sketch");
}

std::string riftProof(std::string const& code, std::string const& device) {
    return fnvHex("sketch|rift|" + riftDigits(code) + "|" + device + "|1");
}

bool riftUnlocked(char const* code, char const* proof, std::string const& device) {
    if (!code || !proof || !*code || !*proof || device.empty()) return false;
    std::string d = riftDigits(code);
    return d.size() == 8 && riftProof(d, device) == proof;
}

}  // namespace unlockcore
