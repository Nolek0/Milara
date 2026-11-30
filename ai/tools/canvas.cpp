#include "canvas.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace mai {

Canvas::Canvas(int width, float minX, float minZ, float maxX, float maxZ, Color bg)
    : w_(width), minX_(minX), minZ_(minZ) {
    scale_ = float(width) / (maxX - minX);
    h_ = int(std::ceil((maxZ - minZ) * scale_));
    rgb_.resize(size_t(w_) * size_t(h_) * 3);
    for (size_t i = 0; i < rgb_.size(); i += 3) {
        rgb_[i] = bg.r;
        rgb_[i + 1] = bg.g;
        rgb_[i + 2] = bg.b;
    }
}

void Canvas::pixel(int x, int y, Color c, float a) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    uint8_t* p = &rgb_[(size_t(y) * size_t(w_) + size_t(x)) * 3];
    if (a >= 1.f) {
        p[0] = c.r; p[1] = c.g; p[2] = c.b;
        return;
    }
    p[0] = uint8_t(p[0] + (c.r - p[0]) * a);
    p[1] = uint8_t(p[1] + (c.g - p[1]) * a);
    p[2] = uint8_t(p[2] + (c.b - p[2]) * a);
}

void Canvas::rectPx(int x0, int y0, int x1, int y1, Color c, float a) {
    for (int y = std::max(0, y0); y < std::min(h_, y1); ++y)
        for (int x = std::max(0, x0); x < std::min(w_, x1); ++x) pixel(x, y, c, a);
}

void Canvas::linePx(Vec2 a, Vec2 b, float wpx, Color c, float alpha) {
    float r = std::max(0.5f, wpx * 0.5f);
    int x0 = int(std::floor(std::min(a.x, b.x) - r - 1)), x1 = int(std::ceil(std::max(a.x, b.x) + r + 1));
    int y0 = int(std::floor(std::min(a.z, b.z) - r - 1)), y1 = int(std::ceil(std::max(a.z, b.z) + r + 1));
    x0 = std::max(x0, 0); y0 = std::max(y0, 0);
    x1 = std::min(x1, w_ - 1); y1 = std::min(y1, h_ - 1);
    if (x0 > x1 || y0 > y1) return;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            Vec2 p(x + 0.5f, y + 0.5f);
            float d = dist(p, closestOnSegment(p, a, b));
            float cov = saturate(r + 0.5f - d);
            if (cov > 0) pixel(x, y, c, cov * alpha);
        }
}

void Canvas::line(Vec2 a, Vec2 b, float wm, Color c, float alpha) {
    linePx({px(a.x), py(a.z)}, {px(b.x), py(b.z)}, std::max(1.f, wm * scale_), c, alpha);
}

void Canvas::discPx(Vec2 ctr, float r, Color c, float alpha) {
    int x0 = int(ctr.x - r - 1), x1 = int(ctr.x + r + 1);
    int y0 = int(ctr.z - r - 1), y1 = int(ctr.z + r + 1);
    for (int y = std::max(0, y0); y <= std::min(h_ - 1, y1); ++y)
        for (int x = std::max(0, x0); x <= std::min(w_ - 1, x1); ++x) {
            float d = dist(Vec2(x + 0.5f, y + 0.5f), ctr);
            float cov = saturate(r + 0.5f - d);
            if (cov > 0) pixel(x, y, c, cov * alpha);
        }
}

void Canvas::disc(Vec2 ctr, float rm, Color c, float alpha) {
    discPx({px(ctr.x), py(ctr.z)}, std::max(0.8f, rm * scale_), c, alpha);
}

void Canvas::ring(Vec2 ctr, float rm, float wpx, Color c, float alpha) {
    Vec2 cp(px(ctr.x), py(ctr.z));
    float r = rm * scale_;
    int x0 = int(cp.x - r - wpx - 1), x1 = int(cp.x + r + wpx + 1);
    int y0 = int(cp.z - r - wpx - 1), y1 = int(cp.z + r + wpx + 1);
    for (int y = std::max(0, y0); y <= std::min(h_ - 1, y1); ++y)
        for (int x = std::max(0, x0); x <= std::min(w_ - 1, x1); ++x) {
            float d = std::fabs(dist(Vec2(x + 0.5f, y + 0.5f), cp) - r);
            float cov = saturate(wpx * 0.5f + 0.5f - d);
            if (cov > 0) pixel(x, y, c, cov * alpha);
        }
}

