#include "milara_ai/nav_graph.h"
#include <cstdio>
#include <cstring>

namespace mai {

static_assert(sizeof(NavNode) == 28, "format du graphe");
static_assert(sizeof(NavEdge) == 44, "format du graphe");
static_assert(sizeof(NavLink) == 16, "format du graphe");
static_assert(sizeof(Crosswalk) == 28, "format du graphe");
static_assert(sizeof(Poi) == 36, "format du graphe");
static_assert(sizeof(CoverPoint) == 20, "format du graphe");

const char* roadKindName(RoadKind k) {
    static const char* n[] = {"pietonne", "service", "zone 20", "residentielle", "tertiaire", "secondaire", "bretelle urbaine", "bretelle", "autoroute"};
    return int(k) < int(RoadKind::Count) ? n[int(k)] : "?";
}

static const char* kPoiNames[] = {"home", "shop", "cafe", "restaurant", "bar", "office", "warehouse", "church", "club", "hotel",
                                  "school", "market", "garage", "bench", "park", "square", "bus_stop", "taxi", "parking",
                                  "viewpoint", "dock"};
static_assert(sizeof(kPoiNames) / sizeof(kPoiNames[0]) == size_t(PoiType::Count), "noms des lieux");

const char* poiTypeName(PoiType t) { return int(t) < int(PoiType::Count) ? kPoiNames[int(t)] : "?"; }
PoiType poiTypeFromName(const std::string& s, bool* ok) {
    for (int i = 0; i < int(PoiType::Count); ++i)
        if (s == kPoiNames[i]) {
            if (ok) *ok = true;
            return PoiType(i);
        }
    if (ok) *ok = false;
    return PoiType::Home;
}

const char* zoneName(Zone z) {
    static const char* n[] = {"centro", "canali", "porto", "colline"};
    return int(z) < int(Zone::Count) ? n[int(z)] : "?";
}

// ---------------- Fichier binaire ----------------

namespace {
struct Header {
    char magic[4];
    uint32_t version;
    uint32_t nodes, edges, links, points, crosswalks, signals, pois, sectors, covers;
    float originX, originZ;
    int32_t sectorsX, sectorsZ;
};
constexpr uint32_t kVersion = 4;

template <class T>
void writeVec(FILE* f, const std::vector<T>& v) {
    if (!v.empty()) std::fwrite(v.data(), sizeof(T), v.size(), f);
}
template <class T>
bool readVec(const uint8_t*& p, const uint8_t* end, std::vector<T>& v, uint32_t n) {
    size_t bytes = size_t(n) * sizeof(T);
    if (size_t(end - p) < bytes) return false;
    v.resize(n);
    if (n) std::memcpy(v.data(), p, bytes);
    p += bytes;
    return true;
}
} // namespace

bool NavGraph::save(const std::string& path) const {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    Header h;
    std::memcpy(h.magic, "MAIG", 4);
    h.version = kVersion;
    h.nodes = uint32_t(nodes.size());
    h.edges = uint32_t(edges.size());
    h.links = uint32_t(links.size());
    h.points = uint32_t(points.size());
    h.crosswalks = uint32_t(crosswalks.size());
    h.signals = uint32_t(signals.size());
    h.pois = uint32_t(pois.size());
    h.sectors = uint32_t(sectors.size());
    h.covers = uint32_t(covers.size());
    h.originX = origin.x;
    h.originZ = origin.z;
    h.sectorsX = sectorsX;
    h.sectorsZ = sectorsZ;
    std::fwrite(&h, sizeof h, 1, f);
    writeVec(f, nodes);
    writeVec(f, edges);
    writeVec(f, links);
    writeVec(f, points);
    writeVec(f, crosswalks);
    writeVec(f, signals);
    writeVec(f, pois);
    writeVec(f, sectors);
    writeVec(f, covers);
    std::fclose(f);
    return true;
}

bool NavGraph::loadFromMemory(const uint8_t* data, size_t size, std::string* error) {
    auto fail = [&](const char* m) {
        if (error) *error = m;
        return false;
    };
    if (size < sizeof(Header)) return fail("graphe trop court");
    Header h;
    std::memcpy(&h, data, sizeof h);
    if (std::memcmp(h.magic, "MAIG", 4) != 0) return fail("ce n'est pas un graphe Milara");
    if (h.version != kVersion) return fail("version du graphe différente : relancer ai_graph");
    const uint8_t* p = data + sizeof h;
    const uint8_t* end = data + size;
    origin = {h.originX, h.originZ};
    sectorsX = h.sectorsX;
    sectorsZ = h.sectorsZ;
    if (!readVec(p, end, nodes, h.nodes) || !readVec(p, end, edges, h.edges) || !readVec(p, end, links, h.links) ||
        !readVec(p, end, points, h.points) || !readVec(p, end, crosswalks, h.crosswalks) ||
        !readVec(p, end, signals, h.signals) || !readVec(p, end, pois, h.pois) || !readVec(p, end, sectors, h.sectors) ||
        !readVec(p, end, covers, h.covers))
        return fail("graphe tronqué");
    finalize();
    return true;
}

bool NavGraph::load(const std::string& path, std::string* error) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        if (error) *error = "impossible d'ouvrir " + path;
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> buf(size_t(n > 0 ? n : 0));
    size_t got = buf.empty() ? 0 : std::fread(buf.data(), 1, buf.size(), f);
    std::fclose(f);
    if (got != buf.size()) {
        if (error) *error = "lecture incomplète de " + path;
        return false;
    }
    return loadFromMemory(buf.data(), buf.size(), error);
}

