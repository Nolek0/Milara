// Milara — réactions : klaxon, dépassement d'une voiture arrêtée, panique au volant, conducteur
// qui abandonne sa voiture, accrochage et colère au volant, vol de voiture, plongeon des piétons.
#include "milara_ai/ai_world.h"
#include <cmath>

namespace mai {

int AiWorld::ejectDriver(int ci, bool removeCar) {
    CarAgent& c = cars_[size_t(ci)];
    Vec2 f = dirOf(c.heading);
    // Porte du conducteur : à gauche (circulation à droite).
    Vec2 door = c.pos - rightOf(f) * (c.width * 0.5f + 0.55f) + f * 0.4f;
    int pi = spawnPed(door, rng_.range(1.2f, 1.5f));
    if (pi < 0) return -1;
    PedAgent& p = peds_[size_t(pi)];
    p.heading = c.heading + kPi * 0.5f;
    p.mind.pers = c.driverPers;
    p.mind.emo.fear = c.driverFear;
    p.mind.emo.anger = c.driverAnger;
    p.anim = PedAnim::ExitCar;
    p.mind.thinkTimer = 0.3f; // le temps de sortir
    c.driver = p.id;
    if (removeCar) despawnCar(ci);
    else {
        c.parked = true;     // voiture abandonnée au milieu de la rue : les autres la doublent
        c.speed = 0;
        c.populated = c.populated; // la population la retirera quand personne ne la verra
    }
    return pi;
}

void AiWorld::feelCarEvent(int ci, const GameEvent& e) {
    CarAgent& c = cars_[size_t(ci)];
    const Personality& pe = c.driverPers;
    switch (e.type) {
        case EventType::VehicleHit: {
            c.driverAnger = saturate(c.driverAnger + 0.3f + 0.5f * pe.aggression);
            c.driverFear = saturate(c.driverFear + 0.15f * (1.f - pe.bravery));
            // Colère au volant : il s'arrête, sort et va s'expliquer.
            if (c.driverAnger > 0.55f && pe.aggression > 0.5f && pe.bravery > 0.35f && !c.panicking && !c.parked) {
                int pi = ejectDriver(ci, false);
                if (pi >= 0) {
                    PedAgent& p = peds_[size_t(pi)];
                    Vec2 from = e.source == kPlayerId && view_ ? flat(view_->player().position) : flat(e.position);
                    MemKind k = e.source == kPlayerId ? MemKind::Player : MemKind::Car;
                    p.mind.remember(k, e.source, from, time_, 1.f, MemSeen | MemAttackedMe, 0.3f);
                    if (e.source == kPlayerId) p.mind.playerAwareness = 1.f;
                    p.mind.emo.anger = maxf(p.mind.emo.anger, 0.75f);
                    sayBark(p, Bark::Insult, 2.f);
                    p.urgent = true;
                    stats.roadRages++;
                }
            } else {
                // Coup de klaxon rageur, et s'il a peur il s'en va plus vite.
                c.hornTimer = 1.2f;
                if (c.driverFear > 0.4f) { c.panicking = true; c.panicFrom = flat(e.position); }
            }
            break;
        }
        case EventType::VehicleJacked: {
            c.driverFear = saturate(c.driverFear + 0.7f * (1.f - 0.5f * pe.bravery));
            c.driverAnger = saturate(c.driverAnger + 0.5f * pe.aggression);
            int pi = ejectDriver(ci, true); // le jeu prend la voiture
            if (pi >= 0) {
                PedAgent& p = peds_[size_t(pi)];
                Vec2 from = e.source == kPlayerId && view_ ? flat(view_->player().position) : flat(e.position);
                p.mind.remember(e.source == kPlayerId ? MemKind::Player : MemKind::Ped, e.source, from, time_, 1.f,
                                MemSeen | MemAttackedMe | MemCrime, 0.6f);
                p.anim = PedAnim::Fall; // jeté dehors
                p.urgent = true;
                sayBark(p, Bark::Scream, 2.f);
                // Il a tout vu : c'est un témoin.
                if (e.source == kPlayerId && view_) {
                    PlayerState pl = view_->player();
                    WitnessReport& w = p.mind.witness;
                    w.valid = true;
                    w.masked = pl.masked;
                    w.outfitId = pl.outfitId;
                    w.crime = uint8_t(EventType::VehicleJacked);
                    w.where = from;
                    w.when = time_;
                    w.crimeTime = time_;
                    w.confidence = pl.masked ? 0.3f : 0.95f;
                    w.reported = false;
                }
            }
            stats.carsJacked++;
            break;
        }
        case EventType::Shot:
            c.driverFear = 1.f;
            c.panicking = true;
            c.panicFrom = flat(e.position);
            break;
        default: break;
    }
}

void AiWorld::updateReactions(float dt) {
    for (int ci = 0; ci < int(cars_.size()); ++ci) {
        CarAgent& c = cars_[size_t(ci)];
        if (!c.active) continue;
        const Personality& pe = c.driverPers;
        c.horn = false;
        c.hornTimer -= dt;
        if (c.hornTimer > 0.f && c.hornTimer < 1.2f) c.horn = true;

        // ---- Klaxon : bloqué trop longtemps (pas au feu rouge) ----
        if (!c.parked && !c.arrived && c.speed < 0.3f && c.waitTime > c.style.hornPatience && c.stopReason != CarStop::Light &&
            c.hornTimer < -2.5f) {
            c.hornTimer = 0.7f + 0.5f * pe.aggression;
            GameEvent h;
            h.type = EventType::Horn;
            h.source = c.id;
            h.position = lift(c.pos, c.height);
            emit(h);
            stats.horns++;
        }

        c.reactTimer -= dt;
        if (c.reactTimer > 0.f) continue;
        c.reactTimer = 0.25f;

        // ---- Coups de feu entendus au volant ----
        if (!c.parked) {
            for (const TimedEvent& te : events_) {
                if (te.time < time_ - 0.3) continue;
                if (te.e.type != EventType::Gunshot && te.e.type != EventType::Explosion) continue;
                float d = dist(c.pos, flat(te.e.position));
                float radius = te.e.type == EventType::Gunshot ? 70.f : 120.f;
                if (d > radius) continue;
                c.driverFear = saturate(c.driverFear + (1.f - d / radius) * (0.9f - 0.5f * pe.bravery));
                c.panicFrom = flat(te.e.position);
            }
            if (c.driverFear > 0.45f && !c.panicking) {
                float d = dist(c.pos, c.panicFrom);
                // Coincé tout près du danger : il abandonne sa voiture et part en courant.
                if (c.speed < 2.f && d < 30.f && rng_.chance(0.35f + 0.5f * pe.nervousness)) {
                    int pi = ejectDriver(ci, false);
                    if (pi >= 0) {
                        PedAgent& p = peds_[size_t(pi)];
                        p.mind.remember(MemKind::Gunfire, kNoEntity, c.panicFrom, time_, 1.f, MemHeard, 0.9f);
                        p.mind.emo.fear = maxf(p.mind.emo.fear, 0.85f);
                        p.urgent = true;
                    }
                    stats.carsAbandoned++;
                    continue;
                }
                // Sinon il fonce dans la direction opposée, sans s'arrêter aux feux.
                c.panicking = true;
            }
        }
        if (c.panicking) {
            if (c.style.speedFactor < 1.4f) {
                c.style.speedFactor = 1.5f;
                c.style.runsRedLights = true;
                c.style.headway = 0.8f;
                c.style.accel = 3.2f;
                // Nouveau trajet : loin du danger.
                if (!c.inJunction) {
                    Vec2 away = normalizeOr(c.pos - c.panicFrom, dirOf(c.heading));
                    for (int k = 0; k < 6; ++k) {
                        Vec2 q = c.pos + dirOf(headingOf(away) + rng_.range(-0.8f, 0.8f)) * rng_.range(250.f, 500.f);
                        float along;
                        uint32_t e = g_->nearestDriveEdge(q, 60.f, &along);
                        if (e == NavGraph::kNone || (g_->edges[e].flags & (EdgeIsolated | EdgeNoTraffic))) continue;
                        if (carGoTo(ci, e, along)) break;
                    }
                }
            }
            c.driverFear = maxf(0.f, c.driverFear - 0.25f * 0.04f);
            if (c.driverFear < 0.15f) {
                c.panicking = false;
                c.style.speedFactor = 1.f;
                c.style.runsRedLights = false;
                c.style.headway = 1.3f;
                c.style.accel = 1.8f;
            }
        } else {
            c.driverFear = maxf(0.f, c.driverFear - 0.25f * 0.05f);
        }
        c.driverAnger = maxf(0.f, c.driverAnger - 0.25f * 0.04f);

        // ---- Dépassement d'une voiture arrêtée (double file, voiture abandonnée) ----
        if (c.parked || c.inJunction || c.committed) continue;
        const PathStep& st = c.path.steps[c.step];
        const NavEdge& e = g_->edges[st.edge];
        if (c.overtakeActive) {
            int oi = findCar(c.overtaking_);
            bool passed = oi < 0;
            if (oi >= 0) {
                const CarAgent& o = cars_[size_t(oi)];
                passed = o.inJunction || o.path.steps[o.step].edge != st.edge || o.s < c.s - (o.length + c.length) * 0.5f - 2.f;
            }
            if (passed) {
                c.overtakeActive = false;
                c.targetLateral = g_->laneOffset(st.edge, st.forward, c.lane);
                stats.overtakes++;
            }
            continue;
        }
        if (c.speed > 0.5f || c.waitTime < 2.f || c.blocker == kNoEntity) continue;
        int bi = findCar(c.blocker);
        if (bi < 0) continue;
        const CarAgent& b = cars_[size_t(bi)];
        bool stuckAhead = b.parked || (b.speed < 0.1f && b.waitTime > 20.f && b.stopReason != CarStop::Light && b.stopReason != CarStop::Queue);
        if (!stuckAhead || b.inJunction || b.path.steps[b.step].edge != st.edge || b.path.steps[b.step].forward != st.forward) continue;
        if ((e.flags & EdgeOneWay) || (st.forward ? e.lanesBA == 0 : e.lanesAB == 0)) continue;
        int lanes = st.forward ? e.lanesAB : e.lanesBA;
        if (lanes > 1) continue; // plusieurs voies : le changement de voie s'en occupe
        // Assez de place après l'obstacle, pas au bord d'un carrefour.
        if (e.length - (b.s + b.length) < 8.f) continue;
        // La voie d'en face doit être libre sur toute la manœuvre.
        bool clear = true;
        float fromAlong = st.forward ? c.s - 10.f : e.length - (b.s + 30.f);
        float toAlong = st.forward ? b.s + 30.f : e.length - (c.s - 10.f);
        for (int oi = laneHead_[size_t(listIndex(st.edge, !st.forward))]; oi >= 0 && clear; oi = cars_[size_t(oi)].listNext) {
            const CarAgent& o = cars_[size_t(oi)];
            float along = o.inJunction ? -1e9f : (st.forward ? e.length - o.s : o.s);
            if (!o.inJunction && along > fromAlong - 40.f && along < toAlong + 40.f) clear = false;
            if (o.inJunction) clear = false;
        }
        if (!clear) continue;
        c.overtakeActive = true;
        c.overtaking_ = b.id;
        c.targetLateral = -g_->laneOffset(st.edge, !st.forward, 0);
    }
}

void AiWorld::dodgeCars(float dt) {
    if (!view_) return;
    PlayerState pl = view_->player();
    if (!pl.inVehicle) return;
    float sp = length(pl.velocity);
    if (sp < 3.f) return;
    Vec2 P = flat(pl.position), v = pl.velocity;
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (!p.active || p.carSeat >= 0 || p.mind.health <= 0.f) continue;
        if (p.anim == PedAnim::Dive && p.move == PedMove::GoTo) continue;
        Vec2 rel = p.pos - P;
        if (lengthSq(rel) > 30.f * 30.f) continue;
        float t = dot(rel, v) / (sp * sp);
        if (t < 0.f || t > 1.4f) continue;
        Vec2 closest = P + v * t;
        float d = dist(closest, p.pos);
        if (d > 2.4f) continue;
        // Il faut le voir venir (ou l'entendre de très près).
        if (seeFactor(i, pl.position + Vec3(0, 1.f, 0), 1.f) <= 0.f && lengthSq(rel) > 36.f) continue;
        Vec2 n = p.pos - closest;
        if (lengthSq(n) < 0.01f) n = rightOf(v / sp);
        n = normalizeOr(n, rightOf(v / sp));
        pedWalkStraight(i, p.pos + n * 3.5f, 4.f);
        p.anim = PedAnim::Dive;
        p.mind.emo.fear = saturate(p.mind.emo.fear + 0.45f * (1.f - 0.4f * p.mind.pers.bravery));
        p.mind.emo.anger = saturate(p.mind.emo.anger + 0.3f * p.mind.pers.aggression);
        p.mind.remember(MemKind::Player, kPlayerId, P, time_, 1.f, MemSeen | MemInCar | MemAttackedMe, 0.6f);
        p.mind.playerAwareness = 1.f;
        sayBark(p, Bark::Scream, 3.f);
        p.urgent = true;
        p.mind.thinkTimer = 0.6f; // il réfléchit une fois relevé
        stats.dives++;
    }
    (void)dt;
}

} // namespace mai
