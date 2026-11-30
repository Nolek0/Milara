#include "graph_builder.h"
#include "demo_world.h"
#include "milara_ai/rng.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <unordered_map>

namespace mai {

namespace {

enum class LineType : uint8_t { Road, Highway, Ramp };

struct Line {
    std::vector<Vec2> pts;
    std::vector<float> cum; // abscisse curviligne de chaque sommet
    LineType type = LineType::Road;
    RoadKind kind = RoadKind::Residential;
    std::string osmKind;
    float width = 8;
    int level = 0;
    float h0 = 0, h1 = 0;
};

struct Cut {
    float param; // indice de segment + t
    int cand;
};

struct RoadRule {
    int lanes = 1;
    float speedKmh = 30;
    int priority = 2;
    bool sidewalks = true;
};

RoadKind kindFromOsm(const std::string& k) {
    if (k == "pedestrian") return RoadKind::Pedestrian;
    if (k == "service") return RoadKind::Service;
    if (k == "living_street") return RoadKind::Living;
    if (k == "tertiary") return RoadKind::Tertiary;
    if (k == "secondary") return RoadKind::Secondary;
    if (k == "secondary_link" || k == "tertiary_link") return RoadKind::Link;
    if (k == "ramp") return RoadKind::Ramp;
    if (k == "highway") return RoadKind::Highway;
    return RoadKind::Residential;
}

struct UnionFind {
    std::vector<int> p;
    int add() { p.push_back(int(p.size())); return int(p.size()) - 1; }
    int find(int x) {
        while (p[size_t(x)] != x) { p[size_t(x)] = p[size_t(p[size_t(x)])]; x = p[size_t(x)]; }
        return x;
    }
    void unite(int a, int b) {
        a = find(a); b = find(b);
        if (a != b) p[size_t(std::max(a, b))] = std::min(a, b);
    }
};

// Grille de hachage générique sur des entiers.
struct HashGrid {
    float cell;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
    explicit HashGrid(float c) : cell(c) {}
    static uint64_t key(int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); }
    void insertPoint(Vec2 p, uint32_t id) { cells[key(int(std::floor(p.x / cell)), int(std::floor(p.z / cell)))].push_back(id); }
    void insertSegment(Vec2 a, Vec2 b, float pad, uint32_t id) {
        int x0 = int(std::floor((minf(a.x, b.x) - pad) / cell)), x1 = int(std::floor((maxf(a.x, b.x) + pad) / cell));
        int z0 = int(std::floor((minf(a.z, b.z) - pad) / cell)), z1 = int(std::floor((maxf(a.z, b.z) + pad) / cell));
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) cells[key(x, z)].push_back(id);
    }
    template <class F>
    void query(Vec2 p, float r, F&& f) const {
        int x0 = int(std::floor((p.x - r) / cell)), x1 = int(std::floor((p.x + r) / cell));
        int z0 = int(std::floor((p.z - r) / cell)), z1 = int(std::floor((p.z + r) / cell));
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                auto it = cells.find(key(x, z));
                if (it != cells.end())
                    for (uint32_t id : it->second) f(id);
            }
    }
};

float polygonArea(const std::vector<Vec2>& p) {
    float a = 0;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) a += cross(p[j], p[i]);
    return std::fabs(a) * 0.5f;
}
Vec2 polygonCentroid(const std::vector<Vec2>& p) {
    float a = 0;
    Vec2 c(0, 0);
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        float k = cross(p[j], p[i]);
        a += k;
        c += (p[j] + p[i]) * k;
    }
    if (std::fabs(a) < 1e-4f) {
        Vec2 m(0, 0);
        for (Vec2 q : p) m += q;
        return m / float(p.size());
    }
    return c / (3.f * a);
}

class Builder {
public:
    Builder(const CityMap& m, const Json& r, NavGraph& g, GraphReport& rep) : map_(m), rules_(r), g_(g), rep_(rep) {}

    bool run() {
        readRules();
        collectLines();
        cuts_.resize(lines_.size());
        vertexCand_.resize(lines_.size());
        for (size_t i = 0; i < lines_.size(); ++i) vertexCand_[i].assign(lines_[i].pts.size(), -1);
        indexSegments();
        shareVertices();
        snapEndpoints();
        findCrossings();
        linkRamps();
        linkHighwayEnds();
        buildNodesAndEdges();
        bridgeGaps();
        sortBySector();
        detectDualCarriageways();
        buildLinks();
        markComponents();
        markOneWayTraps();
        buildSignals();
        buildCrosswalks();
        g_.finalize();
        buildPois();
        buildCovers();
        buildSectorTable();
        g_.finalize();
        return !g_.edges.empty();
    }

private:
    const CityMap& map_;
    const Json& rules_;
    NavGraph& g_;
    GraphReport& rep_;
    std::vector<Line> lines_;
    std::vector<std::vector<Cut>> cuts_;
    std::vector<std::vector<int>> vertexCand_;
    std::vector<Vec2> candPos_;
    std::vector<float> candHeight_;
    UnionFind uf_;
    HashGrid segGrid_{12.f};
    std::vector<std::pair<uint32_t, uint32_t>> segs_; // (ligne, segment)
    std::map<std::string, RoadRule> roadRules_;
    float mergeDist_ = 0.6f, endSnap_ = 2.5f, rampHw_ = 20.f, rampRoad_ = 35.f, maxEdge_ = 60.f, gapMax_ = 9.f;
    // Nœuds provisoires (avant tri par secteur).
    std::vector<Vec2> nodePos_;
    std::vector<float> nodeH_;
    struct TmpEdge {
        int a, b;
        std::vector<Vec2> pts;
        int line;
        float h0, h1;
    };
    std::vector<TmpEdge> tmpEdges_;
    std::vector<uint8_t> nodeIsShape_;

    void readRules() {
        const Json& rr = rules_["routes"];
        for (size_t i = 0; i < rr.size(); ++i) {
            RoadRule r;
            r.lanes = rr[i].getI("voies", 1);
            r.speedKmh = rr[i].getF("vitesse", 30);
            r.priority = rr[i].getI("priorite", 2);
            r.sidewalks = rr[i].getB("trottoirs", true);
            roadRules_[rr.keyAt(i)] = r;
        }
        const Json& rc = rules_["reconstruction"];
        mergeDist_ = rc.getF("fusion_sommets", mergeDist_);
        endSnap_ = rc.getF("accroche_bout_de_rue", endSnap_);
        rampHw_ = rc.getF("accroche_bretelle_autoroute", rampHw_);
        rampRoad_ = rc.getF("accroche_bretelle_rue", rampRoad_);
        maxEdge_ = rc.getF("longueur_max_troncon", maxEdge_);
        gapMax_ = rc.getF("pont_de_raccord_max", gapMax_);
    }

    RoadRule ruleFor(const std::string& osm) const {
        auto it = roadRules_.find(osm);
        if (it != roadRules_.end()) return it->second;
        return RoadRule();
    }

    void addLine(const MapPolyline& p, LineType t, const std::string& osm) {
        if (p.pts.size() < 2) return;
        Line l;
        // Retire les sommets en double.
        for (Vec2 q : p.pts)
            if (l.pts.empty() || distSq(l.pts.back(), q) > 0.01f) l.pts.push_back(q);
        if (l.pts.size() < 2) return;
        l.type = t;
        l.osmKind = osm;
        l.kind = kindFromOsm(osm);
        l.width = p.width > 0 ? p.width : 8;
        l.level = p.level;
        l.h0 = p.heightFrom;
        l.h1 = p.heightTo;
        l.cum.resize(l.pts.size());
        l.cum[0] = 0;
        for (size_t i = 1; i < l.pts.size(); ++i) l.cum[i] = l.cum[i - 1] + dist(l.pts[i - 1], l.pts[i]);
        lines_.push_back(std::move(l));
    }

