// Milara — conduite : suivi de voie, distance de sécurité (modèle IDM), feux, priorités,
// piétons, carrefours sans collision, changement de voie et dépassement simple.
#include "milara_ai/ai_world.h"
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace mai {

namespace {
Vec2 bezier(Vec2 a, Vec2 b, Vec2 c, float t) {
    float u = 1 - t;
    return a * (u * u) + b * (2 * u * t) + c * (t * t);
}
Vec2 bezierTangent(Vec2 a, Vec2 b, Vec2 c, float t) { return (b - a) * (2 * (1 - t)) + (c - b) * (2 * t); }
} // namespace

Vec2 AiWorld::lanePoint(uint32_t edge, bool forward, float s, float lateral, Vec2* dirOut) const {
    const NavEdge& e = g_->edges[edge];
    float along = forward ? s : e.length - s;
    Vec2 dir;
    Vec2 axis = g_->pointAt(edge, clampf(along, 0.f, e.length), &dir);
    Vec2 travel = forward ? dir : -dir;
    if (dirOut) *dirOut = travel;
    return axis + rightOf(travel) * lateral;
}

void AiWorld::placeCar(CarAgent& c) const {
    Vec2 dir;
    if (c.inJunction) {
        float t = clampf(c.ju / c.jlen, 0.f, 1.f);
        c.pos = bezier(c.jp0, c.jp1, c.jp2, t);
        dir = normalizeOr(bezierTangent(c.jp0, c.jp1, c.jp2, t), dirOf(c.heading));
    } else {
        const PathStep& st = c.path.steps[c.step];
        c.pos = lanePoint(st.edge, st.forward, c.s, c.lateral, &dir);
    }
    c.heading = headingOf(dir);
}

float AiWorld::turnAngle(const CarAgent& c, int k) const {
    if (k + 1 >= c.path.count) return 0;
    const PathStep& a = c.path.steps[k];
    const PathStep& b = c.path.steps[k + 1];
    Vec2 da, db;
    lanePoint(a.edge, a.forward, edgeLen(a.edge), 0, &da);
    lanePoint(b.edge, b.forward, 0, 0, &db);
    if (a.edge == b.edge) return kPi; // demi-tour
    return wrapAngle(headingOf(db) - headingOf(da));
}

int AiWorld::chooseLane(const CarAgent& c, int k) const {
    const PathStep& st = c.path.steps[k];
    const NavEdge& e = g_->edges[st.edge];
    int lanes = st.forward ? e.lanesAB : e.lanesBA;
    if (lanes <= 1) return 0;
    float turn = turnAngle(c, k);
    // Angle positif = vers la droite (repère du jeu).
    if (turn > 0.5f) return lanes - 1;   // tourne à droite : voie de droite
    if (turn < -0.5f) return 0;          // tourne à gauche : voie de gauche
    return c.lane < lanes ? c.lane : lanes - 1;
}

void AiWorld::computeJunctionCurve(CarAgent& c, int laneB) const {
    const PathStep& a = c.path.steps[c.step];
    const PathStep& b = c.path.steps[c.step + 1];
    uint32_t node = a.forward ? g_->edges[a.edge].b : g_->edges[a.edge].a;
    float rA = junctionRadius(node, a.edge), rB = junctionRadius(node, b.edge);
    Vec2 dA, dB;
    c.jp0 = lanePoint(a.edge, a.forward, edgeLen(a.edge) - rA, c.lateral, &dA);
    float latB = g_->laneOffset(b.edge, b.forward, laneB);
    c.jp2 = lanePoint(b.edge, b.forward, rB, latB, &dB);
    float d = dist(c.jp0, c.jp2);
    if (a.edge == b.edge) {
        // Demi-tour au bout d'une impasse : on contourne par l'avant.
        c.jp1 = (c.jp0 + c.jp2) * 0.5f + dA * (d * 0.9f + 3.f);
    } else {
        // Point de contrôle à l'intersection des deux voies : la courbe part dans l'axe de la
        // voie d'entrée et arrive dans l'axe de la voie de sortie (elle ne mord pas en face).
        float den = cross(dA, dB);
        bool ok = false;
        if (std::fabs(den) > 0.15f) {
            float t = cross(c.jp2 - c.jp0, dB) / den;
            Vec2 x = c.jp0 + dA * t;
            float u = dot(c.jp2 - x, dB);
            if (t > 0.2f && u > 0.2f && t < d * 1.5f + 2.f && u < d * 1.5f + 2.f) {
                c.jp1 = x;
                ok = true;
            }
        }
        if (!ok) {
            Vec2 p1 = c.jp0 + dA * (d * 0.5f), p2 = c.jp2 - dB * (d * 0.5f);
            c.jp1 = (p1 + p2) * 0.5f;
        }
    }
    float len = 0;
    Vec2 prev = c.jp0;
    for (int k = 1; k <= 8; ++k) {
        Vec2 q = bezier(c.jp0, c.jp1, c.jp2, float(k) / 8.f);
        len += dist(prev, q);
        prev = q;
    }
    c.jlen = maxf(len, 0.5f);
    c.jStartBack = rA;
    c.junctionNode = node;
    c.nextLane = laneB;
}

void AiWorld::noteWhy(int car, const char* fmt, ...) const {
    if (car != explainCar_) return;
    va_list ap;
    va_start(ap, fmt);
    char* w = const_cast<char*>(why_);
    std::vsnprintf(w, sizeof(why_), fmt, ap);
    va_end(ap);
}

int AiWorld::futureTrack(const CarAgent& c, Vec2* out, int maxN, float step, float look) const {
    int n = 0;
    for (float d = step; d <= look && n < maxN; d += step) {
        Vec2 p;
        if (c.inJunction) {
            float u = c.ju + d;
            if (u <= c.jlen) p = bezier(c.jp0, c.jp1, c.jp2, u / c.jlen);
            else {
                const PathStep& b = c.path.steps[c.step + 1];
                float rB = junctionRadius(c.junctionNode, b.edge);
                p = lanePoint(b.edge, b.forward, minf(rB + (u - c.jlen), edgeLen(b.edge)), g_->laneOffset(b.edge, b.forward, c.nextLane));
            }
        } else {
            const PathStep& a = c.path.steps[c.step];
            float len = edgeLen(a.edge);
            float sd = c.s + d;
            if (c.step + 1 < c.path.count) {
                uint32_t node = a.forward ? g_->edges[a.edge].b : g_->edges[a.edge].a;
                float rA = junctionRadius(node, a.edge);
                if (sd <= len - rA) p = lanePoint(a.edge, a.forward, sd, c.targetLateral);
                else {
                    // Approximation du virage : de l'entrée du carrefour à l'entrée de la rue suivante.
                    const PathStep& b = c.path.steps[c.step + 1];
                    float rB = junctionRadius(node, b.edge);
                    Vec2 p0 = lanePoint(a.edge, a.forward, len - rA, c.targetLateral);
                    Vec2 p2 = lanePoint(b.edge, b.forward, rB, g_->laneOffset(b.edge, b.forward, chooseLane(c, c.step + 1)));
                    float span = maxf(dist(p0, p2), 0.5f);
                    float t = (sd - (len - rA)) / span;
                    if (t <= 1.f) p = lerp(p0, p2, t);
                    else p = lanePoint(b.edge, b.forward, minf(rB + (t - 1.f) * span, edgeLen(b.edge)), g_->laneOffset(b.edge, b.forward, chooseLane(c, c.step + 1)));
                }
            } else {
                p = lanePoint(a.edge, a.forward, minf(sd, len), c.targetLateral);
            }
        }
        out[n++] = p;
    }
    return n;
}

void AiWorld::rebuildCarLists() {
    for (uint32_t li : touchedLanes_) laneHead_[li] = -1;
    touchedLanes_.clear();
    std::fill(carGridHead_.begin(), carGridHead_.end(), -1);
    for (int i = 0; i < int(cars_.size()); ++i) {
        if (!cars_[size_t(i)].active) continue;
        int k = carGridKey(int(std::floor(cars_[size_t(i)].pos.x / kCarCell)), int(std::floor(cars_[size_t(i)].pos.z / kCarCell)));
        carGridNext_[size_t(i)] = carGridHead_[size_t(k)];
        carGridHead_[size_t(k)] = i;
    }
    for (int i = 0; i < int(cars_.size()); ++i) {
        CarAgent& c = cars_[size_t(i)];
        if (!c.active) continue;
        int k = c.inJunction ? c.step + 1 : c.step;
        const PathStep& st = c.path.steps[k];
        int li = listIndex(st.edge, st.forward);
        if (laneHead_[size_t(li)] < 0) touchedLanes_.push_back(uint32_t(li));
        c.listNext = laneHead_[size_t(li)];
        laneHead_[size_t(li)] = i;
    }
}

void AiWorld::startCarPath(CarAgent& c) {
    if (!c.path.valid || c.path.count == 0) { c.arrived = true; return; }
    const PathStep& st = c.path.steps[0];
    float len = edgeLen(st.edge);
    c.step = 0;
    c.s = st.forward ? c.path.startAlong : len - c.path.startAlong;
    int lanes = st.forward ? g_->edges[st.edge].lanesAB : g_->edges[st.edge].lanesBA;
    if (c.lane >= lanes) c.lane = lanes - 1;
    if (c.lane < 0) c.lane = 0;
    c.targetLateral = g_->laneOffset(st.edge, st.forward, c.lane);
    c.arrived = false;
}

// Vérifie qu'on peut entrer dans le carrefour sans croiser la trajectoire d'une autre voiture.
bool AiWorld::junctionClear(int i, uint32_t node, uint32_t edgeB, bool fwB, int laneB, EntityId* who) const {
    if (who) *who = kNoEntity;
    const CarAgent& me = cars_[size_t(i)];
    CarAgent tmp = me;
    computeJunctionCurve(tmp, laneB);
    Vec2 mine[9];
    for (int k = 0; k <= 8; ++k) mine[k] = bezier(tmp.jp0, tmp.jp1, tmp.jp2, float(k) / 8.f);
    const PathStep& myA = me.path.steps[me.step];
    float myTurn = turnAngle(me, me.step);
    const NavEdge& eA = g_->edges[myA.edge];
    for (int j = 0; j < int(cars_.size()); ++j) {
        if (j == i) continue;
        const CarAgent& o = cars_[size_t(j)];
        if (!o.active) continue;
        bool inBox = (o.inJunction || o.committed) && o.junctionNode == node;
        const PathStep* oA = &o.path.steps[o.step];
        if (inBox) {
            // Même arrivée, même voie : simple file, l'IDM s'en occupe.
            if (oA->edge == myA.edge && oA->forward == myA.forward && std::fabs(o.jp0.x - tmp.jp0.x) + std::fabs(o.jp0.z - tmp.jp0.z) < 1.0f &&
                o.step + 1 < o.path.count && o.path.steps[o.step + 1].edge == edgeB)
                continue;
            float t0 = o.inJunction ? clampf(o.ju / o.jlen, 0.f, 1.f) : 0.f;
            for (int k = 0; k <= 8; ++k) {
                float t = t0 + (1 - t0) * float(k) / 8.f;
                Vec2 q = bezier(o.jp0, o.jp1, o.jp2, t);
                for (int m = 0; m <= 8; ++m)
                    if (distSq(q, mine[m]) < 3.0f * 3.0f) { noteWhy(i, "voiture %u dans le carrefour", o.id); if (who) *who = o.id; return false; }
            }
            continue;
        }
        if (o.inJunction || o.committed || o.arrived || o.step + 1 >= o.path.count) continue;
        // Voitures sur le point d'entrer (pas encore dans le carrefour).
        const NavEdge& oe = g_->edges[oA->edge];
        uint32_t oNode = oA->forward ? oe.b : oe.a;
        if (oNode != node || oA->edge == myA.edge) continue;
        float oDist = oe.length - junctionRadius(node, oA->edge) - o.s - o.length * 0.5f;
        if (oDist > 45.f || o.speed < 0.5f) continue;
        float tArrive = oDist / maxf(o.speed, 0.1f);
        // Feux : une voiture au rouge qui peut s'arrêter ne compte pas.
        int oGroup = signalGroupFor(node, oA->edge);
        if (oGroup != 0xff) {
            LightState ls = lightFor(node, oGroup);
            if (ls.light == Light::Red && oDist > o.speed * o.speed / (2 * 5.f)) continue;
        }
        bool oPriority;
        int myGroup = signalGroupFor(node, myA.edge);
        if (myGroup != 0xff) {
            float oTurn = turnAngle(o, o.step);
            oPriority = myTurn < -0.5f && oTurn > -0.5f; // en tournant à gauche on laisse passer
        } else if (oe.priority != eA.priority) {
            oPriority = oe.priority > eA.priority;
        } else {
            // Priorité à droite.
            const NavLink* L = g_->linksOf(node);
            float aMine = 0, aOther = 0;
            for (int k = 0; k < g_->nodes[node].linkCount; ++k) {
                if (L[k].edge == myA.edge) aMine = L[k].angle;
                if (L[k].edge == oA->edge) aOther = L[k].angle;
            }
            float rel = wrapAngle(aOther - aMine);
            oPriority = rel < -0.35f && rel > -2.8f;
        }
        if (me.yieldTime > 6.f + float(me.id % 5) && tArrive > 1.6f) continue; // on finit par s'engager
        float horizon = oPriority ? 4.5f : 1.6f;
        if (tArrive > horizon) continue;
        CarAgent ot = o;
        if (ot.step + 1 >= ot.path.count) continue;
        computeJunctionCurve(ot, chooseLane(ot, ot.step + 1));
        for (int k = 0; k <= 8; ++k) {
            Vec2 q = bezier(ot.jp0, ot.jp1, ot.jp2, float(k) / 8.f);
            for (int m = 0; m <= 8; ++m)
                if (distSq(q, mine[m]) < 3.0f * 3.0f) { noteWhy(i, "laisse passer la voiture %u (prio %d, %.1f s)", o.id, int(oPriority), tArrive); if (who) *who = o.id; return false; }
        }
    }
    // Aucune voiture arrêtée ne doit se trouver sur notre courbe (rues qui se chevauchent).
    {
        Vec2 path[40];
        int np = 0;
        for (int k = 0; k <= 8; ++k) path[np++] = mine[k];
        for (int k = 1; k <= 6 && np < 40; ++k) {
            float sB = junctionRadius(node, edgeB) + float(k) * 1.5f;
            if (sB > edgeLen(edgeB)) break;
            path[np++] = lanePoint(edgeB, fwB, sB, g_->laneOffset(edgeB, fwB, laneB));
        }
        Vec2 myFwd = dirOf(me.heading);
        for (int j = 0; j < int(cars_.size()); ++j) {
            if (j == i) continue;
            const CarAgent& o = cars_[size_t(j)];
            if (!o.active || o.speed > 1.f || distSq(o.pos, me.pos) > 50.f * 50.f) continue;
            if (dot(o.pos - me.pos, myFwd) < 0.f) continue;
            // Les voitures déjà sur la rue de sortie, dans notre voie : simple file.
            if (!o.inJunction && o.path.steps[o.step].edge == edgeB && o.path.steps[o.step].forward == fwB) continue;
            Vec2 of = dirOf(o.heading), orr = rightOf(of);
            for (int k = 0; k < np; ++k) {
                Vec2 d = path[k] - o.pos;
                if (std::fabs(dot(d, of)) < o.length * 0.5f + me.width * 0.5f + 0.05f &&
                    std::fabs(dot(d, orr)) < o.width * 0.5f + me.width * 0.5f + 0.05f) {
                    noteWhy(i, "voiture %u arretee sur ma courbe", o.id);
                    if (who) *who = o.id;
                    return false;
                }
            }
        }
    }
    // Pas d'arrêt au milieu du carrefour : il faut de la place à la sortie.
    float need = junctionRadius(node, edgeB) + me.length + 1.5f;
    for (int ci = laneHead_[size_t(listIndex(edgeB, fwB))]; ci >= 0; ci = cars_[size_t(ci)].listNext) {
        if (ci == i) continue;
        const CarAgent& o = cars_[size_t(ci)];
        float os = o.inJunction ? o.ju - o.jStartBack : o.s;
        float latB = g_->laneOffset(edgeB, fwB, laneB);
        float olat = o.inJunction ? g_->laneOffset(edgeB, fwB, o.nextLane) : o.lateral;
        if (std::fabs(olat - latB) > 2.2f) continue;
        if (os - o.length * 0.5f < need && o.speed < 2.f) { noteWhy(i, "pas de place a la sortie (voiture %u)", o.id); if (who) *who = o.id; return false; }
    }
    // Piétons sur les passages de l'entrée ou de la sortie.
    for (const ActiveCrossing& ac : crossings_)
        if (ac.node == node && (ac.edge == myA.edge || ac.edge == edgeB)) { noteWhy(i, "pieton %d sur le passage", ac.ped); return false; }
    return true;
}

float AiWorld::carDesiredAccel(int i, float dt) {
    CarAgent& c = cars_[size_t(i)];
    const DriveStyle& ds = c.style;
    if (c.freeDrive) return 0.f; // conduite libre : freeAdvance s'en charge
    if (c.parked || c.arrived) {
        c.stopReason = c.parked ? CarStop::Parked : CarStop::None;
        return -ds.brake * 2.f;
    }
    const PathStep& st = c.path.steps[c.step];
    const NavEdge& e = g_->edges[st.edge];
    float v = c.speed;
    float v0 = e.speedLimit * ds.speedFactor;
    if (c.inJunction) {
        float turn = std::fabs(turnAngle(c, c.step));
        v0 = minf(v0, lerpf(e.speedLimit, 4.5f, saturate(turn / (kPi * 0.5f))));
    }
    if (c.pullOver > 0.f) v0 = minf(v0, cfg_.driving.pullOverSpeed); // on se range pour la sirène
    // Obstacle le plus proche devant : (distance libre, vitesse).
    float gap = 1e9f, leadV = 0;
    CarStop reason = CarStop::None;
    float aCap = 1e9f;
    bool creep = false;
    EntityId blocker = kNoEntity;
    auto obstacle = [&](float g, float lv, CarStop r, EntityId who = kNoEntity) {
        if (g < gap) { gap = g; leadV = lv; reason = r; blocker = who; }
    };
    bool ghost = c.ghostTimer > 0;
    // 1) Voitures devant, sur le tronçon courant puis les suivants.
    float myS = c.inJunction ? c.ju - c.jStartBack : c.s;
    int k = c.inJunction ? c.step + 1 : c.step;
    float base = -myS; // distance de piste au début du tronçon k
    float myLat = c.inJunction ? g_->laneOffset(c.path.steps[k].edge, c.path.steps[k].forward, c.nextLane) : c.lateral;
    float myLat2 = c.inJunction ? myLat : c.targetLateral;
    for (int depth = 0; depth < 3 && k < c.path.count; ++depth, ++k) {
        const PathStep& ps = c.path.steps[k];
        float lenK = edgeLen(ps.edge);
        if (depth > 0) {
            int lane = chooseLane(c, k);
            myLat = myLat2 = g_->laneOffset(ps.edge, ps.forward, lane);
        }
        for (int ci = laneHead_[size_t(listIndex(ps.edge, ps.forward))]; ci >= 0; ci = cars_[size_t(ci)].listNext) {
            if (ci == i) continue;
            const CarAgent& o = cars_[size_t(ci)];
            float os = o.inJunction ? o.ju - o.jStartBack : o.s;
            float d = base + os;
            if (d <= 0.f) continue;
            float olat = o.inJunction ? g_->laneOffset(ps.edge, ps.forward, o.nextLane) : o.lateral;
            float olat2 = o.inJunction ? olat : o.targetLateral;
            float halfW = (c.width + o.width) * 0.5f + 0.35f;
            bool overlap = std::fabs(olat - myLat) < halfW || std::fabs(olat - myLat2) < halfW ||
                           std::fabs(olat2 - myLat) < halfW;
            if (!overlap) continue;
            obstacle(d - (c.length + o.length) * 0.5f, o.speed, o.parked ? CarStop::Parked : CarStop::Queue, o.id);
            if (d - (c.length + o.length) * 0.5f < 3.f) noteWhy(i, "file derriere la voiture %u", o.id);
        }
        base += lenK;
        if (base > 90.f) break;
    }
    // 2) Carrefour suivant : feu, priorité, piétons, place pour entrer.
    c.indicator = 0;
    if (!c.inJunction && c.step + 1 < c.path.count) {
        uint32_t node = st.forward ? e.b : e.a;
        const NavNode& nd = g_->nodes[node];
        float rj = junctionRadius(node, st.edge);
        float toCurve = e.length - rj - c.s - c.length * 0.5f; // pare-chocs -> début de la courbe
        float turn = turnAngle(c, c.step);
        if (toCurve < 40.f) c.indicator = turn > 0.5f ? 1 : (turn < -0.5f ? -1 : 0);
        // Vitesse de virage.
        float vTurn = c.path.steps[c.step + 1].edge == st.edge ? 2.5f : lerpf(e.speedLimit, 4.5f, saturate(std::fabs(turn) / (kPi * 0.5f)));
        if (v > vTurn && toCurve > 0) aCap = minf(aCap, (vTurn * vTurn - v * v) / (2.f * maxf(toCurve, 1.f)));
        bool junction = nd.linkCount >= 3 || nd.carLinks <= 1;
        if (junction && toCurve < 50.f && !c.committed) {
            bool mustStop = false;
            int group = signalGroupFor(node, st.edge);
            if (group != 0xff && !ds.runsRedLights) {
                LightState ls = lightFor(node, group);
                if (ls.light == Light::Red) mustStop = true;
                else if (ls.light == Light::Amber && toCurve > v * v / (2.f * ds.brake * 1.6f) + 1.f) mustStop = true;
                if (mustStop) obstacle(toCurve - 0.5f, 0, CarStop::Light);
            }
            if (!mustStop && toCurve < v * v / (2.f * ds.brake) + 12.f) {
                const PathStep& nx = c.path.steps[c.step + 1];
                int laneB = chooseLane(c, c.step + 1);
                EntityId who = kNoEntity;
                if (!ghost && !junctionClear(i, node, nx.edge, nx.forward, laneB, &who)) {
                    obstacle(toCurve - 0.5f, 0, CarStop::Yield, who);
                    if (v < 0.5f) c.yieldTime += dt;
                } else {
                    c.yieldTime = 0;
                }
            }
        }
    }
    // 3) Piétons sur la chaussée devant (traversée hors passage, par exemple).
    {
        Vec2 fwd = dirOf(c.heading);
        Vec2 front = c.pos + fwd * (c.length * 0.5f);
        float look = 4.f + v * 1.6f;
        Vec2 far = front + fwd * look;
        int x0 = int(std::floor((minf(front.x, far.x) - 2.f) / kGridCell)), x1 = int(std::floor((maxf(front.x, far.x) + 2.f) / kGridCell));
        int z0 = int(std::floor((minf(front.z, far.z) - 2.f) / kGridCell)), z1 = int(std::floor((maxf(front.z, far.z) + 2.f) / kGridCell));
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx) {
                int key = int((uint32_t(cx) * 73856093u ^ uint32_t(cz) * 19349663u) & uint32_t(kGridBuckets - 1));
                for (int j = gridHead_[size_t(key)]; j >= 0; j = gridNext_[size_t(j)]) {
                    const PedAgent& p = peds_[size_t(j)];
                    Vec2 rel = p.pos - front;
                    float ahead = dot(rel, fwd);
                    if (ahead < -c.length * 0.6f || ahead > look) continue;
                    // Le piéton est dans notre couloir, ou y entre bientôt.
                    float side = dot(rel, rightOf(fwd));
                    float sideV = dot(p.vel, rightOf(fwd));
                    float soon = side + sideV * 1.2f;
                    // Après une longue attente on passe tout près (le piéton s'écarte).
                    float half = c.width * 0.5f + (c.waitTime > 6.f ? 0.15f : 0.6f);
                    if (std::fabs(side) > half && (std::fabs(soon) > half || side * soon > 0)) continue;
                    // Flot continu de piétons : après une attente on avance au pas, ils s'écartent
                    // (on ne s'arrête plus que pour ceux qui sont collés au pare-chocs).
                    if (c.pedWait > 3.f) { creep = true; continue; }
                    // Un piéton qui marche devant nous dans notre sens : on le suit au pas.
                    obstacle(maxf(ahead - 1.2f, 0.f), maxf(0.f, dot(p.vel, fwd)), CarStop::Pedestrian);
                    if (ahead < 4.f) noteWhy(i, "pieton %d devant", j);
                }
            }
    }
    // 4) Filet de sécurité : toute voiture (même sur une autre rue) qui se trouve sur notre
    //    trajectoire des prochaines secondes.
    {
        Vec2 track[24];
        float stepLen = 1.2f;
        float look = minf(4.f + v * 1.4f, stepLen * 24);
        int nTrack = futureTrack(c, track, 24, stepLen, look);
        int cx = int(std::floor(c.pos.x / kCarCell)), cz = int(std::floor(c.pos.z / kCarCell));
        int r = v > 8.f ? 3 : 2;
        auto hitIndex = [&](const Vec2* tr, int n, const CarAgent& o, float halfW) {
            Vec2 of = dirOf(o.heading), orr = rightOf(of);
            for (int k = 0; k < n; ++k) {
                Vec2 d = tr[k] - o.pos;
                if (std::fabs(dot(d, of)) < o.length * 0.5f + halfW && std::fabs(dot(d, orr)) < o.width * 0.5f + halfW) return k;
            }
            return -1;
        };
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx)
                for (int j = carGridHead_[size_t(carGridKey(cx + dx, cz + dz))]; j >= 0; j = carGridNext_[size_t(j)]) {
                    if (j == i) continue;
                    const CarAgent& o = cars_[size_t(j)];
                    if (distSq(o.pos, c.pos) > (look + 30.f) * (look + 30.f)) continue;
                    // Une voiture engagée dans un carrefour a la priorité : on ne s'arrête jamais
                    // sur le chemin qui lui reste à faire (sinon chacun attend l'autre).
                    if ((o.inJunction || o.committed) && !c.inJunction && !c.committed &&
                        dot(o.pos - c.pos, dirOf(c.heading)) > -1.f) { // pas une voiture qui nous suit
                        Vec2 herPath[24];
                        int nh = futureTrack(o, herPath, 24, 1.5f, 30.f);
                        float need = (c.width + o.width) * 0.5f + (o.speed < 0.3f ? 0.25f : 0.5f);
                        for (int k2 = 0; k2 < nTrack; ++k2) {
                            bool hit = false;
                            for (int m = 0; m < nh && !hit; ++m) hit = distSq(track[k2], herPath[m]) < need * need;
                            if (hit) {
                                float g = float(k2 + 1) * stepLen - c.length * 0.5f - 1.f;
                                if (!ghost) obstacle(g, 0, CarStop::Junction, o.id);
                                if (g < 3.f) noteWhy(i, "laisse finir la voiture %u engagee", o.id);
                                break;
                            }
                        }
                    }
                    if (distSq(o.pos, c.pos) > (look + 6.f) * (look + 6.f)) continue;
                    if (dot(o.pos - c.pos, dirOf(c.heading)) < -1.f) continue; // derrière nous
                    if (ghost) continue;
                    // Marge réduite contre une voiture arrêtée : on peut la frôler.
                    int kk = hitIndex(track, nTrack, o, c.width * 0.5f + (o.speed < 0.3f ? 0.05f : 0.25f));
                    if (kk < 0) continue;
                    float myD = float(kk + 1) * stepLen;
                    // Conflit croisé : est-ce que je suis aussi sur SA trajectoire ?
                    Vec2 herTrack[24];
                    float herLook = minf(4.f + o.speed * 1.4f, stepLen * 24);
                    int nh = futureTrack(o, herTrack, 24, stepLen, herLook);
                    int kh = hitIndex(herTrack, nh, c, o.width * 0.5f + (c.speed < 0.3f ? 0.05f : 0.25f));
                    bool headOn = dot(dirOf(o.heading), dirOf(c.heading)) < -0.7f;
                    if (kh >= 0 && !headOn) {
                        float herD = float(kh + 1) * stepLen;
                        // Le plus près du point de conflit passe ; à égalité, le plus petit id.
                        if (myD < herD - 1.f) continue;
                        if (std::fabs(myD - herD) <= 1.f && c.id < o.id) continue;
                    }
                    float g = myD - c.length * 0.5f - 0.6f;
                    float lv = maxf(0.f, dot(dirOf(o.heading), dirOf(c.heading)) * o.speed);
                    obstacle(g, lv, CarStop::Queue, o.id);
                    if (g < 3.f) noteWhy(i, "voiture %u sur ma trajectoire", o.id);
                }
    }
    // Voitures du joueur, arrêtées ou non, et le joueur à pied.
    if (!blocks_.empty()) {
        Vec2 track[24];
        float look = minf(6.f + v * 1.8f, 1.2f * 24);
        int n = -1;
        for (const CarBlock& b : blocks_) {
            if (distSq(b.pos, c.pos) > (look + 8.f) * (look + 8.f) || dot(b.pos - c.pos, dirOf(c.heading)) < 0.f) continue;
            if (n < 0) n = futureTrack(c, track, 24, 1.2f, look);
            Vec2 f = dirOf(b.heading), r = rightOf(f);
            float half = c.width * 0.5f + 0.15f;
            for (int q = 0; q < n; ++q) {
                Vec2 d = track[q] - b.pos;
                if (std::fabs(dot(d, f)) > b.length * 0.5f + half || std::fabs(dot(d, r)) > b.width * 0.5f + half) continue;
                obstacle(float(q + 1) * 1.2f - c.length * 0.5f - 0.8f, maxf(0.f, dot(f, dirOf(c.heading)) * b.speed), CarStop::Queue);
                break;
            }
        }
    }
    // 5) Fin du chemin : on s'arrête au point d'arrivée.
    if (!c.inJunction && c.step == c.path.count - 1) {
        float goalS = st.forward ? c.path.goalAlong : e.length - c.path.goalAlong;
        if (!c.path.partial) obstacle(goalS - c.s + c.length * 0.5f - c.length * 0.5f + 2.f, 0, CarStop::None);
        else obstacle(e.length - c.s + 8.f, 0, CarStop::None);
    }
    // Modèle IDM.
    float a = ds.accel * (1.f - std::pow(minf(v / maxf(v0, 0.5f), 1.5f), 4.f));
    if (gap < 1e8f) {
        float dv = v - leadV;
        float sStar = ds.minGap + maxf(0.f, v * ds.headway + v * dv / (2.f * std::sqrt(ds.accel * ds.brake)));
        float g = maxf(gap, 0.1f);
        a -= ds.accel * (sStar / g) * (sStar / g);
        if (gap < 0.3f && v > 0.f) a = -9.f; // freinage d'urgence
    }
    a = minf(a, aCap);
    // Piétons qui ne s'écartent pas : on avance au pas, ils sont poussés doucement.
    if (creep && v > 0.8f) a = minf(a, -1.5f);
    c.stopReason = (v < 0.3f) ? reason : CarStop::None;
    c.blocker = (v < 0.3f && gap < 4.f) ? blocker : kNoEntity;
    if (reason == CarStop::Pedestrian && gap < 3.f) c.pedWait += dt; else if (!creep) c.pedWait = 0;
    c.brakeLights = a < -0.6f || v < 0.2f;
    return clampf(a, -9.f, ds.accel);
}

