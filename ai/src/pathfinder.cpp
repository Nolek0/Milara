#include "milara_ai/pathfinder.h"
#include <chrono>
#include <cmath>

namespace mai {

void Pathfinder::init(const NavGraph* g, int maxQueue) {
    g_ = g;
    queue_.assign(size_t(maxQueue), Request());
    size_t n = g->nodes.size();
    gCost_.assign(n, 0);
    parentLink_.assign(n, NavGraph::kNone);
    stamp_.assign(n, 0);
    closed_.assign(n, 0);
    heap_.assign(g->links.size() + n + 16, HeapItem{0, 0});
    int nr = g->regionsX * g->regionsZ;
    regionAllowed_.assign(size_t(nr), 0);
    regionAdj_.assign(size_t(nr), {});
    regionG_.assign(size_t(nr), 0);
    regionParent_.assign(size_t(nr), -1);
    regionClosed_.assign(size_t(nr), 0);
    for (const NavEdge& e : g->edges) {
        uint16_t ra = g->nodeRegion[e.a], rb = g->nodeRegion[e.b];
        if (ra == rb) continue;
        auto addAdj = [&](uint16_t x, uint16_t y) {
            for (uint16_t v : regionAdj_[x]) if (v == y) return;
            regionAdj_[x].push_back(y);
        };
        addAdj(ra, rb);
        addAdj(rb, ra);
    }
}

bool Pathfinder::usable(PathMode mode, uint32_t edge, bool forward) const {
    const NavEdge& e = g_->edges[edge];
    if (mode == PathMode::Car) {
        if (!(e.flags & EdgeCars) || (e.flags & EdgeIsolated)) return false;
        if ((e.flags & EdgeOneWay) && !forward) return false;
        return true;
    }
    return (e.flags & EdgePeds) != 0;
}

float Pathfinder::edgeCost(PathMode mode, uint32_t edge, bool forward) const {
    const NavEdge& e = g_->edges[edge];
    if (mode == PathMode::Car) {
        float t = e.length / maxf(e.speedLimit * 0.85f, 3.f);
        if (e.flags & EdgeNoTraffic) t *= 4.f; // ruelles : seulement si on y va vraiment
        return t;
    }
    float c = e.length;
    if (RoadKind(e.kind) == RoadKind::Pedestrian) c *= 0.9f; // on aime les rues piétonnes
    return c;
}

Pathfinder::Ticket Pathfinder::request(PathMode mode, GraphSpot from, GraphSpot to, uint32_t avoidEdge, bool avoidForward) {
    for (auto& r : queue_) {
        if (r.status != Status::Free) continue;
        r.ticket = nextTicket_++;
        if (nextTicket_ == kNoTicket) nextTicket_ = 1;
        r.status = Status::Queued;
        r.mode = mode;
        r.from = from;
        r.to = to;
        r.phase = 0;
        r.avoidEdge = avoidEdge;
        r.avoidForward = avoidForward;
        r.result.valid = false;
        return r.ticket;
    }
    return kNoTicket; // file pleine : on redemandera
}

Pathfinder::Status Pathfinder::status(Ticket t) const {
    for (const auto& r : queue_)
        if (r.ticket == t && r.status != Status::Free) return r.status;
    return Status::Free;
}

bool Pathfinder::take(Ticket t, Path& out) {
    for (auto& r : queue_) {
        if (r.ticket != t || r.status == Status::Free) continue;
        if (r.status == Status::Done) {
            out = r.result;
            r.status = Status::Free;
            r.ticket = 0;
            return true;
        }
        if (r.status == Status::Failed) {
            r.status = Status::Free;
            r.ticket = 0;
            out.valid = false;
            return false;
        }
        return false;
    }
    return false;
}

void Pathfinder::cancel(Ticket t) {
    for (int i = 0; i < int(queue_.size()); ++i)
        if (queue_[size_t(i)].ticket == t) {
            queue_[size_t(i)].status = Status::Free;
            queue_[size_t(i)].ticket = 0;
            if (active_ == i) active_ = -1;
        }
}

int Pathfinder::queued() const {
    int n = 0;
    for (const auto& r : queue_) n += r.status == Status::Queued || r.status == Status::Running;
    return n;
}

void Pathfinder::heapPush(float f, uint32_t n) {
    if (heapSize_ >= int(heap_.size())) return; // ne devrait pas arriver
    int i = heapSize_++;
    heap_[size_t(i)] = {f, n};
    while (i > 0) {
        int p = (i - 1) / 2;
        if (heap_[size_t(p)].f <= heap_[size_t(i)].f) break;
        std::swap(heap_[size_t(p)], heap_[size_t(i)]);
        i = p;
    }
}

uint32_t Pathfinder::heapPop() {
    uint32_t top = heap_[0].node;
    heap_[0] = heap_[size_t(--heapSize_)];
    int i = 0;
    for (;;) {
        int l = 2 * i + 1, r = l + 1, m = i;
        if (l < heapSize_ && heap_[size_t(l)].f < heap_[size_t(m)].f) m = l;
        if (r < heapSize_ && heap_[size_t(r)].f < heap_[size_t(m)].f) m = r;
        if (m == i) break;
        std::swap(heap_[size_t(m)], heap_[size_t(i)]);
        i = m;
    }
    return top;
}

void Pathfinder::touch(uint32_t n) {
    if (stamp_[n] != stampId_) {
        stamp_[n] = stampId_;
        gCost_[n] = 1e30f;
        parentLink_[n] = NavGraph::kNone;
        closed_[n] = 0;
    }
}

float Pathfinder::heuristic(uint32_t n) const {
    return dist(g_->nodes[n].pos, goalPos_) * heuristicScale_;
}

// A* grossier sur les régions de 400 m : donne un couloir pour l'A* fin.
bool Pathfinder::buildCorridor(const Request& r) {
    int nr = int(regionAllowed_.size());
    uint16_t rs = g_->nodeRegion[g_->edges[r.from.edge].a], rg = g_->nodeRegion[g_->edges[r.to.edge].a];
    std::fill(regionAllowed_.begin(), regionAllowed_.end(), 0);
    if (rs == rg) {
        regionAllowed_[rs] = 1;
    } else {
        std::fill(regionG_.begin(), regionG_.end(), 1e30f);
        std::fill(regionClosed_.begin(), regionClosed_.end(), 0);
        std::fill(regionParent_.begin(), regionParent_.end(), -1);
        auto center = [&](int reg) {
            int rx = reg % g_->regionsX, rz = reg / g_->regionsX;
            return g_->origin + Vec2((rx + 0.5f) * 400.f, (rz + 0.5f) * 400.f);
        };
        Vec2 goalC = center(rg);
        regionG_[rs] = 0;
        // Petit Dijkstra/A* naïf : il y a peu de régions (quelques centaines).
        for (int iter = 0; iter < nr; ++iter) {
            int best = -1;
            float bf = 1e30f;
            for (int i = 0; i < nr; ++i)
                if (!regionClosed_[size_t(i)] && regionG_[size_t(i)] < 1e29f) {
                    float f = regionG_[size_t(i)] + dist(center(i), goalC);
                    if (f < bf) { bf = f; best = i; }
                }
            if (best < 0) break;
            regionClosed_[size_t(best)] = 1;
            totalExpansions_++;
            if (best == rg) break;
            for (uint16_t nb : regionAdj_[size_t(best)]) {
                float gn = regionG_[size_t(best)] + dist(center(best), center(nb));
                if (gn < regionG_[nb]) { regionG_[nb] = gn; regionParent_[nb] = best; }
            }
        }
        if (regionParent_[rg] < 0) return false;
        for (int c = rg; c >= 0; c = regionParent_[size_t(c)]) regionAllowed_[size_t(c)] = 1;
    }
    // Élargit le couloir d'une région autour.
    std::vector<uint8_t>& a = regionAllowed_;
    for (int i = 0; i < nr; ++i)
        if (a[size_t(i)] == 1)
            for (uint16_t nb : regionAdj_[size_t(i)]) if (!a[nb]) a[nb] = 2;
    return true;
}

void Pathfinder::beginSearch(Request& r, bool corridor) {
    ++stampId_;
    if (stampId_ == 0) { std::fill(stamp_.begin(), stamp_.end(), 0); stampId_ = 1; }
    heapSize_ = 0;
    useCorridor_ = corridor;
    const NavEdge& se = g_->edges[r.from.edge];
    const NavEdge& ge = g_->edges[r.to.edge];
    goalA_ = ge.a;
    goalB_ = ge.b;
    goalPos_ = g_->pointAt(r.to.edge, r.to.along);
    // Heuristique : en voiture on compte en secondes à la vitesse max des autoroutes urbaines.
    heuristicScale_ = r.mode == PathMode::Car ? 1.f / 22.f : 1.f;
    heuristicScale_ *= 1.25f; // A* légèrement pondéré : bien plus rapide, chemin presque optimal
    float ratio = r.from.along / maxf(se.length, 0.01f);
    // Deux points de départ : les deux bouts de la route où l'on se trouve.
    float costPerUnit = edgeCost(r.mode, r.from.edge, true) / maxf(se.length, 0.01f);
    if (usable(r.mode, r.from.edge, false) && r.from.dir != 1) {
        touch(se.a);
        gCost_[se.a] = r.from.along * costPerUnit;
        heapPush(gCost_[se.a] + heuristic(se.a), se.a);
    }
    if (usable(r.mode, r.from.edge, true) && r.from.dir != 0) {
        touch(se.b);
        gCost_[se.b] = (1 - ratio) * se.length * costPerUnit;
        heapPush(gCost_[se.b] + heuristic(se.b), se.b);
    }
    float gc = edgeCost(r.mode, r.to.edge, true) / maxf(ge.length, 0.01f);
    goalCostA_ = usable(r.mode, r.to.edge, true) ? r.to.along * gc : 1e30f;
    goalCostB_ = usable(r.mode, r.to.edge, false) ? (ge.length - r.to.along) * gc : 1e30f;
}

int Pathfinder::step(Request& r, int& budget) {
    while (heapSize_ > 0 && budget > 0) {
        uint32_t n = heapPop();
        if (closed_[n]) continue;
        closed_[n] = 1;
        --budget;
        ++totalExpansions_;
        if (n == goalA_ || n == goalB_) {
            extract(r, n);
            return 1;
        }
        const NavNode& node = g_->nodes[n];
        const NavLink* l = g_->linksOf(n);
        for (int k = 0; k < node.linkCount; ++k) {
            uint32_t e = l[k].edge, o = l[k].other;
            bool fw = l[k].forward != 0;
            if (!usable(r.mode, e, fw)) continue;
            if (e == r.avoidEdge && fw == r.avoidForward) continue;
            if (useCorridor_ && !regionAllowed_[g_->nodeRegion[o]]) continue;
            // Pas de demi-tour sur place en voiture.
            // (sauf au bout d'un cul-de-sac).
            bool carDeadEnd = (node.flags & NodeDeadEnd) || node.carLinks <= 1;
            if (r.mode == PathMode::Car && !carDeadEnd && parentLink_[n] != NavGraph::kNone &&
                g_->links[parentLink_[n]].edge == e)
                continue;
            if (r.mode == PathMode::Car && !carDeadEnd && parentLink_[n] == NavGraph::kNone &&
                e == r.from.edge)
                continue;
            touch(o);
            if (closed_[o]) continue;
            float c = gCost_[n] + edgeCost(r.mode, e, fw);
            if (r.mode == PathMode::Car && (node.flags & NodeSignal)) c += 8.f; // attente moyenne au feu
            if (c < gCost_[o]) {
                gCost_[o] = c;
                parentLink_[o] = node.firstLink + uint32_t(k);
                heapPush(c + heuristic(o), o);
            }
        }
    }
    return heapSize_ == 0 ? -1 : 0;
}

void Pathfinder::extract(Request& r, uint32_t endNode) {
    Path& p = r.result;
    // On remonte les liens à l'envers.
    PathStep rev[Path::kMaxSteps * 4];
    int n = 0;
    uint32_t cur = endNode;
    int guard = 0;
    while (parentLink_[cur] != NavGraph::kNone && guard++ < 100000) {
        const NavLink& l = g_->links[parentLink_[cur]];
        uint32_t from = g_->otherNode(l.edge, cur);
        if (n < Path::kMaxSteps * 4) rev[n++] = {l.edge, l.forward, {0, 0, 0}};
        cur = from;
    }
    const NavEdge& se = g_->edges[r.from.edge];
    p.count = 0;
    p.partial = false;
    // 1er tronçon : de notre position vers le nœud de départ choisi.
    if (r.from.edge != r.to.edge || true) {
        bool fw = cur == se.b;
        p.steps[p.count++] = {r.from.edge, uint8_t(fw ? 1 : 0), {0, 0, 0}};
    }
    for (int i = n - 1; i >= 0; --i) {
        if (p.count >= Path::kMaxSteps - 1) { p.partial = true; break; }
        p.steps[p.count++] = rev[i];
    }
    if (!p.partial) {
        const NavEdge& ge = g_->edges[r.to.edge];
        bool fw = endNode == ge.a;
        // Si le dernier tronçon est déjà la route d'arrivée dans le bon sens, pas de doublon.
        if (p.count > 0 && p.steps[p.count - 1].edge == r.to.edge) {
            p.steps[p.count - 1].forward = uint8_t(fw ? 1 : 0);
        } else {
            p.steps[p.count++] = {r.to.edge, uint8_t(fw ? 1 : 0), {0, 0, 0}};
        }
    }
    // Départ et arrivée sur la même route : un seul tronçon direct si possible.
    if (r.from.edge == r.to.edge && p.count >= 2 && n == 0) {
        bool fw = r.to.along >= r.from.along;
        if (usable(r.mode, r.from.edge, fw)) {
            p.count = 1;
            p.steps[0] = {r.from.edge, uint8_t(fw ? 1 : 0), {0, 0, 0}};
        }
    }
    p.startAlong = r.from.along;
    p.goalAlong = r.to.along;
    p.cost = gCost_[endNode] + (endNode == goalA_ ? goalCostA_ : goalCostB_);
    p.valid = true;
}

void Pathfinder::update(int budget, Profiler* prof) {
    auto t0 = std::chrono::steady_clock::now();
    uint64_t before = totalExpansions_;
    while (budget > 0) {
        if (active_ < 0) {
            for (int i = 0; i < int(queue_.size()); ++i)
                if (queue_[size_t(i)].status == Status::Queued) { active_ = i; break; }
            if (active_ < 0) break;
            Request& r = queue_[size_t(active_)];
            r.status = Status::Running;
            bool corridor = buildCorridor(r);
            beginSearch(r, corridor);
            r.phase = corridor ? 1 : 2;
        }
        Request& r = queue_[size_t(active_)];
        // Cas simple : l'arrivée est sur la même route, droit devant.
        if (r.phase != 3 && r.from.edge == r.to.edge) {
            bool fw = r.to.along >= r.from.along;
            bool allowedDir = r.from.dir < 0 || r.from.dir == (fw ? 1 : 0);
            if (allowedDir && usable(r.mode, r.from.edge, fw)) {
                Path& p = r.result;
                p.count = 1;
                p.steps[0] = {r.from.edge, uint8_t(fw ? 1 : 0), {0, 0, 0}};
                p.startAlong = r.from.along;
                p.goalAlong = r.to.along;
                p.partial = false;
                p.valid = true;
                p.cost = std::fabs(r.to.along - r.from.along);
                r.status = Status::Done;
                active_ = -1;
                continue;
            }
        }
        int res = step(r, budget);
        if (res == 1) {
            r.status = Status::Done;
            active_ = -1;
        } else if (res == -1) {
            if (r.phase == 1) {
                // Le couloir était trop étroit : recherche complète.
                beginSearch(r, false);
                r.phase = 2;
            } else {
                r.status = Status::Failed;
                active_ = -1;
            }
        }
    }
    if (prof) {
        prof->addOps(AiSystem::Pathfinding, (totalExpansions_ - before) * 6);
        prof->addTime(AiSystem::Pathfinding, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
}

bool Pathfinder::solveNow(PathMode mode, GraphSpot from, GraphSpot to, Path& out) {
    Ticket t = request(mode, from, to);
    if (t == kNoTicket) return false;
    // Termine d'abord ce qui tourne, puis notre demande.
    for (int guard = 0; guard < 1000; ++guard) {
        Status s = status(t);
        if (s == Status::Done || s == Status::Failed) break;
        update(1 << 30);
    }
    return take(t, out);
}

} // namespace mai