    void collectLines() {
        for (const auto& r : map_.roads) addLine(r, LineType::Road, r.kind);
        for (const auto& h : map_.highways) addLine(h, LineType::Highway, "highway");
        for (const auto& r : map_.ramps) addLine(r, LineType::Ramp, "ramp");
        rep_.lines = int(lines_.size());
    }

    Vec2 at(const Line& l, float param) const {
        int s = int(param);
        if (s >= int(l.pts.size()) - 1) return l.pts.back();
        return lerp(l.pts[size_t(s)], l.pts[size_t(s) + 1], param - float(s));
    }
    float heightAt(const Line& l, float param) const {
        if (l.type == LineType::Road) return 0.f;
        float total = l.cum.back();
        int s = int(param);
        float d = s >= int(l.pts.size()) - 1 ? total : l.cum[size_t(s)] + (param - float(s)) * (l.cum[size_t(s) + 1] - l.cum[size_t(s)]);
        return lerpf(l.h0, l.h1, total > 0 ? d / total : 0.f);
    }

    int newCand(Vec2 p, float h) {
        candPos_.push_back(p);
        candHeight_.push_back(h);
        return uf_.add();
    }
    int vertexCut(int li, int k) {
        int& c = vertexCand_[size_t(li)][size_t(k)];
        if (c < 0) {
            const Line& l = lines_[size_t(li)];
            c = newCand(l.pts[size_t(k)], heightAt(l, float(k)));
            cuts_[size_t(li)].push_back({float(k), c});
        }
        return c;
    }
    int paramCut(int li, float param) {
        const Line& l = lines_[size_t(li)];
        int s = int(param);
        float t = param - float(s);
        // Près d'un sommet : on réutilise le sommet.
        float segLen = l.cum[size_t(s) + 1] - l.cum[size_t(s)];
        if (t * segLen < 0.3f) return vertexCut(li, s);
        if ((1 - t) * segLen < 0.3f) return vertexCut(li, s + 1);
        int c = newCand(at(l, param), heightAt(l, param));
        cuts_[size_t(li)].push_back({param, c});
        return c;
    }

    void indexSegments() {
        for (uint32_t li = 0; li < lines_.size(); ++li) {
            const Line& l = lines_[li];
            for (uint32_t k = 0; k + 1 < l.pts.size(); ++k) {
                segGrid_.insertSegment(l.pts[k], l.pts[k + 1], 1.f, uint32_t(segs_.size()));
                segs_.push_back({li, k});
            }
        }
        // Les bouts de chaque ligne sont toujours des nœuds.
        for (size_t li = 0; li < lines_.size(); ++li) {
            vertexCut(int(li), 0);
            vertexCut(int(li), int(lines_[li].pts.size()) - 1);
        }
    }

    // 1) Sommets partagés entre deux rues (les nœuds communs d'OpenStreetMap).
    void shareVertices() {
        HashGrid vg(2.f);
        std::vector<std::pair<uint32_t, uint32_t>> verts;
        for (uint32_t li = 0; li < lines_.size(); ++li) {
            if (lines_[li].type != LineType::Road) continue;
            for (uint32_t k = 0; k < lines_[li].pts.size(); ++k) {
                vg.insertPoint(lines_[li].pts[k], uint32_t(verts.size()));
                verts.push_back({li, k});
            }
        }
        float md2 = mergeDist_ * mergeDist_;
        for (uint32_t vi = 0; vi < verts.size(); ++vi) {
            const uint32_t li = verts[vi].first, k = verts[vi].second;
            const Line& l = lines_[li];
            bool endA = k == 0 || k + 1 == l.pts.size();
            vg.query(l.pts[k], mergeDist_, [&](uint32_t vj) {
                if (vj <= vi) return;
                auto [lj, m] = verts[vj];
                const Line& o = lines_[lj];
                if (li == lj && (k > m ? k - m : m - k) <= 1) return;
                if (distSq(l.pts[k], o.pts[m]) > md2) return;
                bool endB = m == 0 || m + 1 == o.pts.size();
                if (!endA && !endB && l.level != o.level) return; // pont au-dessus d'une rue
                uf_.unite(vertexCut(int(li), int(k)), vertexCut(int(lj), int(m)));
                ++rep_.sharedVertices;
            });
        }
    }

    // 2) Bout de rue posé sur le milieu d'une autre rue (croisement en T).
    void snapEndpoints() {
        for (uint32_t li = 0; li < lines_.size(); ++li) {
            const Line& l = lines_[li];
            if (l.type != LineType::Road) continue;
            for (int end = 0; end < 2; ++end) {
                uint32_t k = end == 0 ? 0 : uint32_t(l.pts.size() - 1);
                Vec2 p = l.pts[k];
                float best = endSnap_;
                int bestLine = -1;
                float bestParam = 0;
                segGrid_.query(p, endSnap_, [&](uint32_t si) {
                    auto [lj, s] = segs_[si];
                    const Line& o = lines_[lj];
                    if (o.type != LineType::Road) return;
                    if (lj == li && (s + 1 >= k && s <= k)) return; // segments voisins
                    float t;
                    Vec2 q = closestOnSegment(p, o.pts[s], o.pts[s + 1], &t);
                    float d = dist(p, q);
                    if (d < best) { best = d; bestLine = int(lj); bestParam = float(s) + t; }
                });
                if (bestLine < 0) continue;
                uf_.unite(vertexCut(int(li), int(k)), paramCut(bestLine, minf(bestParam, float(lines_[size_t(bestLine)].pts.size() - 1) - 1e-4f)));
                ++rep_.endpointSnaps;
            }
        }
    }

    // 3) Deux rues au même niveau qui se croisent sans sommet commun.
    void findCrossings() {
        std::vector<uint64_t> done;
        for (auto& kv : segGrid_.cells) {
            const auto& v = kv.second;
            for (size_t i = 0; i < v.size(); ++i)
                for (size_t j = i + 1; j < v.size(); ++j) {
                    uint32_t a = std::min(v[i], v[j]), b = std::max(v[i], v[j]);
                    auto [la, sa] = segs_[a];
                    auto [lb, sb] = segs_[b];
                    const Line &A = lines_[la], &B = lines_[lb];
                    if (A.type != LineType::Road || B.type != LineType::Road) continue;
                    if (A.level != B.level) continue;
                    if (la == lb && (sa > sb ? sa - sb : sb - sa) <= 1) continue;
                    float t, u;
                    if (!segmentIntersect(A.pts[sa], A.pts[sa + 1], B.pts[sb], B.pts[sb + 1], &t, &u)) continue;
                    done.push_back((uint64_t(a) << 32) | b);
                }
        }
        std::sort(done.begin(), done.end());
        done.erase(std::unique(done.begin(), done.end()), done.end());
        for (uint64_t key : done) {
            uint32_t a = uint32_t(key >> 32), b = uint32_t(key);
            auto [la, sa] = segs_[a];
            auto [lb, sb] = segs_[b];
            const Line &A = lines_[la], &B = lines_[lb];
            float t, u;
            segmentIntersect(A.pts[sa], A.pts[sa + 1], B.pts[sb], B.pts[sb + 1], &t, &u);
            int ca = paramCut(int(la), float(sa) + clampf(t, 0.f, 0.9999f));
            int cb = paramCut(int(lb), float(sb) + clampf(u, 0.f, 0.9999f));
            if (uf_.find(ca) != uf_.find(cb)) {
                uf_.unite(ca, cb);
                ++rep_.crossings;
            }
        }
    }

    // Accroche un point sur la ligne la plus proche qui respecte le filtre.
    template <class F>
    bool attach(int fromCand, Vec2 p, float radius, F&& accept) {
        float best = radius;
        int bestLine = -1;
        float bestParam = 0;
        segGrid_.query(p, radius, [&](uint32_t si) {
            auto [lj, s] = segs_[si];
            if (!accept(lines_[lj])) return;
            float t;
            Vec2 q = closestOnSegment(p, lines_[lj].pts[s], lines_[lj].pts[s + 1], &t);
            float d = dist(p, q);
            if (d < best) { best = d; bestLine = int(lj); bestParam = float(s) + t; }
        });
        if (bestLine < 0) return false;
        bestParam = minf(bestParam, float(lines_[size_t(bestLine)].pts.size() - 1) - 1e-4f);
        uf_.unite(fromCand, paramCut(bestLine, bestParam));
        return true;
    }

