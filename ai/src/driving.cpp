// Milara — conduite avancée : styles, se ranger devant une sirène, poursuite (par les rues puis en
// conduite libre, percussion), fuite, dégagement (marche arrière, demi-tour, autre itinéraire).
#include "milara_ai/ai_world.h"
#include "milara_ai/json.h"
#include <cmath>

namespace mai {

int DrivingSettings::styleIndex(const std::string& name) const {
    for (int k = 0; k < styleCount; ++k)
        if (styleNames[k] == name) return k;
    return -1;
}

bool loadDrivingSettings(const Json& j, DrivingSettings& s) {
    if (!j.isObject()) return false;
    const Json& st = j["styles"];
    s.styleCount = 0;
    for (size_t k = 0; k < st.size() && s.styleCount < DrivingSettings::kStyles; ++k) {
        const Json& d = st[k];
        DriveStyle ds;
        ds.speedFactor = d.getF("vitesse", 1.f);
        ds.accel = d.getF("accel", 1.8f);
        ds.brake = d.getF("frein", 2.6f);
        ds.headway = d.getF("ecart", 1.3f);
        ds.minGap = d.getF("ecart_mini", 2.2f);
        ds.hornPatience = d.getF("klaxon", 5.f);
        ds.runsRedLights = d.getB("feux_rouges", false);
        ds.laneChangeEagerness = d.getF("changement_de_voie", 0.5f);
        s.styleNames[s.styleCount] = st.keyAt(k);
        s.styles[s.styleCount] = ds;
        s.styleCount++;
    }
    const Json& mix = j["melange_trafic"];
    for (size_t k = 0; k < mix.size(); ++k) {
        int idx = s.styleIndex(mix.keyAt(k));
        if (idx >= 0) s.trafficMix[idx] = mix[k].f(0);
    }
    const Json& p = j["poursuite"];
    s.freeBelow = p.getF("conduite_libre_sous", s.freeBelow);
    s.anticipation = p.getF("anticipation", s.anticipation);
    s.ramBelow = p.getF("percuter_sous", s.ramBelow);
    s.replanEvery = p.getF("recalcul_toutes_les", s.replanEvery);
    const Json& si = j["sirene"];
    s.sirenRange = si.getF("portee", s.sirenRange);
    s.pullOverSpeed = si.getF("vitesse_rangee", s.pullOverSpeed);
    s.pullOverShift = si.getF("decalage", s.pullOverShift);
    const Json& dg = j["degagement"];
    s.stuckAfter = dg.getF("bloque_depuis", s.stuckAfter);
    s.reverseTime = dg.getF("marche_arriere", s.reverseTime);
    s.turnTime = dg.getF("demi_tour", s.turnTime);
    return s.styleCount > 0;
}

bool AiWorld::setDriveStyle(int ci, const std::string& name) {
    int k = cfg_.driving.styleIndex(name);
    if (k < 0) return false;
    CarAgent& c = cars_[size_t(ci)];
    c.style = cfg_.driving.styles[k];
    c.styleIndex = int8_t(k);
    return true;
}

void AiWorld::carChase(int ci, EntityId target, bool ram) {
    CarAgent& c = cars_[size_t(ci)];
    c.mode = CarAgent::Mode::Chase;
    c.chaseTarget = target;
    c.ram = ram;
    c.modeTimer = 10.f; // recalcul tout de suite
    if (c.styleIndex < 0 || cfg_.driving.styleIndex("police") < 0) {
        c.style.speedFactor = 1.45f; c.style.runsRedLights = true; c.style.accel = 3.f; c.style.headway = 0.8f;
    } else if (!c.police) setDriveStyle(ci, "mafieux");
    else setDriveStyle(ci, "police");
}

void AiWorld::carFlee(int ci, EntityId from) {
    CarAgent& c = cars_[size_t(ci)];
    c.mode = CarAgent::Mode::Flee;
    c.fleeFrom = from;
    c.modeTimer = 10.f;
    if (!setDriveStyle(ci, "fuite")) { c.style.speedFactor = 1.5f; c.style.runsRedLights = true; c.style.accel = 3.2f; }
}

void AiWorld::carNormal(int ci) {
    CarAgent& c = cars_[size_t(ci)];
    if (c.freeDrive) snapToGraph(ci);
    c.mode = CarAgent::Mode::Normal;
    c.chaseTarget = c.fleeFrom = kNoEntity;
    c.ram = false;
    setDriveStyle(ci, "normal");
}

bool AiWorld::targetState(EntityId id, Vec2& pos, Vec2& vel, float& heading) const {
    if (id == kPlayerId) {
        if (!view_) return false;
        PlayerState pl = view_->player();
        pos = flat(pl.position);
        vel = pl.velocity;
        heading = pl.heading;
        return true;
    }
    int ci = findCar(id);
    if (ci >= 0) {
        const CarAgent& t = cars_[size_t(ci)];
        pos = t.pos;
        vel = dirOf(t.heading) * t.speed;
        heading = t.heading;
        return true;
    }
    int pi = findPed(id);
    if (pi >= 0) {
        const PedAgent& p = peds_[size_t(pi)];
        pos = p.pos;
        vel = p.vel;
        heading = p.heading;
        return true;
    }
    return false;
}

// Retour sur le graphe : la route au sol la plus proche, dans le sens où l'on regarde.
void AiWorld::snapToGraph(int i) {
    CarAgent& c = cars_[size_t(i)];
    float along = 0;
    uint32_t e = g_->nearestDriveEdge(c.pos, 30.f, &along);
    c.freeDrive = false;
    c.unstuckPhase = 0;
    if (e == NavGraph::kNone) { c.arrived = true; c.speed = 0; return; }
    Vec2 dir;
    g_->pointAt(e, along, &dir);
    bool fw = dot(dir, dirOf(c.heading)) >= 0.f;
    if ((g_->edges[e].flags & EdgeOneWay) && !fw) fw = true;
    c.path.count = 1;
    c.path.steps[0] = {e, uint8_t(fw ? 1 : 0), {0, 0, 0}};
    c.path.startAlong = along;
    c.path.goalAlong = fw ? g_->edges[e].length : 0.f;
    c.path.partial = false;
    c.path.valid = true;
    c.step = 0;
    c.s = fw ? along : g_->edges[e].length - along;
    c.inJunction = c.committed = false;
    int lanes = fw ? g_->edges[e].lanesAB : g_->edges[e].lanesBA;
    c.lane = lanes > 0 ? lanes - 1 : 0;
    c.targetLateral = g_->laneOffset(e, fw, c.lane);
    // On garde la position latérale réelle et on rejoint la voie en douceur.
    Vec2 axisDir;
    Vec2 axis = g_->pointAt(e, along, &axisDir);
    Vec2 travel = fw ? axisDir : -axisDir;
    c.lateral = clampf(dot(c.pos - axis, rightOf(travel)), -g_->edges[e].width * 0.5f, g_->edges[e].width * 0.5f);
    c.arrived = true; // la poursuite ou la population redonne un trajet
    c.ticket = 0;
}

// Conduite libre : modèle de voiture simple (braquage limité), vers freeTarget.
void AiWorld::freeAdvance(int i, float dt) {
    CarAgent& c = cars_[size_t(i)];
    stats.freeDriveFrames++;
    Vec2 fwd = dirOf(c.heading);
    Vec2 to = c.freeTarget - c.pos;
    float d = length(to);
    bool reverse = c.unstuckPhase == 1;
    // Vitesse visée.
    float vt;
    if (reverse) vt = -2.5f;
    else if (c.unstuckPhase == 2) vt = 2.5f;
    else {
        Vec2 tp, tv;
        float th;
        float tSpeed = 0;
        if (targetState(c.chaseTarget, tp, tv, th)) tSpeed = length(tv);
        vt = clampf(tSpeed + (c.ram ? 6.f : 2.f) + (d - 10.f) * 0.4f, 2.f, 32.f);
    }
    // Obstacles devant : mur (rayon du jeu), voitures, piétons.
    float look = 2.5f + maxf(3.f, std::fabs(c.speed) * 0.9f);
    Vec2 dir = reverse ? -fwd : fwd;
    bool blocked = false;
    if (view_) {
        stats.rays++;
        blocked = view_->raycast(lift(c.pos + dir * 2.3f, 0.8f), lift(c.pos + dir * look, 0.8f)).blocked;
    }
    for (const CarAgent& o : cars_) {
        if (!o.active || &o == &c) continue;
        Vec2 rel = o.pos - c.pos;
        float ahead = dot(rel, dir);
        if (ahead < 0.f || ahead > look + 2.f || std::fabs(dot(rel, rightOf(dir))) > 2.2f) continue;
        if (c.ram && o.id == c.chaseTarget) { stats.rams += ahead < 4.8f ? 1 : 0; continue; } // on percute la cible
        blocked = true;
    }
    for (const PedAgent& p : peds_) {
        if (!p.active || p.carSeat >= 0) continue;
        Vec2 rel = p.pos - c.pos;
        float ahead = dot(rel, dir);
        if (ahead > 0.f && ahead < look && std::fabs(dot(rel, rightOf(dir))) < 1.6f) blocked = true;
    }
    if (blocked) vt = 0.f;
    float a = vt > c.speed ? c.style.accel * 1.4f : -c.style.brake * 2.f;
    c.speed += clampf(vt - c.speed, -std::fabs(a) * dt, std::fabs(a) * dt);
    // Braquage : rayon de braquage d'environ 5,5 m.
    float desired = headingOf(to);
    if (c.unstuckPhase != 0) desired = c.turnFrom + kPi; // demi-tour : on vise le sens opposé
    float maxYaw = std::fabs(c.speed) / 5.5f;
    float turn = clampf(wrapAngle(desired - c.heading), -maxYaw * dt, maxYaw * dt);
    // (en marche arrière on braque à l'envers : le cap tourne quand même vers le but)
    c.heading = wrapAngle(c.heading + (c.unstuckPhase != 0 ? turn : (c.speed >= 0 ? turn : -turn)));
    c.pos += dirOf(c.heading) * (c.speed * dt);
    c.brakeLights = blocked || vt < c.speed - 0.5f;
    c.waitTime = std::fabs(c.speed) < 0.2f ? c.waitTime + dt : 0.f;
    // Coincé en conduite libre : retour au graphe.
    c.freeTimer += dt;
    if (c.unstuckPhase != 0) {
        c.unstuckTotal += dt;
        // Bloqué par un mur ou une voiture : on change de sens de manœuvre.
        if (c.waitTime > 1.f || c.freeTimer > 2.5f) {
            c.unstuckPhase = c.unstuckPhase == 1 ? 2 : 1;
            c.freeTimer = 0;
            c.waitTime = 0;
        }
    } else if (c.waitTime > 3.f) snapToGraph(i);
}

void AiWorld::updateDriving(float dt) {
    const DrivingSettings& ds = cfg_.driving;
    for (int i = 0; i < int(cars_.size()); ++i) {
        CarAgent& c = cars_[size_t(i)];
        if (!c.active || c.parked) continue;
        c.modeTimer += dt;
        c.pullOver = maxf(0.f, c.pullOver - dt);

        // ---- Se ranger devant une sirène ----
        if (!c.police && !c.freeDrive && c.mode == CarAgent::Mode::Normal) {
            for (const CarAgent& o : cars_) {
                if (!o.active || !o.siren || o.parked || &o == &c) continue;
                Vec2 rel = o.pos - c.pos;
                if (lengthSq(rel) > ds.sirenRange * ds.sirenRange) continue;
                if (dot(rel, dirOf(c.heading)) > -2.f) continue;              // elle est derrière nous
                if (dot(dirOf(o.heading), dirOf(c.heading)) < 0.5f) continue;  // dans le même sens
                if (c.pullOver <= 0.f) stats.pullOvers++;
                c.pullOver = 2.f;
                break;
            }
            if (!c.inJunction && !c.committed) {
                const PathStep& st = c.path.steps[c.step];
                float base = g_->laneOffset(st.edge, st.forward, c.lane);
                float edgeMax = g_->edges[st.edge].width * 0.5f - c.width * 0.5f - 0.1f;
                if (c.pullOver > 0.f) c.targetLateral = minf(base + ds.pullOverShift, maxf(base, edgeMax));
                else if (!c.overtakeActive && std::fabs(c.targetLateral - base) > 0.05f && c.targetLateral > base) c.targetLateral = base;
            }
        }

        // ---- Sirène : on double par le milieu ceux qui se rangent ----
        if (c.siren && !c.freeDrive && !c.inJunction && !c.committed) {
            const PathStep& st = c.path.steps[c.step];
            float base = g_->laneOffset(st.edge, st.forward, c.lane);
            bool passing = false;
            for (const CarAgent& o : cars_) {
                if (!o.active || &o == &c || o.pullOver <= 0.f) continue;
                Vec2 rel = o.pos - c.pos;
                float ahead = dot(rel, dirOf(c.heading));
                if (ahead > -3.f && ahead < 35.f && std::fabs(dot(rel, rightOf(dirOf(c.heading)))) < 4.f) { passing = true; break; }
            }
            c.targetLateral = passing ? minf(base, -0.6f) : base;
        }
        // ---- Dégagement : bloqué derrière un obstacle qui ne bougera pas ----
        if (c.unstuckPhase == 0 && !c.freeDrive && !c.inJunction && !c.committed && c.waitTime > ds.stuckAfter &&
            c.stopReason != CarStop::Light && c.blocker != kNoEntity) {
            int bi = findCar(c.blocker);
            bool staticBlock = bi >= 0 && (cars_[size_t(bi)].parked || cars_[size_t(bi)].roadblock);
            if (staticBlock && !c.overtakeActive) {
                const PathStep& st = c.path.steps[c.step];
                c.goalEdge = c.path.steps[c.path.count - 1].edge;
                c.goalAlong = c.path.goalAlong;
                c.unstuckPhase = 1;
                c.freeDrive = true;
                c.freeTimer = 0;
                c.speed = 0;
                c.waitTime = 0;
                c.turnFrom = c.heading;
                c.unstuckTotal = 0;
                c.freeTarget = c.pos - dirOf(c.heading) * 8.f;
                stats.unstuck++;
                // Le chemin bloqué (ce tronçon, dans ce sens) sera évité.
                c.blockedEdge = st.edge;
                c.blockedForward = st.forward != 0;
                c.blocker = kNoEntity;
            }
        }
        bool turned = c.unstuckPhase != 0 && dot(dirOf(c.heading), dirOf(c.turnFrom)) < -0.75f;
        if (c.unstuckPhase != 0 && !turned && c.unstuckTotal > ds.reverseTime + ds.turnTime * 3.f &&
            (!view_ || !view_->visibleToCamera(lift(c.pos, 1.f), 3.f))) {
            // Personne ne regarde et la manœuvre n'en finit pas : on retourne la voiture.
            c.heading = wrapAngle(c.turnFrom + kPi);
            turned = true;
        }
        if (turned) {
            uint32_t blockedEdge = c.blockedEdge;
            bool blockedFw = c.blockedForward;
            snapToGraph(i);
            // Nouvel itinéraire vers la même destination, sans repasser par l'obstacle.
            if (c.goalEdge != 0xffffffffu) {
                const PathStep& st = c.path.steps[0];
                GraphSpot from{st.edge, st.forward ? c.s : edgeLen(st.edge) - c.s, int8_t(st.forward)};
                GraphSpot to{c.goalEdge, c.goalAlong, -1};
                c.ticket = pf_.request(PathMode::Car, from, to, blockedEdge, blockedFw);
            }
        }
        if (c.freeDrive && c.unstuckPhase == 0 && c.mode != CarAgent::Mode::Chase) snapToGraph(i);

        // ---- Poursuite ----
        if (c.mode == CarAgent::Mode::Chase && c.unstuckPhase == 0) {
            Vec2 tp, tv;
            float th;
            if (!targetState(c.chaseTarget, tp, tv, th)) { carNormal(i); continue; }
            float d = dist(c.pos, tp);
            Vec2 predicted = tp + tv * minf(ds.anticipation, d / 20.f);
            bool los = !view_ || !view_->raycast(lift(c.pos, 1.f), lift(tp, 1.f)).blocked;
            if (d < ds.freeBelow && los) {
                if (!c.freeDrive) {
                    if (c.inJunction) continue;
                    c.freeDrive = true;
                    c.freeTimer = 0;
                }
                // Pour percuter : l'arrière de la cible, un peu sur le côté (manœuvre de blocage).
                if (c.ram && d < ds.ramBelow + 6.f)
                    c.freeTarget = tp - dirOf(th) * 1.8f + rightOf(dirOf(th)) * 0.9f + tv * 0.3f;
                else c.freeTarget = predicted;
            } else {
                if (c.freeDrive) snapToGraph(i);
                if (c.modeTimer > ds.replanEvery && !c.inJunction && !c.committed) {
                    c.modeTimer = 0;
                    float along;
                    uint32_t e = g_->nearestDriveEdge(predicted, 60.f, &along);
                    if (e != NavGraph::kNone) carGoTo(i, e, along, true);
                }
            }
        }
        // ---- Fuite ----
        if (c.mode == CarAgent::Mode::Flee && !c.freeDrive && c.modeTimer > 2.5f && !c.inJunction && !c.committed) {
            c.modeTimer = 0;
            Vec2 tp, tv;
            float th;
            if (!targetState(c.fleeFrom, tp, tv, th)) { carNormal(i); continue; }
            // Le prochain grand trajet part dans la direction opposée au poursuivant.
            Vec2 away = normalizeOr(c.pos - tp, dirOf(c.heading));
            bool replan = c.arrived || c.step >= c.path.count - 2;
            if (!replan && c.path.count > 0) {
                Vec2 goal = g_->pointAt(c.path.steps[c.path.count - 1].edge, c.path.goalAlong);
                replan = dot(normalizeOr(goal - c.pos, away), away) < 0.2f;
            }
            if (replan)
                for (int k = 0; k < 6; ++k) {
                    Vec2 q = c.pos + dirOf(headingOf(away) + rng_.range(-0.9f, 0.9f)) * rng_.range(300.f, 600.f);
                    float along;
                    uint32_t e = g_->nearestDriveEdge(q, 60.f, &along);
                    if (e != NavGraph::kNone && carGoTo(i, e, along)) break;
                }
        }
    }
}

} // namespace mai
