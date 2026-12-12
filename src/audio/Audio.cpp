#include "audio/Audio.h"

#include "core/Log.h"
#include "platform/Paths.h"

#include <SDL.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace milara {

namespace {
constexpr float kTwoPi = 6.2831853f;

constexpr int kTable = 2048;

// Sinus et exponentielle tout prets : le calcul exact couterait trop cher a la console.
struct Tables {
    float sine[kTable + 1];
    float fall[kTable + 1]; // exp(-x) de 0 a 20
    Tables()
    {
        for (int i = 0; i <= kTable; ++i) {
            sine[i] = std::sin(kTwoPi * static_cast<float>(i) / kTable);
            fall[i] = std::exp(-20.0f * static_cast<float>(i) / kTable);
        }
    }
};
const Tables kTables;

float sine(double turns)
{
    const float at = static_cast<float>(turns - std::floor(turns)) * kTable;
    const int i = std::min(static_cast<int>(at), kTable - 1);
    return kTables.sine[i] + (kTables.sine[i + 1] - kTables.sine[i]) * (at - static_cast<float>(i));
}

float fall(float x)
{
    return kTables.fall[std::clamp(static_cast<int>(x * (kTable / 20.0f)), 0, kTable)];
}

float soft(float x) // ecrete en douceur
{
    return x / (1.0f + std::fabs(x));
}

// Tout un fichier .son, decode en nombres (a sa frequence).
std::vector<float> decodeAll(const std::shared_ptr<const SoundFile>& file)
{
    std::vector<float> out;
    if (!file)
        return out;
    out.reserve(file->frames + 2);
    SoundReader reader;
    reader.start(file, false);
    float left = 0.0f, right = 0.0f;
    reader.next(1.0f, left, right); // le lecteur a un instant de retard
    while (reader.on()) {
        reader.next(1.0f, left, right);
        if (reader.on())
            out.push_back(0.5f * (left + right));
    }
    return out;
}

// Change la frequence d'un son court (lecture lineaire, suffisant pour des bruitages).
std::vector<float> resample(const std::vector<float>& in, float from, float to)
{
    if (in.empty() || from == to)
        return in;
    const double step = static_cast<double>(from) / static_cast<double>(to);
    std::vector<float> out(static_cast<std::size_t>(static_cast<double>(in.size()) / step));
    for (std::size_t i = 0; i < out.size(); ++i) {
        const double at = static_cast<double>(i) * step;
        const std::size_t k = std::min(static_cast<std::size_t>(at), in.size() - 1);
        const std::size_t k1 = std::min(k + 1, in.size() - 1);
        const float f = static_cast<float>(at - static_cast<double>(k));
        out[i] = in[k] + (in[k1] - in[k]) * f;
    }
    return out;
}

// Un instant d'une boucle, lue a la vitesse step (instants de la boucle par instant de sortie).
float readLoop(const std::vector<float>& pcm, double& at, double step)
{
    const std::size_t n = pcm.size();
    if (n < 2)
        return 0.0f;
    const std::size_t k = static_cast<std::size_t>(at);
    const float f = static_cast<float>(at - static_cast<double>(k));
    const float a = pcm[k % n];
    const float b = pcm[(k + 1) % n];
    at += step;
    if (at >= static_cast<double>(n))
        at -= static_cast<double>(n) * std::floor(at / static_cast<double>(n));
    return a + (b - a) * f;
}

int soundIndex(const std::string& name)
{
    static const char* names[] = {"DoorOpen", "DoorClose", "Start", "Crash", "Punch", "Horn", "Step", "StepWet", "StepSnow", "Scrape", "Metal", "Explosion", "Thunder", "Shift", "Backfire", "Glass"};
    static_assert(sizeof(names) / sizeof(names[0]) == static_cast<std::size_t>(Audio::Sound::Count), "noms des sons");
    for (std::size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (name == names[i])
            return static_cast<int>(i);
    return -1;
}
}

float Audio::noise()
{
    seed_ = seed_ * 1664525u + 1013904223u;
    return static_cast<float>(seed_ >> 16) / 32768.0f - 1.0f;
}

bool Audio::init()
{
    // --- Petits sons, calcules une fois ---
    const auto make = [this](Sound sound, float seconds, auto&& f) {
        std::vector<float>& data = bank_[static_cast<std::size_t>(sound)];
        data.resize(static_cast<std::size_t>(seconds * rate_));
        for (std::size_t i = 0; i < data.size(); ++i)
            data[i] = f(static_cast<float>(i) / rate_);
    };
    float low = 0.0f;
    float low2 = 0.0f;
    make(Sound::DoorOpen, 0.35f, [&](float t) { // declic de serrure puis frottement
        const float n = noise();
        low += (n - low) * 0.25f;
        const float click = std::exp(-t * 90.0f) * (sine(static_cast<double>(t * 950.0f)) * 0.5f + n * 0.6f);
        const float second = t > 0.06f ? std::exp(-(t - 0.06f) * 70.0f) * (sine(static_cast<double>(t * 420.0f)) * 0.7f + n * 0.3f) : 0.0f;
        return click * 0.7f + second * 0.6f + low * 0.10f * std::exp(-t * 7.0f);
    });
    low = 0.0f;
    make(Sound::DoorClose, 0.5f, [&](float t) { // coup sourd, joint, claquement
        low += (noise() - low) * 0.10f;
        low2 += (low - low2) * 0.10f;
        const float thump = std::exp(-t * 22.0f) * sine(static_cast<double>(t * (95.0f - 60.0f * t)));
        return thump * 1.2f + low * std::exp(-t * 26.0f) * 2.2f + std::exp(-t * 120.0f) * noise() * 0.5f;
    });
    low = low2 = 0.0f;
    make(Sound::Start, 1.15f, [&](float t) { // demarreur puis le moteur prend
        const float crank = t < 0.75f ? 0.5f + 0.5f * sine(static_cast<double>(t * 8.5f)) : 0.0f;
        low += (noise() - low) * 0.22f;
        const float whine = sine(static_cast<double>(t * (310.0f + 40.0f * crank))) * 0.25f + sine(static_cast<double>(t * 622.0f)) * 0.12f;
        const float start = t < 0.75f ? (whine + low * 0.7f) * (0.35f + 0.65f * crank) * std::min(t * 20.0f, 1.0f) : 0.0f;
        const float u = t - 0.68f;
        const float burst = u > 0.0f ? std::exp(-u * 5.0f) * (sine(static_cast<double>(u * 62.0f)) * 1.1f + low * 1.2f) : 0.0f;
        return start * 0.55f + burst * 0.9f;
    });
    low = low2 = 0.0f;
    make(Sound::Crash, 0.9f, [&](float t) { // tole froissee et verre
        const float n = noise();
        low += (n - low) * 0.16f;
        const float body = std::exp(-t * 9.0f) * (sine(static_cast<double>(t * 70.0f)) * 1.0f + low * 1.8f);
        const float metal = std::exp(-t * 7.0f) * (sine(static_cast<double>(t * 431.0f)) + sine(static_cast<double>(t * 613.0f)) + sine(static_cast<double>(t * 977.0f))) * 0.16f;
        const float glass = t > 0.05f ? std::exp(-(t - 0.05f) * 6.0f) * (n - low) * (0.5f + 0.5f * sine(static_cast<double>(t * 47.0f))) * 0.5f : 0.0f;
        return body + metal + glass;
    });
    low = 0.0f;
    make(Sound::Punch, 0.22f, [&](float t) {
        low += (noise() - low) * 0.18f;
        return std::exp(-t * 30.0f) * (sine(static_cast<double>(t * (140.0f - 180.0f * t))) + low * 1.5f);
    });

    const auto step = [&](Sound sound, float tone, float grit, float length) { // talon puis semelle
        low = low2 = 0.0f;
        make(sound, length, [&](float t) {
            const float n = noise();
            low += (n - low) * tone;
            low2 += (low - low2) * tone;
            const float heel = std::exp(-t * 55.0f) * (sine(static_cast<double>(t * 110.0f)) * 0.5f + low2 * 1.6f);
            const float sole = t > 0.06f ? std::exp(-(t - 0.06f) * 34.0f) * low * 0.7f : 0.0f;
            return heel * 0.8f + sole + std::exp(-t * 18.0f) * (n - low) * grit;
        });
    };
    step(Sound::Step, 0.22f, 0.04f, 0.22f);
    step(Sound::StepWet, 0.40f, 0.22f, 0.26f);
    step(Sound::StepSnow, 0.12f, 0.16f, 0.30f);
    low = low2 = 0.0f;
    make(Sound::Scrape, 0.8f, [&](float t) { // tole qui glisse sur le bitume
        const float n = noise();
        low += (n - low) * 0.30f;
        low2 += (low - low2) * 0.08f;
        return (low - low2) * (0.6f + 0.4f * sine(static_cast<double>(t * 23.0f))) * std::exp(-t * 3.2f) * 0.8f;
    });
    low = 0.0f;
    make(Sound::Metal, 0.7f, [&](float t) { // une moto ou une poubelle qui tombe
        low += (noise() - low) * 0.2f;
        float out = std::exp(-t * 26.0f) * (low * 2.0f + sine(static_cast<double>(t * 92.0f)));
        out += std::exp(-t * 8.0f) * (sine(static_cast<double>(t * 520.0f)) + 0.7f * sine(static_cast<double>(t * 1187.0f)) + 0.5f * sine(static_cast<double>(t * 1873.0f))) * 0.16f;
        if (t > 0.17f)
            out += std::exp(-(t - 0.17f) * 18.0f) * (low * 1.1f + 0.2f * sine(static_cast<double>(t * 640.0f)));
        return out;
    });
    low = low2 = 0.0f;
    make(Sound::Explosion, 3.4f, [&](float t) { // coup, souffle grave, debris
        const float n = noise();
        low += (n - low) * (0.05f + 0.5f * std::exp(-t * 9.0f));
        low2 += (low - low2) * 0.05f;
        const float boom = sine(static_cast<double>(52.0f * t - 12.0f * t * t)) * std::exp(-t * 2.6f);
        return std::tanh((low * 2.6f * std::exp(-t * 2.0f) + boom * 1.5f + low2 * 7.0f * std::exp(-t * 1.2f) + n * std::exp(-t * 40.0f)) * 1.4f);
    });
    low = low2 = 0.0f;
    make(Sound::Thunder, 5.5f, [&](float t) { // claquement puis roulement
        const float n = noise();
        low += (n - low) * (0.02f + 0.35f * std::exp(-t * 7.0f));
        low2 += (low - low2) * 0.03f;
        const float roll = 0.55f + 0.45f * sine(static_cast<double>(t * 1.3f + 0.4f * std::sin(t * 2.1f)));
        return std::tanh(low * 1.3f * std::exp(-t * 1.7f) + low2 * 11.0f * roll * std::exp(-t * 0.65f));
    });

    if (!loadCarSounds())
        log::info("Son : sons des voitures enregistres absents, sons calcules");
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        log::error("Son indisponible : %s", SDL_GetError());
        return false;
    }
    SDL_AudioSpec want = {};
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 2048;
    want.callback = callback;
    want.userdata = this;
    SDL_AudioSpec got = {};
    device_ = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);
    if (!device_) {
        log::error("Son indisponible : %s", SDL_GetError());
        return false;
    }
    SDL_PauseAudioDevice(device_, 0);
    log::info("Son : %d Hz", got.freq);
    return true;
}