void Canvas::polygon(const std::vector<Vec2>& pts, Color c, float alpha) {
    if (pts.size() < 3) return;
    float ymin = 1e30f, ymax = -1e30f;
    std::vector<Vec2> p(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) {
        p[i] = {px(pts[i].x), py(pts[i].z)};
        ymin = std::min(ymin, p[i].z);
        ymax = std::max(ymax, p[i].z);
    }
    int y0 = std::max(0, int(std::floor(ymin))), y1 = std::min(h_ - 1, int(std::ceil(ymax)));
    std::vector<float> xs;
    for (int y = y0; y <= y1; ++y) {
        float sy = y + 0.5f;
        xs.clear();
        for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
            Vec2 a = p[i], b = p[j];
            if ((a.z > sy) != (b.z > sy)) xs.push_back(a.x + (sy - a.z) / (b.z - a.z) * (b.x - a.x));
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            int xa = std::max(0, int(std::ceil(xs[k] - 0.5f))), xb = std::min(w_ - 1, int(std::floor(xs[k + 1] - 0.5f)));
            for (int x = xa; x <= xb; ++x) pixel(x, y, c, alpha);
        }
    }
}

void Canvas::arrow(Vec2 from, Vec2 dir, float len, float wpx, Color c) {
    Vec2 d = normalizeOr(dir, {1, 0});
    Vec2 tip = from + d * len;
    line(from, tip, wpx / scale_, c);
    Vec2 l = perpLeft(d);
    line(tip, tip - d * (len * 0.35f) + l * (len * 0.22f), wpx / scale_, c);
    line(tip, tip - d * (len * 0.35f) - l * (len * 0.22f), wpx / scale_, c);
}

void Canvas::cone(Vec2 apex, float heading, float half, float range, Color c, float alpha) {
    std::vector<Vec2> pts;
    pts.push_back(apex);
    const int n = 12;
    for (int k = 0; k <= n; ++k) {
        float a = heading - half + 2 * half * float(k) / n;
        pts.push_back(apex + dirOf(a) * range);
    }
    polygon(pts, c, alpha);
}

void Canvas::blit(const Canvas& src, int x, int y) {
    for (int j = 0; j < src.h_; ++j)
        for (int i = 0; i < src.w_; ++i) {
            const uint8_t* p = &src.rgb_[(size_t(j) * size_t(src.w_) + size_t(i)) * 3];
            pixel(x + i, y + j, {p[0], p[1], p[2]});
        }
}

// ---- Police 3x5 ----
static const char* glyph(char ch) {
    switch (ch) {
        case '0': return "111101101101111"; case '1': return "010110010010111";
        case '2': return "111001111100111"; case '3': return "111001111001111";
        case '4': return "101101111001001"; case '5': return "111100111001111";
        case '6': return "111100111101111"; case '7': return "111001010010010";
        case '8': return "111101111101111"; case '9': return "111101111001111";
        case 'A': return "010101111101101"; case 'B': return "110101110101110";
        case 'C': return "011100100100011"; case 'D': return "110101101101110";
        case 'E': return "111100110100111"; case 'F': return "111100110100100";
        case 'G': return "011100101101011"; case 'H': return "101101111101101";
        case 'I': return "111010010010111"; case 'J': return "001001001101010";
        case 'K': return "101101110101101"; case 'L': return "100100100100111";
        case 'M': return "101111111101101"; case 'N': return "110101101101101";
        case 'O': return "010101101101010"; case 'P': return "110101110100100";
        case 'Q': return "010101101110011"; case 'R': return "110101110101101";
        case 'S': return "011100010001110"; case 'T': return "111010010010010";
        case 'U': return "101101101101111"; case 'V': return "101101101101010";
        case 'W': return "101101111111101"; case 'X': return "101101010101101";
        case 'Y': return "101101010010010"; case 'Z': return "111001010100111";
        case ':': return "000010000010000"; case '.': return "000000000000010";
        case ',': return "000000000010100"; case '-': return "000000111000000";
        case '/': return "001001010100100"; case '%': return "101001010100101";
        case '+': return "000010111010000"; case '(': return "010100100100010";
        case ')': return "010001001001010"; case '=': return "000111000111000";
        case '\'': return "010010000000000"; case '>': return "100010001010100";
        case '<': return "001010100010001"; case '!': return "010010010000010";
        case '?': return "111001010000010"; case '*': return "000101010101000";
        default: return nullptr;
    }
}

