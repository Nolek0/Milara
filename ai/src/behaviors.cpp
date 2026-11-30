// Milara — décision (IA par utilité) et comportements des passants.
#include "milara_ai/ai_world.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace mai {

const char* barkName(Bark b) {
    static const char* n[] = {"rien", "cri", "insulte", "menace", "au secours", "appel police", "douleur", "surprise",
                              "excuse", "supplication", "plainte", "encouragement", "avertissement"};
    return int(b) < int(Bark::Count) ? n[int(b)] : "?";
}

// ---------------------------------------------------------------- Entrées

void AiWorld::computeInputs(int i, float* in) const {
    const PedAgent& p = peds_[size_t(i)];
    const PedMind& m = p.mind;
    const Personality& pe = m.pers;
    for (int k = 0; k < int(Input::Count); ++k) in[k] = 0.f;
    in[int(Input::Always)] = 1.f;
    in[int(Input::Fear)] = m.emo.fear;
    in[int(Input::Anger)] = m.emo.anger;
    in[int(Input::Curiosity)] = m.emo.curiosity;
    in[int(Input::Stress)] = m.emo.stress;
    in[int(Input::Bravery)] = pe.bravery;
    in[int(Input::Aggression)] = pe.aggression;
    in[int(Input::CuriousTrait)] = pe.curiosity;
    in[int(Input::Civic)] = pe.civic;
    in[int(Input::Nervousness)] = pe.nervousness;
    in[int(Input::Sociability)] = pe.sociability;
    in[int(Input::Health)] = m.health;
    float threatNear = 0, hurt = 0, event = 0, police = 0;
    bool armed = false, attacked = false;
    float bumped = 0;
    for (const MemoryRecord& r : m.mem) {
        if (r.confidence <= 0.f) continue;
        float d = dist(p.pos, r.pos);
        float age = float(time_ - r.time);
        if (r.threat > 0.f) threatNear = maxf(threatNear, r.threat * r.confidence * (1.f - saturate(d / 60.f)));
        if ((r.flags & MemArmed) && r.confidence > 0.3f && r.threat > 0.2f) armed = true;
        if ((r.flags & MemAttackedMe) && age < 10.f) attacked = true;
        if ((r.flags & MemBumpedMe) && age < 12.f) bumped = maxf(bumped, float(r.count) / 3.f);
        if ((r.flags & (MemHurt | MemDead)) && r.confidence > 0.3f) hurt = maxf(hurt, 1.f - saturate(d / 35.f));
        bool interesting = r.kind == MemKind::Fight || r.kind == MemKind::Crash || r.kind == MemKind::Body ||
                           r.kind == MemKind::Scream || (r.kind == MemKind::Player && (r.flags & MemCrime));
        if (interesting) event = maxf(event, r.confidence * (1.f - saturate(d / 60.f)));
        if (r.kind == MemKind::Police) police = maxf(police, 1.f - saturate(d / 40.f));
    }
    in[int(Input::ThreatNear)] = threatNear;
    in[int(Input::ThreatArmed)] = armed ? 1.f : 0.f;
    in[int(Input::AttackedMe)] = attacked ? 1.f : 0.f;
    in[int(Input::Bumped)] = saturate(bumped);
    in[int(Input::Provocation)] = maxf(attacked ? 1.f : 0.f, saturate(bumped));
    in[int(Input::HurtNearby)] = hurt;
    in[int(Input::Event)] = event;
    in[int(Input::PoliceNear)] = police;
    if (const MemoryRecord* pl = m.find(MemKind::Player, kPlayerId)) {
        float age = float(time_ - pl->time);
        if ((pl->flags & MemAimedAtMe) && age < 1.5f) in[int(Input::AimedAtMe)] = 1.f;
        if (age < 3.f) in[int(Input::PlayerNear)] = 1.f - saturate(dist(p.pos, pl->pos) / 15.f);
        if ((pl->flags & MemArmed) && pl->confidence > 0.3f) in[int(Input::PlayerArmed)] = 1.f;
        in[int(Input::AttackerStrong)] = (pl->flags & MemArmed) ? 1.f : 0.3f;
    }
    in[int(Input::Witness)] = (m.witness.valid && !m.witness.reported) ? 1.f : 0.f;
    in[int(Input::Night)] = (gameHour_ >= 21.0 || gameHour_ < 6.0) ? 1.f : 0.f;
    // Panique de la foule : voisins qui fuient.
    int fleeing = 0;
    int gx = int(std::floor(p.pos.x / kGridCell)), gz = int(std::floor(p.pos.z / kGridCell));
    for (int dz = -3; dz <= 3; ++dz)
        for (int dx = -3; dx <= 3; ++dx) {
            int key = int((uint32_t(gx + dx) * 73856093u ^ uint32_t(gz + dz) * 19349663u) & uint32_t(kGridBuckets - 1));
            for (int j = gridHead_[size_t(key)]; j >= 0; j = gridNext_[size_t(j)])
                if (j != i && peds_[size_t(j)].action == Action::Flee && distSq(peds_[size_t(j)].pos, p.pos) < 100.f) ++fleeing;
        }
    in[int(Input::CrowdPanic)] = saturate(float(fleeing) / 4.f);
}

