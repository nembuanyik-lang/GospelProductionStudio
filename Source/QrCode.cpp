#include "QrCode.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace QrCode
{
namespace
{
    // Level M, versions 1..10
    const int eccPerBlock[11] = { 0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26 };
    const int numBlocks[11]   = { 0,  1,  1,  1,  2,  2,  4,  4,  4,  5,  5 };

    int rawModules (int ver)
    {
        int result = (16 * ver + 128) * ver + 64;
        if (ver >= 2)
        {
            const int numAlign = ver / 7 + 2;
            result -= (25 * numAlign - 10) * numAlign - 55;
            if (ver >= 7) result -= 36;
        }
        return result;
    }

    int dataCodewords (int ver)  { return rawModules (ver) / 8 - eccPerBlock[ver] * numBlocks[ver]; }

    uint8_t gfMul (uint8_t x, uint8_t y)
    {
        int z = 0;
        for (int i = 7; i >= 0; --i)
        {
            z = (z << 1) ^ ((z >> 7) * 0x11D);
            z ^= ((y >> i) & 1) * x;
        }
        return (uint8_t) z;
    }

    std::vector<uint8_t> rsDivisor (int degree)
    {
        std::vector<uint8_t> result ((size_t) degree, 0);
        result.back() = 1;
        uint8_t root = 1;
        for (int i = 0; i < degree; ++i)
        {
            for (size_t j = 0; j < result.size(); ++j)
            {
                result[j] = gfMul (result[j], root);
                if (j + 1 < result.size()) result[j] ^= result[j + 1];
            }
            root = gfMul (root, 0x02);
        }
        return result;
    }

    std::vector<uint8_t> rsRemainder (const std::vector<uint8_t>& data, const std::vector<uint8_t>& divisor)
    {
        std::vector<uint8_t> result (divisor.size(), 0);
        for (auto b : data)
        {
            const uint8_t factor = b ^ result[0];
            result.erase (result.begin());
            result.push_back (0);
            for (size_t i = 0; i < result.size(); ++i)
                result[i] ^= gfMul (divisor[i], factor);
        }
        return result;
    }

    struct Grid
    {
        int size;
        std::vector<std::vector<bool>> dark, func;
        explicit Grid (int s) : size (s), dark ((size_t) s, std::vector<bool> ((size_t) s)), func ((size_t) s, std::vector<bool> ((size_t) s)) {}
        void set (int x, int y, bool d) { dark[(size_t) y][(size_t) x] = d; func[(size_t) y][(size_t) x] = true; }
    };

    std::vector<int> alignmentPositions (int ver)
    {
        if (ver == 1) return {};
        const int numAlign = ver / 7 + 2;
        const int step = (ver * 4 + numAlign * 2 + 1) / (numAlign * 2 - 2) * 2;
        std::vector<int> result ((size_t) numAlign);
        result[0] = 6;
        for (int i = numAlign - 1, pos = ver * 4 + 10; i >= 1; --i, pos -= step)
            result[(size_t) i] = pos;
        return result;
    }

    void drawFormat (Grid& g, int mask)
    {
        const int data = (0 << 3) | mask;          // level M = 0
        int rem = data;
        for (int i = 0; i < 10; ++i) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
        const int bits = ((data << 10) | rem) ^ 0x5412;
        auto bit = [bits] (int i) { return ((bits >> i) & 1) != 0; };
        for (int i = 0; i <= 5; ++i) g.set (8, i, bit (i));
        g.set (8, 7, bit (6));
        g.set (8, 8, bit (7));
        g.set (7, 8, bit (8));
        for (int i = 9; i < 15; ++i) g.set (14 - i, 8, bit (i));
        for (int i = 0; i < 8; ++i) g.set (g.size - 1 - i, 8, bit (i));
        for (int i = 8; i < 15; ++i) g.set (8, g.size - 15 + i, bit (i));
        g.set (8, g.size - 8, true);
    }

    bool maskBit (int mask, int x, int y)
    {
        switch (mask)
        {
            case 0:  return (x + y) % 2 == 0;
            case 1:  return y % 2 == 0;
            case 2:  return x % 3 == 0;
            case 3:  return (x + y) % 3 == 0;
            case 4:  return (x / 3 + y / 2) % 2 == 0;
            case 5:  return x * y % 2 + x * y % 3 == 0;
            case 6:  return (x * y % 2 + x * y % 3) % 2 == 0;
            default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
        }
    }

    long penalty (const Grid& g)
    {
        long p = 0;
        const int n = g.size;
        for (int pass = 0; pass < 2; ++pass)          // runs of 5+ in rows, then columns
            for (int a = 0; a < n; ++a)
            {
                int run = 1;
                for (int b = 1; b < n; ++b)
                {
                    const bool cur  = pass == 0 ? g.dark[(size_t) a][(size_t) b] : g.dark[(size_t) b][(size_t) a];
                    const bool prev = pass == 0 ? g.dark[(size_t) a][(size_t) b - 1] : g.dark[(size_t) b - 1][(size_t) a];
                    if (cur == prev) { if (++run == 5) p += 3; else if (run > 5) ++p; }
                    else run = 1;
                }
            }
        int darkCount = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
            {
                if (g.dark[(size_t) y][(size_t) x]) ++darkCount;
                if (x + 1 < n && y + 1 < n)
                {
                    const bool c = g.dark[(size_t) y][(size_t) x];
                    if (c == g.dark[(size_t) y][(size_t) x + 1] && c == g.dark[(size_t) y + 1][(size_t) x] && c == g.dark[(size_t) y + 1][(size_t) x + 1])
                        p += 3;
                }
            }
        const int total = n * n;
        const int k = (std::abs (darkCount * 20 - total * 10) + total - 1) / total - 1;
        return p + std::max (0, k) * 10;
    }
}

std::vector<std::vector<bool>> make (const std::string& text)
{
    int ver = 1;
    for (; ver <= 10; ++ver)
    {
        const int bits = 4 + (ver < 10 ? 8 : 16) + (int) text.size() * 8;
        if (bits <= dataCodewords (ver) * 8) break;
    }
    if (ver > 10) return {};

    // Data bits
    std::vector<bool> bits;
    auto append = [&bits] (unsigned value, int len) { for (int i = len - 1; i >= 0; --i) bits.push_back (((value >> i) & 1) != 0); };
    append (4, 4);
    append ((unsigned) text.size(), ver < 10 ? 8 : 16);
    for (unsigned char c : text) append (c, 8);
    const int capacity = dataCodewords (ver) * 8;
    append (0, std::min (4, capacity - (int) bits.size()));
    append (0, (8 - (int) bits.size() % 8) % 8);
    for (unsigned pad = 0xEC; (int) bits.size() < capacity; pad ^= 0xEC ^ 0x11) append (pad, 8);
    std::vector<uint8_t> data (bits.size() / 8, 0);
    for (size_t i = 0; i < bits.size(); ++i) if (bits[i]) data[i >> 3] |= (uint8_t) (1 << (7 - (i & 7)));

    // Error correction, interleaved
    const int nb = numBlocks[ver], eccLen = eccPerBlock[ver];
    const int rawCodewords = rawModules (ver) / 8;
    const int numShort = nb - rawCodewords % nb;
    const int shortLen = rawCodewords / nb;
    const auto divisor = rsDivisor (eccLen);
    std::vector<std::vector<uint8_t>> blocks;
    for (int i = 0, k = 0; i < nb; ++i)
    {
        const int len = shortLen - eccLen + (i < numShort ? 0 : 1);
        std::vector<uint8_t> dat (data.begin() + k, data.begin() + k + len);
        k += len;
        const auto ecc = rsRemainder (dat, divisor);
        if (i < numShort) dat.push_back (0);
        dat.insert (dat.end(), ecc.begin(), ecc.end());
        blocks.push_back (dat);
    }
    std::vector<uint8_t> all;
    for (size_t i = 0; i < blocks[0].size(); ++i)
        for (int j = 0; j < nb; ++j)
            if ((int) i != shortLen - eccLen || j >= numShort)
                all.push_back (blocks[(size_t) j][i]);

    // Function patterns
    const int size = ver * 4 + 17;
    Grid g (size);
    for (int i = 0; i < size; ++i) { g.set (6, i, i % 2 == 0); g.set (i, 6, i % 2 == 0); }
    for (auto [cx, cy] : { std::pair<int, int> { 3, 3 }, { size - 4, 3 }, { 3, size - 4 } })
        for (int dy = -4; dy <= 4; ++dy)
            for (int dx = -4; dx <= 4; ++dx)
            {
                const int d = std::max (std::abs (dx), std::abs (dy));
                const int xx = cx + dx, yy = cy + dy;
                if (xx >= 0 && xx < size && yy >= 0 && yy < size) g.set (xx, yy, d != 2 && d != 4);
            }
    const auto align = alignmentPositions (ver);
    const int na = (int) align.size();
    for (int i = 0; i < na; ++i)
        for (int j = 0; j < na; ++j)
        {
            if ((i == 0 && j == 0) || (i == 0 && j == na - 1) || (i == na - 1 && j == 0)) continue;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx)
                    g.set (align[(size_t) i] + dx, align[(size_t) j] + dy, std::max (std::abs (dx), std::abs (dy)) != 1);
        }
    drawFormat (g, 0);
    if (ver >= 7)
    {
        int rem = ver;
        for (int i = 0; i < 12; ++i) rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
        const long vbits = ((long) ver << 12) | rem;
        for (int i = 0; i < 18; ++i)
        {
            const bool b = ((vbits >> i) & 1) != 0;
            const int a = size - 11 + i % 3, c = i / 3;
            g.set (a, c, b);
            g.set (c, a, b);
        }
    }

    // Codewords, zigzag
    size_t bi = 0;
    for (int right = size - 1; right >= 1; right -= 2)
    {
        if (right == 6) right = 5;
        for (int vert = 0; vert < size; ++vert)
            for (int j = 0; j < 2; ++j)
            {
                const int x = right - j;
                const bool upward = ((right + 1) & 2) == 0;
                const int y = upward ? size - 1 - vert : vert;
                if (! g.func[(size_t) y][(size_t) x] && bi < all.size() * 8)
                {
                    g.dark[(size_t) y][(size_t) x] = ((all[bi >> 3] >> (7 - (bi & 7))) & 1) != 0;
                    ++bi;
                }
            }
    }

    // Best of the 8 masks
    int bestMask = 0;
    long best = -1;
    for (int m = 0; m < 8; ++m)
    {
        Grid t = g;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                if (! t.func[(size_t) y][(size_t) x] && maskBit (m, x, y)) t.dark[(size_t) y][(size_t) x] = ! t.dark[(size_t) y][(size_t) x];
        drawFormat (t, m);
        const long p = penalty (t);
        if (best < 0 || p < best) { best = p; bestMask = m; }
    }
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (! g.func[(size_t) y][(size_t) x] && maskBit (bestMask, x, y)) g.dark[(size_t) y][(size_t) x] = ! g.dark[(size_t) y][(size_t) x];
    drawFormat (g, bestMask);
    return g.dark;
}
}