void AiWorld::advanceCar(int i, float dt) {
    CarAgent& c = cars_[size_t(i)];
    if (c.freeDrive) { freeAdvance(i, dt); return; }
    c.speed = maxf(0.f, c.speed + c.accel * dt);
    if (c.speed < 0.05f && c.accel <= 0) c.speed = 0;
    float ds = c.speed * dt;
    // Glissement latéral vers la voie visée.
    float dl = c.targetLateral - c.lateral;
    float maxL = 1.3f * dt;
    c.lateral += clampf(dl, -maxL, maxL);
    if (c.inJunction) {
        c.ju += ds;
        if (c.ju >= c.jlen) {
            float over = c.ju - c.jlen;
            const PathStep& b = c.path.steps[c.step + 1];
            float rB = junctionRadius(c.junctionNode, b.edge);
            c.step++;
            c.inJunction = false;
            c.committed = false;
            c.lane = c.nextLane;
            c.lateral = c.targetLateral = g_->laneOffset(b.edge, b.forward, c.lane);
            c.s = rB + over;
        }
    } else {
        const PathStep& st = c.path.steps[c.step];
        float len = edgeLen(st.edge);
        c.s += ds;
        if (c.step + 1 < c.path.count) {
            uint32_t node = st.forward ? g_->edges[st.edge].b : g_->edges[st.edge].a;
            float rj = junctionRadius(node, st.edge);
            // Le nez arrive au carrefour : dernière vérification et réservation (une autre
            // voiture a pu entrer pendant cette même image).
            if (!c.committed && c.s + c.length * 0.5f >= len - rj) {
                int laneB = chooseLane(c, c.step + 1);
                const PathStep& nx = c.path.steps[c.step + 1];
                const NavNode& nd = g_->nodes[node];
                bool check = nd.linkCount >= 3 || nd.carLinks <= 1;
                if (check && c.ghostTimer <= 0 && !junctionClear(i, node, nx.edge, nx.forward, laneB)) {
                    c.s = minf(c.s, len - rj - c.length * 0.5f - 0.01f);
                    c.speed = 0;
                    c.stopReason = CarStop::Yield;
                } else {
                    computeJunctionCurve(c, laneB);
                    c.committed = true;
                }
            }
            if (c.committed && c.s >= len - rj) {
                computeJunctionCurve(c, c.nextLane);
                c.inJunction = true;
                c.ju = c.s - (len - rj);
            }
        } else {
            float goalS = st.forward ? c.path.goalAlong : len - c.path.goalAlong;
            if (c.path.partial) goalS = len;
            if (c.s >= goalS - 0.5f && c.speed < 0.3f) {
                c.arrived = true;
                stats.carArrivals++;
            }
            if (c.s > len) { c.s = len; c.speed = 0; c.arrived = true; }
        }
        // Changements de voie (routes à plusieurs voies).
        c.laneChangeTimer -= dt;
        if (!c.inJunction && c.laneChangeTimer <= 0) {
            c.laneChangeTimer = 0.7f;
            const PathStep& cur = c.path.steps[c.step];
            const NavEdge& e = g_->edges[cur.edge];
            int lanes = cur.forward ? e.lanesAB : e.lanesBA;
            float remain = e.length - c.s;
            if (lanes > 1 && remain > 25.f && std::fabs(c.lateral - c.targetLateral) < 0.2f) {
                int want = c.lane;
                if (c.step + 1 < c.path.count && remain < 140.f) want = chooseLane(c, c.step);
                else if (c.stopReason == CarStop::Queue || c.speed < e.speedLimit * 0.6f) want = c.lane > 0 ? c.lane - 1 : c.lane + 1;
                if (want != c.lane && want >= 0 && want < lanes) {
                    int target = c.lane + (want > c.lane ? 1 : -1);
                    float tl = g_->laneOffset(cur.edge, cur.forward, target);
                    bool safe = true;
                    for (int ci = laneHead_[size_t(listIndex(cur.edge, cur.forward))]; ci >= 0 && safe; ci = cars_[size_t(ci)].listNext) {
                        if (ci == i) continue;
                        const CarAgent& o = cars_[size_t(ci)];
                        float os = o.inJunction ? o.ju - o.jStartBack : o.s;
                        float olat = o.inJunction ? g_->laneOffset(cur.edge, cur.forward, o.nextLane) : o.lateral;
                        if (std::fabs(olat - tl) > 2.4f && std::fabs(o.targetLateral - tl) > 2.4f) continue;
                        float d = os - c.s;
                        if (d > 0 && d < 8.f + c.speed * 0.9f) safe = false;
                        if (d <= 0 && -d < 7.f + o.speed * 1.1f) safe = false;
                    }
                    if (safe) {
                        c.lane = target;
                        c.targetLateral = tl;
                    }
                }
            }
        }
    }
    placeCar(c);
}

