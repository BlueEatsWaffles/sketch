#include "Png.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <queue>

// PNG writer with its own small "deflate" squeezer (no zlib needed):
// each row gets the PNG filter that suits it best, then repeats are found
// (LZ77) and everything is packed with Huffman codes made for this picture.
namespace png {

namespace {
uint32_t crcTable[256];
bool crcReady = false;

uint32_t crc(uint8_t const* p, size_t n, uint32_t c = 0xFFFFFFFFu) {
    if (!crcReady) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crcTable[i] = v;
        }
        crcReady = true;
    }
    for (size_t i = 0; i < n; i++) c = crcTable[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}

void be32(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 3; i >= 0; i--) o.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

void chunk(std::vector<uint8_t>& o, char const* type, std::vector<uint8_t> const& data) {
    be32(o, static_cast<uint32_t>(data.size()));
    size_t start = o.size();
    o.insert(o.end(), type, type + 4);
    o.insert(o.end(), data.begin(), data.end());
    be32(o, crc(o.data() + start, o.size() - start) ^ 0xFFFFFFFFu);
}

// --- PNG row filters ---------------------------------------------------------
inline uint8_t paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
    if (pb <= pc) return static_cast<uint8_t>(b);
    return static_cast<uint8_t>(c);
}

// rows of the picture, each starting with its filter number, ready to squeeze
std::vector<uint8_t> filterRows(uint8_t const* rgb, int w, int h, bool bottomUp) {
    size_t row = static_cast<size_t>(w) * 3;
    std::vector<uint8_t> out;
    out.reserve((row + 1) * static_cast<size_t>(h));
    std::vector<uint8_t> zero(row, 0), cand(row);
    std::vector<uint8_t> bestRow(row);
    for (int y = 0; y < h; y++) {
        uint8_t const* cur = rgb + static_cast<size_t>(bottomUp ? (h - 1 - y) : y) * row;
        uint8_t const* up = y ? rgb + static_cast<size_t>(bottomUp ? (h - y) : (y - 1)) * row : zero.data();
        int bestType = 0;
        long long bestScore = -1;
        for (int type = 0; type < 5; type++) {
            long long score = 0;
            for (size_t i = 0; i < row; i++) {
                int a = i >= 3 ? cur[i - 3] : 0;
                int b = up[i];
                int c = i >= 3 ? up[i - 3] : 0;
                int x = cur[i];
                uint8_t v = 0;
                switch (type) {
                    case 0: v = static_cast<uint8_t>(x); break;
                    case 1: v = static_cast<uint8_t>(x - a); break;
                    case 2: v = static_cast<uint8_t>(x - b); break;
                    case 3: v = static_cast<uint8_t>(x - ((a + b) >> 1)); break;
                    default: v = static_cast<uint8_t>(x - paeth(a, b, c)); break;
                }
                cand[i] = v;
                score += v < 128 ? v : 256 - v;  // small numbers squeeze best
            }
            if (bestScore < 0 || score < bestScore) {
                bestScore = score;
                bestType = type;
                bestRow.swap(cand);
            }
        }
        out.push_back(static_cast<uint8_t>(bestType));
        out.insert(out.end(), bestRow.begin(), bestRow.end());
    }
    return out;
}

// --- deflate -----------------------------------------------------------------
struct Bits {
    std::vector<uint8_t>& out;
    uint32_t acc = 0;
    int n = 0;
    explicit Bits(std::vector<uint8_t>& o) : out(o) {}
    void put(uint32_t v, int count) {  // least significant bit first
        acc |= v << n;
        n += count;
        while (n >= 8) {
            out.push_back(static_cast<uint8_t>(acc & 0xFF));
            acc >>= 8;
            n -= 8;
        }
    }
    void putRev(uint32_t code, int len) {  // Huffman codes go most significant bit first
        uint32_t r = 0;
        for (int i = 0; i < len; i++) r |= ((code >> i) & 1u) << (len - 1 - i);
        put(r, len);
    }
    void flush() {
        if (n > 0) out.push_back(static_cast<uint8_t>(acc & 0xFF));
        acc = 0;
        n = 0;
    }
};

