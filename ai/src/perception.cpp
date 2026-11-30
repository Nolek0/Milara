// Milara — perception des PNJ : vue (cône, distance, lumière, brouillard, murs), ouïe (tirs,
// explosions, cris, klaxons, coups...), mémoire qui s'efface. Un PNJ ne sait que ce qu'il a perçu.
#include "milara_ai/ai_world.h"
#include <chrono>
#include <cmath>

namespace mai {

namespace {
MemKind kindForEvent(EventType t) {
    switch (t) {
        case EventType::Gunshot: return MemKind::Gunfire;
        case EventType::Explosion: return MemKind::Explosion;
        case EventType::Scream: return MemKind::Scream;
        case EventType::Horn: case EventType::EngineRev: return MemKind::Horn;
        case EventType::Bump: case EventType::Punch: case EventType::VehicleJacked: return MemKind::Fight;
        case EventType::Shot: case EventType::Death: return MemKind::Body;
        case EventType::VehicleHit: case EventType::PropertyDamage: return MemKind::Crash;
        default: return MemKind::None;
    }
}
// Danger ressenti à la source, de 0 à 1.
float threatForEvent(EventType t) {
    switch (t) {
        case EventType::Gunshot: return 0.85f;
        case EventType::Explosion: return 0.95f;
        case EventType::Shot: case EventType::Death: return 0.3f; // la victime n'est pas un danger (le tireur l'est)
        case EventType::Punch: case EventType::VehicleJacked: return 0.35f;
        case EventType::Scream: return 0.3f;
        case EventType::VehicleHit: return 0.25f;
        case EventType::Bump: return 0.05f;
        default: return 0.f;
    }
}
bool isVisualEvent(EventType t) {
    return t == EventType::Punch || t == EventType::Bump || t == EventType::Shot || t == EventType::Death ||
           t == EventType::VehicleJacked || t == EventType::WeaponAimed || t == EventType::Gunshot ||
           t == EventType::Explosion || t == EventType::VehicleHit || t == EventType::PropertyDamage;
}
// Crimes : ce qui fait appeler la police.
bool isCrime(EventType t) {
    return t == EventType::Gunshot || t == EventType::Explosion || t == EventType::Punch || t == EventType::Shot ||
           t == EventType::Death || t == EventType::VehicleJacked || t == EventType::WeaponAimed || t == EventType::VehicleHit;
}
} // namespace

void AiWorld::pushEvent(const GameEvent& e) {
    if (events_.size() >= events_.capacity()) events_.erase(events_.begin());
    // Daté juste après « maintenant » : tous les PNJ le verront à leur prochaine réflexion.
    events_.push_back({e, time_ + 1e-6});
    if (e.target != kNoEntity && e.target != kPlayerId) {
        int pi = findPed(e.target);
        if (pi >= 0) feelEvent(pi, e);
        else {
            int ci = findCar(e.target);
            if (ci >= 0) feelCarEvent(ci, e);
        }
    }
}

void AiWorld::ingestEvents() {
    // Les événements de plus de 3 s ne servent plus.
    size_t drop = 0;
    while (drop < events_.size() && events_[drop].time < time_ - 3.0) ++drop;
    if (drop) events_.erase(events_.begin(), events_.begin() + long(drop));
    if (!view_) return;
    GameEvent buf[64];
    int n;
    while ((n = view_->drainEvents(buf, 64)) > 0)
        for (int k = 0; k < n; ++k) pushEvent(buf[k]);
}

float AiWorld::seeFactor(int i, Vec3 target, float salience) const {
    const PedAgent& p = peds_[size_t(i)];
    const PerceptionSettings& ps = cfg_.perception;
    Vec2 d = flat(target) - p.pos;
    float l = length(d);
    if (l < ps.feelBehind) return 1.f;
    float light = view_ ? view_->lightLevel(target) : 1.f;
    float vis = view_ ? view_->weather().visibility : 1.f;
    float range = ps.viewRange * lerpf(ps.darkRangeFactor, 1.f, saturate(light)) * vis * (0.6f + 0.4f * saturate(salience));
    if (l > range) return 0.f;
    float cosA = dot(d / l, dirOf(p.heading));
    float f;
    if (cosA >= std::cos(ps.centralHalfAngle * kPi / 180.f)) f = 1.f;
    else if (cosA >= std::cos(ps.peripheralHalfAngle * kPi / 180.f)) f = ps.peripheralFactor;
    else return 0.f;
    if (view_) {
        const_cast<AiWorld*>(this)->stats.rays++;
        Vec3 eye(p.pos.x, p.height + ps.eyeHeight, p.pos.z);
        if (view_->raycast(eye, target).blocked) return 0.f;
    }
    float r = l / range;
    return f * (1.f - 0.7f * r * r);
}

void AiWorld::feelEvent(int i, const GameEvent& e) {
    PedAgent& p = peds_[size_t(i)];
    PedMind& m = p.mind;
    const Personality& pe = m.pers;
    MemKind who = e.source == kPlayerId ? MemKind::Player : MemKind::Ped;
    if (e.source == kNoEntity) who = MemKind::Car;
    Vec2 from = flat(e.position);
    if (e.source == kPlayerId && view_) from = flat(view_->player().position);
    switch (e.type) {
        case EventType::Bump: {
            MemoryRecord& r = m.remember(who, e.source, from, time_, 1.f, MemSeen | MemBumpedMe, 0.05f);
            // Chaque nouvelle bousculade énerve un peu plus.
            m.emo.anger += 0.12f + 0.25f * pe.aggression + 0.08f * float(r.count - 1);
            m.emo.fear += 0.04f * pe.nervousness;
            // Le timide s'excuse presque, le râleur proteste.
            if (r.count == 1) sayBark(p, pe.aggression < 0.3f && pe.bravery < 0.5f ? Bark::Apology : Bark::Complain, 2.f);
            if (p.action == Action::Routine && length(p.vel) > 0.5f) p.anim = PedAnim::Stumble;
            break;
        }
        case EventType::Punch: {
            MemoryRecord& r = m.remember(who, e.source, from, time_, 1.f, MemSeen | MemAttackedMe, 0.5f);
            (void)r;
            m.emo.anger += 0.3f + 0.45f * pe.aggression;
            m.emo.fear += 0.7f * (1.f - pe.bravery) * (0.5f + 0.5f * pe.nervousness);
            m.health -= 0.08f * maxf(e.strength, 0.5f);
            break;
        }
        case EventType::Shot:
            m.remember(who, e.source, from, time_, 1.f, MemAttackedMe | MemArmed, 1.f);
            m.emo.fear += 1.f;
            m.health -= 0.6f * maxf(e.strength, 0.3f);
            break;
        case EventType::VehicleHit:
            m.remember(MemKind::Car, e.source, from, time_, 1.f, MemAttackedMe, 0.5f);
            m.emo.fear += 0.6f;
            m.emo.anger += 0.3f * pe.aggression;
            m.health -= 0.6f * maxf(e.strength, 0.2f);
            break;
        case EventType::WeaponAimed:
            m.remember(who, e.source, from, time_, 1.f, MemSeen | MemArmed | MemAimedAtMe, 0.9f);
            m.emo.fear += 0.9f * (1.f - 0.4f * pe.bravery);
            break;
        case EventType::VehicleJacked:
            m.remember(who, e.source, from, time_, 1.f, MemSeen | MemAttackedMe | MemCrime, 0.6f);
            m.emo.fear += 0.6f * (1.f - 0.5f * pe.bravery);
            m.emo.anger += 0.4f * pe.aggression;
            break;
        default: return;
    }
    if (e.source == kPlayerId) m.playerAwareness = 1.f;
    m.emo.fear = saturate(m.emo.fear);
    m.emo.anger = saturate(m.emo.anger);
    m.health = clampf(m.health, 0.f, 1.f);
    m.thinkTimer = 0; // réagit tout de suite
    p.urgent = true;
}

void AiWorld::perceive(int i, float /*dt*/) {
    PedAgent& p = peds_[size_t(i)];
    PedMind& m = p.mind;
    const PerceptionSettings& ps = cfg_.perception;
    const Personality& pe = m.pers;
    double prev = m.lastThink;
    float el = float(time_ - prev);
    m.lastThink = time_;
    stats.thinks++;
    // Oubli.
    for (MemoryRecord& r : m.mem) {
        if (r.confidence <= 0) continue;
        float life = r.threat > 0.3f ? ps.forgetDanger : ps.forgetNormal;
        r.confidence -= el / life;
        if (r.confidence <= 0) r = MemoryRecord();
    }
    if (m.witness.valid) {
        m.witness.confidence -= el / ps.forgetWitness;
        if (m.witness.confidence <= 0) m.witness.valid = false;
    }
    // Les émotions retombent (plus lentement chez les nerveux).
    m.emo.fear = maxf(0.f, m.emo.fear - el * (0.03f + 0.05f * (1.f - pe.nervousness)));
    m.emo.anger = maxf(0.f, m.emo.anger - el * 0.035f);
    m.emo.curiosity = maxf(0.f, m.emo.curiosity - el * 0.07f);
    m.emo.stress = maxf(0.f, m.emo.stress - el * 0.01f);
    if (!view_) return;

    // ---- Luca ----
    PlayerState pl = view_->player();
    float sal = 0.35f + (pl.weaponDrawn ? 0.35f : 0.f) + (pl.sprinting ? 0.15f : 0.f) + (pl.aiming ? 0.25f : 0.f) +
                (pl.inVehicle ? 0.25f : 0.f) - (pl.crouching ? 0.2f : 0.f);
    float distP = dist(flat(pl.position), p.pos);
    float f = distP < ps.viewRange * 1.2f ? seeFactor(i, pl.position + Vec3(0, 1.2f, 0), sal) : 0.f;
    if (f > 0.f) m.playerAwareness = minf(1.f, m.playerAwareness + f * ps.spotSpeed * el * maxf(sal, 0.2f));
    else m.playerAwareness = maxf(0.f, m.playerAwareness - el * 0.15f);
    bool aimedAtMe = pl.aiming && pl.aimTarget == p.id;
    if (f > 0.f && (aimedAtMe || distP < 2.5f)) m.playerAwareness = 1.f;
    if (f > 0.f && m.playerAwareness >= 1.f) {
        uint16_t flags = MemSeen;
        float threat = 0.f;
        if (pl.inVehicle) flags |= MemInCar;
        if (pl.weaponDrawn) { flags |= MemArmed; threat += 0.45f; }
        if (aimedAtMe) { flags |= MemAimedAtMe; threat += 0.45f; }
        MemoryRecord& r = m.remember(MemKind::Player, kPlayerId, flat(pl.position), time_, 1.f, flags, threat);
        // Ce qu'on ne voit plus n'est plus vrai : l'arme rangée, la visée finie.
        if (!pl.weaponDrawn) r.flags &= uint16_t(~MemArmed);
        if (!aimedAtMe) r.flags &= uint16_t(~MemAimedAtMe);
        if (aimedAtMe) m.emo.fear += 0.9f * (1.f - 0.4f * pe.bravery);
        else if (pl.weaponDrawn) m.emo.fear += el * 0.35f * (0.4f + pe.nervousness) * (1.f - 0.6f * pe.bravery);
        // Un témoin reconnaît Luca s'il porte la même tenue (ou conduit la même voiture) :
        // il a peur et rappelle la police avec la nouvelle position.
        if (m.witness.valid && !pl.masked && m.witness.reported && time_ - m.witness.when > 5.0) {
            bool sameOutfit = !m.witness.masked && pl.outfitId == m.witness.outfitId && !pl.inVehicle;
            bool sameCar = m.witness.sawVehicle && pl.inVehicle && pl.vehicleLookId == m.witness.vehicleLookId;
            if (sameOutfit || sameCar) {
                m.witness.where = flat(pl.position);
                m.witness.when = time_;
                m.witness.reported = false;
                m.emo.fear = saturate(m.emo.fear + 0.3f * (1.f - pe.bravery));
                stats.recognitions++;
                r.flags |= MemCrime;
                r.threat = maxf(r.threat, 0.5f);
            }
        }
    }

    // ---- Événements depuis la dernière réflexion ----
    for (const TimedEvent& te : events_) {
        if (te.time <= prev || te.time > time_) continue;
        const GameEvent& e = te.e;
        if (e.source == p.id || e.target == p.id) continue; // déjà ressenti directement
        Vec2 ep = flat(e.position);
        float d = dist(p.pos, ep);
        float radius = ps.hearing[int(e.type)] * maxf(e.strength, 0.2f);
        bool heard = false, seen = false;
        if (d < radius) {
            heard = true;
            // Plus loin que la moitié du rayon, un mur étouffe le son.
            if (d > radius * ps.wallAttenuation) {
                stats.rays++;
                Vec3 ear(p.pos.x, p.height + ps.eyeHeight, p.pos.z);
                if (view_->raycast(ear, e.position + Vec3(0, 1.f, 0)).blocked) heard = false;
            }
        }
        if (isVisualEvent(e.type) && d < ps.viewRange) seen = seeFactor(i, e.position + Vec3(0, 1.1f, 0), 0.9f) > 0.15f;
        if (!heard && !seen) continue;
        if (seen) stats.eventsSeen++; else stats.eventsHeard++;
        float prox = 1.f - saturate(d / maxf(radius, 1.f)) * 0.6f;
        MemKind k = kindForEvent(e.type);
        // Entendu seulement : position approximative.
        Vec2 est = ep;
        if (!seen) est += Vec2(rng_.range(-1.f, 1.f), rng_.range(-1.f, 1.f)) * (d * 0.15f);
        float threat = threatForEvent(e.type) * prox;
        if (k != MemKind::None) {
            uint16_t fl = seen ? MemSeen : MemHeard;
            if (e.type == EventType::Death) fl |= MemDead;
            if (e.type == EventType::Shot || e.type == EventType::VehicleHit) fl |= MemHurt;
            m.remember(k, (e.type == EventType::Shot || e.type == EventType::Death || e.type == EventType::VehicleHit) ? e.target : kNoEntity, est, time_,
                       seen ? 1.f : 0.6f, fl, threat);
        }
        // Témoin d'un crime de Luca.
        if (seen && e.source == kPlayerId && isCrime(e.type)) {
            m.playerAwareness = 1.f;
            uint16_t fl = MemSeen | MemCrime;
            if (e.type == EventType::Gunshot || e.type == EventType::Shot || e.type == EventType::WeaponAimed) fl |= MemArmed;
            m.remember(MemKind::Player, kPlayerId, flat(pl.position), time_, 1.f, fl, maxf(threat, 0.5f));
            WitnessReport& w = m.witness;
            float sawWell = seeFactor(i, pl.position + Vec3(0, 1.2f, 0), 0.8f);
            w.valid = true;
            w.masked = pl.masked;
            w.outfitId = pl.outfitId;
            w.sawVehicle = pl.inVehicle;
            w.vehicleLookId = pl.inVehicle ? pl.vehicleLookId : w.vehicleLookId;
            w.crime = uint8_t(e.type);
            w.where = flat(pl.position);
            w.when = time_;
            w.crimeTime = te.time;
            w.confidence = maxf(w.confidence, pl.masked ? 0.2f : 0.4f + 0.6f * sawWell);
            w.reported = false;
        }
        // Émotions.
        float scare = (1.f - 0.5f * pe.bravery) * (0.5f + 0.5f * pe.nervousness);
        switch (e.type) {
            case EventType::Gunshot: m.emo.fear += (seen ? 0.7f : 0.4f) * scare * prox; m.emo.stress += 0.1f; break;
            case EventType::Explosion: m.emo.fear += 0.9f * scare * prox; m.emo.stress += 0.15f; break;
            case EventType::Shot: case EventType::Death: m.emo.fear += 0.6f * scare * prox; m.emo.curiosity += 0.1f; break;
            case EventType::Scream: m.emo.fear += 0.15f * scare; m.emo.curiosity += 0.25f * pe.curiosity; break;
            case EventType::Punch: case EventType::VehicleJacked:
                m.emo.curiosity += 0.35f * pe.curiosity; m.emo.fear += 0.12f * scare; break;
            case EventType::VehicleHit: case EventType::PropertyDamage: m.emo.curiosity += 0.3f * pe.curiosity; break;
            case EventType::WeaponAimed: if (seen) m.emo.fear += 0.35f * scare; break;
            case EventType::Horn: m.emo.anger += 0.03f * pe.aggression; break;
            default: break;
        }
    }
    m.emo.fear = saturate(m.emo.fear);
    m.emo.anger = saturate(m.emo.anger);
    m.emo.curiosity = saturate(m.emo.curiosity);
    m.emo.stress = saturate(m.emo.stress);
}

void AiWorld::updatePerception(float dt) {
    auto t0 = std::chrono::steady_clock::now();
    uint64_t raysBefore = stats.rays, thinksBefore = stats.thinks;
    const PerceptionSettings& ps = cfg_.perception;
    Vec2 playerPos = view_ ? flat(view_->player().position) : Vec2();
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (!p.active) continue;
        p.mind.thinkTimer -= dt;
        if (p.mind.thinkTimer > 0) continue;
        perceive(i, dt);
        decide(i);
        const Emotions& e = p.mind.emo;
        float hz = (e.fear > 0.3f || e.anger > 0.3f) ? ps.thinkHzAlert : ps.thinkHzCalm;
        if (distSq(p.pos, playerPos) > 150.f * 150.f || !p.detailedThink) hz = ps.thinkHzFar;
        // Petite variation pour que les réflexions restent étalées.
        p.mind.thinkTimer += 1.f / hz * (0.9f + 0.2f * hashUnit(p.id * 31u + uint32_t(stats.thinks)));
        if (p.mind.thinkTimer < 0) p.mind.thinkTimer = 0.05f;
    }
    prof_.addOps(AiSystem::Perception, (stats.rays - raysBefore) * 60 + (stats.thinks - thinksBefore) * 150);
    prof_.addTime(AiSystem::Perception, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

} // namespace mai