    // 4) Bretelles : un bout sur une autoroute (même hauteur), l'autre sur une autoroute ou une rue.
    void linkRamps() {
        HashGrid big(40.f);
        (void)big;
        for (size_t li = 0; li < lines_.size(); ++li) {
            if (lines_[li].type != LineType::Ramp) continue;
            for (int end = 0; end < 2; ++end) {
                const Line& l = lines_[li];
                int k = end == 0 ? 0 : int(l.pts.size()) - 1;
                float h = end == 0 ? l.h0 : l.h1;
                Vec2 p = l.pts[size_t(k)];
                int c = vertexCut(int(li), k);
                bool ok;
                if (h > 0.5f) {
                    ok = attach(c, p, rampHw_, [&](const Line& o) { return o.type == LineType::Highway && std::fabs(o.h0 - h) < 1.f; });
                } else {
                    ok = attach(c, p, rampRoad_, [&](const Line& o) {
                        return o.type == LineType::Road && o.level == 0 && o.kind != RoadKind::Pedestrian && o.kind != RoadKind::Service;
                    });
                }
                if (ok) ++rep_.rampLinks;
                else ++rep_.rampMisses;
            }
        }
    }

    // 5) Bouts d'autoroute : boucle fermée, ou raccord avec une autre autoroute.
    void linkHighwayEnds() {
        for (size_t li = 0; li < lines_.size(); ++li) {
            if (lines_[li].type != LineType::Highway) continue;
            for (int end = 0; end < 2; ++end) {
                const Line& l = lines_[li];
                int k = end == 0 ? 0 : int(l.pts.size()) - 1;
                int c = vertexCut(int(li), k);
                attach(c, l.pts[size_t(k)], 3.f, [&](const Line& o) { return o.type == LineType::Highway; });
            }
        }
    }

    int newNode(Vec2 p, float h, bool shape) {
        nodePos_.push_back(p);
        nodeH_.push_back(h);
        nodeIsShape_.push_back(shape ? 1 : 0);
        return int(nodePos_.size()) - 1;
    }

    void buildNodesAndEdges() {
        // Racine -> nœud, position moyenne.
        std::vector<int> rootNode(candPos_.size(), -1);
        std::vector<Vec2> sum;
        std::vector<int> cnt;
        std::vector<float> hmax;
        for (size_t c = 0; c < candPos_.size(); ++c) {
            int r = uf_.find(int(c));
            if (rootNode[size_t(r)] < 0) {
                rootNode[size_t(r)] = int(sum.size());
                sum.push_back({0, 0});
                cnt.push_back(0);
                hmax.push_back(0);
            }
            int n = rootNode[size_t(r)];
            sum[size_t(n)] += candPos_[c];
            cnt[size_t(n)]++;
            hmax[size_t(n)] = maxf(hmax[size_t(n)], candHeight_[c]);
        }
        for (size_t n = 0; n < sum.size(); ++n) newNode(sum[n] / float(cnt[n]), hmax[n], false);
        auto nodeOf = [&](int cand) { return rootNode[size_t(uf_.find(cand))]; };

        for (size_t li = 0; li < lines_.size(); ++li) {
            const Line& l = lines_[li];
            auto& cs = cuts_[li];
            std::sort(cs.begin(), cs.end(), [](const Cut& a, const Cut& b) { return a.param < b.param; });
            for (size_t i = 0; i + 1 < cs.size(); ++i) {
                float p0 = cs[i].param, p1 = cs[i + 1].param;
                if (p1 - p0 < 1e-5f) continue;
                int na = nodeOf(cs[i].cand), nb = nodeOf(cs[i + 1].cand);
                // Tracé entre les deux coupes.
                std::vector<Vec2> pts;
                pts.push_back(nodePos_[size_t(na)]);
                for (int k = int(std::floor(p0)) + 1; k <= int(std::ceil(p1)) - 1 && k < int(l.pts.size()); ++k)
                    if (float(k) > p0 && float(k) < p1) pts.push_back(l.pts[size_t(k)]);
                pts.push_back(nodePos_[size_t(nb)]);
                float len = 0;
                for (size_t k = 0; k + 1 < pts.size(); ++k) len += dist(pts[k], pts[k + 1]);
                if (len < 0.5f && na == nb) continue;
                float h0 = heightAt(l, p0), h1 = heightAt(l, p1);
                // Découpe des longs tronçons (et des boucles) en morceaux de 60 m au plus.
                int pieces = int(std::ceil(len / maxEdge_));
                if (pieces < 1) pieces = 1;
                if (na == nb && pieces < 3) pieces = 3;
                splitInto(int(li), na, nb, pts, len, pieces, h0, h1);
            }
        }
        // Doublons : même paire de nœuds, même longueur.
        std::map<std::pair<int, int>, std::vector<size_t>> byPair;
        for (size_t e = 0; e < tmpEdges_.size(); ++e) {
            auto& te = tmpEdges_[e];
            byPair[{std::min(te.a, te.b), std::max(te.a, te.b)}].push_back(e);
        }
        std::vector<uint8_t> drop(tmpEdges_.size(), 0);
        for (auto& kv : byPair) {
            auto& v = kv.second;
            for (size_t i = 0; i < v.size(); ++i)
                for (size_t j = i + 1; j < v.size(); ++j) {
                    if (drop[v[j]] || drop[v[i]]) continue;
                    float li = polyLen(tmpEdges_[v[i]].pts), lj = polyLen(tmpEdges_[v[j]].pts);
                    if (std::fabs(li - lj) < 1.5f) {
                        // Garde la route la plus importante.
                        bool keepJ = lines_[size_t(tmpEdges_[v[j]].line)].kind > lines_[size_t(tmpEdges_[v[i]].line)].kind;
                        drop[keepJ ? v[i] : v[j]] = 1;
                    }
                }
        }
        std::vector<TmpEdge> kept;
        for (size_t e = 0; e < tmpEdges_.size(); ++e)
            if (!drop[e] && tmpEdges_[e].a != tmpEdges_[e].b) kept.push_back(std::move(tmpEdges_[e]));
        tmpEdges_.swap(kept);
    }

    static float polyLen(const std::vector<Vec2>& p) {
        float l = 0;
        for (size_t k = 0; k + 1 < p.size(); ++k) l += dist(p[k], p[k + 1]);
        return l;
    }

    void splitInto(int line, int na, int nb, const std::vector<Vec2>& pts, float len, int pieces, float h0, float h1) {
        int prev = na;
        std::vector<Vec2> cur;
        cur.push_back(pts[0]);
        float target = len / float(pieces), acc = 0;
        int made = 0;
        for (size_t k = 0; k + 1 < pts.size(); ++k) {
            Vec2 a = pts[k], b = pts[k + 1];
            float l = dist(a, b), start = 0;
            while (made < pieces - 1 && acc + (l - start) >= target * float(made + 1) - 1e-4f) {
                float need = target * float(made + 1) - acc;
                Vec2 p = lerp(a, b, l > 0 ? (start + need) / l : 0.f);
                acc += need;
                start += need;
                ++made;
                float h = lerpf(h0, h1, float(made) / float(pieces));
                int n = newNode(p, h, true);
                cur.push_back(p);
                tmpEdges_.push_back({prev, n, cur, line, lerpf(h0, h1, float(made - 1) / pieces), h});
                cur.clear();
                cur.push_back(p);
                prev = n;
                a = p;
                l = dist(a, b);
                start = 0;
            }
            acc += l - start;
            cur.push_back(b);
        }
        cur.back() = nodePos_[size_t(nb)];
        tmpEdges_.push_back({prev, nb, cur, line, lerpf(h0, h1, float(pieces - 1) / pieces), h1});
    }

