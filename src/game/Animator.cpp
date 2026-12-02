#include "game/Animator.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace milara {

namespace {

// Emotions : memes melanges que tools/visages.py.
const std::map<std::string, std::vector<std::pair<const char*, float>>>& moods()
{
    static const std::map<std::string, std::vector<std::pair<const char*, float>>> all = {
        {"joie", {{"sourire", 0.95f}, {"levres_ecartees", 0.5f}, {"yeux_plisses", 0.45f}}},
        {"colere", {{"sourcils_fronces", 1.25f}, {"yeux_plisses", 0.45f}, {"nez_plisse", 0.55f}, {"narines", 0.8f}, {"levre_relevee", 0.35f}, {"coins_bas", 0.4f}}},
        {"peur", {{"sourcils_hauts", 0.55f}, {"sourcils_inquiets", 1.0f}, {"yeux_ecarquilles", 1.0f}, {"levres_etirees", 0.3f}, {"bouche_ouverte", 0.22f}}},
        {"choc", {{"sourcils_hauts", 0.75f}, {"sourcils_inquiets", 0.75f}, {"yeux_ecarquilles", 1.0f}, {"bouche_ouverte", 0.65f}}},
        {"tristesse", {{"sourcils_inquiets", 1.0f}, {"coins_bas", 0.9f}, {"cligne_g", 0.28f}, {"cligne_d", 0.28f}}},
        {"degout", {{"nez_plisse", 1.0f}, {"levre_relevee", 0.8f}, {"yeux_plisses", 0.6f}, {"sourcils_fronces", 0.5f}}},
        {"mefiance", {{"sourcil_g_haut", 0.8f}, {"sourcils_fronces", 0.35f}, {"yeux_plisses", 0.7f}, {"levres_serrees", 0.5f}}},
    };
    return all;
}

glm::quat blend(const glm::quat& a, const glm::quat& b, float t)
{
    const glm::quat c = glm::dot(a, b) < 0.0f ? -b : b;
    return glm::normalize(glm::quat(a.w + (c.w - a.w) * t, a.x + (c.x - a.x) * t, a.y + (c.y - a.y) * t, a.z + (c.z - a.z) * t));
}

float toward(float from, float to, float step)
{
    return from + std::clamp(to - from, -step, step);
}

}

void Animator::init(const ClipSet* clips, CharacterModel* model, unsigned seed)
{
    clips_ = clips;
    model_ = model;
    random_ = seed * 7919u + 17u;
    clock_ = static_cast<float>(seed % 13u) * 0.7f;
    idleTime_ = clock_;
    link_.clear();
    for (const std::string& name : clips->bones())
        link_.push_back(model->bone(name));
    idle_ = clips->find("breathing idle");
    air_ = clips->find("falling idle");
    crouchIdle_ = clips->find("crouch idle");
    crouchWalk_ = clips->find("crouch walk forward");
    cycles_.clear();
    const std::pair<const char*, float> wanted[] = {{"homme walking", 1.6f}, {"slow jog", 2.7f}, {"running", 4.3f}, {"sprint", 6.2f}};
    for (const auto& item : wanted) {
        const ClipSet::Clip* clip = clips->find(item.first);
        if (clip)
            cycles_.push_back({clip, item.second, phaseOf(*clip)});
    }
    hairs_.clear();
    for (std::size_t i = 0; i < model->bones().size(); ++i) {
        const std::string& name = model->bones()[i].name;
        if (name.rfind("cheveux", 0) == 0 || name.rfind("meche", 0) == 0) {
            Hair strand;
            strand.bone = static_cast<int>(i);
            hairs_.push_back(strand);
        }
    }
    // Sans animation, au moins les bras le long du corps.
    work_.turns.assign(model->bones().size(), glm::quat(1, 0, 0, 0));
    for (const auto& side : {std::pair<const char*, float>("upperarm_l", -1.35f), std::pair<const char*, float>("upperarm_r", 1.35f)}) {
        const int bone = model->bone(side.first);
        if (bone >= 0)
            work_.turns[static_cast<std::size_t>(bone)] = glm::angleAxis(side.second, glm::vec3(0, 0, 1));
    }
    other_ = work_;
}

