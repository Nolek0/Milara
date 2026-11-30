#include "milara_ai/mind.h"

namespace mai {

const char* memKindName(MemKind k) {
    static const char* n[] = {"rien", "Luca", "passant", "voiture", "coups de feu", "explosion", "bagarre", "corps", "cri",
                              "accident", "klaxon", "police"};
    return int(k) < 12 ? n[int(k)] : "?";
}

MemoryRecord* PedMind::find(MemKind k, EntityId who) {
    for (auto& m : mem)
        if (m.kind == k && m.who == who && m.confidence > 0) return &m;
    return nullptr;
}
const MemoryRecord* PedMind::find(MemKind k, EntityId who) const {
    for (const auto& m : mem)
        if (m.kind == k && m.who == who && m.confidence > 0) return &m;
    return nullptr;
}

MemoryRecord* PedMind::strongestThreat() {
    MemoryRecord* best = nullptr;
    for (auto& m : mem)
        if (m.confidence > 0.05f && m.threat > 0.f && (!best || m.threat * m.confidence > best->threat * best->confidence)) best = &m;
    return best;
}
const MemoryRecord* PedMind::strongestThreat() const { return const_cast<PedMind*>(this)->strongestThreat(); }

MemoryRecord& PedMind::remember(MemKind k, EntityId who, Vec2 pos, double t, float confidence, uint16_t flags, float threat) {
    MemoryRecord* r = nullptr;
    // Même chose déjà en mémoire (même personne, ou même genre d'événement tout près).
    for (auto& m : mem) {
        if (m.confidence <= 0 || m.kind != k) continue;
        if (who != kNoEntity ? m.who == who : distSq(m.pos, pos) < 30.f * 30.f) { r = &m; break; }
    }
    if (!r) {
        // Place libre, sinon le souvenir le plus faible.
        r = &mem[0];
        for (auto& m : mem) {
            if (m.confidence <= 0) { r = &m; break; }
            if (m.confidence * (0.3f + m.threat) < r->confidence * (0.3f + r->threat)) r = &m;
        }
        *r = MemoryRecord();
        r->kind = k;
        r->who = who;
    }
    r->pos = pos;
    r->time = t;
    r->confidence = maxf(r->confidence, confidence);
    r->flags |= flags;
    r->threat = maxf(r->threat, threat);
    if (r->count < 255) r->count++;
    return *r;
}

} // namespace mai