    // Raccorde les culs-de-sac à moins de quelques mètres d'une autre rue (rues mal reliées).
    void bridgeGaps() {
        std::vector<int> degree(nodePos_.size(), 0);
        for (auto& e : tmpEdges_) { degree[size_t(e.a)]++; degree[size_t(e.b)]++; }
        HashGrid eg(15.f);
        for (uint32_t e = 0; e < tmpEdges_.size(); ++e)
            for (size_t k = 0; k + 1 < tmpEdges_[e].pts.size(); ++k) eg.insertSegment(tmpEdges_[e].pts[k], tmpEdges_[e].pts[k + 1], 1.f, e);
        size_t count = tmpEdges_.size();
        for (uint32_t e = 0; e < count; ++e) {
            for (int end = 0; end < 2; ++end) {
                int n = end == 0 ? tmpEdges_[e].a : tmpEdges_[e].b;
                const Line& l = lines_[size_t(tmpEdges_[e].line)];
                if (degree[size_t(n)] != 1 || l.type != LineType::Road) continue;
                Vec2 p = nodePos_[size_t(n)];
                // Direction du cul-de-sac (vers l'extérieur de la rue).
                const auto& pts = tmpEdges_[e].pts;
                Vec2 out = end == 0 ? pts[0] - pts[1] : pts.back() - pts[pts.size() - 2];
                out = normalizeOr(out, {1, 0});
                float best = gapMax_;
                int bestNode = -1;
                eg.query(p, gapMax_, [&](uint32_t o) {
                    if (o == e) return;
                    const TmpEdge& te = tmpEdges_[o];
                    if (lines_[size_t(te.line)].type != LineType::Road || te.a == n || te.b == n) return;
                    if (lines_[size_t(te.line)].level != l.level) return;
                    for (int k = 0; k < 2; ++k) {
                        int m = k == 0 ? te.a : te.b;
                        Vec2 q = nodePos_[size_t(m)];
                        float d = dist(p, q);
                        // Seulement vers l'avant : on ne relie pas une rue à sa voisine parallèle.
                        if (d < best && d > 0.01f && dot((q - p) / d, out) > 0.5f) { best = d; bestNode = m; }
                    }
                });
                if (bestNode < 0) continue;
                tmpEdges_.push_back({n, bestNode, {p, nodePos_[size_t(bestNode)]}, tmpEdges_[e].line, 0, 0});
                degree[size_t(n)]++;
                degree[size_t(bestNode)]++;
                ++rep_.gapBridges;
            }
        }
    }

    std::vector<int> nodeRemap_;