void Animator::move(float speed, bool onGround, bool crouched)
{
    if (onGround && !ground_ && airTime_ > 0.75f)
        play("falling to landing", 0.12f);
    speed_ = speed;
    ground_ = onGround;
    crouched_ = crouched;
}

void Animator::idle(const std::string& clip)
{
    const ClipSet::Clip* found = clips_->find(clip);
    if (found && found != idle_) {
        idle_ = found;
        phone_ = clip == "talking on phone" || clip == "texting while standing";
        idleTime_ = std::fmod(clock_ * 3.1f, std::max(found->seconds(), 0.1f));
    }
}

void Animator::playWithin(const std::string& clip, float seconds)
{
    play(clip);
    if (once_)
        onceSpeed_ = once_->seconds() / std::max(seconds, 0.1f);
}

void Animator::play(const std::string& clip, float from)
{
    onceSpeed_ = 1.0f;
    flat_ = false;
    const ClipSet::Clip* found = clips_->find(clip);
    if (!found)
        return;
    once_ = found;
    onceTime_ = from;
}

float Animator::phaseOf(const ClipSet::Clip& clip) const
{
    // Image ou la cuisse gauche est le plus en avant.
    int pelvis = -1;
    int thigh = -1;
    for (std::size_t i = 0; i < clips_->bones().size(); ++i) {
        if (clips_->bones()[i] == "pelvis")
            pelvis = static_cast<int>(i);
        if (clips_->bones()[i] == "thigh_l")
            thigh = static_cast<int>(i);
    }
    if (pelvis < 0 || thigh < 0)
        return 0.0f;
    const std::size_t width = clips_->bones().size();
    float best = -2.0f;
    int at = 0;
    for (int f = 0; f < clip.frames; ++f) {
        const glm::quat turn = clip.turns[static_cast<std::size_t>(f) * width + static_cast<std::size_t>(pelvis)]
            * clip.turns[static_cast<std::size_t>(f) * width + static_cast<std::size_t>(thigh)];
        const float ahead = (turn * glm::vec3(0, -1, 0)).z;
        if (ahead > best) {
            best = ahead;
            at = f;
        }
    }
    return static_cast<float>(at) / static_cast<float>(clip.frames);
}

void Animator::sample(const ClipSet::Clip& clip, float time, Pose& out) const
{
    const float length = static_cast<float>(clip.frames);
    float at = time * clip.fps;
    if (clip.loop) {
        at = std::fmod(at, length);
        if (at < 0.0f)
            at += length;
    } else {
        at = std::clamp(at, 0.0f, length - 1.0f);
    }
    const int first = std::min(static_cast<int>(at), clip.frames - 1);
    const int second = clip.loop ? (first + 1) % clip.frames : std::min(first + 1, clip.frames - 1);
    const float t = at - static_cast<float>(first);
    const std::size_t width = clips_->bones().size();
    const glm::quat* a = &clip.turns[static_cast<std::size_t>(first) * width];
    const glm::quat* b = &clip.turns[static_cast<std::size_t>(second) * width];
    for (std::size_t i = 0; i < width; ++i) {
        if (link_[i] >= 0)
            out.turns[static_cast<std::size_t>(link_[i])] = blend(a[i], b[i], t);
    }
    out.hips = glm::mix(clip.hips[static_cast<std::size_t>(first)], clip.hips[static_cast<std::size_t>(second)], t) * model_->hipHeight();
}

void Animator::mix(Pose& into, const Pose& other, float amount) const
{
    if (amount <= 0.0f)
        return;
    for (const int bone : link_) {
        if (bone >= 0) {
            glm::quat& q = into.turns[static_cast<std::size_t>(bone)];
            q = blend(q, other.turns[static_cast<std::size_t>(bone)], std::min(amount, 1.0f));
        }
    }
    into.hips = glm::mix(into.hips, other.hips, std::min(amount, 1.0f));
}