// ---------------------------------------------------------------- Décision

void AiWorld::decide(int i) {
    PedAgent& p = peds_[size_t(i)];
    if (p.combat.role != CombatRole::None) { combatDecide(i); return; }
    if (p.carSeat >= 0) return;
    const DecisionSettings& ds = cfg_.decisions;
    float in[int(Input::Count)];
    computeInputs(i, in);
    // La panique est contagieuse (un peu, selon la nervosité).
    if (in[int(Input::CrowdPanic)] > 0.f && p.action != Action::Flee)
        p.mind.emo.fear = saturate(p.mind.emo.fear + in[int(Input::CrowdPanic)] * 0.12f * (0.5f + p.mind.pers.nervousness));
    in[int(Input::Fear)] = p.mind.emo.fear;
    stats.decisions++;
    int best = int(Action::Routine);
    float bestScore = -1.f;
    for (int a = 0; a < int(Action::Count); ++a) {
        const ActionDef& def = ds.actions[a];
        float s = scoreAction(def, in);
        if (a != int(p.action) && def.cooldown > 0.f && time_ - p.lastUsed[a] < def.cooldown && p.lastUsed[a] > 0) s = 0.f;
        if (a == int(p.action)) s += ds.inertia;
        p.scores[a] = s;
        if (s > bestScore) { bestScore = s; best = a; }
    }
    if (best == int(p.action)) { p.urgent = false; return; }
    // Hystérésis : l'action en cours dure au moins sa durée minimale, sauf urgence.
    float cur = p.scores[int(p.action)];
    float held = float(time_ - p.actionStart);
    if (!p.urgent && held < ds.actions[int(p.action)].minDuration && bestScore < cur * ds.urgentRatio) return;
    p.urgent = false;
    enterAction(i, Action(best));
}

void AiWorld::forceAction(int i, Action a) { enterAction(i, a); }

void AiWorld::sayBark(PedAgent& p, Bark b, float cooldown) {
    if (p.barkCooldown > 0.f) return;
    p.bark = b;
    p.barkCooldown = cooldown;
}

void AiWorld::emit(const GameEvent& e) {
    if (outbox_.size() < outbox_.capacity()) outbox_.push_back(e);
    pushEvent(e); // le reste du monde le perçoit aussi
}

int AiWorld::drainOutgoing(GameEvent* out, int maxCount) {
    int n = int(outbox_.size()) < maxCount ? int(outbox_.size()) : maxCount;
    for (int k = 0; k < n; ++k) out[k] = outbox_[size_t(k)];
    outbox_.erase(outbox_.begin(), outbox_.begin() + n);
    return n;
}