// ---------------- Tables dérivées ----------------

int NavGraph::sectorOf(Vec2 p) const {
    int sx = int((p.x - origin.x) / kSectorSize), sz = int((p.z - origin.z) / kSectorSize);
    if (sx < 0 || sz < 0 || sx >= sectorsX || sz >= sectorsZ) return -1;
    return sz * sectorsX + sx;
}

Vec2 NavGraph::sectorCenter(int s) const {
    int sx = s % sectorsX, sz = s / sectorsX;
    return {origin.x + (sx + 0.5f) * kSectorSize, origin.z + (sz + 0.5f) * kSectorSize};
}

void NavGraph::finalize() {
    // Couverture : chaque route est inscrite dans tous les secteurs que son tracé traverse.
    size_t ns = size_t(sectorsX) * size_t(sectorsZ);
    std::vector<std::vector<uint32_t>> cover(ns);
    for (uint32_t e = 0; e < edges.size(); ++e) {
        const NavEdge& ed = edges[e];
        int last = -2;
        for (uint32_t k = 0; k + 1 < ed.pointCount; ++k) {
            Vec2 a = points[ed.firstPoint + k], b = points[ed.firstPoint + k + 1];
            int steps = int(dist(a, b) / (kSectorSize * 0.25f)) + 1;
            for (int s = 0; s <= steps; ++s) {
                int sec = sectorOf(lerp(a, b, float(s) / steps));
                if (sec < 0 || sec == last) continue;
                last = sec;
                auto& v = cover[size_t(sec)];
                if (v.empty() || v.back() != e) v.push_back(e);
            }
        }
    }
    sectorEdgeStart.assign(ns + 1, 0);
    sectorEdgeList.clear();
    for (size_t s = 0; s < ns; ++s) {
        sectorEdgeStart[s] = uint32_t(sectorEdgeList.size());
        // dédoublonnage (une route peut revenir dans un secteur)
        auto& v = cover[s];
        for (size_t i = 0; i < v.size(); ++i) {
            bool dup = false;
            for (size_t j = 0; j < i && !dup; ++j) dup = v[j] == v[i];
            if (!dup) sectorEdgeList.push_back(v[i]);
        }
    }
    sectorEdgeStart[ns] = uint32_t(sectorEdgeList.size());
    // Régions de 400 m pour le chemin hiérarchique.
    regionsX = (sectorsX + 3) / 4;
    regionsZ = (sectorsZ + 3) / 4;
    nodeRegion.resize(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
        int sec = nodes[i].sector;
        int sx = sec % sectorsX, sz = sec / sectorsX;
        nodeRegion[i] = uint16_t((sz / 4) * regionsX + sx / 4);
    }
}