void AiWorld::updateCars(float dt) {
    auto t0 = std::chrono::steady_clock::now();
    int n = 0;
    for (int i = 0; i < int(cars_.size()); ++i) {
        CarAgent& c = cars_[size_t(i)];
        if (!c.active) continue;
        c.accel = carDesiredAccel(i, dt);
        ++n;
    }
    // Interblocage : A attend B qui attend A (ou un cycle de 3) depuis longtemps.
    // Le plus petit id passe en « fantôme » quelques secondes (dans le jeu : collisions entre
    // voitures de l'IA coupées pour lui, comme le font les jeux du genre). Très rare.
    for (int i = 0; i < int(cars_.size()); ++i) {
        CarAgent& c = cars_[size_t(i)];
        if (!c.active) continue;
        if (c.ghostTimer > 0) {
            c.ghostTimer -= dt;
            // On ne redevient « solide » qu'une fois dégagé des autres voitures.
            if (c.ghostTimer <= 0) {
                Vec2 f = dirOf(c.heading), r = rightOf(f);
                for (const CarAgent& o : cars_) {
                    if (!o.active || &o == &c || distSq(o.pos, c.pos) > 49.f) continue;
                    Vec2 of = dirOf(o.heading), orr = rightOf(of), d = o.pos - c.pos;
                    bool sep = false;
                    for (Vec2 ax : {f, r, of, orr}) {
                        float ra = c.length * 0.5f * std::fabs(dot(f, ax)) + c.width * 0.5f * std::fabs(dot(r, ax));
                        float rb = o.length * 0.5f * std::fabs(dot(of, ax)) + o.width * 0.5f * std::fabs(dot(orr, ax));
                        if (std::fabs(dot(d, ax)) > ra + rb + 0.2f) { sep = true; break; }
                    }
                    if (!sep) { c.ghostTimer = 0.5f; break; }
                }
            }
            continue;
        }
        if (c.waitTime < 15.f || c.blocker == kNoEntity) continue;
        EntityId cur = c.blocker, smallest = c.id;
        for (int hop = 0; hop < 16; ++hop) {
            const CarAgent* b = nullptr;
            for (const CarAgent& o : cars_) if (o.active && o.id == cur) { b = &o; break; }
            if (!b || b->waitTime < 5.f || b->blocker == kNoEntity || b->ghostTimer > 0) break;
            if (b->id < smallest) smallest = b->id;
            if (b->blocker == c.id) {
                // Cycle trouvé : le plus petit id du cycle sort.
                if (smallest == c.id) { c.ghostTimer = 6.f; stats.deadlocks++; }
                break;
            }
            cur = b->blocker;
        }
    }
    for (int i = 0; i < int(cars_.size()); ++i)
        if (cars_[size_t(i)].active) {
            advanceCar(i, dt);
            CarAgent& c = cars_[size_t(i)];
            if (c.speed < 0.2f && !c.arrived && !c.parked) c.waitTime += dt; else c.waitTime = 0;
        }
    prof_.addOps(AiSystem::CarMovement, uint64_t(n) * 400);
    prof_.addTime(AiSystem::CarMovement, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

} // namespace mai