void Audio::shutdown()
{
    if (device_)
        SDL_CloseAudioDevice(device_);
    device_ = 0;
}

void Audio::listen(const glm::vec3& ear, const glm::vec3& forward)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    ear_ = ear;
    forward_ = forward;
}

void Audio::pan(const glm::vec3& place, float reach, float& left, float& right) const
{
    const glm::vec3 to = place - ear_;
    const float away = glm::length(to);
    const float gain = 1.0f / (1.0f + (away * away) / (reach * reach));
    const float fade = std::clamp(1.0f - (away - reach * 5.0f) / (reach * 4.0f), 0.0f, 1.0f);
    const glm::vec3 side(-forward_.z, 0.0f, forward_.x); // la droite de la camera
    const float x = away > 0.3f ? std::clamp((to.x * side.x + to.z * side.z) / away, -1.0f, 1.0f) : 0.0f;
    left = gain * fade * std::sqrt(0.5f * (1.0f - 0.75f * x));
    right = gain * fade * std::sqrt(0.5f * (1.0f + 0.75f * x));
}

void Audio::engines(const std::vector<Engine>& list)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    for (Voice& voice : voices_) {
        const auto found = std::find_if(list.begin(), list.end(), [&](const Engine& e) { return e.id == voice.now.id; });
        if (voice.used && found != list.end())
            voice.now = *found;
        else
            voice.used = false;
    }
    for (const Engine& engine : list) {
        if (std::any_of(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.used && v.now.id == engine.id; }))
            continue;
        const auto free = std::find_if(voices_.begin(), voices_.end(), [](const Voice& v) { return !v.used && v.gain < 0.01f; });
        if (free == voices_.end())
            break;
        *free = Voice{};
        free->used = true;
        free->now = engine;
        free->rpm = engine.rpm;
    }
}

