// Milara — déplacement des piétons : trottoirs, carrefours, passages piétons, feux,
// évitement entre piétons.
#include "milara_ai/ai_world.h"
#include <chrono>
#include <cmath>

namespace mai {

namespace {
int wrapIndex(int k, int n) { return ((k % n) + n) % n; }
// Ce côté (relatif au sens de marche) est-il le terre-plein d'une double chaussée ?
bool isMedian(const NavEdge& e, bool forward, int side) {
    if (!(e.flags & (EdgeMedianRight | EdgeMedianLeft))) return false;
    bool rightOfAB = forward ? side > 0 : side < 0;
    return rightOfAB ? (e.flags & EdgeMedianRight) != 0 : (e.flags & EdgeMedianLeft) != 0;
}
} // namespace

int AiWorld::gridKey(Vec2 p) const {
    int cx = int(std::floor(p.x / kGridCell)), cz = int(std::floor(p.z / kGridCell));
    return int((uint32_t(cx) * 73856093u ^ uint32_t(cz) * 19349663u) & uint32_t(kGridBuckets - 1));
}

void AiWorld::rebuildPedGrid() {
    std::fill(gridHead_.begin(), gridHead_.end(), -1);
    crossings_.clear();
    for (int i = 0; i < int(peds_.size()); ++i) {
        const PedAgent& p = peds_[size_t(i)];
        if (!p.active || p.carSeat >= 0) continue;
        int k = gridKey(p.pos);
        gridNext_[size_t(i)] = gridHead_[size_t(k)];
        gridHead_[size_t(k)] = i;
        if (p.onRoad && p.crossingEdge != 0xffffffffu) {
            const PedRoute& r = p.route;
            ActiveCrossing ac;
            ac.node = p.crossingNode;
            ac.edge = p.crossingEdge;
            ac.ped = i;
            ac.a = r.wpIndex > 0 ? r.wps[r.wpIndex - 1].p : p.pos;
            ac.b = r.wps[r.wpIndex < r.wpCount ? r.wpIndex : r.wpCount - 1].p;
            crossings_.push_back(ac);
        }
    }
}

Vec2 AiWorld::sidewalkPoint(uint32_t edge, bool forward, float s, int8_t side, float lateral) const {
    const NavEdge& e = g_->edges[edge];
    float along = forward ? s : e.length - s;
    Vec2 dir;
    Vec2 axis = g_->pointAt(edge, along, &dir);
    Vec2 travel = forward ? dir : -dir;
    float off;
    if (e.flags & EdgeSidewalks) off = g_->sidewalkOffset(edge) + lateral * 0.6f;
    else if (e.flags & EdgeCars) off = g_->sidewalkOffset(edge) - 0.1f * (lateral + 0.5f); // le long du mur
    else off = maxf(0.4f, (e.width * 0.5f - 0.8f) * (0.35f + 0.6f * (lateral + 0.5f)));
    Vec2 out = rightOf(travel) * float(side);
    if (obstacles_ && obstacles_->blocked(axis + out * off)) {
        // Un mur ou un objet sur la ligne : on décale, d'abord vers les façades, puis vers la rue.
        float most = off + 2.5f, least = maxf(0.4f, (e.flags & EdgeCars) ? minf(off, e.width * 0.5f - 0.9f) : 0.f);
        for (float d = 0.25f; d <= 4.f; d += 0.25f) {
            if (off + d <= most && !obstacles_->blocked(axis + out * (off + d))) return axis + out * (off + d);
            if (off - d >= least && !obstacles_->blocked(axis + out * (off - d))) return axis + out * (off - d);
        }
        return obstacles_->nearestFree(axis + out * off, 4.f);
    }
    return axis + out * off;
}

// La cible à suivre pour ne rien traverser : la cible elle-même si la voie est libre, sinon un contournement.
Vec2 AiWorld::aroundObstacles(PedAgent& p, Vec2 target, float dt, int& searches) {
    p.detourWait -= dt;
    if (obstacles_->lineFree(p.pos, target)) {
        p.detourCount = 0;
        return target;
    }
    if (p.detourIndex < p.detourCount && distSq(p.detourGoal, target) < 9.f) {
        while (p.detourIndex < p.detourCount && dist(p.pos, p.detour[p.detourIndex]) < 0.45f) ++p.detourIndex;
        if (p.detourIndex < p.detourCount && obstacles_->lineFree(p.pos, p.detour[p.detourIndex])) return p.detour[p.detourIndex];
    }
    if (p.detourWait <= 0.f && searches > 0) {
        --searches;
        p.detourWait = 0.6f;
        p.detourCount = int8_t(obstacles_->detour(p.pos, obstacles_->nearestFree(target, 4.f), p.detour, PedAgent::kDetour));
        p.detourIndex = 0;
        p.detourGoal = target;
        if (p.detourCount > 0) return p.detour[0];
        // Déjà au plus près d'un point inaccessible : il compte comme atteint.
        if (p.move == PedMove::Route && p.route.inJunction) p.route.wps[p.route.wpIndex].p = p.pos;
        else if (p.move == PedMove::Route && !p.route.inJunction) p.route.s += 2.f;
        else if (p.move == PedMove::GoTo) p.target = p.pos;
    }
    return p.detourIndex < p.detourCount ? p.detour[p.detourIndex] : target;
}

void AiWorld::enterPedStep(PedAgent& p, int step, float s) {
    p.route.step = step;
    p.route.s = s;
    p.route.inJunction = false;
    p.route.wpCount = p.route.wpIndex = 0;
}

void AiWorld::startPedPath(PedAgent& p) {
    PedRoute& r = p.route;
    if (!r.path.valid || r.path.count == 0) {
        r.arrived = true;
        return;
    }
    const PathStep& st = r.path.steps[0];
    float len = edgeLen(st.edge);
    float s = st.forward ? r.path.startAlong : len - r.path.startAlong;
    enterPedStep(p, 0, s);
    Vec2 dir;
    Vec2 axis = g_->pointAt(st.edge, r.path.startAlong, &dir);
    Vec2 travel = st.forward ? dir : -dir;
    r.side = dot(p.pos - axis, rightOf(travel)) >= 0 ? 1 : -1;
    if (isMedian(g_->edges[st.edge], st.forward, r.side)) r.side = int8_t(-r.side);
    r.arrived = false;
    r.waitingToCross = false;
    p.move = PedMove::Route;
}

// Côté du trottoir où se trouve l'arrivée, pour le dernier tronçon du chemin.
static int8_t neededSide(const NavGraph& g, const Path& path, Vec2 finalPoint) {
    const PathStep& st = path.steps[path.count - 1];
    Vec2 dir;
    Vec2 axis = g.pointAt(st.edge, path.goalAlong, &dir);
    Vec2 travel = st.forward ? dir : -dir;
    float d = dot(finalPoint - axis, rightOf(travel));
    if (std::fabs(d) < 0.5f) return 0; // au milieu (rue piétonne) : peu importe
    return d > 0 ? 1 : -1;
}

void AiWorld::buildJunctionWaypoints(PedAgent& p, uint32_t node, int inLink, int outLink, int8_t sideOut) {
    PedRoute& r = p.route;
    const NavNode& nd = g_->nodes[node];
    const NavLink* L = g_->linksOf(node);
    int n = nd.linkCount;
    Vec2 N = nd.pos;
    r.wpCount = 0;
    r.wpIndex = 0;
    auto armOff = [&](int k) {
        const NavEdge& e = g_->edges[L[k].edge];
        if (e.flags & EdgeSidewalks) return g_->sidewalkOffset(L[k].edge) + r.lateral * 0.6f;
        return maxf(0.6f, e.width * 0.5f - 0.8f);
    };
    // Point sur la branche k, à la distance d du nœud, du côté du secteur k (+1) ou k-1 (-1).
    auto armPoint = [&](int k, float d, int sign) {
        const NavEdge& e = g_->edges[L[k].edge];
        d = minf(d, e.length * 0.45f);
        Vec2 dir;
        Vec2 axis = g_->pointAt(L[k].edge, L[k].forward ? d : e.length - d, &dir);
        Vec2 out = L[k].forward ? dir : -dir;
        return axis + rightOf(out) * (float(sign) * armOff(k));
    };
    auto push = [&](Vec2 pt, uint8_t kind, uint32_t crossEdge, int link) {
        if (r.wpCount >= 16) return;
        PedWaypoint& w = r.wps[r.wpCount++];
        w.p = obstacles_ ? obstacles_->nearestFree(pt, 20.f) : pt;
        w.kind = kind;
        w.crossEdge = crossEdge;
        w.node = node;
        w.linkIndex = uint8_t(link);
    };
    auto corner = [&](int k) {
        if (n == 1) return N - dirOf(L[0].angle) * 1.0f;
        int k2 = wrapIndex(k + 1, n);
        float span = L[k2].angle - L[k].angle;
        while (span <= 0) span += 2 * kPi;
        float half = span * 0.5f;
        Vec2 bis = dirOf(L[k].angle + half);
        float off = maxf(armOff(k), armOff(k2));
        float d = half > 2.1f ? off : off / maxf(std::sin(half), 0.45f);
        return N + bis * d;
    };
    if (n == 1) {
        // Cul-de-sac : on fait le tour du bout de la rue.
        Vec2 d0 = dirOf(L[0].angle);
        float off = armOff(0);
        Vec2 inSide = -rightOf(d0) * (float(r.side) * off);
        Vec2 outSide = rightOf(d0) * (float(sideOut) * off);
        push(N - d0 * 1.f + inSide, PedWaypoint::Walk, 0xffffffffu, 0);
        push(N - d0 * 1.f + outSide, PedWaypoint::Walk, 0xffffffffu, 0);
        float back = minf(3.f, g_->edges[L[0].edge].length * 0.4f);
        push(armPoint(0, back, sideOut > 0 ? 1 : -1), PedWaypoint::Walk, 0xffffffffu, 0);
        r.side = sideOut;
        r.inJunction = true;
        return;
    }
    int secIn = r.side > 0 ? wrapIndex(inLink - 1, n) : inLink;
    int secOut = sideOut > 0 ? outLink : wrapIndex(outLink - 1, n);
    auto armCost = [&](int k) {
        const NavEdge& e = g_->edges[L[k].edge];
        if (!(e.flags & EdgeCars)) return 0.05f;
        if (e.flags & EdgeElevated) return 1000.f;
        return 1.f + e.width * 0.05f;
    };
    float upCost = 0, downCost = 0;
    int up = wrapIndex(secOut - secIn, n), down = wrapIndex(secIn - secOut, n);
    for (int j = 1; j <= up; ++j) upCost += armCost(wrapIndex(secIn + j, n));
    for (int j = 0; j < down; ++j) downCost += armCost(wrapIndex(secIn - j, n));
    bool goUp = upCost <= downCost;
    int crossingsCount = goUp ? up : down;
    int sec = secIn;
    push(corner(sec), PedWaypoint::Walk, 0xffffffffu, 0);
    for (int j = 0; j < crossingsCount && r.wpCount < 13; ++j) {
        int arm = goUp ? wrapIndex(sec + 1, n) : sec;
        const NavEdge& e = g_->edges[L[arm].edge];
        float cw = nd.linkCount >= 3 ? crosswalkDistance(node, L[arm].edge) : minf(2.5f, e.length * 0.4f);
        bool car = (e.flags & EdgeCars) != 0;
        Vec2 a = armPoint(arm, cw, goUp ? -1 : 1), b = armPoint(arm, cw, goUp ? 1 : -1);
        push(a, car ? PedWaypoint::CrossStart : PedWaypoint::Walk, L[arm].edge, arm);
        push(b, car ? PedWaypoint::CrossEnd : PedWaypoint::Walk, L[arm].edge, arm);
        sec = goUp ? arm : wrapIndex(arm - 1, n);
        if (j + 1 < crossingsCount) push(corner(sec), PedWaypoint::Walk, 0xffffffffu, 0);
    }
    if (crossingsCount > 0) push(corner(sec), PedWaypoint::Walk, 0xffffffffu, 0);
    // Sortie sur le trottoir de la branche de départ.
    float back = nd.linkCount >= 3 ? crosswalkDistance(node, L[outLink].edge) + 1.5f : 1.5f;
    push(armPoint(outLink, back, sideOut > 0 ? 1 : -1), PedWaypoint::Walk, 0xffffffffu, 0);
    r.side = sideOut;
    r.inJunction = true;
}

void AiWorld::buildMidblockCrossing(PedAgent& p) {
    PedRoute& r = p.route;
    const PathStep& st = r.path.steps[r.step];
    const NavEdge& e = g_->edges[st.edge];
    float s = minf(r.s + 3.f, e.length - 0.5f);
    r.wpCount = r.wpIndex = 0;
    PedWaypoint a, b;
    a.p = sidewalkPoint(st.edge, st.forward, s, r.side, r.lateral);
    b.p = sidewalkPoint(st.edge, st.forward, s + 2.f, int8_t(-r.side), r.lateral);
    bool car = (e.flags & EdgeCars) != 0;
    a.kind = car ? PedWaypoint::CrossStart : PedWaypoint::Walk;
    b.kind = car ? PedWaypoint::CrossEnd : PedWaypoint::Walk;
    a.crossEdge = b.crossEdge = st.edge;
    a.node = b.node = 0xffffffffu;
    r.wps[r.wpCount++] = a;
    r.wps[r.wpCount++] = b;
    r.side = int8_t(-r.side);
    r.inJunction = true;
    r.s = s + 2.f;
}

bool AiWorld::pedMayCross(const PedAgent& p, const PedWaypoint& w, float timeNeeded) const {
    // Feux : il faut le bonhomme vert.
    if (w.node != 0xffffffffu) {
        const NavNode& nd = g_->nodes[w.node];
        if (nd.signal != 0xffff) {
            const NavLink* L = g_->linksOf(w.node);
            int group = L[w.linkIndex].signalGroup;
            if (!pedestriansMayCross(g_->signals[nd.signal], group, time_, timeNeeded * 0.6f)) return false;
        }
    }
    // Voitures : pas de traversée si une voiture arrive ou est dans le carrefour vers cette rue.
    const NavEdge& e = g_->edges[w.crossEdge];
    float crossAlong = 0;
    {
        float best = 1e9f, acc = 0;
        for (uint32_t k = 0; k + 1 < e.pointCount; ++k) {
            Vec2 a = g_->points[e.firstPoint + k], b = g_->points[e.firstPoint + k + 1];
            float t;
            Vec2 q = closestOnSegment(w.p, a, b, &t);
            float d = distSq(q, w.p);
            float l = dist(a, b);
            if (d < best) { best = d; crossAlong = acc + t * l; }
            acc += l;
        }
    }
    for (int dirIdx = 0; dirIdx < 2; ++dirIdx) {
        bool fw = dirIdx == 1;
        for (int ci = laneHead_[size_t(listIndex(w.crossEdge, fw))]; ci >= 0; ci = cars_[size_t(ci)].listNext) {
            const CarAgent& c = cars_[size_t(ci)];
            float along;
            if (c.inJunction) along = fw ? (c.ju - c.jStartBack) : e.length - (c.ju - c.jStartBack);
            else along = fw ? c.s : e.length - c.s;
            float d = fw ? crossAlong - along : along - crossAlong; // distance devant la voiture
            d -= c.length * 0.5f;
            if (d < -c.length - 1.5f) continue;              // déjà passée
            if (c.speed < 0.4f) continue;                     // arrêtée : elle nous attendra (on la contourne)
            // Voiture lente et pas trop près : elle a largement le temps de freiner.
            if (c.speed < 2.f && d > 4.f) continue;
            if (d < 4.f) return false;                        // trop près
            // Plus on attend, plus on accepte un petit trou dans la circulation.
            float patience = p.route.waitTime > 20.f ? 0.6f : 1.f;
            if (d / c.speed < (timeNeeded + 1.5f) * patience) return false;
        }
    }
    // Voitures en train de tourner vers cette rue.
    if (w.node != 0xffffffffu) {
        for (const CarAgent& c : cars_) {
            if (!c.active) continue;
            if (c.inJunction && c.junctionNode == w.node && c.step + 1 < c.path.count && c.path.steps[c.step + 1].edge == w.crossEdge &&
                c.speed > 0.4f)
                return false;
        }
    }
    return true;
}

void AiWorld::pedRouteTarget(int i, float dt, Vec2& target, float& speed, bool& hold) {
    PedAgent& p = peds_[size_t(i)];
    PedRoute& r = p.route;
    hold = false;
    speed = p.walkSpeed * p.speedFactor;
    target = p.pos;
    if (r.ticket || !r.path.valid || r.arrived) {
        hold = true;
        return;
    }
    if (r.inJunction) {
        PedWaypoint& w = r.wps[r.wpIndex];
        float reach = w.kind == PedWaypoint::Walk ? 0.9f : 0.6f;
        if (w.kind == PedWaypoint::CrossStart && dist(p.pos, w.p) < 0.9f) {
            const PedWaypoint& endW = r.wps[r.wpIndex + 1 < r.wpCount ? r.wpIndex + 1 : r.wpIndex];
            float needed = dist(w.p, endW.p) / maxf(speed, 0.5f);
            if (!pedMayCross(p, w, needed)) {
                hold = true;
                r.waitingToCross = true;
                r.waitTime += dt;
                target = w.p;
                return;
            }
            r.waitingToCross = false;
            r.waitTime = 0;
            p.onRoad = true;
            p.crossingEdge = w.crossEdge;
            p.crossingNode = w.node;
            stats.crossings++;
            r.wpIndex++;
        } else if (dist(p.pos, w.p) < reach) {
            if (w.kind == PedWaypoint::CrossEnd) {
                p.onRoad = false;
                p.crossingEdge = p.crossingNode = 0xffffffffu;
            }
            r.wpIndex++;
        }
        if (r.wpIndex >= r.wpCount) {
            r.inJunction = false;
            p.onRoad = false;
            p.crossingEdge = p.crossingNode = 0xffffffffu;
            if (r.wps[0].node == 0xffffffffu) {
                // Traversée en pleine rue : on reste sur le même tronçon.
            } else if (r.step + 1 < r.path.count) {
                const PathStep& nx = r.path.steps[r.step + 1];
                uint32_t nodeId = r.wps[0].node;
                float back = g_->nodes[nodeId].linkCount >= 3 ? crosswalkDistance(nodeId, nx.edge) + 1.5f : 1.5f;
                enterPedStep(p, r.step + 1, minf(back, edgeLen(nx.edge) * 0.45f));
            }
        } else {
            // Pendant la traversée on presse le pas.
            if (p.onRoad) speed *= 1.25f;
            target = r.wps[r.wpIndex].p;
            return;
        }
    }
    const PathStep& st = r.path.steps[r.step];
    const NavEdge& e = g_->edges[st.edge];
    bool last = r.step == r.path.count - 1;
    uint32_t endNode = st.forward ? e.b : e.a;
    // Progression : projection de la position sur le tronçon.
    {
        float best = 1e9f, acc = 0, along = 0;
        for (uint32_t k = 0; k + 1 < e.pointCount; ++k) {
            Vec2 a = g_->points[e.firstPoint + k], b = g_->points[e.firstPoint + k + 1];
            float t;
            Vec2 q = closestOnSegment(p.pos, a, b, &t);
            float d = distSq(q, p.pos);
            float l = dist(a, b);
            if (d < best) { best = d; along = acc + t * l; }
            acc += l;
        }
        float sNew = st.forward ? along : e.length - along;
        if (sNew > r.s - 1.f) r.s = maxf(r.s, sNew);
    }
    if (last) {
        float goalS = st.forward ? r.path.goalAlong : e.length - r.path.goalAlong;
        int8_t need = neededSide(*g_, r.path, r.finalPoint);
        if (need != 0 && need != r.side && r.s < goalS - 3.f && (e.flags & EdgeCars) && !isMedian(e, st.forward, need)) {
            buildMidblockCrossing(p);
            target = r.wps[0].p;
            return;
        }
        if (r.s >= goalS - 1.5f || dist(p.pos, sidewalkPoint(st.edge, st.forward, goalS, r.side, r.lateral)) < 1.0f) {
            target = r.finalPoint;
            if (dist(p.pos, r.finalPoint) < 0.6f) {
                r.arrived = true;
                hold = true;
                stats.pedArrivals++;
            }
            return;
        }
        target = sidewalkPoint(st.edge, st.forward, minf(r.s + 2.5f, goalS), r.side, r.lateral);
        return;
    }
    const NavNode& nd = g_->nodes[endNode];
    float back = nd.linkCount >= 3 ? crosswalkDistance(endNode, st.edge) + 1.5f : 1.5f;
    back = minf(back, e.length * 0.45f);
    float endS = e.length - back;
    // Dans les virages, la projection sur l'axe retarde : on regarde aussi la distance réelle.
    bool atEnd = r.s >= endS - 0.6f || dist(p.pos, sidewalkPoint(st.edge, st.forward, endS, r.side, r.lateral)) < 0.9f;
    if (atEnd) {
        // Entrée dans le carrefour.
        const PathStep& nx = r.path.steps[r.step + 1];
        const NavLink* L = g_->linksOf(endNode);
        int inLink = -1, outLink = -1;
        for (int k = 0; k < nd.linkCount; ++k) {
            if (L[k].edge == st.edge && L[k].other == (st.forward ? e.a : e.b) && inLink < 0) inLink = k;
            if (L[k].edge == nx.edge && L[k].forward == nx.forward && outLink < 0) outLink = k;
        }
        if (inLink < 0 || outLink < 0) {
            // Ne devrait pas arriver : on recommence le chemin.
            r.arrived = true;
            stats.pathFailures++;
            return;
        }
        int8_t sideOut = r.side;
        if (r.step + 1 == r.path.count - 1) {
            int8_t need = neededSide(*g_, r.path, r.finalPoint);
            if (need != 0) sideOut = need;
        }
        // Pas de trottoir côté terre-plein : on passe de l'autre côté.
        if (isMedian(g_->edges[nx.edge], nx.forward, sideOut)) sideOut = int8_t(-sideOut);
        buildJunctionWaypoints(p, endNode, inLink, outLink, sideOut);
        target = r.wps[0].p;
        return;
    }
    // Cible devant nous, à au moins 1,5 m (sinon on avance la cible le long du trottoir).
    float sT = minf(r.s + 2.5f, endS);
    target = sidewalkPoint(st.edge, st.forward, sT, r.side, r.lateral);
    while (sT < endS && dist(p.pos, target) < 1.5f) {
        sT = minf(sT + 1.5f, endS);
        target = sidewalkPoint(st.edge, st.forward, sT, r.side, r.lateral);
        r.s = maxf(r.s, sT - 2.5f);
    }
}

void AiWorld::updatePeds(float dt) {
    auto t0 = std::chrono::steady_clock::now();
    uint64_t ops = 0;
    int searches = 2; // contournements calculés au plus par image
    if (obstacles_) {
        pedBefore_.resize(peds_.size());
        for (size_t i = 0; i < peds_.size(); ++i) pedBefore_[i] = peds_[i].pos;
    }
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (!p.active || p.carSeat >= 0) continue;
        Vec2 target = p.pos;
        float speed = 0;
        bool hold = true;
        switch (p.move) {
            case PedMove::Route: pedRouteTarget(i, dt, target, speed, hold); break;
            case PedMove::GoTo:
                if (obstacles_) p.target = obstacles_->nearestFree(p.target, 4.f);
                target = p.target;
                speed = p.walkSpeed * p.speedFactor;
                hold = dist(p.pos, target) < 0.4f;
                break;
            case PedMove::FleeFrom: {
                Vec2 away = normalizeOr(p.pos - p.target, dirOf(p.heading));
                target = p.pos + away * 4.f;
                if (obstacles_ && !obstacles_->lineFree(p.pos, target)) // dos au mur : on fuit de côté
                    for (float turn : {0.7f, -0.7f, 1.4f, -1.4f, 2.1f, -2.1f}) {
                        Vec2 t = p.pos + dirOf(headingOf(away) + turn) * 4.f;
                        if (obstacles_->lineFree(p.pos, t)) { target = t; break; }
                    }
                speed = p.walkSpeed * p.speedFactor;
                hold = false;
                break;
            }
            default: break;
        }
        Vec2 desired(0, 0);
        if (!hold) {
            if (obstacles_) target = aroundObstacles(p, target, dt, searches);
            Vec2 d = target - p.pos;
            float l = length(d);
            if (l > 0.05f) {
                float sp = speed;
                bool finalApproach = p.move == PedMove::GoTo || (p.move == PedMove::Route && p.route.step == p.route.path.count - 1 && !p.route.inJunction);
                if (finalApproach && l < 1.2f) sp *= maxf(0.3f, l / 1.2f);
                desired = d / l * sp;
            }
        }
        // Évitement des autres piétons (prédictif + séparation).
        Vec2 avoid(0, 0);
        Vec2 fwd = normalizeOr(desired, dirOf(p.heading));
        int cx = int(std::floor(p.pos.x / kGridCell)), cz = int(std::floor(p.pos.z / kGridCell));
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                int key = int((uint32_t(cx + dx) * 73856093u ^ uint32_t(cz + dz) * 19349663u) & uint32_t(kGridBuckets - 1));
                for (int j = gridHead_[size_t(key)]; j >= 0; j = gridNext_[size_t(j)]) {
                    if (j == i) continue;
                    const PedAgent& o = peds_[size_t(j)];
                    ++ops;
                    Vec2 rel = o.pos - p.pos;
                    float d2 = lengthSq(rel);
                    if (d2 > 16.f || d2 < 1e-6f) continue;
                    float d = std::sqrt(d2);
                    float R = p.radius + o.radius + 0.12f;
                    if (d < R + 0.35f) avoid -= rel / d * ((R + 0.35f - d) * 3.f);
                    Vec2 relV = o.vel - desired;
                    float rv2 = lengthSq(relV);
                    if (rv2 > 1e-4f) {
                        float tca = -dot(rel, relV) / rv2;
                        if (tca > 0 && tca < 2.5f) {
                            Vec2 closest = rel + relV * tca;
                            float dm = length(closest);
                            if (dm < R + 0.35f) {
                                Vec2 away = dm > 1e-3f ? -closest / dm : -rightOf(fwd);
                                // Garde sa droite quand on se croise de face.
                                if (dot(o.vel, fwd) < -0.2f) away += rightOf(fwd) * 0.6f;
                                avoid += away * ((R + 0.35f - dm) / (tca + 0.4f) * 1.6f);
                            }
                        }
                    }
                }
            }
        // Les voitures : on ne marche jamais dedans.
        {
            int ccx = int(std::floor(p.pos.x / kCarCell)), ccz = int(std::floor(p.pos.z / kCarCell));
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx)
                    for (int j = carGridHead_[size_t(carGridKey(ccx + dx, ccz + dz))]; j >= 0; j = carGridNext_[size_t(j)]) {
                        const CarAgent& c = cars_[size_t(j)];
                        ++ops;
                        Vec2 f = dirOf(c.heading), rr = rightOf(f);
                        Vec2 d = p.pos - c.pos;
                        float lx = clampf(dot(d, f), -c.length * 0.5f, c.length * 0.5f);
                        float lz = clampf(dot(d, rr), -c.width * 0.5f, c.width * 0.5f);
                        Vec2 q = c.pos + f * lx + rr * lz;
                        Vec2 away = p.pos - q;
                        float dd = length(away);
                        float margin = p.radius + 0.45f + (c.speed > 1.f ? 0.6f : 0.f);
                        if (dd < margin) avoid += normalizeOr(away, -rr) * ((margin - dd) * 5.f);
                        // Voiture entre nous et notre but : on la contourne par le côté le plus court.
                        if (dd < margin + 1.2f && lengthSq(desired) > 0.01f) {
                            Vec2 n = normalizeOr(away, -rr);
                            if (dot(desired, n) < 0.f) {
                                Vec2 tang = rightOf(n);
                                if (dot(tang, desired) < 0.f) tang = -tang;
                                avoid += tang * (length(desired) * 0.9f);
                            }
                        }
                    }
        }
        // Les piétons qui attendent au bord du trottoir ne bougent pas pour rien.
        Vec2 newVel = desired + clampLength(avoid, 2.2f);
        float maxSp = maxf(speed, p.walkSpeed) * 1.15f + 0.3f;
        newVel = clampLength(newVel, maxSp);
        if (hold && lengthSq(avoid) < 0.04f) newVel = {0, 0};
        float k = minf(1.f, dt * 7.f);
        p.vel = p.vel + (newVel - p.vel) * k;
        p.pos += p.vel * dt;
        float sp = length(p.vel);
        if (sp > 0.15f) p.heading = headingOf(p.vel);
        else if (!hold && lengthSq(desired) > 0.01f) p.heading = headingOf(desired);
        // Blocage : on recalcule le chemin si on ne progresse plus.
        bool shouldMove = !hold && lengthSq(desired) > 0.04f;
        if (shouldMove && sp < 0.1f) p.stuckTime += dt; else p.stuckTime = 0;
        bool special = p.anim > PedAnim::Wait; // animation choisie par le comportement (s'accroupir, filmer...)
        if (p.anim == PedAnim::Dive && p.move == PedMove::GoTo && !hold) { /* plongeon en cours */ }
        else if (p.anim == PedAnim::Dive && p.move == PedMove::GoTo && hold) { p.move = PedMove::None; p.anim = PedAnim::GetUp; }
        else if (special && sp < 0.6f) { /* on garde l'animation du comportement */ }
        else if (p.route.waitingToCross && hold) p.anim = PedAnim::Wait;
        else if (sp < 0.15f) p.anim = PedAnim::Idle;
        else if (p.umbrella && sp < 2.2f && p.action == Action::Routine) p.anim = PedAnim::Umbrella;
        else if (p.action == Action::Routine && p.archetype >= 0 && p.activity >= 0 &&
                 cfg_.population.activities[size_t(p.activity)].run) p.anim = PedAnim::Jog;
        else if (p.action == Action::Routine && p.activity >= 0 &&
                 cfg_.population.activities[size_t(p.activity)].anim == PedAnim::Carry && sp < 2.2f) p.anim = PedAnim::Carry;
        else if (sp < 2.2f) p.anim = PedAnim::Walk;
        else if (sp < 4.f) p.anim = PedAnim::Run;
        else p.anim = PedAnim::Sprint;
    }
    // Correction douce des chevauchements (le moteur physique ferait pareil).
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (!p.active || p.carSeat >= 0) continue;
        int gx = int(std::floor(p.pos.x / kGridCell)), gz = int(std::floor(p.pos.z / kGridCell));
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                int key = int((uint32_t(gx + dx) * 73856093u ^ uint32_t(gz + dz) * 19349663u) & uint32_t(kGridBuckets - 1));
                for (int j = gridHead_[size_t(key)]; j >= 0; j = gridNext_[size_t(j)]) {
                    if (j <= i) continue;
                    PedAgent& o = peds_[size_t(j)];
                    Vec2 rel = o.pos - p.pos;
                    float d = length(rel);
                    float R = p.radius + o.radius;
                    if (d < R && d > 1e-4f) {
                        Vec2 push = rel / d * ((R - d) * 0.5f);
                        p.pos -= push;
                        o.pos += push;
                    }
                }
            }
    }
    // Personne n'est jamais à l'intérieur d'une voiture (le moteur physique ferait pareil).
    // Deux passes : un piéton coincé entre deux voitures d'une file sort par le côté.
    for (int pass = 0; pass < 2; ++pass)
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (!p.active || p.carSeat >= 0) continue;
        int ccx = int(std::floor(p.pos.x / kCarCell)), ccz = int(std::floor(p.pos.z / kCarCell));
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                for (int j = carGridHead_[size_t(carGridKey(ccx + dx, ccz + dz))]; j >= 0; j = carGridNext_[size_t(j)]) {
                    const CarAgent& c = cars_[size_t(j)];
                    Vec2 f = dirOf(c.heading), rr = rightOf(f);
                    Vec2 d = p.pos - c.pos;
                    float lx = dot(d, f), lz = dot(d, rr);
                    float hx = c.length * 0.5f + p.radius, hz = c.width * 0.5f + p.radius;
                    if (std::fabs(lx) >= hx || std::fabs(lz) >= hz) continue;
                    // Sortie par le côté le plus proche.
                    if (pass == 0 && hx - std::fabs(lx) < hz - std::fabs(lz)) p.pos += f * ((lx >= 0 ? 1.f : -1.f) * (hx - std::fabs(lx)));
                    else p.pos += rr * ((lz >= 0 ? 1.f : -1.f) * (hz - std::fabs(lz)));
                }
    }
    // Personne n'est jamais dans un mur ni dans un objet.
    if (obstacles_) {
        for (size_t i = 0; i < peds_.size(); ++i) {
            PedAgent& p = peds_[i];
            if (!p.active || p.carSeat >= 0) continue;
            if (!obstacles_->blocked(p.pos)) {
                p.pushTime = maxf(0.f, p.pushTime - dt);
                continue;
            }
            Vec2 was = pedBefore_[i];
            p.pushTime += dt;
            if (obstacles_->blocked(was)) {
                p.pos = obstacles_->nearestFree(p.pos, 30.f);
            } else {
                Vec2 a(p.pos.x, was.z), b(was.x, p.pos.z);
                bool fa = !obstacles_->blocked(a), fb = !obstacles_->blocked(b);
                if (fa && fb) p.pos = distSq(a, was) > distSq(b, was) ? a : b;
                else p.pos = fa ? a : fb ? b : was;
            }
            if (p.pushTime > 4.f && p.move == PedMove::Route) { // bloqué : on reprend le chemin un peu plus loin
                p.pushTime = 0;
                p.route.s += 3.f;
                if (p.route.inJunction && p.route.wpIndex + 1 < p.route.wpCount && !p.onRoad) ++p.route.wpIndex;
            }
        }
    }
    prof_.addOps(AiSystem::PedMovement, ops * 3 + 40 * uint64_t(peds_.size()));
    prof_.addTime(AiSystem::PedMovement, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

} // namespace mai
