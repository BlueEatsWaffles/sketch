#pragma once
#include <string>

// ---------------------------------------------------------------------------
//  The plain parts of the Black Hole unlock (no game code, so they can be tested).
// ---------------------------------------------------------------------------
namespace unlockcore {

std::string trimKey(std::string const& s);           // drop spaces / new lines around a pasted code
std::string normalizeCode(std::string const& s);     // "ab-12 cd" -> "AB12CD" (only letters + numbers)
std::string codeHash(std::string const& code);       // a scrambled form of the code (the real code is never in the source)
bool codeMatches(std::string const& typed, char const* hash);
std::string proofFor(std::string const& key);        // saved next to the code once it was right
bool isUnlocked(char const* key, char const* proof);

// Dimension Rift: an 8-digit code from a ticket in #support, checked by the Number Generator server.
std::string riftDigits(std::string const& s);         // "1234 5678" -> "12345678" (only numbers)
std::string deviceTag(std::string const& raw);        // this PC's id, scrambled (the real id never leaves the PC)
std::string riftProof(std::string const& code, std::string const& device);  // saved once the server said yes
bool riftUnlocked(char const* code, char const* proof, std::string const& device);

}  // namespace unlockcore