void Audio::play(Sound sound, const glm::vec3& place, float volume)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    for (Shot& shot : shots_) {
        if (shot.data)
            continue;
        pan(place, 9.0f, shot.left, shot.right);
        shot.left *= volume;
        shot.right *= volume;
        shot.at = 0;
        const std::size_t which = static_cast<std::size_t>(sound);
        if (!recorded_[which].empty()) { // un enregistrement, au hasard, jamais deux fois de suite le meme
            seed_ = seed_ * 1664525u + 1013904223u;
            const std::size_t pick = (seed_ >> 16) % recorded_[which].size();
            shot.data = &recorded_[which][pick];
            shot.left *= recordedVolume_[which];
            shot.right *= recordedVolume_[which];
        } else {
            shot.data = &bank_[which];
        }
        return;
    }
}

bool Audio::loadCarSounds()
{
    std::ifstream stream(paths::asset("audio/voiture/voiture.json"));
    if (!stream)
        return false;
    try {
        const nlohmann::json root = nlohmann::json::parse(stream);
        const auto pcm = [&](const std::string& name) {
            const auto sound = SoundFile::load(paths::asset("audio/" + name));
            if (!sound)
                log::error("Son manquant : %s", name.c_str());
            else
                loopRate_ = static_cast<float>(sound->rate);
            return decodeAll(sound);
        };
        std::map<std::string, int> engines;
        for (const auto& item : root.at("moteurs").items()) {
            EngineSound sound;
            const nlohmann::json& e = item.value();
            sound.volume = e.value("volume", 1.0f);
            sound.offTreble = std::clamp(e.value("aigus_pied_leve", 0.6f), 0.05f, 1.0f);
            sound.exponent = std::clamp(e.value("exposant", 1.0f), 0.3f, 1.5f);
            for (const nlohmann::json& l : e.at("boucles")) {
                Loop loop;
                loop.pcm = pcm(l.at("fichier").get<std::string>());
                loop.rpm = std::max(l.value("regime", 1000.0f), 300.0f);
                loop.load = l.value("charge", 0.0f);
                loop.inside = l.value("dedans", false);
                if (loop.pcm.size() > 64 && sound.loops.size() < 12)
                    sound.loops.push_back(std::move(loop));
            }
            std::sort(sound.loops.begin(), sound.loops.end(), [](const Loop& a, const Loop& b) { return a.rpm < b.rpm; });
            if (!sound.loops.empty()) {
                engines[item.key()] = static_cast<int>(engineSounds_.size());
                engineSounds_.push_back(std::move(sound));
            }
        }
        const char* kinds[] = {"normale", "sportive", "v8", "camion"};
        const nlohmann::json types = root.value("types", nlohmann::json::object());
        for (std::size_t i = 0; i < kinds_.size(); ++i) {
            const nlohmann::json t = types.value(kinds[i], nlohmann::json::object());
            const auto found = engines.find(t.value("moteur", std::string("essence")));
            kinds_[i].engine = found != engines.end() ? found->second : -1;
            kinds_[i].pitch = std::clamp(t.value("hauteur", 1.0f), 0.3f, 3.0f);
            kinds_[i].volume = std::clamp(t.value("volume", 1.0f), 0.0f, 3.0f);
            kinds_[i].rumble = std::clamp(t.value("grondement", 0.0f), 0.0f, 1.0f);
        }
        const auto loopOf = [&](const char* key, std::vector<float>& out, float& volume) {
            const nlohmann::json l = root.value(key, nlohmann::json::object());
            if (l.contains("fichier"))
                out = pcm(l.at("fichier").get<std::string>());
            volume = l.value("volume", volume);
        };
        loopOf("pneus", tyresLoop_, tyresVolume_);
        loopOf("route", roadLoop_, roadVolume_);
        loopOf("klaxon", hornLoop_, hornVolume_);
        hornLow_ = root.value("klaxon", nlohmann::json::object()).value("grave", hornLow_);
        const nlohmann::json volumes = root.value("volumes", nlohmann::json::object());
        int shots = 0;
        const nlohmann::json coups = root.value("coups", nlohmann::json::object()); // garde en vie pendant la boucle
        for (const auto& item : coups.items()) {
            const int which = soundIndex(item.key());
            if (which < 0)
                continue;
            for (const nlohmann::json& name : item.value()) {
                const auto sound = SoundFile::load(paths::asset("audio/" + name.get<std::string>()));
                std::vector<float> data = resample(decodeAll(sound), sound ? static_cast<float>(sound->rate) : rate_, rate_);
                if (!data.empty()) {
                    recorded_[static_cast<std::size_t>(which)].push_back(std::move(data));
                    ++shots;
                }
            }
            recordedVolume_[static_cast<std::size_t>(which)] = volumes.value(item.key(), 1.0f);
        }
        log::info("Son : %d moteur(s) et %d bruitage(s) de voiture enregistres", static_cast<int>(engineSounds_.size()), shots);
        return !engineSounds_.empty();
    } catch (const nlohmann::json::exception& e) {
        log::error("Sons des voitures illisibles : %s", e.what());
        return false;
    }
}

