// Milara — carte des obstacles à pied et petits contournements.
#include "milara_ai/obstacles.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mai {

namespace {
// Fenêtre de recherche d'un contournement (36 m de côté). L'IA tourne sur un seul fil :
// cette mémoire est partagée d'un appel à l'autre.
constexpr int kW = 72, kCells = kW * kW, kHeap = kCells * 4;
float gCost[kCells];
int16_t gBack[kCells];
uint8_t gState[kCells]; // 0 inconnu, 1 ouvert, 2 fermé
int gHeap[kHeap];
float gKey[kHeap];
int gPath[kCells];
} // namespace

bool ObstacleMap::load(const std::string& path) {
    bits_.clear();
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char magic[4];
    uint32_t head[2]; // version, taille
    float place[3];   // x0, z0, case
    bool ok = std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "MILO", 4) == 0 && std::fread(head, 4, 2, f) == 2 && head[0] == 1 &&
              head[1] > 0 && head[1] <= 32768 && head[1] % 8 == 0 && std::fread(place, 4, 3, f) == 3 && place[2] > 0.05f;
    if (ok) {
        size_ = int(head[1]);
        x0_ = place[0];
        z0_ = place[1];
        cell_ = place[2];
        bits_.resize(size_t(size_) / 8 * size_t(size_));
        ok = std::fread(bits_.data(), 1, bits_.size(), f) == bits_.size();
    }
    std::fclose(f);
    if (!ok) bits_.clear();
    return ok;
}

void ObstacleMap::create(float x0, float z0, float cell, int size) {
    x0_ = x0;
    z0_ = z0;
    cell_ = cell;
    size_ = (size + 7) / 8 * 8;
    bits_.assign(size_t(size_) / 8 * size_t(size_), 0);
}

void ObstacleMap::block(Vec2 low, Vec2 high) {
    for (int j = 0; j < size_; ++j)
        for (int i = 0; i < size_; ++i) {
            float x = x0_ + (float(i) + 0.5f) * cell_, z = z0_ + (float(j) + 0.5f) * cell_;
            if (x >= low.x && x <= high.x && z >= low.z && z <= high.z)
                bits_[size_t(j) * size_t(size_ / 8) + size_t(i >> 3)] |= uint8_t(1u << (i & 7));
        }
}

bool ObstacleMap::cellBlocked(int i, int j) const {
    if (i < 0 || j < 0 || i >= size_ || j >= size_) return false;
    return ((bits_[size_t(j) * size_t(size_ / 8) + size_t(i >> 3)] >> (i & 7)) & 1) != 0;
}

bool ObstacleMap::blocked(Vec2 p) const {
    if (bits_.empty()) return false;
    return cellBlocked(int(std::floor((p.x - x0_) / cell_)), int(std::floor((p.z - z0_) / cell_)));
}

bool ObstacleMap::lineFree(Vec2 a, Vec2 b) const {
    if (bits_.empty()) return true;
    float l = dist(a, b);
    int n = int(l / (cell_ * 0.45f)) + 1;
    for (int k = 1; k <= n; ++k)
        if (blocked(a + (b - a) * (float(k) / float(n)))) return false;
    return true;
}

Vec2 ObstacleMap::nearestFree(Vec2 p, float reach) const {
    if (!blocked(p)) return p;
    int ci = int(std::floor((p.x - x0_) / cell_)), cj = int(std::floor((p.z - z0_) / cell_));
    int rings = int(reach / cell_);
    float best = 1e9f;
    Vec2 found = p;
    for (int r = 1; r <= rings; ++r) {
        if (best < float(r - 1) * cell_) break; // plus rien de plus près
        for (int dj = -r; dj <= r; ++dj)
            for (int di = -r; di <= r; di += (dj == -r || dj == r) ? 1 : 2 * r) {
                if (cellBlocked(ci + di, cj + dj)) continue;
                Vec2 q(x0_ + (float(ci + di) + 0.5f) * cell_, z0_ + (float(cj + dj) + 0.5f) * cell_);
                float d = dist(p, q);
                if (d < best) { best = d; found = q; }
            }
    }
    return found;
}