constexpr int kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr int kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr int kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr int kClOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

int lenSym(int len) {
    int i = 28;
    while (i > 0 && kLenBase[i] > len) i--;
    if (len == 258) i = 28;
    else if (i == 28) i = 27;
    return i;
}
int distSym(int d) {
    int i = 29;
    while (i > 0 && kDistBase[i] > d) i--;
    return i;
}

// Huffman code lengths for these counts, none longer than maxLen
std::vector<uint8_t> codeLengths(std::vector<uint32_t> freq, int maxLen) {
    size_t n = freq.size();
    std::vector<uint8_t> len(n, 0);
    for (;;) {
        std::vector<size_t> used;
        for (size_t i = 0; i < n; i++)
            if (freq[i]) used.push_back(i);
        std::fill(len.begin(), len.end(), 0);
        if (used.empty()) return len;
        if (used.size() == 1) {
            len[used[0]] = 1;
            return len;
        }
        // build the tree: nodes 0..n-1 are symbols, then the joined ones
        struct Node {
            uint64_t w;
            int id;
        };
        auto cmp = [](Node const& a, Node const& b) { return a.w > b.w || (a.w == b.w && a.id > b.id); };
        std::priority_queue<Node, std::vector<Node>, decltype(cmp)> pq(cmp);
        std::vector<int> parent(n + used.size(), -1);
        for (size_t i : used) pq.push(Node{freq[i], static_cast<int>(i)});
        int next = static_cast<int>(n);
        while (pq.size() > 1) {
            Node a = pq.top();
            pq.pop();
            Node b = pq.top();
            pq.pop();
            parent[static_cast<size_t>(a.id)] = next;
            parent[static_cast<size_t>(b.id)] = next;
            pq.push(Node{a.w + b.w, next});
            next++;
        }
        int worst = 0;
        for (size_t i : used) {
            int d = 0;
            for (int p = parent[i]; p >= 0; p = parent[static_cast<size_t>(p)]) d++;
            len[i] = static_cast<uint8_t>(d);
            worst = std::max(worst, d);
        }
        if (worst <= maxLen) return len;
        for (auto& f : freq)
            if (f) f = (f + 1) / 2;  // flatten the counts and try again
    }
}

// canonical codes from lengths (RFC 1951, 3.2.2)
std::vector<uint32_t> makeCodes(std::vector<uint8_t> const& len) {
    int maxBits = 0;
    for (uint8_t l : len) maxBits = std::max<int>(maxBits, l);
    std::vector<uint32_t> blCount(static_cast<size_t>(maxBits) + 1, 0), nextCode(static_cast<size_t>(maxBits) + 2, 0);
    for (uint8_t l : len)
        if (l) blCount[l]++;
    uint32_t code = 0;
    for (int bits = 1; bits <= maxBits; bits++) {
        code = (code + blCount[static_cast<size_t>(bits) - 1]) << 1;
        nextCode[static_cast<size_t>(bits)] = code;
    }
    std::vector<uint32_t> codes(len.size(), 0);
    for (size_t i = 0; i < len.size(); i++)
        if (len[i]) codes[i] = nextCode[len[i]]++;
    return codes;
}

struct Token {
    uint16_t lenOrLit;  // < 256 literal, else match length (+256 offset not used)
    uint16_t dist;      // 0 = literal
};