// Part de chaque boucle : les deux regimes qui encadrent celui du moteur, pleine charge et pied leve.
void Audio::weigh(Voice& v, const EngineSound& sound, bool inside) const
{
    v.weight.fill(0.0f);
    bool anyInside = false;
    for (const Loop& l : sound.loops)
        anyInside = anyInside || l.inside;
    const float rpm = std::max(v.rpm, 200.0f);
    for (int group = 0; group < 2; ++group) {
        const bool full = group == 1;
        int below = -1, above = -1;
        bool any = false;
        for (std::size_t i = 0; i < sound.loops.size(); ++i) {
            const Loop& l = sound.loops[i];
            if ((l.load > 0.5f) != full || (anyInside && l.inside != inside))
                continue;
            any = true;
            if (l.rpm <= rpm)
                below = static_cast<int>(i);
            else if (above < 0)
                above = static_cast<int>(i);
        }
        if (!any)
            continue;
        bool other = false; // l'autre groupe existe-t-il ?
        for (const Loop& l : sound.loops)
            other = other || ((l.load > 0.5f) != full && (!anyInside || l.inside == inside));
        const float share = !other ? 1.0f : full ? v.load : 1.0f - v.load;
        if (below < 0 || above < 0) {
            v.weight[static_cast<std::size_t>(below >= 0 ? below : above)] += share;
            continue;
        }
        const float a = std::log(sound.loops[static_cast<std::size_t>(below)].rpm);
        const float b = std::log(sound.loops[static_cast<std::size_t>(above)].rpm);
        const float t = std::clamp((std::log(rpm) - a) / std::max(b - a, 1e-3f), 0.0f, 1.0f);
        // A puissance egale : pas de creux au milieu du fondu.
        v.weight[static_cast<std::size_t>(below)] += share * std::cos(t * 1.5707963f);
        v.weight[static_cast<std::size_t>(above)] += share * std::sin(t * 1.5707963f);
    }
}