// ---------------- Requêtes ----------------

Vec2 NavGraph::pointAt(uint32_t edge, float d, Vec2* dirOut) const {
    const NavEdge& e = edges[edge];
    const Vec2* pts = &points[e.firstPoint];
    if (d <= 0) {
        if (dirOut) *dirOut = normalizeOr(pts[1] - pts[0], {1, 0});
        return pts[0];
    }
    float acc = 0;
    for (uint32_t k = 0; k + 1 < e.pointCount; ++k) {
        float l = dist(pts[k], pts[k + 1]);
        if (acc + l >= d || k + 2 == e.pointCount) {
            float t = l > 1e-5f ? clampf((d - acc) / l, 0.f, 1.f) : 0.f;
            if (dirOut) *dirOut = normalizeOr(pts[k + 1] - pts[k], {1, 0});
            return lerp(pts[k], pts[k + 1], t);
        }
        acc += l;
    }
    if (dirOut) *dirOut = normalizeOr(pts[e.pointCount - 1] - pts[e.pointCount - 2], {1, 0});
    return pts[e.pointCount - 1];
}

uint32_t NavGraph::nearestEdge(Vec2 p, float radius, uint16_t required, float* along, float* distance, uint16_t excluded) const {
    uint32_t best = kNone;
    float bestD2 = radius * radius, bestAlong = 0;
    int r = int(radius / kSectorSize) + 1;
    int cx = int((p.x - origin.x) / kSectorSize), cz = int((p.z - origin.z) / kSectorSize);
    for (int sz = cz - r; sz <= cz + r; ++sz)
        for (int sx = cx - r; sx <= cx + r; ++sx) {
            if (sx < 0 || sz < 0 || sx >= sectorsX || sz >= sectorsZ) continue;
            int s = sz * sectorsX + sx;
            for (uint32_t k = sectorEdgeStart[size_t(s)]; k < sectorEdgeStart[size_t(s) + 1]; ++k) {
                uint32_t e = sectorEdgeList[k];
                const NavEdge& ed = edges[e];
                if ((ed.flags & required) != required || (ed.flags & excluded)) continue;
                float acc = 0;
                for (uint32_t i = 0; i + 1 < ed.pointCount; ++i) {
                    Vec2 a = points[ed.firstPoint + i], b = points[ed.firstPoint + i + 1];
                    float t;
                    Vec2 q = closestOnSegment(p, a, b, &t);
                    float d2 = distSq(p, q);
                    float l = dist(a, b);
                    if (d2 < bestD2) {
                        bestD2 = d2;
                        best = e;
                        bestAlong = acc + t * l;
                    }
                    acc += l;
                }
            }
        }
    if (along) *along = bestAlong;
    if (distance) *distance = best == kNone ? 0 : std::sqrt(bestD2);
    return best;
}