void writeBlock(Bits& bits, std::vector<Token> const& toks, bool last) {
    std::vector<uint32_t> lf(286, 0), df(30, 0);
    for (auto const& t : toks) {
        if (t.dist == 0) lf[t.lenOrLit]++;
        else {
            lf[static_cast<size_t>(257 + lenSym(t.lenOrLit))]++;
            df[static_cast<size_t>(distSym(t.dist))]++;
        }
    }
    lf[256] = 1;  // end of block
    bool anyDist = false;
    for (auto f : df) anyDist = anyDist || f;
    if (!anyDist) df[0] = 1;  // the format wants at least one distance code
    auto ll = codeLengths(lf, 15), dl = codeLengths(df, 15);
    // count how many we need to send
    int hlit = 286;
    while (hlit > 257 && ll[static_cast<size_t>(hlit) - 1] == 0) hlit--;
    int hdist = 30;
    while (hdist > 1 && dl[static_cast<size_t>(hdist) - 1] == 0) hdist--;
    std::vector<uint8_t> all(ll.begin(), ll.begin() + hlit);
    all.insert(all.end(), dl.begin(), dl.begin() + hdist);
    // run-length the lengths (16 = repeat last, 17/18 = runs of zeros)
    struct Cl {
        uint8_t sym, extra;
    };
    std::vector<Cl> cl;
    for (size_t i = 0; i < all.size();) {
        uint8_t v = all[i];
        size_t run = 1;
        while (i + run < all.size() && all[i + run] == v) run++;
        if (v == 0 && run >= 3) {
            size_t r = run;
            while (r >= 3) {
                size_t take = std::min<size_t>(r, 138);
                if (take >= 11) cl.push_back(Cl{18, static_cast<uint8_t>(take - 11)});
                else cl.push_back(Cl{17, static_cast<uint8_t>(take - 3)});
                r -= take;
            }
            for (; r > 0; r--) cl.push_back(Cl{0, 0});
        } else if (v != 0 && run >= 4) {
            cl.push_back(Cl{v, 0});
            size_t r = run - 1;
            while (r >= 3) {
                size_t take = std::min<size_t>(r, 6);
                cl.push_back(Cl{16, static_cast<uint8_t>(take - 3)});
                r -= take;
            }
            for (; r > 0; r--) cl.push_back(Cl{v, 0});
        } else {
            for (size_t k = 0; k < run; k++) cl.push_back(Cl{v, 0});
        }
        i += run;
    }
    std::vector<uint32_t> cf(19, 0);
    for (auto const& c : cl) cf[c.sym]++;
    int usedCl = 0;
    for (auto f : cf) usedCl += f ? 1 : 0;
    if (usedCl < 2) cf[cf[0] ? 18 : 0] = 1;  // this code must have at least two entries to be complete
    auto cll = codeLengths(cf, 7);
    auto clc = makeCodes(cll);
    int hclen = 19;
    while (hclen > 4 && cll[static_cast<size_t>(kClOrder[hclen - 1])] == 0) hclen--;

    bits.put(last ? 1u : 0u, 1);
    bits.put(2u, 2);  // made-for-this-block Huffman codes
    bits.put(static_cast<uint32_t>(hlit - 257), 5);
    bits.put(static_cast<uint32_t>(hdist - 1), 5);
    bits.put(static_cast<uint32_t>(hclen - 4), 4);
    for (int i = 0; i < hclen; i++) bits.put(cll[static_cast<size_t>(kClOrder[i])], 3);
    for (auto const& c : cl) {
        bits.putRev(clc[c.sym], cll[c.sym]);
        if (c.sym == 16) bits.put(c.extra, 2);
        else if (c.sym == 17) bits.put(c.extra, 3);
        else if (c.sym == 18) bits.put(c.extra, 7);
    }
    auto lc = makeCodes(ll), dc = makeCodes(dl);
    for (auto const& t : toks) {
        if (t.dist == 0) {
            bits.putRev(lc[t.lenOrLit], ll[t.lenOrLit]);
            continue;
        }
        int ls = lenSym(t.lenOrLit);
        size_t lsym = static_cast<size_t>(257 + ls);
        bits.putRev(lc[lsym], ll[lsym]);
        if (kLenExtra[ls]) bits.put(static_cast<uint32_t>(t.lenOrLit - kLenBase[ls]), kLenExtra[ls]);
        int ds = distSym(t.dist);
        bits.putRev(dc[static_cast<size_t>(ds)], dl[static_cast<size_t>(ds)]);
        if (kDistExtra[ds]) bits.put(static_cast<uint32_t>(t.dist - kDistBase[ds]), kDistExtra[ds]);
    }
    bits.putRev(lc[256], ll[256]);
}