    void sortBySector() {
        Vec2 lo(1e9f, 1e9f), hi(-1e9f, -1e9f);
        for (Vec2 p : nodePos_) {
            lo = {minf(lo.x, p.x), minf(lo.z, p.z)};
            hi = {maxf(hi.x, p.x), maxf(hi.z, p.z)};
        }
        for (const auto& b : map_.buildings)
            for (Vec2 p : b.outline) {
                lo = {minf(lo.x, p.x), minf(lo.z, p.z)};
                hi = {maxf(hi.x, p.x), maxf(hi.z, p.z)};
            }
        const float S = NavGraph::kSectorSize;
        g_.origin = {std::floor(lo.x / S) * S - S, std::floor(lo.z / S) * S - S};
        g_.sectorsX = int((hi.x - g_.origin.x) / S) + 2;
        g_.sectorsZ = int((hi.z - g_.origin.z) / S) + 2;
        std::vector<int> order(nodePos_.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
        std::vector<int> sec(nodePos_.size());
        for (size_t i = 0; i < nodePos_.size(); ++i) sec[i] = g_.sectorOf(nodePos_[i]);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return sec[size_t(a)] < sec[size_t(b)]; });
        nodeRemap_.assign(nodePos_.size(), -1);
        g_.nodes.resize(nodePos_.size());
        for (size_t i = 0; i < order.size(); ++i) {
            int o = order[i];
            nodeRemap_[size_t(o)] = int(i);
            NavNode& n = g_.nodes[i];
            std::memset(&n, 0, sizeof n);
            n.pos = nodePos_[size_t(o)];
            n.height = nodeH_[size_t(o)];
            n.sector = uint16_t(sec[size_t(o)]);
            n.signal = 0xffff;
            n.flags = nodeIsShape_[size_t(o)] ? NodeShape : 0;
            n.zone = uint8_t(zoneAt(n.pos));
        }
        // Routes triées par secteur de leur milieu.
        std::vector<int> eorder(tmpEdges_.size());
        std::vector<int> esec(tmpEdges_.size());
        for (size_t e = 0; e < tmpEdges_.size(); ++e) {
            eorder[e] = int(e);
            const auto& p = tmpEdges_[e].pts;
            esec[e] = g_.sectorOf(lerp(p.front(), p.back(), 0.5f));
        }
        std::stable_sort(eorder.begin(), eorder.end(), [&](int a, int b) { return esec[size_t(a)] < esec[size_t(b)]; });
        g_.edges.clear();
        g_.points.clear();
        for (int eo : eorder) {
            const TmpEdge& te = tmpEdges_[size_t(eo)];
            const Line& l = lines_[size_t(te.line)];
            NavEdge e;
            std::memset(&e, 0, sizeof e);
            e.a = uint32_t(nodeRemap_[size_t(te.a)]);
            e.b = uint32_t(nodeRemap_[size_t(te.b)]);
            e.firstPoint = uint32_t(g_.points.size());
            e.pointCount = uint16_t(te.pts.size());
            for (Vec2 p : te.pts) g_.points.push_back(p);
            e.length = maxf(0.1f, polyLen(te.pts));
            e.width = l.width;
            e.kind = uint8_t(l.kind);
            RoadRule rr = ruleFor(l.osmKind);
            e.speedLimit = rr.speedKmh / 3.6f;
            e.priority = uint8_t(rr.priority);
            e.lanesAB = e.lanesBA = uint8_t(rr.lanes);
            uint16_t f = 0;
            if (rr.lanes > 0) f |= EdgeCars;
            if (l.type == LineType::Road) f |= EdgePeds;
            if (rr.sidewalks && l.type == LineType::Road) f |= EdgeSidewalks;
            if (l.kind == RoadKind::Service || l.kind == RoadKind::Living) f |= EdgeNoTraffic;
            if (l.level > 0) f |= EdgeBridge;
            if (l.level < 0) f |= EdgeTunnel;
            if (l.type != LineType::Road) f |= EdgeElevated;
            e.flags = f;
            e.heightA = te.h0;
            e.heightB = te.h1;
            e.sector = uint16_t(esec[size_t(eo)] < 0 ? 0 : esec[size_t(eo)]);
            g_.edges.push_back(e);
        }
    }

    // Deux chaussées parallèles collées = une rue à double chaussée : chacune devient un sens
    // unique (circulation à droite), sans trottoir côté terre-plein.
    void detectDualCarriageways() {
        HashGrid eg(12.f);
        for (uint32_t e = 0; e < g_.edges.size(); ++e) {
            const NavEdge& ed = g_.edges[e];
            if (!(ed.flags & EdgeCars) || (ed.flags & EdgeElevated)) continue;
            for (uint32_t k = 0; k + 1 < ed.pointCount; ++k)
                eg.insertSegment(g_.points[ed.firstPoint + k], g_.points[ed.firstPoint + k + 1], 2.f, e);
        }
        std::vector<int8_t> dirSign(g_.edges.size(), 0); // +1 : sens a->b, -1 : b->a
        std::vector<int8_t> medianSide(g_.edges.size(), 0); // côté du terre-plein (+1 droite de a->b)
        std::vector<uint32_t> partnerOf(g_.edges.size(), NavGraph::kNone);
        for (uint32_t e = 0; e < g_.edges.size(); ++e) {
            const NavEdge& ed = g_.edges[e];
            if (!(ed.flags & EdgeCars) || (ed.flags & (EdgeElevated | EdgeNoTraffic)) || ed.length < 8.f) continue;
            // Échantillons le long de la route.
            int samples = 0, close = 0;
            float sideSum = 0;
            uint32_t partner = NavGraph::kNone;
            for (float d = 2.f; d < ed.length - 2.f; d += 4.f) {
                Vec2 dir;
                Vec2 p = g_.pointAt(e, d, &dir);
                ++samples;
                float best = 1e9f;
                Vec2 bestQ;
                uint32_t bestE = NavGraph::kNone;
                Vec2 bestDir;
                eg.query(p, 12.f, [&](uint32_t o) {
                    if (o == e) return;
                    const NavEdge& oe = g_.edges[o];
                    if (oe.a == ed.a || oe.a == ed.b || oe.b == ed.a || oe.b == ed.b) {
                        // Voisines qui partagent un nœud : seulement si vraiment parallèles plus loin.
                    }
                    for (uint32_t k = 0; k + 1 < oe.pointCount; ++k) {
                        Vec2 a = g_.points[oe.firstPoint + k], b = g_.points[oe.firstPoint + k + 1];
                        Vec2 q = closestOnSegment(p, a, b);
                        float dd = dist(p, q);
                        if (dd < best) { best = dd; bestQ = q; bestE = o; bestDir = normalizeOr(b - a, {1, 0}); }
                    }
                });
                if (bestE == NavGraph::kNone) continue;
                const NavEdge& oe = g_.edges[bestE];
                float limit = (ed.width + oe.width) * 0.5f + 1.5f;
                if (best < limit && best > 1.0f && std::fabs(dot(dir, bestDir)) > 0.9f) {
                    ++close;
                    sideSum += dot(bestQ - p, rightOf(dir)) > 0 ? 1.f : -1.f;
                    partner = bestE;
                }
            }
            if (samples < 2 || close * 10 < samples * 7 || partner == NavGraph::kNone) continue;
            // L'autre chaussée est à droite de a->b : on roule donc dans le sens b->a.
            // Le terre-plein doit être toujours du même côté (sinon c'est un croisement, pas une paire).
            if (std::fabs(sideSum) < float(close) * 0.8f) continue;
            bool otherOnRight = sideSum > 0;
            dirSign[e] = otherOnRight ? -1 : 1;
            medianSide[e] = otherOnRight ? 1 : -1;
            partnerOf[e] = partner;
        }
        // Contrôle : les deux chaussées d'une paire doivent être détectées et rouler en sens opposés.
        std::vector<int8_t> keep(g_.edges.size(), 0);
        for (uint32_t e = 0; e < g_.edges.size(); ++e) {
            uint32_t p2 = partnerOf[e];
            if (!dirSign[e] || p2 == NavGraph::kNone || !dirSign[p2]) continue;
            Vec2 de, dp;
            Vec2 pe = g_.pointAt(e, g_.edges[e].length * 0.5f, &de);
            float along = 0;
            (void)pe;
            // Direction de la partenaire au plus près.
            const NavEdge& pp = g_.edges[p2];
            g_.pointAt(p2, pp.length * 0.5f, &dp);
            (void)along;
            Vec2 te = de * float(dirSign[e]), tp = dp * float(dirSign[p2]);
            if (dot(te, tp) < -0.5f) keep[e] = 1;
        }
        for (uint32_t e = 0; e < g_.edges.size(); ++e) if (!keep[e]) dirSign[e] = 0;
        int pairs = 0;
        for (uint32_t e = 0; e < g_.edges.size(); ++e) {
            if (!dirSign[e]) continue;
            NavEdge& ed = g_.edges[e];
            bool reverse = dirSign[e] < 0;
            int8_t median = medianSide[e];
            if (reverse) {
                std::swap(ed.a, ed.b);
                std::swap(ed.heightA, ed.heightB);
                std::reverse(g_.points.begin() + ed.firstPoint, g_.points.begin() + ed.firstPoint + ed.pointCount);
                median = int8_t(-median); // le côté droit change avec le sens
            }
            int lanes = ed.lanesAB + ed.lanesBA;
            ed.lanesAB = uint8_t(lanes > 2 ? lanes / 2 + 1 : (lanes > 1 ? lanes - 1 : 1));
            if (ed.width >= 10.f && ed.lanesAB < 2) ed.lanesAB = 2;
            ed.lanesBA = 0;
            ed.flags |= EdgeOneWay | EdgeDualCarriageway;
            ed.flags |= median > 0 ? EdgeMedianRight : EdgeMedianLeft;
            ++pairs;
        }
        rep_.dualCarriageway = pairs;
    }

    Zone zoneAt(Vec2 p) const {
        const Json& z = rules_["zones"];
        float best = 1e30f;
        Zone out = Zone::Centro;
        for (size_t i = 0; i < z.size(); ++i) {
            Vec2 c(z[i].getF("x", 0), z[i].getF("z", 0));
            float d = dist(p, c) / z[i].getF("poids", 1);
            if (d < best) {
                best = d;
                std::string n = z[i].getS("nom", "centro");
                out = n == "canali" ? Zone::Canali : n == "porto" ? Zone::Porto : n == "colline" ? Zone::Colline : Zone::Centro;
            }
        }
        return out;
    }

    void buildLinks() {
        std::vector<std::vector<NavLink>> per(g_.nodes.size());
        for (uint32_t e = 0; e < g_.edges.size(); ++e) {
            const NavEdge& ed = g_.edges[e];
            const Vec2* p = &g_.points[ed.firstPoint];
            NavLink la{e, ed.b, headingOf(p[1] - p[0]), 0, 1, 0};
            NavLink lb{e, ed.a, headingOf(p[ed.pointCount - 2] - p[ed.pointCount - 1]), 0, 0, 0};
            per[ed.a].push_back(la);
            per[ed.b].push_back(lb);
        }
        g_.links.clear();
        for (size_t n = 0; n < per.size(); ++n) {
            auto& v = per[n];
            std::sort(v.begin(), v.end(), [](const NavLink& a, const NavLink& b) { return a.angle < b.angle; });
            NavNode& node = g_.nodes[n];
            node.firstLink = uint32_t(g_.links.size());
            node.linkCount = uint16_t(v.size());
            int cars = 0;
            bool hw = false;
            for (auto& l : v) {
                g_.links.push_back(l);
                if (g_.edges[l.edge].flags & EdgeCars) ++cars;
                if (g_.edges[l.edge].flags & EdgeElevated) hw = true;
            }
            node.carLinks = uint8_t(cars);
            if (v.size() >= 3) node.flags = uint16_t((node.flags & ~NodeShape) | NodeJunction);
            if (v.size() == 1) node.flags |= NodeDeadEnd;
            if (hw) node.flags |= NodeHighway;
        }
    }

    // Composantes connexes : voitures d'un côté, piétons de l'autre.
    void markComponents() {
        for (int pass = 0; pass < 2; ++pass) {
            uint16_t need = pass == 0 ? EdgeCars : EdgePeds;
            std::vector<int> comp(g_.edges.size(), -1);
            std::vector<int> sizes;
            std::vector<float> lens;
            std::vector<uint32_t> stack;
            for (uint32_t s = 0; s < g_.edges.size(); ++s) {
                if (comp[s] >= 0 || !(g_.edges[s].flags & need)) continue;
                int id = int(sizes.size());
                sizes.push_back(0);
                lens.push_back(0);
                stack.push_back(s);
                comp[s] = id;
                while (!stack.empty()) {
                    uint32_t e = stack.back();
                    stack.pop_back();
                    sizes[size_t(id)]++;
                    lens[size_t(id)] += g_.edges[e].length;
                    for (uint32_t node : {g_.edges[e].a, g_.edges[e].b}) {
                        const NavLink* l = g_.linksOf(node);
                        for (int k = 0; k < g_.nodes[node].linkCount; ++k) {
                            uint32_t o = l[k].edge;
                            if (comp[o] < 0 && (g_.edges[o].flags & need)) {
                                comp[o] = id;
                                stack.push_back(o);
                            }
                        }
                    }
                }
            }
            int main = 0;
            float total = 0;
            for (size_t i = 0; i < lens.size(); ++i) {
                total += lens[i];
                if (lens[i] > lens[size_t(main)]) main = int(i);
            }
            if (pass == 0) { rep_.carComponents = int(sizes.size()); rep_.carMainShare = total > 0 ? lens[size_t(main)] / total : 0; }
            else { rep_.pedComponents = int(sizes.size()); rep_.pedMainShare = total > 0 ? lens[size_t(main)] / total : 0; }
            std::vector<uint8_t> spotted(sizes.size(), 0);
            for (uint32_t e = 0; e < g_.edges.size(); ++e) {
                if (comp[e] < 0) continue;
                if (pass == 0 || !(g_.edges[e].flags & EdgeCars)) g_.edges[e].component = uint16_t(comp[e] == main ? 0 : std::min(comp[e] + 1, 65535));
                if (comp[e] == main) continue;
                // Morceau isolé : les voitures (ou les piétons) n'y vont jamais au hasard.
                if (pass == 0) { g_.edges[e].flags |= EdgeIsolated; ++rep_.isolatedCarEdges; }
                else ++rep_.isolatedPedEdges;
                if (!spotted[size_t(comp[e])]) {
                    spotted[size_t(comp[e])] = 1;
                    if (pass == 0) rep_.isolatedSpots.push_back(g_.nodes[g_.edges[e].a].pos);
                }
            }
        }
    }

    // Avec les sens uniques, un morceau peut être relié mais sans retour possible (on y entre,
    // on n'en sort plus). Composantes fortement connexes (Kosaraju) : tout ce qui n'est pas dans
    // la grande composante est marqué isolé.
    void markOneWayTraps() {
        size_t n = g_.nodes.size();
        auto canGo = [&](const NavLink& l) {
            const NavEdge& e = g_.edges[l.edge];
            if (!(e.flags & EdgeCars) || (e.flags & EdgeIsolated)) return false;
            return !(e.flags & EdgeOneWay) || l.forward;
        };
        auto canCome = [&](const NavLink& l) {
            const NavEdge& e = g_.edges[l.edge];
            if (!(e.flags & EdgeCars) || (e.flags & EdgeIsolated)) return false;
            return !(e.flags & EdgeOneWay) || !l.forward;
        };
        std::vector<uint8_t> seen(n, 0);
        std::vector<uint32_t> order;
        order.reserve(n);
        std::vector<std::pair<uint32_t, int>> st;
        for (uint32_t s0 = 0; s0 < n; ++s0) {
            if (seen[s0]) continue;
            seen[s0] = 1;
            st.push_back({s0, 0});
            while (!st.empty()) {
                auto& top = st.back();
                const NavNode& nd = g_.nodes[top.first];
                if (top.second < nd.linkCount) {
                    const NavLink& l = g_.links[nd.firstLink + uint32_t(top.second++)];
                    if (canGo(l) && !seen[l.other]) { seen[l.other] = 1; st.push_back({l.other, 0}); }
                } else {
                    order.push_back(top.first);
                    st.pop_back();
                }
            }
        }
        std::vector<int> comp(n, -1);
        int nc = 0;
        std::vector<uint32_t> stack2;
        for (size_t k = order.size(); k-- > 0;) {
            uint32_t s0 = order[k];
            if (comp[s0] >= 0) continue;
            comp[s0] = nc;
            stack2.push_back(s0);
            while (!stack2.empty()) {
                uint32_t u = stack2.back();
                stack2.pop_back();
                const NavNode& nd = g_.nodes[u];
                for (int j = 0; j < nd.linkCount; ++j) {
                    const NavLink& l = g_.links[nd.firstLink + uint32_t(j)];
                    if (canCome(l) && comp[l.other] < 0) { comp[l.other] = nc; stack2.push_back(l.other); }
                }
            }
            ++nc;
        }
        std::vector<float> len(size_t(nc), 0.f);
        for (const NavEdge& e : g_.edges)
            if ((e.flags & EdgeCars) && !(e.flags & EdgeIsolated) && comp[e.a] == comp[e.b]) len[size_t(comp[e.a])] += e.length;
        int main = 0;
        for (int c = 0; c < nc; ++c) if (len[size_t(c)] > len[size_t(main)]) main = c;
        for (NavEdge& e : g_.edges) {
            if (!(e.flags & EdgeCars) || (e.flags & EdgeIsolated)) continue;
            if (comp[e.a] == main && comp[e.b] == main) continue;
            e.flags |= EdgeIsolated;
            ++rep_.isolatedCarEdges;
            ++rep_.oneWayTraps;
        }
    }

    void buildSignals() {
        const Json& f = rules_["feux"];
        int minLinks = f.getI("branches_min", 3), minPrio = f.getI("priorite_min", 3);
        float g0 = f.getF("vert_principal", 24), g1 = f.getF("vert_secondaire", 16);
        float amber = f.getF("orange", 3), allRed = f.getF("rouge_integral", 2);
        for (uint32_t n = 0; n < g_.nodes.size(); ++n) {
            NavNode& node = g_.nodes[n];
            if (node.carLinks < minLinks || (node.flags & NodeHighway)) continue;
            NavLink* l = &g_.links[node.firstLink];
            int big = 0, bestPrio = -1;
            float axis = 0;
            for (int k = 0; k < node.linkCount; ++k) {
                const NavEdge& e = g_.edges[l[k].edge];
                if (!(e.flags & EdgeCars) || (e.flags & EdgeNoTraffic)) continue;
                if (e.priority >= minPrio) ++big;
                if (e.priority > bestPrio) { bestPrio = e.priority; axis = l[k].angle; }
            }
            if (big < 2) continue;
            // Pas de feux collés à un autre feu (grands carrefours en plusieurs nœuds).
            bool near = false;
            for (const Signal& s : g_.signals)
                if (distSq(g_.nodes[s.node].pos, node.pos) < 30.f * 30.f) { near = true; break; }
            if (near) continue;
            int count1 = 0, worst = -1;
            float worstD = -1;
            for (int k = 0; k < node.linkCount; ++k) {
                float d = std::fabs(wrapAngle(l[k].angle - axis));
                if (d > kPi / 2) d = kPi - d;
                l[k].signalGroup = d < kPi / 4 ? 0 : 1;
                count1 += l[k].signalGroup;
                bool car = (g_.edges[l[k].edge].flags & EdgeCars) != 0;
                if (car && d > worstD) { worstD = d; worst = k; }
            }
            // Carrefour en Y : tout le monde sur le même axe. La branche la plus en biais
            // passe dans le second groupe, sinon elle n'aurait jamais le vert à part.
            if (count1 == 0 && worst >= 0) l[worst].signalGroup = 1;
            Signal s;
            s.node = n;
            s.green0 = g0;
            s.green1 = g1;
            s.amber = amber;
            s.allRed = allRed;
            s.cycle = g0 + g1 + 2 * (amber + allRed);
            s.offset = hashUnit(n * 7919u) * s.cycle;
            node.signal = uint16_t(g_.signals.size());
            node.flags |= NodeSignal;
            g_.signals.push_back(s);
        }
    }

    void buildCrosswalks() {
        for (uint32_t n = 0; n < g_.nodes.size(); ++n) {
            const NavNode& node = g_.nodes[n];
            if (!(node.flags & NodeJunction) || node.carLinks < 2 || (node.flags & NodeHighway)) continue;
            const NavLink* l = g_.linksOf(n);
            float maxW = 0;
            int real = 0;
            for (int k = 0; k < node.linkCount; ++k) {
                const NavEdge& e = g_.edges[l[k].edge];
                maxW = maxf(maxW, e.width);
                if ((e.flags & EdgeCars) && !(e.flags & EdgeNoTraffic)) ++real;
            }
            // Pas de passage piéton à l'entrée d'une simple ruelle.
            if (real < 3 && !(node.flags & NodeSignal)) continue;
            for (int k = 0; k < node.linkCount; ++k) {
                const NavEdge& e = g_.edges[l[k].edge];
                if (!(e.flags & EdgeCars) || !(e.flags & EdgeSidewalks) || (e.flags & EdgeNoTraffic)) continue;
                float back = g_.armClearance(n, k);
                if (back >= e.length * 0.45f - 0.01f) continue;
                Vec2 dir;
                Vec2 c = g_.pointAt(l[k].edge, l[k].forward ? back : e.length - back, &dir);
                Vec2 side = perpLeft(dir);
                float half = e.width * 0.5f + 1.f;
                Crosswalk cw;
                cw.a = c - side * half;
                cw.b = c + side * half;
                cw.node = n;
                cw.edge = l[k].edge;
                cw.signalGroup = (node.flags & NodeSignal) ? l[k].signalGroup : 0xff;
                cw.pad[0] = cw.pad[1] = cw.pad[2] = 0;
                g_.crosswalks.push_back(cw);
            }
        }
    }

    void addPoi(PoiType t, Vec2 pos, Vec2 nearHint, uint16_t cap, uint32_t building, float radius = 45.f) {
        float along = 0, d = 0;
        uint32_t e = g_.nearestEdge(nearHint, radius, EdgePeds, &along, &d);
        if (e == NavGraph::kNone || (g_.edges[e].flags & EdgeIsolated && !(g_.edges[e].flags & EdgeCars) && false)) return;
        Vec2 dir;
        Vec2 axisP = g_.pointAt(e, along, &dir);
        Vec2 side = perpLeft(dir);
        float s = dot(pos - axisP, side) >= 0 ? 1.f : -1.f;
        Poi p;
        std::memset(&p, 0, sizeof p);
        p.pos = pos;
        p.door = axisP + side * (s * g_.sidewalkOffset(e));
        // La porte ne doit jamais tomber sur la chaussée d'une autre rue (rues proches, carrefours).
        for (int iter = 0; iter < 6; ++iter) {
            float d2 = 0;
            uint32_t ce = g_.nearestEdge(p.door, 20.f, EdgeCars, nullptr, &d2);
            if (ce == NavGraph::kNone) break;
            float need = g_.edges[ce].width * 0.5f + 0.7f;
            if (d2 >= need) break;
            float a2 = 0;
            g_.nearestEdge(p.door, 20.f, EdgeCars, &a2, nullptr);
            Vec2 q = g_.pointAt(ce, a2);
            p.door = p.door + normalizeOr(p.door - q, normalizeOr(pos - p.door, {1, 0})) * (need - d2 + 0.3f);
        }
        p.edge = e;
        p.edgeT = along;
        p.type = uint8_t(t);
        p.zone = uint8_t(zoneAt(pos));
        p.capacity = cap;
        p.sector = uint16_t(maxf(0, float(g_.sectorOf(pos))));
        p.building = building;
        g_.pois.push_back(p);
        rep_.poiCount[int(t)]++;
    }

    void buildPois() {
        const Json& byZone = rules_["lieux_par_zone"];
        const Json& gen = rules_["lieux_generes"];
        float bigArea = gen.getF("grand_batiment", 1600);
        // Bâtiments.
        for (uint32_t bi = 0; bi < map_.buildings.size(); ++bi) {
            const auto& b = map_.buildings[bi];
            if (b.outline.size() < 3) continue;
            float area = polygonArea(b.outline);
            Vec2 c = polygonCentroid(b.outline);
            Zone z = zoneAt(c);
            PoiType t = PoiType::Home;
            float r = hashUnit(bi * 2654435761u + 17);
            if (b.landmark) t = PoiType::Church;
            else if (area > bigArea && z == Zone::Porto) t = PoiType::Warehouse;
            else if (area > bigArea && z == Zone::Centro && r < 0.5f) t = PoiType::Office;
            else {
                const Json& w = byZone[zoneName(z)];
                float total = 0;
                for (size_t i = 0; i < w.size(); ++i) total += w[i].f();
                float pick = r * total, acc = 0;
                for (size_t i = 0; i < w.size(); ++i) {
                    acc += w[i].f();
                    if (pick <= acc) {
                        bool ok;
                        PoiType pt = poiTypeFromName(w.keyAt(i), &ok);
                        if (ok) t = pt;
                        break;
                    }
                }
            }
            // La porte : le point du contour le plus proche d'une rue.
            uint16_t cap = uint16_t(clampf(area * b.height / 120.f, 2, 400));
            addPoi(t, c, c, cap, bi, 60.f);
        }
        // Parcs : centre + bancs sur le pourtour.
        float benchEvery = gen.getF("banc_tous_les", 45);
        for (const auto& p : map_.parks) {
            if (p.outline.size() < 3) continue;
            Vec2 c = polygonCentroid(p.outline);
            float area = polygonArea(p.outline);
            addPoi(PoiType::Park, c, c, uint16_t(clampf(area / 200.f, 5, 300)), 0xffffffffu, 120.f);
            float acc = 0;
            for (size_t i = 0; i < p.outline.size(); ++i) {
                Vec2 a = p.outline[i], b = p.outline[(i + 1) % p.outline.size()];
                acc += dist(a, b);
                if (acc > benchEvery) {
                    acc = 0;
                    Vec2 q = lerp(a, b, 0.5f);
                    addPoi(PoiType::Bench, q + (c - q) * 0.03f, q, 3, 0xffffffffu, 25.f);
                }
            }
        }
        // Le long des routes : bancs des rues piétonnes, arrêts de bus, parkings.
        float busEvery = gen.getF("arret_bus_tous_les", 380), parkEvery = gen.getF("parking_tous_les", 70);
        float busAcc = 0, parkAcc = 0, benchAcc = 0;
        for (uint32_t e = 0; e < g_.edges.size(); ++e) {
            const NavEdge& ed = g_.edges[e];
            if (ed.flags & (EdgeIsolated | EdgeElevated)) continue;
            Vec2 dir;
            Vec2 mid = g_.pointAt(e, ed.length * 0.5f, &dir);
            Vec2 side = perpLeft(dir);
            RoadKind k = RoadKind(ed.kind);
            if (k == RoadKind::Pedestrian) {
                benchAcc += ed.length;
                if (benchAcc > benchEvery) { benchAcc = 0; addPoi(PoiType::Bench, mid + side * (ed.width * 0.45f), mid, 3, 0xffffffffu, 10.f); }
            }
            if (k == RoadKind::Secondary || k == RoadKind::Tertiary) {
                busAcc += ed.length;
                if (busAcc > busEvery && ed.length > 25) { busAcc = 0; addPoi(PoiType::BusStop, mid + side * g_.sidewalkOffset(e), mid, 12, 0xffffffffu, 10.f); }
            }
            if (k == RoadKind::Residential || k == RoadKind::Tertiary) {
                parkAcc += ed.length;
                if (parkAcc > parkEvery && ed.length > 15) { parkAcc = 0; addPoi(PoiType::Parking, mid - side * (ed.width * 0.5f - 1.2f), mid, 1, 0xffffffffu, 10.f); }
            }
        }
        // Places : carrefours de rues piétonnes.
        for (uint32_t n = 0; n < g_.nodes.size(); ++n) {
            const NavNode& node = g_.nodes[n];
            if (node.linkCount < 3) continue;
            const NavLink* l = g_.linksOf(n);
            int ped = 0;
            for (int k = 0; k < node.linkCount; ++k) ped += RoadKind(g_.edges[l[k].edge].kind) == RoadKind::Pedestrian;
            if (ped >= 3) addPoi(PoiType::Square, node.pos, node.pos, 40, 0xffffffffu, 10.f);
        }
        // Belvédères dans les collines, quais et taxis.
        for (uint32_t n = 0; n < g_.nodes.size(); n += 1) {
            const NavNode& node = g_.nodes[n];
            if (node.zone == uint8_t(Zone::Colline) && (node.flags & NodeDeadEnd) && hashUnit(n) < 0.35f)
                addPoi(PoiType::Viewpoint, node.pos, node.pos, 6, 0xffffffffu, 10.f);
        }
        for (const auto& q : map_.quays) {
            Vec2 c(0, 0);
            for (Vec2 p : q.pts) c += p;
            c = c / float(q.pts.size());
            addPoi(PoiType::Dock, c, c, 20, 0xffffffffu, 250.f);
        }
        size_t base = g_.pois.size();
        for (size_t i = 0; i < base; ++i) {
            PoiType t = PoiType(g_.pois[i].type);
            if ((t == PoiType::Hotel || t == PoiType::Church) && hashUnit(uint32_t(i) * 31u) < 0.8f)
                addPoi(PoiType::TaxiStand, g_.pois[i].door, g_.pois[i].door, 3, 0xffffffffu, 15.f);
        }
        std::stable_sort(g_.pois.begin(), g_.pois.end(), [](const Poi& a, const Poi& b) { return a.sector < b.sector; });
    }

    // Coins d'immeubles (convexes) et longs pans de mur près des trottoirs.
    void buildCovers() {
        DemoWorld probe(&map_); // pour savoir si un point est dans un immeuble
        for (const auto& b : map_.buildings) {
            const auto& o = b.outline;
            size_t n = o.size();
            if (n < 3 || b.height < 2.5f) continue;
            float area2 = 0;
            for (size_t i = 0, j = n - 1; i < n; j = i++) area2 += cross(o[j], o[i]);
            float orient = area2 > 0 ? 1.f : -1.f; // sens du contour
            for (size_t i = 0; i < n; ++i) {
                Vec2 prev = o[(i + n - 1) % n], cur = o[i], next = o[(i + 1) % n];
                Vec2 d1 = normalizeOr(cur - prev, {1, 0}), d2 = normalizeOr(next - cur, {1, 0});
                // Normale extérieure de chaque côté.
                Vec2 n1 = perpLeft(d1) * -orient, n2 = perpLeft(d2) * -orient;
                bool convex = cross(d1, d2) * orient > 0.05f;
                if (convex && dist(prev, cur) > 2.f && dist(cur, next) > 2.f) {
                    // Deux places par coin : le long de chaque face, juste avant l'angle
                    // (on se penche pour tirer, le mur protège de l'autre côté).
                    addCover(cur - d1 * 0.7f + n1 * 0.65f, n1, 0, probe);
                    addCover(cur + d2 * 0.7f + n2 * 0.65f, n2, 0, probe);
                }
                // Pan de mur assez long : un point au milieu.
                if (dist(cur, next) > 9.f) addCover(lerp(cur, next, 0.5f) + n2 * 0.7f, n2, 1, probe);
            }
        }
        std::stable_sort(g_.covers.begin(), g_.covers.end(), [](const CoverPoint& a, const CoverPoint& b) { return a.sector < b.sector; });
        rep_.covers = int(g_.covers.size());
    }

    void addCover(Vec2 p, Vec2 normal, uint8_t type, const DemoWorld& probe) {
        float d = 0;
        uint32_t e = g_.nearestEdge(p, 18.f, EdgePeds, nullptr, &d);
        if (e == NavGraph::kNone) return;
        // Pas sur une chaussée, pas dans un autre immeuble.
        float dc = 0;
        uint32_t ce = g_.nearestEdge(p, 12.f, EdgeCars, nullptr, &dc);
        if (ce != NavGraph::kNone && dc < g_.edges[ce].width * 0.5f + 0.3f) return;
        if (probe.insideBuilding(p)) return;
        int sec = g_.sectorOf(p);
        if (sec < 0) return;
        CoverPoint c;
        c.pos = p;
        c.normal = normalizeOr(normal, {1, 0});
        c.type = type;
        c.pad = 0;
        c.sector = uint16_t(sec);
        g_.covers.push_back(c);
    }

    void buildSectorTable() {
        size_t ns = size_t(g_.sectorsX) * size_t(g_.sectorsZ);
        g_.sectors.assign(ns, Sector{0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
        auto fill = [&](size_t count, auto secOf, auto setFirst, auto setCount) {
            size_t i = 0;
            for (size_t s = 0; s < ns; ++s) {
                setFirst(g_.sectors[s], uint32_t(i));
                size_t start = i;
                while (i < count && size_t(secOf(i)) == s) ++i;
                setCount(g_.sectors[s], uint32_t(i - start));
            }
        };
        fill(g_.nodes.size(), [&](size_t i) { return g_.nodes[i].sector; },
             [](Sector& s, uint32_t v) { s.firstNode = v; }, [](Sector& s, uint32_t v) { s.nodeCount = v; });
        fill(g_.edges.size(), [&](size_t i) { return g_.edges[i].sector; },
             [](Sector& s, uint32_t v) { s.firstEdge = v; }, [](Sector& s, uint32_t v) { s.edgeCount = v; });
        fill(g_.pois.size(), [&](size_t i) { return g_.pois[i].sector; },
             [](Sector& s, uint32_t v) { s.firstPoi = v; }, [](Sector& s, uint32_t v) { s.poiCount = v; });
        fill(g_.crosswalks.size(), [&](size_t i) { return g_.nodes[g_.crosswalks[i].node].sector; },
             [](Sector& s, uint32_t v) { s.firstCross = v; }, [](Sector& s, uint32_t v) { s.crossCount = v; });
        fill(g_.covers.size(), [&](size_t i) { return g_.covers[i].sector; },
             [](Sector& s, uint32_t v) { s.firstCover = v; }, [](Sector& s, uint32_t v) { s.coverCount = v; });
    }
};

} // namespace