uint32_t NavGraph::nearestNode(Vec2 p, float radius, uint16_t requiredEdgeFlags) const {
    uint32_t best = kNone;
    float bestD2 = radius * radius;
    int r = int(radius / kSectorSize) + 1;
    int cx = int((p.x - origin.x) / kSectorSize), cz = int((p.z - origin.z) / kSectorSize);
    for (int sz = cz - r; sz <= cz + r; ++sz)
        for (int sx = cx - r; sx <= cx + r; ++sx) {
            if (sx < 0 || sz < 0 || sx >= sectorsX || sz >= sectorsZ) continue;
            const Sector& s = sectors[size_t(sz * sectorsX + sx)];
            for (uint32_t n = s.firstNode; n < s.firstNode + s.nodeCount; ++n) {
                float d2 = distSq(nodes[n].pos, p);
                if (d2 >= bestD2) continue;
                bool ok = requiredEdgeFlags == 0;
                const NavLink* l = linksOf(n);
                for (int k = 0; k < nodes[n].linkCount && !ok; ++k)
                    ok = (edges[l[k].edge].flags & requiredEdgeFlags) == requiredEdgeFlags &&
                         !(edges[l[k].edge].flags & EdgeIsolated);
                if (!ok) continue;
                bestD2 = d2;
                best = n;
            }
        }
    return best;
}

float NavGraph::laneOffset(uint32_t edge, bool forward, int lane) const {
    const NavEdge& e = edges[edge];
    int lanes = forward ? e.lanesAB : e.lanesBA;
    if (e.flags & EdgeOneWay) {
        // Sens unique : les voies sont réparties sur toute la largeur.
        int total = e.lanesAB;
        float lw = e.width / float(total > 0 ? total : 1);
        return -e.width * 0.5f + lw * (float(lane) + 0.5f);
    }
    // Circulation à droite. Voie 0 = la plus proche de l'axe (voie de dépassement),
    // la dernière = le long du trottoir. Décalage positif = à droite du sens de marche.
    int total = e.lanesAB + e.lanesBA;
    float lw = minf(3.5f, e.width / float(total > 0 ? total : 1));
    if (lane >= lanes) lane = lanes - 1;
    float off = lw * (float(lane) + 0.5f);
    // Ruelle très étroite sans trottoir : une seule file au centre, les piétons longent le mur.
    if (!(e.flags & EdgeSidewalks) && e.width < 5.f) off = 0.f;
    return off;
}

float NavGraph::armClearance(uint32_t node, int k) const {
    const NavNode& n = nodes[node];
    if (n.linkCount < 3) return 0.f;
    const NavLink* L = linksOf(node);
    const NavEdge& ek = edges[L[k].edge];
    float maxW = 0;
    for (int j = 0; j < n.linkCount; ++j) maxW = maxf(maxW, edges[L[j].edge].width);
    float r = maxW * 0.5f + 2.5f;
    for (int j = 0; j < n.linkCount; ++j) {
        if (j == k) continue;
        const NavEdge& ej = edges[L[j].edge];
        if (!(ej.flags & EdgeCars)) continue;
        float th = std::fabs(wrapAngle(L[j].angle - L[k].angle));
        if (th >= kPi * 0.5f) continue;
        float need = (ek.width * 0.5f + ej.width * 0.5f + 0.6f) / maxf(std::sin(th), 0.25f);
        r = maxf(r, need);
    }
    return minf(minf(r, 22.f), ek.length * 0.45f);
}

float NavGraph::sidewalkOffset(uint32_t edge) const {
    const NavEdge& e = edges[edge];
    const float width = e.width * kStreetScale;
    if (!(e.flags & EdgeSidewalks)) return maxf(0.5f, width * 0.5f - 0.4f);
    return width * 0.5f + 1.1f;
}

size_t NavGraph::memoryBytes() const {
    return nodes.size() * sizeof(NavNode) + edges.size() * sizeof(NavEdge) + links.size() * sizeof(NavLink) +
           points.size() * sizeof(Vec2) + crosswalks.size() * sizeof(Crosswalk) + signals.size() * sizeof(Signal) +
           pois.size() * sizeof(Poi) + sectors.size() * sizeof(Sector) + covers.size() * sizeof(CoverPoint) + sectorEdgeList.size() * 4 +
           sectorEdgeStart.size() * 4 + nodeRegion.size() * 2;
}

} // namespace mai