std::shared_ptr<const SoundFile> Audio::file(const std::string& name)
{
    const auto found = files_.find(name);
    if (found != files_.end())
        return found->second;
    auto loaded = SoundFile::load(paths::asset("audio/" + name));
    if (name.rfind("voix/", 0) != 0) // les phrases ne restent pas en memoire
        files_[name] = loaded;
    return loaded;
}

bool Audio::speak(const std::string& name, const glm::vec3& place, bool flat)
{
    const auto sound = file("voix/" + name + ".son");
    if (!sound) {
        log::info("Voix manquante : %s", name.c_str());
        return false;
    }
    log::info("Voix : %s", name.c_str());
    const std::lock_guard<std::mutex> lock(mutex_);
    voice_.start(sound, false);
    voiceFlat_ = flat;
    if (flat) {
        voiceLeft_ = voiceRight_ = 0.62f;
    } else { // toujours claire, un peu du cote de la personne
        pan(place, 14.0f, voiceLeft_, voiceRight_);
        const float most = std::max(std::max(voiceLeft_, voiceRight_), 0.05f);
        voiceLeft_ = 0.45f + 0.5f * voiceLeft_ / most;
        voiceRight_ = 0.45f + 0.5f * voiceRight_ / most;
    }
    speaking_ = true;
    return true;
}

void Audio::hush()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    voice_.stop();
    speaking_ = false;
    mouth_ = 0.0f;
}

void Audio::music(const std::string& name, float volume, bool radio)
{
    Deck& now = decks_[static_cast<std::size_t>(deck_)];
    if (now.name == name) {
        const std::lock_guard<std::mutex> lock(mutex_);
        now.wanted = name.empty() ? 0.0f : volume;
        now.radio = radio;
        return;
    }
    const auto sound = name.empty() ? nullptr : file("musique/" + name + ".son");
    const std::lock_guard<std::mutex> lock(mutex_);
    now.wanted = 0.0f; // fondu : l'ancienne s'en va, la nouvelle arrive
    now.name.clear();
    deck_ = 1 - deck_;
    Deck& next = decks_[static_cast<std::size_t>(deck_)];
    next.name = name;
    next.radio = radio;
    next.wanted = sound ? volume : 0.0f;
    if (sound) {
        next.gain = 0.0f;
        next.reader.start(sound, true);
    }
}

void Audio::ambience(float rain, float wind, float city, bool inside)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    rainWanted_ = rain;
    windWanted_ = wind;
    cityWanted_ = city;
    muffleWanted_ = inside ? 0.16f : 1.0f;
}

void Audio::fire(float strength, const glm::vec3& place)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    fireWanted_ = strength;
    pan(place, 10.0f, fireLeft_, fireRight_);
}

void Audio::mixMusic(float* out, int frames)
{
    const float duckWanted = speaking_ ? 0.34f : 1.0f; // la musique baisse quand on parle
    for (Deck& d : decks_) {
        if (!d.reader.on() || (d.wanted <= 0.0f && d.gain < 0.0005f)) {
            if (d.wanted <= 0.0f)
                d.reader.stop();
            continue;
        }
        const float speed = d.reader.rate() / rate_;
        float duck = duck_;
        for (int i = 0; i < frames; ++i) {
            d.gain += (d.wanted - d.gain) * 0.000025f;
            duck += (duckWanted - duck) * 0.00008f;
            float l = 0.0f;
            float r = 0.0f;
            d.reader.next(speed, l, r);
            if (d.radio) { // petit haut-parleur : ni graves ni aigus
                const float m = (l + r) * 0.5f;
                d.low += (m - d.low) * 0.30f;
                d.high += (d.low - d.high) * 0.035f;
                l = r = (d.low - d.high) * 1.25f;
            }
            out[i * 2] += l * d.gain * duck;
            out[i * 2 + 1] += r * d.gain * duck;
        }
    }
    duck_ += (duckWanted - duck_) * (1.0f - std::exp(-0.00008f * static_cast<float>(frames)));
    if (voice_.on()) {
        const float speed = voice_.rate() / rate_;
        float most = 0.0f;
        for (int i = 0; i < frames; ++i) {
            float l = 0.0f;
            float r = 0.0f;
            voice_.next(speed, l, r);
            if (voiceFlat_) {
                voiceLow_ += (l - voiceLow_) * 0.34f;
                voiceHigh_ += (voiceLow_ - voiceHigh_) * 0.05f;
                l = (voiceLow_ - voiceHigh_) * 1.5f;
            }
            most = std::max(most, std::fabs(l));
            out[i * 2] += l * voiceLeft_ * 1.5f;
            out[i * 2 + 1] += l * voiceRight_ * 1.5f;
        }
        mouth_ = mouth_ * 0.35f + std::min(most * 2.6f, 1.0f) * 0.65f;
        if (!voice_.on())
            speaking_ = false;
    } else {
        mouth_ = mouth_ * 0.5f;
    }
}

