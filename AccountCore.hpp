#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
//  The plain parts of sketch accounts (no game code, so they can be tested):
//  password scrambling, reading the server's answers, name rules.
// ---------------------------------------------------------------------------
namespace accountcore {

// --- scrambling
std::string sha256Hex(std::string const& data);
std::string hmacSha256Hex(std::string const& key, std::string const& data);
std::string pbkdf2Hex(std::string const& password, std::string const& salt, int rounds);  // PBKDF2-HMAC-SHA256, 32 bytes
// What sketch sends instead of your password (100,000 rounds, so a stolen copy is slow to guess).
std::string passwordPre(std::string const& name, std::string const& password);

// --- rules (the server checks these too)
bool validName(std::string const& name);      // 3-20 letters, numbers, _ . -
bool validPassword(std::string const& pass);  // 6-64 characters
std::string lower(std::string s);

// --- roles: None = not logged in / no Discord / not in the server
enum Role { None = 0, Sketcher = 1, Moderator = 2, Creator = 3 };
Role roleFromString(std::string const& s);
char const* roleName(Role r);
// saved next to the role, so a role typed into the file by hand doesn't count
std::string roleProof(int role, std::string const& name, std::string const& token);

// --- a tiny JSON reader (enough for the server's answers and mod.json)
struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<Json> arr;
    std::map<std::string, Json> obj;

    Json const& operator[](char const* key) const;  // missing -> a Null
    Json const& at(size_t i) const;                 // array item, missing -> a Null
    bool isTrue() const { return kind == Bool && b; }
    std::string text(std::string const& fallback = "") const { return kind == String ? str : fallback; }
    double number(double fallback = 0.0) const { return kind == Number ? num : fallback; }
    size_t size() const { return kind == Array ? arr.size() : 0; }
};
bool parseJson(std::string const& src, Json& out);  // false = not valid JSON
std::string jsonEscape(std::string const& s);       // "a\"b" (with the quotes)

}  // namespace accountcore