bool buildNavGraph(const CityMap& map, const Json& rules, NavGraph& out, GraphReport& report) {
    out = NavGraph();
    report = GraphReport();
    Builder b(map, rules, out, report);
    return b.run();
}

std::string reportText(const NavGraph& g, const GraphReport& r) {
    char buf[4096];
    int n = std::snprintf(buf, sizeof buf,
        "Graphe de l'IA\n"
        "  lignes lues : %d\n"
        "  sommets partages : %d, bouts accroches : %d, croisements trouves : %d\n"
        "  bretelles accrochees : %d (ratees : %d), culs-de-sac raccordes : %d, troncons de double chaussee : %d\n"
        "  noeuds : %zu, routes : %zu, points de trace : %zu\n"
        "  feux : %zu, passages pietons : %zu, lieux : %zu, couvertures : %zu\n"
        "  voitures : %d composantes, la principale = %.1f %% du reseau, %d troncons isoles (dont %d pieges a sens unique)\n"
        "  pietons  : %d composantes, la principale = %.1f %% du reseau, %d troncons isoles\n"
        "  memoire : %.2f Mo\n",
        r.lines, r.sharedVertices, r.endpointSnaps, r.crossings, r.rampLinks, r.rampMisses, r.gapBridges, r.dualCarriageway,
        g.nodes.size(), g.edges.size(), g.points.size(), g.signals.size(), g.crosswalks.size(), g.pois.size(), g.covers.size(),
        r.carComponents, r.carMainShare * 100, r.isolatedCarEdges, r.oneWayTraps, r.pedComponents, r.pedMainShare * 100,
        r.isolatedPedEdges, double(g.memoryBytes()) / (1024.0 * 1024.0));
    std::string s(buf, size_t(n));
    s += "  lieux par type :";
    for (int i = 0; i < int(PoiType::Count); ++i) {
        std::snprintf(buf, sizeof buf, " %s=%d", poiTypeName(PoiType(i)), r.poiCount[i]);
        s += buf;
    }
    s += "\n";
    return s;
}

} // namespace mai
