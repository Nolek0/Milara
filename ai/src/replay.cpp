#include "milara_ai/replay.h"
#include <cstdio>
#include <cstring>

namespace mai {

void RecordingView::beginFrame(float dt, double hour, int day) {
    ReplayFrame f;
    f.dt = dt;
    f.hour = hour;
    f.day = day;
    f.player = inner_->player();
    f.weather = inner_->weather();
    rec.frames.push_back(f);
}

int RecordingView::drainEvents(GameEvent* out, int maxCount) {
    int n = inner_->drainEvents(out, maxCount);
    if (!rec.frames.empty())
        for (int k = 0; k < n; ++k) rec.frames.back().events.push_back(out[k]);
    return n;
}

bool ReplayView::nextFrame() {
    if (index_ + 1 >= int(rec_->frames.size())) return false;
    ++index_;
    drained_ = false;
    return true;
}

int ReplayView::drainEvents(GameEvent* out, int maxCount) {
    if (drained_ || index_ < 0) return 0;
    drained_ = true;
    const auto& ev = frame().events;
    int n = int(ev.size()) < maxCount ? int(ev.size()) : maxCount;
    for (int k = 0; k < n; ++k) out[k] = ev[size_t(k)];
    return n;
}

// Format : « MAIR », version, graine, note, puis les images (structures copiées telles quelles :
// même format sur Mac, PC et Switch, tous en petit-boutiste 64 bits).
bool Recording::save(const std::string& path) const {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    uint32_t version = 1, nlen = uint32_t(note.size()), count = uint32_t(frames.size());
    std::fwrite("MAIR", 1, 4, f);
    std::fwrite(&version, 4, 1, f);
    std::fwrite(&seed, 8, 1, f);
    std::fwrite(&nlen, 4, 1, f);
    std::fwrite(note.data(), 1, nlen, f);
    std::fwrite(&count, 4, 1, f);
    for (const ReplayFrame& fr : frames) {
        uint32_t ne = uint32_t(fr.events.size());
        std::fwrite(&fr.dt, sizeof fr.dt, 1, f);
        std::fwrite(&fr.hour, sizeof fr.hour, 1, f);
        std::fwrite(&fr.day, sizeof fr.day, 1, f);
        std::fwrite(&fr.player, sizeof fr.player, 1, f);
        std::fwrite(&fr.weather, sizeof fr.weather, 1, f);
        std::fwrite(&ne, 4, 1, f);
        if (ne) std::fwrite(fr.events.data(), sizeof(GameEvent), ne, f);
    }
    std::fclose(f);
    return true;
}

bool Recording::load(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char magic[4];
    uint32_t version = 0, nlen = 0, count = 0;
    bool ok = std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "MAIR", 4) == 0 && std::fread(&version, 4, 1, f) == 1 &&
              version == 1 && std::fread(&seed, 8, 1, f) == 1 && std::fread(&nlen, 4, 1, f) == 1 && nlen < 65536;
    if (ok) {
        note.resize(nlen);
        ok = (nlen == 0 || std::fread(&note[0], 1, nlen, f) == nlen) && std::fread(&count, 4, 1, f) == 1;
    }
    frames.clear();
    for (uint32_t k = 0; ok && k < count; ++k) {
        ReplayFrame fr;
        uint32_t ne = 0;
        ok = std::fread(&fr.dt, sizeof fr.dt, 1, f) == 1 && std::fread(&fr.hour, sizeof fr.hour, 1, f) == 1 &&
             std::fread(&fr.day, sizeof fr.day, 1, f) == 1 && std::fread(&fr.player, sizeof fr.player, 1, f) == 1 &&
             std::fread(&fr.weather, sizeof fr.weather, 1, f) == 1 && std::fread(&ne, 4, 1, f) == 1 && ne < 4096;
        if (ok && ne) {
            fr.events.resize(ne);
            ok = std::fread(fr.events.data(), sizeof(GameEvent), ne, f) == ne;
        }
        frames.push_back(fr);
    }
    std::fclose(f);
    return ok;
}

} // namespace mai