void deflate(std::vector<uint8_t> const& in, std::vector<uint8_t>& out) {
    constexpr int kWindow = 32768;
    constexpr int kHashBits = 15;
    constexpr size_t kHashSize = size_t(1) << kHashBits;
    constexpr int kChain = 24;          // how hard to look for repeats
    constexpr size_t kBlockTokens = 1u << 16;
    size_t n = in.size();
    std::vector<int32_t> head(kHashSize, -1);
    std::vector<int32_t> prev(kWindow, -1);
    auto hashAt = [&](size_t i) -> uint32_t {
        uint32_t v = (static_cast<uint32_t>(in[i]) << 16) | (static_cast<uint32_t>(in[i + 1]) << 8) | in[i + 2];
        return (v * 2654435761u) >> (32 - kHashBits);
    };
    auto insert = [&](size_t i) {
        if (i + 2 >= n) return;
        uint32_t h = hashAt(i);
        prev[i & (kWindow - 1)] = head[h];
        head[h] = static_cast<int32_t>(i);
    };
    Bits bits(out);
    std::vector<Token> toks;
    toks.reserve(kBlockTokens + 8);
    size_t i = 0;
    while (i < n) {
        int bestLen = 0, bestDist = 0;
        if (i + 2 < n) {
            uint32_t h = hashAt(i);
            int32_t cand = head[h];
            int tries = kChain;
            size_t maxLen = std::min<size_t>(258, n - i);
            while (cand >= 0 && tries-- > 0) {
                size_t c = static_cast<size_t>(cand);
                if (i - c > static_cast<size_t>(kWindow - 1)) break;
                if (in[c + static_cast<size_t>(bestLen)] == in[i + static_cast<size_t>(bestLen)] && in[c] == in[i]) {
                    size_t l = 0;
                    while (l < maxLen && in[c + l] == in[i + l]) l++;
                    if (static_cast<int>(l) > bestLen) {
                        bestLen = static_cast<int>(l);
                        bestDist = static_cast<int>(i - c);
                        if (l == maxLen) break;
                    }
                }
                int32_t p = prev[c & (kWindow - 1)];
                if (p >= cand) break;  // (that slot was reused by a newer spot)
                cand = p;
            }
        }
        if (bestLen >= 3) {
            toks.push_back(Token{static_cast<uint16_t>(bestLen), static_cast<uint16_t>(bestDist)});
            for (int k = 0; k < bestLen; k++) insert(i + static_cast<size_t>(k));
            i += static_cast<size_t>(bestLen);
        } else {
            toks.push_back(Token{in[i], 0});
            insert(i);
            i++;
        }
        if (toks.size() >= kBlockTokens) {
            writeBlock(bits, toks, false);
            toks.clear();
        }
    }
    writeBlock(bits, toks, true);
    bits.flush();
}
}  // namespace

std::vector<uint8_t> encodeRgb(uint8_t const* rgb, int w, int h, bool bottomUp) {
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<uint8_t> ihdr;
    be32(ihdr, static_cast<uint32_t>(w));
    be32(ihdr, static_cast<uint32_t>(h));
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8-bit RGB
    chunk(out, "IHDR", ihdr);

    std::vector<uint8_t> raw = filterRows(rgb, w, h, bottomUp);
    std::vector<uint8_t> z = {0x78, 0x5E};  // zlib header (default window, "fast" level hint)
    z.reserve(raw.size() / 3 + 64);
    deflate(raw, z);
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw.size();) {  // Adler-32, in pieces so the sums don't overflow
        size_t end = std::min(raw.size(), i + 5552);
        for (; i < end; i++) {
            a += raw[i];
            b += a;
        }
        a %= 65521u;
        b %= 65521u;
    }
    be32(z, (b << 16) | a);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    return out;
}

}  // namespace png