void Animator::update(float seconds, const glm::mat4& transform, CharacterInstance& out, bool detailed)
{
    if (!model_)
        return;
    clock_ += seconds;
    shown_ += (speed_ - shown_) * (1.0f - std::exp(-10.0f * seconds));
    if (shown_ < 0.02f)
        shown_ = 0.0f;

    if (idle_) {
        idleTime_ += seconds;
        sample(*idle_, idleTime_, work_);
    }
    if (shown_ > 0.02f && !cycles_.empty()) {
        std::size_t high = 0;
        while (high + 1 < cycles_.size() && shown_ > cycles_[high].speed)
            ++high;
        const std::size_t low = high > 0 ? high - 1 : 0;
        const Cycle& a = cycles_[low];
        const Cycle& b = cycles_[high];
        const float t = high > low ? std::clamp((shown_ - a.speed) / (b.speed - a.speed), 0.0f, 1.0f) : 0.0f;
        // Les pas vont a la vitesse du sol : les pieds ne glissent pas.
        const float natural = std::max(glm::mix(a.clip->speed, b.clip->speed, t), 0.3f);
        const float length = glm::mix(a.clip->seconds(), b.clip->seconds(), t);
        phase_ = std::fmod(phase_ + seconds / length * std::clamp(shown_ / natural, 0.45f, 1.5f), 1.0f);
        Pose& pose = other_;
        sample(*a.clip, (phase_ + a.shift) * a.clip->seconds(), pose);
        if (t > 0.0f) {
            Pose second = pose;
            sample(*b.clip, (phase_ + b.shift) * b.clip->seconds(), second);
            mix(pose, second, t);
        }
        mix(work_, pose, std::min(shown_ / 0.9f, 1.0f));
    }
    crouchAmount_ = toward(crouchAmount_, crouched_ ? 1.0f : 0.0f, seconds * 4.5f);
    if (crouchAmount_ > 0.0f && crouchIdle_ && crouchWalk_) {
        sample(*crouchIdle_, clock_, other_);
        if (shown_ > 0.05f) {
            Pose walk = other_;
            phase_ = std::fmod(phase_ + seconds / crouchWalk_->seconds() * std::clamp(shown_ / 1.7f, 0.4f, 1.3f), 1.0f);
            sample(*crouchWalk_, phase_ * crouchWalk_->seconds(), walk);
            mix(other_, walk, std::min(shown_ / 0.8f, 1.0f));
        }
        mix(work_, other_, crouchAmount_ * crouchAmount_ * (3.0f - 2.0f * crouchAmount_));
    }
    airTime_ = ground_ ? 0.0f : airTime_ + seconds;
    airAmount_ = toward(airAmount_, airTime_ > 0.10f ? 1.0f : 0.0f, seconds * 7.0f);
    if (airAmount_ > 0.0f && air_) {
        sample(*air_, clock_, other_);
        other_.hips = glm::vec3(0.0f);
        mix(work_, other_, airAmount_ * 0.9f);
    }
    if (once_) {
        onceTime_ += seconds * onceSpeed_;
        const float left = once_->seconds() - onceTime_;
        if (left <= 0.0f) {
            once_ = nullptr;
        } else {
            onceAmount_ = std::min({onceTime_ / (0.15f * onceSpeed_), left / (0.25f * onceSpeed_), 1.0f});
            sample(*once_, onceTime_, other_);
            other_.hips.x = other_.hips.z = 0.0f; // sur place
            if (flat_)
                other_.hips.y = 0.0f;
            mix(work_, other_, onceAmount_);
        }
    }
    out.transform = transform;
    out.pose.hips = work_.hips;
    out.pose.turns = work_.turns;
    carryPose(seconds, out.pose);
    if (detailed) {
        hair(seconds, transform, out.pose);
        face(seconds, out);
    }
}