int ObstacleMap::detour(Vec2 from, Vec2 to, Vec2* out, int maxCount) const {
    if (bits_.empty() || maxCount < 1) return 0;
    float span = float(kW) * cell_;
    if (dist(from, to) > span * 0.6f) to = from + normalizeOr(to - from, Vec2(1, 0)) * (span * 0.4f);
    Vec2 mid = (from + to) * 0.5f;
    int oi = int(std::floor((mid.x - x0_) / cell_)) - kW / 2, oj = int(std::floor((mid.z - z0_) / cell_)) - kW / 2;
    auto at = [&](Vec2 p, int& i, int& j) {
        i = std::min(std::max(int(std::floor((p.x - x0_) / cell_)) - oi, 0), kW - 1);
        j = std::min(std::max(int(std::floor((p.z - z0_) / cell_)) - oj, 0), kW - 1);
    };
    auto center = [&](int c) { return Vec2(x0_ + (float(oi + c % kW) + 0.5f) * cell_, z0_ + (float(oj + c / kW) + 0.5f) * cell_); };
    int si, sj, gi, gj;
    at(from, si, sj);
    at(to, gi, gj);
    std::memset(gState, 0, sizeof(gState));
    int heapSize = 0;
    auto guess = [&](int i, int j) {
        float dx = float(std::abs(i - gi)), dz = float(std::abs(j - gj));
        return std::max(dx, dz) + 0.41f * std::min(dx, dz);
    };
    auto push = [&](int c, float k) {
        if (heapSize >= kHeap) return;
        int h = heapSize++;
        while (h > 0 && gKey[(h - 1) / 2] > k) {
            gHeap[h] = gHeap[(h - 1) / 2];
            gKey[h] = gKey[(h - 1) / 2];
            h = (h - 1) / 2;
        }
        gHeap[h] = c;
        gKey[h] = k;
    };
    auto pop = [&]() {
        int top = gHeap[0];
        --heapSize;
        int c = gHeap[heapSize];
        float k = gKey[heapSize];
        int h = 0;
        for (;;) {
            int n = 2 * h + 1;
            if (n >= heapSize) break;
            if (n + 1 < heapSize && gKey[n + 1] < gKey[n]) ++n;
            if (gKey[n] >= k) break;
            gHeap[h] = gHeap[n];
            gKey[h] = gKey[n];
            h = n;
        }
        gHeap[h] = c;
        gKey[h] = k;
        return top;
    };
    int start = sj * kW + si, goal = gj * kW + gi;
    gCost[start] = 0;
    gBack[start] = -1;
    gState[start] = 1;
    push(start, guess(si, sj));
    int best = start;
    float bestGuess = guess(si, sj);
    while (heapSize > 0) {
        int c = pop();
        if (gState[c] == 2) continue;
        gState[c] = 2;
        int i = c % kW, j = c / kW;
        float h = guess(i, j);
        if (h < bestGuess) { bestGuess = h; best = c; }
        if (c == goal) break;
        for (int dj = -1; dj <= 1; ++dj)
            for (int di = -1; di <= 1; ++di) {
                int ni = i + di, nj = j + dj;
                if ((!di && !dj) || ni < 0 || nj < 0 || ni >= kW || nj >= kW) continue;
                if (cellBlocked(oi + ni, oj + nj)) continue;
                if (di && dj && (cellBlocked(oi + ni, oj + j) || cellBlocked(oi + i, oj + nj))) continue; // pas de coin coupé
                int n = nj * kW + ni;
                if (gState[n] == 2) continue;
                float g = gCost[c] + (di && dj ? 1.41f : 1.f);
                if (gState[n] == 1 && gCost[n] <= g) continue;
                gCost[n] = g;
                gBack[n] = int16_t(c);
                gState[n] = 1;
                push(n, g + guess(ni, nj));
            }
    }
    if (best == start) return 0;
    // Les cases du chemin, puis seulement les tournants utiles.
    int count = 0;
    for (int c = best; c >= 0 && count < kCells; c = gBack[c]) gPath[count++] = c;
    int written = 0, here = count - 1;
    while (here > 0 && written < maxCount) {
        int next = here - 1;
        for (int k = 0; k < here; ++k) // le point le plus loin en ligne droite
            if (lineFree(center(gPath[here]), center(gPath[k]))) { next = k; break; }
        out[written++] = center(gPath[next]);
        here = next;
    }
    return written;
}

} // namespace mai