void Canvas::text(int x, int y, const std::string& s, int size, Color c) {
    int cx = x;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char ch = (unsigned char)s[i];
        char g = char(ch);
        if (ch == 0xC3 && i + 1 < s.size()) {
            unsigned char n = (unsigned char)s[++i];
            if (n >= 0xA0 && n <= 0xA5) g = 'A';
            else if (n == 0xA7) g = 'C';
            else if (n >= 0xA8 && n <= 0xAB) g = 'E';
            else if (n >= 0xAC && n <= 0xAF) g = 'I';
            else if (n >= 0xB2 && n <= 0xB6) g = 'O';
            else if (n >= 0xB9 && n <= 0xBC) g = 'U';
            else if (n >= 0x80 && n <= 0x85) g = 'A';
            else if (n >= 0x88 && n <= 0x8B) g = 'E';
            else g = '?';
        } else if (ch >= 0x80) {
            continue;
        }
        if (g == '\n') { y += 6 * size; cx = x; continue; }
        if (g >= 'a' && g <= 'z') g = char(g - 'a' + 'A');
        const char* gl = glyph(g);
        if (gl) {
            for (int r = 0; r < 5; ++r)
                for (int col = 0; col < 3; ++col)
                    if (gl[r * 3 + col] == '1') rectPx(cx + col * size, y + r * size, cx + (col + 1) * size, y + (r + 1) * size, c);
        }
        cx += 4 * size;
    }
}

// ---- PNG (deflate « stocké », sans compression) ----
static uint32_t crcTable[256];
static void initCrc() {
    static bool done = false;
    if (done) return;
    for (uint32_t n = 0; n < 256; ++n) {
        uint32_t c = n;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
        crcTable[n] = c;
    }
    done = true;
}
static uint32_t crc(const uint8_t* d, size_t n, uint32_t c = 0xffffffffu) {
    for (size_t i = 0; i < n; ++i) c = crcTable[(c ^ d[i]) & 0xff] ^ (c >> 8);
    return c;
}
static void be32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16)); v.push_back(uint8_t(x >> 8)); v.push_back(uint8_t(x));
}
static void chunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> buf;
    be32(buf, uint32_t(data.size()));
    buf.insert(buf.end(), type, type + 4);
    buf.insert(buf.end(), data.begin(), data.end());
    uint32_t c = crc(buf.data() + 4, buf.size() - 4) ^ 0xffffffffu;
    be32(buf, c);
    std::fwrite(buf.data(), 1, buf.size(), f);
}

bool Canvas::savePng(const std::string& path) const {
    initCrc();
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    std::fwrite(sig, 1, 8, f);
    std::vector<uint8_t> ihdr;
    be32(ihdr, uint32_t(w_));
    be32(ihdr, uint32_t(h_));
    ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(f, "IHDR", ihdr);
    // Données brutes : un octet de filtre (0) par ligne.
    std::vector<uint8_t> raw;
    raw.reserve(size_t(h_) * (size_t(w_) * 3 + 1));
    for (int y = 0; y < h_; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb_.begin() + size_t(y) * w_ * 3, rgb_.begin() + size_t(y + 1) * w_ * 3);
    }
    std::vector<uint8_t> z;
    z.push_back(0x78); z.push_back(0x01);
    size_t pos = 0;
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    while (pos < raw.size()) {
        size_t n = std::min<size_t>(65535, raw.size() - pos);
        z.push_back(pos + n == raw.size() ? 1 : 0);
        z.push_back(uint8_t(n)); z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n)); z.push_back(uint8_t((~n) >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    }
    be32(z, (b << 16) | a);
    chunk(f, "IDAT", z);
    chunk(f, "IEND", {});
    std::fclose(f);
    return true;
}

} // namespace mai