// Bras portant un plateau : avant-bras vers l'avant, paumes vers le haut. Le plateau se prend en se penchant un peu.
void Animator::carryPose(float seconds, Pose& pose)
{
    carryTime_ += seconds;
    carryAmount_ = std::clamp(carryAmount_ + (carry_ ? seconds / 0.55f : -seconds / 0.35f), 0.0f, 1.0f);
    if (carryAmount_ <= 0.0f || !model_)
        return;
    const std::vector<Bone>& bones = model_->bones();
    const auto index = [&](const char* name) { return model_->bone(name); };
    const int footL = index("foot_l"), ballL = index("ball_l"), armL = index("upperarm_l"), armR = index("upperarm_r");
    if (footL < 0 || ballL < 0 || armL < 0 || armR < 0)
        return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    glm::vec3 ahead = bones[static_cast<std::size_t>(ballL)].head - bones[static_cast<std::size_t>(footL)].head;
    ahead.y = 0.0f;
    ahead = glm::normalize(ahead);
    const float smooth = carryAmount_ * carryAmount_ * (3.0f - 2.0f * carryAmount_);
    // Se pencher pour prendre le plateau, au debut seulement.
    if (carry_ && carryTime_ < 0.9f) {
        const int spine = index("spine_02");
        if (spine >= 0) {
            const float bend = std::sin(3.14159f * carryTime_ / 0.9f) * 0.42f;
            const glm::vec3 axis = glm::normalize(glm::cross(up, ahead));
            pose.turns[static_cast<std::size_t>(spine)] = glm::angleAxis(bend, axis) * pose.turns[static_cast<std::size_t>(spine)];
        }
    }
    std::vector<glm::quat> turns(bones.size());
    for (std::size_t i = 0; i < bones.size(); ++i)
        turns[i] = bones[i].parent < 0 ? pose.turns[i] : turns[static_cast<std::size_t>(bones[i].parent)] * pose.turns[i];
    const auto frame = [](glm::vec3 dir, glm::vec3 second) {
        dir = glm::normalize(dir);
        second = glm::normalize(second - dir * glm::dot(second, dir));
        return glm::mat3(dir, second, glm::cross(dir, second));
    };
    // Repere du torse : le plateau suit le buste.
    const int chest = index("spine_03");
    const glm::quat torso = chest >= 0 ? turns[static_cast<std::size_t>(chest)] : glm::quat(1, 0, 0, 0);
    for (int side = 0; side < 2; ++side) {
        const char* names[3] = {side ? "upperarm_r" : "upperarm_l", side ? "lowerarm_r" : "lowerarm_l", side ? "hand_r" : "hand_l"};
        int b[3];
        for (int k = 0; k < 3; ++k)
            b[k] = index(names[k]);
        if (b[0] < 0 || b[1] < 0 || b[2] < 0)
            continue;
        const glm::vec3 out = glm::normalize(bones[static_cast<std::size_t>(b[0])].head - bones[static_cast<std::size_t>(side ? armL : armR)].head);
        const glm::vec3 wantUpper = torso * glm::normalize(-up * 0.86f + ahead * 0.42f + out * 0.16f);
        const glm::vec3 wantLower = torso * glm::normalize(ahead * 0.96f + up * 0.10f - out * 0.22f);
        const glm::vec3 want[3] = {wantUpper, wantLower, wantLower};
        const glm::vec3 wantSecond[3] = {torso * ahead, torso * up, torso * up}; // devant du bras, puis paume vers le haut
        for (int k = 0; k < 3; ++k) {
            const std::size_t i = static_cast<std::size_t>(b[k]);
            const Bone& bone = bones[i];
            const glm::vec3 rest = bone.tail - bone.head;
            if (glm::length(rest) < 1e-5f)
                continue;
            const glm::vec3 restSecond = k == 0 ? ahead : -up; // pose en T : paumes vers le bas
            const glm::quat global = glm::quat_cast(frame(want[k], wantSecond[k]) * glm::transpose(frame(rest, restSecond)));
            const glm::quat parent = bone.parent < 0 ? glm::quat(1, 0, 0, 0) : turns[static_cast<std::size_t>(bone.parent)];
            const glm::quat own = glm::normalize(glm::inverse(parent) * global);
            pose.turns[i] = glm::slerp(pose.turns[i], own, smooth);
            turns[i] = parent * pose.turns[i];
            // les enfants suivent
            for (std::size_t j = i + 1; j < bones.size(); ++j) {
                if (bones[j].parent >= 0)
                    turns[j] = turns[static_cast<std::size_t>(bones[j].parent)] * pose.turns[j];
            }
        }
    }
}