// Pluie, vent, rumeur de la ville, feu : du bruit filtre, tout doux pour le processeur.
void Audio::mixAmbience(float* out, int frames)
{
    const float far = 1.0f - std::exp(-static_cast<float>(frames) * 0.00003f);
    rain_ += (rainWanted_ - rain_) * far;
    wind_ += (windWanted_ - wind_) * far;
    city_ += (cityWanted_ - city_) * far;
    fire_ += (fireWanted_ - fire_) * std::min(far * 4.0f, 1.0f);
    muffle_ += (muffleWanted_ - muffle_) * std::min(far * 3.0f, 1.0f);
    if (rain_ + wind_ + city_ + fire_ < 0.004f)
        return;
    ambClock_ += static_cast<float>(frames) / rate_;
    const float gust = 0.55f + 0.30f * std::sin(ambClock_ * 0.43f) + 0.15f * std::sin(ambClock_ * 1.31f + 1.0f);
    const float traffic = 0.75f + 0.25f * std::sin(ambClock_ * 0.17f);
    const float open = 0.10f + 0.60f * muffle_; // les murs retirent les aigus
    for (int i = 0; i < frames; ++i) {
        const float a = noise();
        const float b = noise();
        float l = 0.0f;
        float r = 0.0f;
        if (rain_ > 0.002f) {
            amb_[0] += (a - amb_[0]) * open;
            amb_[1] += (b - amb_[1]) * open;
            amb_[2] += (amb_[0] - amb_[2]) * 0.05f;
            amb_[3] += (amb_[1] - amb_[3]) * 0.05f;
            if (a * a * a > 0.9965f) // quelques grosses gouttes
                drop_ = 0.5f;
            drop_ *= 0.996f;
            const float tap = drop_ * b * 0.12f * muffle_;
            l += ((amb_[0] - amb_[2]) * 0.085f + tap) * rain_;
            r += ((amb_[1] - amb_[3]) * 0.085f + tap) * rain_;
        }
        if (wind_ > 0.002f) {
            amb_[4] += (a - amb_[4]) * (0.006f + 0.010f * gust);
            amb_[5] += (b - amb_[5]) * (0.006f + 0.010f * gust);
            l += amb_[4] * wind_ * gust * 0.5f;
            r += amb_[5] * wind_ * gust * 0.5f;
        }
        if (city_ > 0.002f) { // grondement lointain
            amb_[6] += (a - amb_[6]) * 0.010f;
            amb_[7] += (b - amb_[7]) * 0.010f;
            amb_[8] += (amb_[6] - amb_[8]) * 0.02f;
            amb_[9] += (amb_[7] - amb_[9]) * 0.02f;
            l += amb_[8] * city_ * traffic * 0.5f;
            r += amb_[9] * city_ * traffic * 0.5f;
        }
        l *= 0.35f + 0.65f * muffle_;
        r *= 0.35f + 0.65f * muffle_;
        if (fire_ > 0.002f) {
            if (b * b * b > 0.994f)
                crackle_ = 0.8f;
            crackle_ *= 0.985f;
            amb_[10] += (a - amb_[10]) * 0.06f;
            const float burn = (amb_[10] * 0.55f + crackle_ * b * 0.35f) * fire_;
            l += burn * fireLeft_;
            r += burn * fireRight_;
        }
        out[i * 2] += l;
        out[i * 2 + 1] += r;
    }
}

void Audio::horn(bool on, const glm::vec3& place, bool deep)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    hornOn_ = on;
    hornDeep_ = deep;
    pan(place, 14.0f, hornLeft_, hornRight_);
}

void Audio::callback(void* self, unsigned char* stream, int bytes)
{
    static_cast<Audio*>(self)->mix(reinterpret_cast<float*>(stream), bytes / static_cast<int>(2 * sizeof(float)));
}