void AiWorld::wander(int i) {
    PedAgent& p = peds_[size_t(i)];
    int sec = g_->sectorOf(p.pos);
    if (sec < 0) return;
    int sx = sec % g_->sectorsX, sz = sec / g_->sectorsX;
    for (int tries = 0; tries < 8; ++tries) {
        int x = sx + rng_.range(-3, 3), z = sz + rng_.range(-3, 3);
        if (x < 0 || z < 0 || x >= g_->sectorsX || z >= g_->sectorsZ) continue;
        const Sector& s = g_->sectors[size_t(z * g_->sectorsX + x)];
        if (!s.poiCount) continue;
        const Poi& poi = g_->pois[s.firstPoi + rng_.below(s.poiCount)];
        if (PoiType(poi.type) == PoiType::Parking || (g_->edges[poi.edge].flags & EdgeIsolated)) continue;
        if (pedGoTo(i, poi.door)) return;
    }
}

bool AiWorld::pickFleeTarget(int i, Vec2 threat, Vec2& out) {
    PedAgent& p = peds_[size_t(i)];
    Vec2 away = normalizeOr(p.pos - threat, dirOf(p.heading));
    float bestScore = -1e9f;
    bool found = false;
    for (int k = 0; k < 10; ++k) {
        float ang = rng_.range(-1.2f, 1.2f);
        float d = rng_.range(60.f, 130.f);
        Vec2 dir = dirOf(headingOf(away) + ang);
        Vec2 q = p.pos + dir * d;
        float along = 0;
        uint32_t e = g_->nearestEdge(q, 40.f, EdgePeds, &along);
        if (e == NavGraph::kNone || (g_->edges[e].flags & EdgeElevated)) continue;
        Vec2 pt = g_->pointAt(e, along);
        float gain = dist(pt, threat) - dist(p.pos, threat);
        if (gain < 25.f) continue;
        float score = gain - 0.2f * dist(pt, p.pos);
        if (score > bestScore) { bestScore = score; out = pt; found = true; }
    }
    return found;
}

// Qui m'a provoqué en dernier ?
static const MemoryRecord* provoker(const PedMind& m) {
    const MemoryRecord* best = nullptr;
    for (const MemoryRecord& r : m.mem)
        if (r.confidence > 0 && (r.flags & (MemAttackedMe | MemBumpedMe | MemInsultedMe)) && (r.kind == MemKind::Player || r.kind == MemKind::Ped))
            if (!best || r.time > best->time) best = &r;
    return best;
}

static const MemoryRecord* interestingEvent(const PedMind& m, Vec2 pos) {
    const MemoryRecord* best = nullptr;
    float bs = 0;
    for (const MemoryRecord& r : m.mem) {
        bool interesting = r.kind == MemKind::Fight || r.kind == MemKind::Crash || r.kind == MemKind::Body ||
                           r.kind == MemKind::Scream || (r.kind == MemKind::Player && (r.flags & MemCrime));
        if (!interesting || r.confidence <= 0) continue;
        float s = r.confidence * (1.f - saturate(dist(pos, r.pos) / 60.f));
        if (s > bs) { bs = s; best = &r; }
    }
    return best;
}