void Animator::hair(float seconds, const glm::mat4& transform, Pose& pose)
{
    if (hairs_.empty())
        return;
    // Positions du monde, puis un ressort amorti sur la pointe de chaque os.
    const std::vector<Bone>& bones = model_->bones();
    std::vector<glm::quat> turns(bones.size());
    std::vector<glm::vec3> places(bones.size());
    const glm::quat body = glm::quat_cast(glm::mat3(transform));
    const float step = std::min(seconds, 1.0f / 20.0f);
    std::size_t next = 0;
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const Bone& bone = bones[i];
        if (bone.parent < 0) {
            turns[i] = pose.turns[i];
            places[i] = bone.head + (bone.name == "pelvis" ? pose.hips : glm::vec3(0.0f));
        } else {
            const std::size_t up = static_cast<std::size_t>(bone.parent);
            turns[i] = turns[up] * pose.turns[i];
            places[i] = places[up] + turns[up] * (bone.head - bones[up].head);
        }
        if (next >= hairs_.size() || hairs_[next].bone != static_cast<int>(i))
            continue;
        Hair& strand = hairs_[next++];
        const glm::quat parent = bone.parent < 0 ? glm::quat(1, 0, 0, 0) : turns[static_cast<std::size_t>(bone.parent)];
        const glm::vec3 rest = parent * (bone.tail - bone.head);
        const glm::vec3 root = glm::vec3(transform * glm::vec4(places[i], 1.0f));
        const glm::vec3 goal = root + body * rest;
        if (!strand.started || glm::length(strand.place - goal) > 1.5f) {
            strand.place = goal;
            strand.speed = glm::vec3(0.0f);
            strand.started = true;
        }
        strand.speed += (goal - strand.place) * (160.0f * step) + glm::vec3(0.0f, -0.6f, 0.0f) * step;
        strand.speed *= std::exp(-9.0f * step);
        strand.place += strand.speed * step;
        const glm::vec3 from = glm::normalize(rest);
        glm::vec3 to = glm::inverse(body) * (strand.place - root);
        const float length = glm::length(to);
        if (length < 1e-4f)
            continue;
        to /= length;
        const float angle = std::acos(std::clamp(glm::dot(from, to), -1.0f, 1.0f));
        const glm::vec3 axis = glm::cross(from, to);
        if (angle < 0.002f || glm::length(axis) < 1e-5f)
            continue;
        const glm::quat bend = glm::angleAxis(std::min(angle, 0.38f), glm::normalize(axis));
        pose.turns[i] = glm::normalize(glm::inverse(parent) * bend * parent) * pose.turns[i];
        turns[i] = parent * pose.turns[i];
    }
}

void Animator::face(float seconds, CharacterInstance& out)
{
    const auto set = [&](const char* name, float value, bool keep) {
        const int index = model_->morph(name);
        if (index >= 0) {
            float& slot = out.faces[static_cast<std::size_t>(index)];
            slot = keep ? std::max(slot, value) : slot + (value - slot) * std::min(seconds * 8.0f, 1.0f);
        }
    };
    std::vector<float> wanted(out.faces.size(), 0.0f);
    const auto mood = moods().find(mood_);
    if (mood != moods().end()) {
        for (const auto& item : mood->second) {
            const int index = model_->morph(item.first);
            if (index >= 0)
                wanted[static_cast<std::size_t>(index)] = item.second;
        }
    }
    for (std::size_t i = 0; i < wanted.size(); ++i)
        out.faces[i] += (wanted[i] - out.faces[i]) * std::min(seconds * 6.0f, 1.0f);
    // Clignement : environ toutes les 2 a 6 secondes.
    blink_ -= seconds;
    if (blink_ < -0.18f) {
        random_ = random_ * 1664525u + 1013904223u;
        blink_ = 2.0f + static_cast<float>(random_ >> 22) / 1024.0f * 4.0f;
    }
    const float closed = blink_ < 0.0f ? std::sin(std::clamp(-blink_ / 0.18f, 0.0f, 1.0f) * 3.14159f) : 0.0f;
    for (const char* eye : {"cligne_g", "cligne_d"}) {
        const int index = model_->morph(eye);
        if (index >= 0 && closed > 0.0f)
            out.faces[static_cast<std::size_t>(index)] = std::max(out.faces[static_cast<std::size_t>(index)], closed);
    }
    if (talking_) {
        const float t = clock_;
        const float guess = std::max(0.0f, std::sin(t * 11.0f) * 0.5f + std::sin(t * 17.3f + 1.0f) * 0.35f) * (std::sin(t * 1.7f) > -0.6f ? 1.0f : 0.0f);
        const float open = mouth_ >= 0.0f ? mouth_ * 1.25f : guess;
        set("bouche_ouverte", 0.36f * open, true);
        set("levres_rondes", 0.35f * std::max(0.0f, std::sin(t * 6.1f)) * open, true);
        set("levres_ecartees", 0.25f * open, true);
    }
}

}