float Audio::test(int frames, std::vector<float>* keep)
{
    std::vector<float> out(static_cast<std::size_t>(frames) * 2);
    mix(out.data(), frames);
    if (keep)
        keep->insert(keep->end(), out.begin(), out.end());
    float most = 0.0f;
    for (const float v : out)
        most = std::max(most, std::isfinite(v) ? std::fabs(v) : 100.0f);
    return most;
}

void Audio::mix(float* out, int frames)
{
    std::fill(out, out + frames * 2, 0.0f);
#ifdef __SWITCH__
    if (!placed_) { // sur le coeur 1 : le jeu garde le coeur 0
        placed_ = true;
        svcSetThreadCoreMask(CUR_THREAD_HANDLE, 1, 1u << 1);
    }
#endif
    const std::lock_guard<std::mutex> lock(mutex_);
    const float dt = 1.0f / rate_;
    for (Voice& v : voices_) {
        if (!v.used && v.gain < 0.001f)
            continue;
        const Engine& e = v.now;
        float left = 0.0f;
        float right = 0.0f;
        pan(e.place, e.truck ? 13.0f : e.race ? 14.0f : 9.0f, left, right);
        if (e.mine) { // au volant : partout, et pas trop fort
            left = right = e.inside ? 0.50f : 0.62f;
        }
        const float wanted = v.used ? 1.0f : 0.0f;
        v.kind = e.truck ? 3 : e.cylinders >= 8 ? 2 : e.race ? 1 : 0;
        const CarKind& kind = kinds_[static_cast<std::size_t>(v.kind)];
        const EngineSound* recorded = kind.engine >= 0 ? &engineSounds_[static_cast<std::size_t>(kind.engine)] : nullptr;
        const bool cockpit = e.mine && e.inside;
        const float toLoop = loopRate_ / rate_;
        // Le filtre s'ouvre quand on accelere ; l'habitacle etouffe.
        const float firing = static_cast<float>(e.cylinders) * 0.5f;
        for (int i = 0; i < frames; ++i) {
            v.gain += (wanted - v.gain) * 0.0004f;
            v.left += (left - v.left) * 0.0006f;
            v.right += (right - v.right) * 0.0006f;
            v.rpm += (e.rpm - v.rpm) * 0.0009f;
            v.load += (e.load - v.load) * 0.0007f;
            v.skid += (e.skid - v.skid) * 0.0008f;
            v.speed += (e.speed - v.speed) * 0.0005f;
            const float turn = std::clamp(v.rpm / std::max(e.redline, 1000.0f), 0.0f, 1.2f);
            float sound = 0.0f; // moteur enregistre
            if (recorded) {
                if ((i & 31) == 0) { // parts et vitesses de lecture, recalculees toutes les 32 instants
                    weigh(v, *recorded, cockpit);
                    for (std::size_t k = 0; k < recorded->loops.size(); ++k)
                        v.step[k] = static_cast<double>(std::pow(std::max(v.rpm, 200.0f) / recorded->loops[k].rpm, recorded->exponent) * kind.pitch * toLoop);
                }
                for (std::size_t k = 0; k < recorded->loops.size(); ++k) {
                    if (v.weight[k] > 0.001f)
                        sound += v.weight[k] * readLoop(recorded->loops[k].pcm, v.at[k], v.step[k]);
                }
                // Pied leve : moins d'aigus ; dans l'habitacle, la caisse etouffe.
                const float keep = glm::mix(recorded->offTreble, 1.0f, v.load) * (cockpit ? 0.45f : 1.0f);
                v.treble += (sound - v.treble) * std::clamp(keep, 0.03f, 1.0f);
                sound = v.treble * recorded->volume * kind.volume * (0.55f + 0.25f * turn + 0.35f * v.load) * 1.7f;
            }
            const double per = static_cast<double>(v.rpm / 60.0f * firing * dt);
            v.phase += per;
            if (v.phase >= 1.0) { // une explosion : jamais tout a fait la meme
                v.phase -= std::floor(v.phase);
                ++v.beat;
                const float uneven = e.cylinders >= 8 ? 0.22f : 0.13f;
                v.rough = 1.0f + uneven * noise() * (1.4f - turn) + (v.beat % 2 ? 0.10f : -0.10f) + (v.beat % std::max(e.cylinders, 1) == 0 ? 0.16f : 0.0f);
            }
            const float p = static_cast<float>(v.phase);
            const float n = noise();
            // Coup de piston : une bosse qui retombe, plus seche quand on accelere.
            const float sharp = 4.0f + 9.0f * v.load + 4.0f * turn;
            const float pulse = fall(p * sharp) * sine(static_cast<double>(std::min(p * 9.0f, 3.1416f) / kTwoPi)) * v.rough;
            const float order = sine(v.phase) * 0.34f + sine(v.phase * 2.0) * (0.12f + 0.16f * turn) + sine(v.phase * 0.5 + 0.5 * static_cast<double>(v.beat % 2)) * 0.22f;
            float sample = (pulse * 1.5f - 0.22f) * (0.45f + 0.75f * v.load) + order * (0.35f + 0.35f * v.load);
            sample += n * (0.05f + 0.13f * v.load * turn) * (0.4f + pulse);
            sample = soft(sample * (1.3f + 1.9f * v.load)); // echappement qui sature
            const float cut = std::clamp((e.truck ? 0.035f : 0.055f) + 0.20f * v.load * turn + 0.12f * turn * turn + (e.race ? 0.12f : 0.0f), 0.02f, 0.6f) * (e.mine && e.inside ? 0.40f : 1.0f);
            v.low1 += (sample - v.low1) * cut;
            v.low2 += (v.low1 - v.low2) * cut;
            // Resonance de la ligne d'echappement.
            const float tune = kTwoPi * (e.truck ? 62.0f : e.race ? 150.0f : 98.0f) * dt;
            v.body1 += tune * (v.low2 - v.body2 - 0.45f * v.body1);
            v.body2 += tune * v.body1;
            float engine = v.low2 * 0.75f + v.body2 * (e.truck ? 0.95f : 0.60f);
            if (e.truck || e.race) { // turbo ou sifflement de boite
                const float pitch = e.truck ? 1900.0f + 2600.0f * turn : 600.0f + 2400.0f * turn;
                v.hiss += pitch * dt;
                v.hiss -= std::floor(v.hiss);
                engine += sine(static_cast<double>(v.hiss)) * 0.035f * (e.truck ? v.load : turn * turn);
            }
            engine *= (0.22f + 0.40f * turn + 0.32f * v.load) * (e.race ? 1.15f : 1.0f);
            if (recorded)
                engine = sound + engine * kind.rumble;
            // Pneus : un frottement sourd, filtre, qui monte en douceur. Seulement quand ils glissent vraiment.
            const float slide = std::clamp((v.skid - 0.35f) * 1.6f, 0.0f, 1.0f);
            v.band += kTwoPi * 430.0f * dt * (n - v.squeal - 0.55f * v.band);
            v.squeal += kTwoPi * 430.0f * dt * v.band;
            float tyres = v.band * slide * slide * 0.20f;
            if (!tyresLoop_.empty()) // vrai crissement, plus aigu quand ca glisse fort
                tyres = readLoop(tyresLoop_, v.tyreAt, static_cast<double>((0.86f + 0.28f * slide + 0.003f * v.speed) * toLoop)) * slide * std::sqrt(slide) * tyresVolume_ * 1.6f;
            if (e.mine && !roadLoop_.empty()) { // roulement et bruit de route
                const float fast = std::clamp(v.speed / 30.0f, 0.0f, 1.3f);
                tyres += readLoop(roadLoop_, v.roadAt, static_cast<double>((0.65f + 0.45f * fast) * toLoop)) * fast * roadVolume_ * (cockpit ? 1.0f : 0.55f);
            }
            v.wind += (n - v.wind) * 0.06f;
            const float air = e.mine ? v.wind * std::clamp(v.speed / 45.0f, 0.0f, 1.0f) * (e.inside ? 0.22f : 0.36f) : 0.0f;
            const float total = (engine + tyres + air) * v.gain;
            out[i * 2] += total * v.left;
            out[i * 2 + 1] += total * v.right;
        }
    }
    for (Shot& shot : shots_) {
        if (!shot.data)
            continue;
        for (int i = 0; i < frames && shot.at < shot.data->size(); ++i, ++shot.at) {
            out[i * 2] += (*shot.data)[shot.at] * shot.left * 0.8f;
            out[i * 2 + 1] += (*shot.data)[shot.at] * shot.right * 0.8f;
        }
        if (shot.at >= shot.data->size())
            shot.data = nullptr;
    }
    if (hornOn_ || hornGain_ > 0.001f) {
        const float f = hornDeep_ ? 175.0f : 410.0f;
        for (int i = 0; i < frames; ++i) {
            hornGain_ += ((hornOn_ ? 1.0f : 0.0f) - hornGain_) * 0.002f;
            hornPhase_ += static_cast<double>(dt);
            float tone = soft(3.0f * (sine(hornPhase_ * static_cast<double>(f)) + sine(hornPhase_ * static_cast<double>(f * 1.26f)))) * 0.32f * hornGain_;
            if (!hornLoop_.empty())
                tone = readLoop(hornLoop_, hornAt_, static_cast<double>((hornDeep_ ? hornLow_ : 1.0f) * loopRate_ / rate_)) * hornGain_ * hornVolume_ * 1.8f;
            out[i * 2] += tone * hornLeft_;
            out[i * 2 + 1] += tone * hornRight_;
        }
    }
    mixAmbience(out, frames);
    mixMusic(out, frames);
    for (int i = 0; i < frames * 2; ++i)
        out[i] = std::tanh(out[i] * volume_ * 1.4f);
}

}