void AiWorld::enterAction(int i, Action a) {
    PedAgent& p = peds_[size_t(i)];
    PedMind& m = p.mind;
    p.lastUsed[int(p.action)] = time_;
    p.action = a;
    p.actionStart = time_;
    p.phase = 0;
    p.timer = 0;
    p.focus = kNoEntity;
    p.speedFactor = 1.f;
    stats.actionChanges++;
    const MemoryRecord* threat = m.strongestThreat();
    Vec2 threatPos = threat ? threat->pos : p.pos + dirOf(p.heading) * 10.f;
    switch (a) {
        case Action::Routine:
            p.anim = PedAnim::Idle;
            p.atActivity = false;
            p.activity = -1;
            if (p.archetype < 0 || !cfg_.population.enabled) wander(i);
            else if (p.leader < 0) chooseActivity(i);
            break;
        case Action::Idle:
            pedStop(i);
            break;
        case Action::Flee: {
            p.focusPos = threatPos;
            p.focus = threat ? threat->who : kNoEntity;
            Vec2 dest;
            p.speedFactor = 2.0f + 1.2f * m.emo.fear;
            if (pickFleeTarget(i, threatPos, dest) && pedGoTo(i, dest, true)) {
                p.speedFactor = 2.0f + 1.2f * m.emo.fear;
            } else {
                pedFlee(i, threatPos, p.speedFactor);
            }
            if (rng_.chance(0.3f + 0.6f * m.pers.nervousness)) {
                sayBark(p, Bark::Scream, 3.f);
                GameEvent sc;
                sc.type = EventType::Scream;
                sc.source = p.id;
                sc.position = lift(p.pos, p.height);
                emit(sc);
            }
            break;
        }
        case Action::Hide: {
            p.focusPos = threatPos;
            // La porte la plus proche qui ne nous rapproche pas du danger.
            float best = 1e9f;
            Vec2 door;
            bool found = false;
            int sec = g_->sectorOf(p.pos);
            if (sec >= 0) {
                int sx = sec % g_->sectorsX, sz = sec / g_->sectorsX;
                for (int z = sz - 1; z <= sz + 1; ++z)
                    for (int x = sx - 1; x <= sx + 1; ++x) {
                        if (x < 0 || z < 0 || x >= g_->sectorsX || z >= g_->sectorsZ) continue;
                        const Sector& s = g_->sectors[size_t(z * g_->sectorsX + x)];
                        for (uint32_t k = s.firstPoi; k < s.firstPoi + s.poiCount; ++k) {
                            const Poi& poi = g_->pois[k];
                            if (poi.building == 0xffffffffu) continue;
                            float d = dist(poi.door, p.pos);
                            if (d > 45.f) continue;
                            if (dot(poi.door - p.pos, p.pos - threatPos) < -0.3f * d * dist(p.pos, threatPos)) continue;
                            if (dist(poi.door, threatPos) < dist(p.pos, threatPos) * 0.8f) continue;
                            if (d < best) { best = d; door = poi.door; found = true; }
                        }
                    }
            }
            if (found && pedGoTo(i, door, true)) {
                p.speedFactor = 2.2f;
                p.target = door;
            } else {
                // Pas d'abri : on se recroqueville.
                p.action = Action::Cower;
                pedStop(i);
                p.anim = PedAnim::Cower;
            }
            break;
        }
        case Action::Cower:
            p.focusPos = threatPos;
            pedStop(i);
            p.anim = PedAnim::Cower;
            sayBark(p, Bark::Plead, 4.f);
            break;
        case Action::HandsUp:
            p.focus = kPlayerId;
            if (const MemoryRecord* pl = m.find(MemKind::Player, kPlayerId)) p.focusPos = pl->pos;
            pedStop(i);
            p.anim = PedAnim::HandsUp;
            sayBark(p, Bark::Plead, 3.f);
            break;
        case Action::CallPolice:
            p.focusPos = m.witness.valid ? m.witness.where : threatPos;
            if (dist(p.pos, p.focusPos) < 25.f) {
                Vec2 dest;
                if (pickFleeTarget(i, p.focusPos, dest) && pedGoTo(i, dest, true)) p.speedFactor = 1.6f;
                p.phase = 0;
            } else {
                pedStop(i);
                p.phase = 1;
            }
            break;
        case Action::Film:
        case Action::Investigate:
        case Action::Watch: {
            const MemoryRecord* ev = interestingEvent(m, p.pos);
            p.focusPos = ev ? ev->pos : threatPos;
            p.focus = ev ? ev->who : kNoEntity;
            float want = a == Action::Investigate ? 6.f : (a == Action::Film ? 15.f : 20.f);
            if (dist(p.pos, p.focusPos) > want + 4.f) {
                Vec2 dest = p.focusPos + normalizeOr(p.pos - p.focusPos, {1, 0}) * want;
                if (!pedGoTo(i, dest)) pedStop(i);
                p.speedFactor = a == Action::Investigate ? 1.25f : 1.1f;
            } else {
                pedStop(i);
            }
            break;
        }
        case Action::Insult:
        case Action::Shove:
        case Action::Fight: {
            const MemoryRecord* pr = provoker(m);
            p.focus = pr ? pr->who : kPlayerId;
            p.focusPos = pr ? pr->pos : threatPos;
            if (a == Action::Insult) {
                pedStop(i);
                p.anim = PedAnim::Insult;
                sayBark(p, Bark::Insult, 2.5f);
            } else {
                p.attackTimer = 0.3f;
            }
            break;
        }
        case Action::HelpVictim: {
            const MemoryRecord* best = nullptr;
            for (const MemoryRecord& r : m.mem)
                if (r.confidence > 0.3f && (r.flags & (MemHurt | MemDead)) && (!best || dist(r.pos, p.pos) < dist(best->pos, p.pos))) best = &r;
            p.focus = best ? best->who : kNoEntity;
            p.focusPos = best ? best->pos : p.pos;
            if (!pedGoTo(i, p.focusPos, true)) pedWalkStraight(i, p.focusPos, 1.8f);
            p.speedFactor = 1.8f;
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------- Comportements

void AiWorld::runBehavior(int i, float dt) {
    PedAgent& p = peds_[size_t(i)];
    PedMind& m = p.mind;
    p.bark = Bark::None;
    p.barkCooldown = maxf(0.f, p.barkCooldown - dt);
    p.hasLookAt = false;
    p.timer += dt;
    if (p.carSeat >= 0) return;
    if (m.health <= 0.f && p.anim != PedAnim::Dead) stats.deaths++;
    // Blessé ou mort : il reste au sol (les autres peuvent venir l'aider).
    if (m.health <= 0.f) {
        if (p.move != PedMove::None) pedStop(i);
        p.anim = PedAnim::Dead;
        return;
    }
    if (m.health < (p.combat.role != CombatRole::None ? 0.12f : 0.45f)) {
        if (p.move != PedMove::None) pedStop(i);
        p.anim = PedAnim::Injured;
        if (m.emo.fear > 0.5f) sayBark(p, Bark::Help, 6.f);
        else sayBark(p, Bark::Pain, 5.f);
        return;
    }
    if (p.combat.role != CombatRole::None) {
        if (p.mind.health > 0.f) combatTick(i, dt);
        return;
    }
    // La position de celui dont on s'occupe, d'après ce qu'on en sait.
    if (p.focus != kNoEntity) {
        if (p.focus == kPlayerId) {
            if (const MemoryRecord* r = m.find(MemKind::Player, kPlayerId)) p.focusPos = r->pos;
        } else {
            int fi = findPed(p.focus);
            if (fi >= 0 && dist(peds_[size_t(fi)].pos, p.pos) < 30.f) p.focusPos = peds_[size_t(fi)].pos;
        }
    }
    auto face = [&](Vec2 where) {
        Vec2 d = where - p.pos;
        if (lengthSq(d) > 0.01f) p.heading = headingOf(d);
        p.hasLookAt = true;
        p.lookAt = lift(where, p.height + 1.6f);
    };
    float d = dist(p.pos, p.focusPos);
    switch (p.action) {
        case Action::Routine:
            routineTick(i, dt);
            break;
        case Action::Flee:
            if (p.move == PedMove::Route) p.speedFactor = 2.0f + 1.2f * m.emo.fear;
            if ((p.move == PedMove::Route && p.route.arrived) || p.stuckTime > 2.f || (p.move == PedMove::FleeFrom && p.timer > 3.f)) {
                p.timer = 0;
                Vec2 dest;
                if (m.emo.fear > 0.4f && pickFleeTarget(i, p.focusPos, dest) && pedGoTo(i, dest, true)) {}
                else if (m.emo.fear > 0.4f) pedFlee(i, p.focusPos, 2.2f);
                else pedStop(i);
            }
            break;
        case Action::Hide:
            if (p.move != PedMove::Route || p.route.arrived || dist(p.pos, p.target) < 1.5f) {
                pedStop(i);
                p.anim = PedAnim::Hide;
                face(p.focusPos);
            }
            break;
        case Action::Cower:
            p.anim = PedAnim::Cower;
            break;
        case Action::HandsUp:
            p.anim = PedAnim::HandsUp;
            face(p.focusPos);
            break;
        case Action::CallPolice:
            // On s'éloigne un peu, puis on appelle (au plus tard au bout de 6 s, en marchant s'il le faut).
            if (p.phase == 0 && (p.move != PedMove::Route || p.route.arrived || d > 30.f || p.timer > 6.f)) {
                pedStop(i);
                p.phase = 1;
                p.timer = 0;
            }
            if (p.phase == 1) {
                p.anim = PedAnim::CallPhone;
                face(p.focusPos);
                if (p.timer > 5.f && m.witness.valid && !m.witness.reported) {
                    PoliceReport rep;
                    rep.witness = p.id;
                    rep.where = p.pos;
                    rep.info = m.witness;
                    rep.time = time_;
                    if (reports_.size() < reports_.capacity()) reports_.push_back(rep);
                    m.witness.reported = true;
                    stats.policeCalls++;
                    sayBark(p, Bark::CallPolice, 5.f);
                }
            }
            break;
        case Action::Film:
        case Action::Watch:
        case Action::Investigate: {
            float want = p.action == Action::Investigate ? 6.f : (p.action == Action::Film ? 15.f : 20.f);
            if (p.move == PedMove::Route && (d < want || p.route.arrived)) pedStop(i);
            if (p.move == PedMove::None) {
                p.anim = p.action == Action::Film ? PedAnim::Film : (p.timer > 6.f && p.mind.pers.sociability > 0.6f ? PedAnim::Point : PedAnim::LookAround);
                face(p.focusPos);
                // On ne reste pas collé à un danger.
                if (d < 4.f && p.action != Action::Investigate) pedWalkStraight(i, p.pos + normalizeOr(p.pos - p.focusPos, {1, 0}) * 6.f, 1.f);
            }
            m.emo.curiosity = maxf(0.f, m.emo.curiosity - dt * 0.02f);
            break;
        }
        case Action::Insult:
            face(p.focusPos);
            if (p.move != PedMove::None) pedStop(i);
            p.anim = PedAnim::Insult;
            sayBark(p, Bark::Insult, 2.5f);
            // Se défouler calme un peu.
            m.emo.anger = maxf(0.f, m.emo.anger - dt * 0.03f);
            break;
        case Action::Shove:
            if (p.phase == 0) {
                if (d > 1.3f) pedWalkStraight(i, p.focusPos, 1.6f);
                else {
                    pedStop(i);
                    face(p.focusPos);
                    p.anim = PedAnim::Shove;
                    GameEvent e;
                    e.type = EventType::Bump;
                    e.source = p.id;
                    e.target = p.focus;
                    e.position = lift((p.pos + p.focusPos) * 0.5f, p.height);
                    e.strength = 0.5f + 0.5f * m.pers.aggression;
                    emit(e);
                    m.emo.anger = maxf(0.f, m.emo.anger - 0.2f);
                    p.phase = 1;
                    p.timer = 0;
                }
                if (p.timer > 6.f) m.emo.anger *= 0.7f; // il s'est éloigné : on laisse tomber
            } else {
                face(p.focusPos);
                p.anim = PedAnim::Insult;
                sayBark(p, Bark::Threat, 3.f);
            }
            break;
        case Action::Fight:
            p.attackTimer -= dt;
            if (d > 18.f) {
                // Trop loin : on abandonne la poursuite.
                m.emo.anger *= 0.6f;
                pedStop(i);
                break;
            }
            if (d > 1.25f) {
                pedWalkStraight(i, p.focusPos, d > 4.f ? 2.4f : 1.4f);
                p.anim = PedAnim::Run;
            } else {
                if (p.move != PedMove::None) pedStop(i);
                face(p.focusPos);
                if (p.attackTimer <= 0.f) {
                    p.anim = PedAnim::Punch;
                    GameEvent e;
                    e.type = EventType::Punch;
                    e.source = p.id;
                    e.target = p.focus;
                    e.position = lift((p.pos + p.focusPos) * 0.5f, p.height);
                    e.strength = 0.4f + 0.4f * m.pers.aggression;
                    emit(e);
                    stats.punchesThrown++;
                    p.attackTimer = 0.8f + rng_.uniform() * 0.6f;
                    sayBark(p, Bark::Threat, 4.f);
                } else if (p.attackTimer < 0.5f) {
                    p.anim = PedAnim::Block;
                }
            }
            break;
        case Action::HelpVictim:
            if (d < 1.6f) {
                pedStop(i);
                face(p.focusPos);
                p.anim = p.timer > 4.f ? PedAnim::CallPhone : PedAnim::Help;
                if (p.timer > 4.f) sayBark(p, Bark::Help, 8.f);
            } else if (p.move == PedMove::None || (p.move == PedMove::Route && p.route.arrived)) {
                pedWalkStraight(i, p.focusPos, 1.6f);
            }
            break;
        default: break;
    }
}

// ---------------------------------------------------------------- Explication

std::string AiWorld::explainPed(int i) const {
    const PedAgent& p = peds_[size_t(i)];
    const PedMind& m = p.mind;
    float in[int(Input::Count)];
    computeInputs(i, in);
    char buf[256];
    std::string s;
    std::snprintf(buf, sizeof buf, "PNJ %u : %s depuis %.1f s (%s)\n", p.id, actionName(p.action), time_ - p.actionStart, pedAnimName(p.anim));
    s += buf;
    std::snprintf(buf, sizeof buf, "  emotions : peur %.2f, colere %.2f, curiosite %.2f, stress %.2f ; sante %.2f\n", m.emo.fear,
                  m.emo.anger, m.emo.curiosity, m.emo.stress, m.health);
    s += buf;
    std::snprintf(buf, sizeof buf, "  caractere : courage %.2f, agressivite %.2f, curiosite %.2f, civisme %.2f, nervosite %.2f\n",
                  m.pers.bravery, m.pers.aggression, m.pers.curiosity, m.pers.civic, m.pers.nervousness);
    s += buf;
    s += "  ce qu'il percoit :";
    for (int k = int(Input::ThreatNear); k < int(Input::Count); ++k)
        if (in[k] > 0.01f) {
            std::snprintf(buf, sizeof buf, " %s=%.2f", inputName(Input(k)), in[k]);
            s += buf;
        }
    s += "\n  souvenirs :";
    for (const MemoryRecord& r : m.mem)
        if (r.confidence > 0) {
            std::snprintf(buf, sizeof buf, " [%s a %.0f m, sur %.0f%%, danger %.2f]", memKindName(r.kind), dist(r.pos, p.pos),
                          r.confidence * 100, r.threat);
            s += buf;
        }
    if (p.combat.role != CombatRole::None) {
        const Combatant& cb = p.combat;
        std::snprintf(buf, sizeof buf, "\n  combat : %s (%s), %s, cible %s a %.0f m (%s), %s, munitions %d, moral %.2f, tirs %u dont %u touches%s",
                      factionName(cb.faction), cb.role == CombatRole::Cop ? "policier" : cb.role == CombatRole::Ally ? "allie" : "membre de clan",
                      combatActionName(cb.act), cb.target == kPlayerId ? "Luca" : (cb.target == kNoEntity ? "aucune" : "un PNJ"),
                      dist(p.pos, cb.targetPos), cb.targetVisible ? "visible" : "cachee", cb.inCover ? "a couvert" : "a decouvert", cb.ammo,
                      cb.morale, cb.shotsFired, cb.hits, cb.token ? ", A LE DROIT DE TIRER" : "");
        s += buf;
    }
    s += "\n  notes :";
    int order[int(Action::Count)];
    for (int k = 0; k < int(Action::Count); ++k) order[k] = k;
    std::sort(order, order + int(Action::Count), [&](int a, int b) { return p.scores[a] > p.scores[b]; });
    for (int k = 0; k < 5; ++k) {
        std::snprintf(buf, sizeof buf, " %s %.2f", actionName(Action(order[k])), p.scores[order[k]]);
        s += buf;
    }
    s += "\n";
    return s;
}

} // namespace mai
