// Küçük zip açıcı (stored + deflate). Windows 7'de ek program gerektirmez.
// Mehmet Karadeniz, 2026-2027
#pragma once
#include <windows.h>
#include <functional>
#include <string>
#include <vector>

namespace unzip {

struct Bits {
    const BYTE* p;
    size_t n, pos = 0;
    unsigned buf = 0, cnt = 0;
    bool bad = false;
    unsigned get(unsigned k) {
        while (cnt < k) {
            if (pos >= n) {
                bad = true;
                return 0;
            }
            buf |= (unsigned)p[pos++] << cnt;
            cnt += 8;
        }
        unsigned v = buf & ((1u << k) - 1);
        buf >>= k;
        cnt -= k;
        return v;
    }
};
struct Huff {
    unsigned short count[16], sym[288];
    bool build(const BYTE* len, int n) {
        memset(count, 0, sizeof(count));
        for (int i = 0; i < n; i++) count[len[i]]++;
        count[0] = 0;
        int left = 1;
        for (int i = 1; i < 16; i++)
            if ((left = left * 2 - count[i]) < 0) return false;
        unsigned short off[16] = {0};
        for (int i = 1; i < 15; i++) off[i + 1] = off[i] + count[i];
        for (int i = 0; i < n; i++)
            if (len[i]) sym[off[len[i]]++] = (unsigned short)i;
        return true;
    }
    int read(Bits& b) const {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16; l++) {
            code |= b.get(1);
            if (b.bad) return -1;
            int c = count[l];
            if (code - c < first) return sym[index + (code - first)];
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return -1;
    }
};
// Çıktı tam olarak "size" bayt değilse veya veri bozuksa false döner.
static bool Inflate(const BYTE* src, size_t n, size_t size, std::vector<BYTE>& out) {
    static const unsigned short LB[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const BYTE LE[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const unsigned short DB[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const BYTE DE[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    static const BYTE ORD[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    Bits b{src, n};
    out.clear();
    out.reserve(size);
    for (bool last = false; !last;) {
        last = b.get(1) != 0;
        unsigned type = b.get(2);
        if (b.bad || type == 3) return false;
        if (type == 0) {
            b.buf = b.cnt = 0;
            if (b.pos + 4 > n) return false;
            unsigned len = src[b.pos] | src[b.pos + 1] << 8, inv = src[b.pos + 2] | src[b.pos + 3] << 8;
            b.pos += 4;
            if ((len ^ inv) != 0xFFFF || b.pos + len > n || out.size() + len > size) return false;
            out.insert(out.end(), src + b.pos, src + b.pos + len);
            b.pos += len;
            continue;
        }
        Huff lit, dist;
        BYTE l[320] = {0};
        if (type == 1) {
            for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            lit.build(l, 288);
            memset(l, 5, 30);
            dist.build(l, 30);
        } else {
            int nl = b.get(5) + 257, nd = b.get(5) + 1, nc = b.get(4) + 4;
            if (b.bad || nl > 286 || nd > 30) return false;
            for (int i = 0; i < nc; i++) l[ORD[i]] = (BYTE)b.get(3);
            Huff cl;
            if (!cl.build(l, 19)) return false;
            memset(l, 0, sizeof(l));
            for (int i = 0; i < nl + nd;) {
                int s = cl.read(b);
                if (s < 0) return false;
                if (s < 16) {
                    l[i++] = (BYTE)s;
                    continue;
                }
                if (s == 16 && !i) return false;
                BYTE v = s == 16 ? l[i - 1] : 0;
                int r = s == 16 ? 3 + b.get(2) : s == 17 ? 3 + b.get(3) : 11 + b.get(7);
                if (i + r > nl + nd) return false;
                while (r--) l[i++] = v;
            }
            if (!lit.build(l, nl) || !dist.build(l + nl, nd)) return false;
        }
        while (true) {
            int s = lit.read(b);
            if (s < 0 || s > 285) return false;
            if (s == 256) break;
            if (s < 256) {
                if (out.size() >= size) return false;
                out.push_back((BYTE)s);
                continue;
            }
            size_t len = LB[s - 257] + b.get(LE[s - 257]);
            int d = dist.read(b);
            if (d < 0 || d > 29) return false;
            size_t back = DB[d] + b.get(DE[d]);
            if (b.bad || back > out.size() || out.size() + len > size) return false;
            for (size_t from = out.size() - back; len--; from++) out.push_back(out[from]);
        }
    }
    return out.size() == size;
}
static DWORD Crc(const std::vector<BYTE>& d) {
    static DWORD t[256];
    if (!t[1])
        for (DWORD i = 0; i < 256; i++) {
            DWORD c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
    DWORD c = ~0u;
    for (BYTE b : d) c = t[(c ^ b) & 255] ^ (c >> 8);
    return ~c;
}
// Hedef klasörün dışına çıkan adlar (.., C:, \) kabul edilmez.
static bool SafeName(const std::wstring& n) {
    if (n.empty() || n[0] == L'/' || n.find_first_of(L"\\:*?\"<>|") != std::wstring::npos) return false;
    for (size_t p = 0; p <= n.size();) {
        size_t e = n.find(L'/', p);
        if (e == std::wstring::npos) e = n.size();
        std::wstring part = n.substr(p, e - p);
        if (part == L".." || part == L".") return false;
        p = e + 1;
    }
    return true;
}
static bool Extract(const std::vector<BYTE>& z, const std::wstring& dir) {
    auto u16 = [&](size_t p) { return (DWORD)z[p] | z[p + 1] << 8; };
    auto u32 = [&](size_t p) { return u16(p) | u16(p + 2) << 16; };
    if (z.size() < 22) return false;
    size_t e = z.size() - 22;
    while (u32(e) != 0x06054b50) {
        if (!e || z.size() - e > 65600) return false;
        e--;
    }
    size_t p = u32(e + 16);
    DWORD count = u16(e + 10);
    for (DWORD i = 0; i < count; i++) {
        if (p + 46 > z.size() || u32(p) != 0x02014b50) return false;
        DWORD flags = u16(p + 8), method = u16(p + 10), crc = u32(p + 16), cs = u32(p + 20), us = u32(p + 24), nl = u16(p + 28);
        size_t loc = u32(p + 42);
        if (p + 46 + nl > z.size() || (flags & 1) || us > (512u << 20)) return false;
        wchar_t w[512];
        int k = MultiByteToWideChar(flags & 0x800 ? CP_UTF8 : 437, 0, (const char*)&z[p + 46], nl, w, 511);
        std::wstring name(w, k > 0 ? k : 0);
        p += 46 + nl + u16(p + 30) + u16(p + 32);
        if (!SafeName(name)) return false;
        std::wstring dst = dir + L"\\";
        for (wchar_t c : name) {
            if (c == L'/') CreateDirectoryW(dst.c_str(), nullptr);
            dst += c == L'/' ? L'\\' : c;
        }
        if (name.back() == L'/') continue;
        if (loc + 30 > z.size() || u32(loc) != 0x04034b50) return false;
        size_t data = loc + 30 + u16(loc + 26) + u16(loc + 28);
        if (data + cs > z.size()) return false;
        std::vector<BYTE> out;
        if (method == 0 && cs == us)
            out.assign(z.begin() + data, z.begin() + data + cs);
        else if (method != 8 || !Inflate(z.data() + data, cs, us, out))
            return false;
        if (Crc(out) != crc) return false;
        HANDLE f = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        DWORD wr = 0;
        bool ok = out.empty() || (WriteFile(f, out.data(), (DWORD)out.size(), &wr, nullptr) && wr == out.size());
        CloseHandle(f);
        if (!ok) return false;
    }
    return count > 0;
}

}  // namespace unzip
