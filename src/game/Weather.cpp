#include "game/Weather.h"

#include <algorithm>
#include <cmath>

namespace milara {

const char* Weather::name(int kind)
{
    static const char* const names[kKinds] = {"soleil", "nuages", "pluie", "orage", "brouillard", "neige"};
    return kind < 0 || kind >= kKinds ? "auto" : names[kind];
}

Look Weather::aim() const
{
    Look l;
    switch (kind_) {
    case Cloudy:
        l.sun = {0.85f, 0.80f, 0.72f};
        l.sky = {0.80f, 0.81f, 0.82f};
        l.bounce = {0.36f, 0.33f, 0.30f};
        l.fog = {0.68f, 0.67f, 0.66f};
        l.haze = 0.000008f;
        l.low = {0.76f, 0.75f, 0.73f};
        l.middle = {0.69f, 0.71f, 0.73f};
        l.high = {0.50f, 0.54f, 0.60f};
        l.wind = 0.35f;
        break;
    case Rain:
        l.sun = {0.22f, 0.22f, 0.22f};
        l.sky = {0.60f, 0.64f, 0.68f};
        l.bounce = {0.24f, 0.24f, 0.24f};
        l.fog = {0.46f, 0.50f, 0.53f};
        l.haze = 0.000030f;
        l.low = {0.52f, 0.55f, 0.57f};
        l.middle = {0.46f, 0.50f, 0.54f};
        l.high = {0.33f, 0.37f, 0.42f};
        l.wet = 1.0f;
        l.rain = 0.75f;
        l.wind = 0.5f;
        break;
    case Storm:
        l.sun = {0.08f, 0.08f, 0.10f};
        l.sky = {0.36f, 0.40f, 0.47f};
        l.bounce = {0.15f, 0.15f, 0.17f};
        l.fog = {0.24f, 0.27f, 0.32f};
        l.haze = 0.000045f;
        l.low = {0.30f, 0.33f, 0.37f};
        l.middle = {0.23f, 0.26f, 0.31f};
        l.high = {0.14f, 0.15f, 0.20f};
        l.wet = 1.0f;
        l.rain = 1.0f;
        l.wind = 1.0f;
        break;
    case Fog:
        l.sun = {0.45f, 0.43f, 0.40f};
        l.sky = {0.74f, 0.75f, 0.76f};
        l.bounce = {0.36f, 0.35f, 0.34f};
        l.fog = {0.72f, 0.72f, 0.71f};
        l.haze = 0.00016f;
        l.low = {0.72f, 0.72f, 0.71f};
        l.middle = {0.71f, 0.71f, 0.71f};
        l.high = {0.62f, 0.64f, 0.66f};
        l.wet = 0.25f;
        l.wind = 0.05f;
        break;
    case Snow:
        l.sun = {0.55f, 0.55f, 0.56f};
        l.sky = {0.84f, 0.87f, 0.92f};
        l.bounce = {0.52f, 0.54f, 0.58f};
        l.fog = {0.76f, 0.79f, 0.83f};
        l.haze = 0.000035f;
        l.low = {0.80f, 0.82f, 0.85f};
        l.middle = {0.74f, 0.77f, 0.81f};
        l.high = {0.58f, 0.62f, 0.68f};
        l.snow = 1.0f;
        l.flakes = 1.0f;
        l.wind = 0.3f;
        break;
    default: break;
    }
    return l;
}

void Weather::now()
{
    look_ = aim();
    daylight();
}

namespace {
float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
glm::vec3 mixed(const glm::vec3& a, const glm::vec3& b, float t) { return a + (b - a) * t; }
}

void Weather::daylight()
{
    shown_ = look_;
    // Le soleil se leve a 6 h 30 a l'est (-x) et se couche a 19 h 30 a l'ouest (+x).
    const float a = (hour_ - 6.5f) / 13.0f * 3.14159265f;
    const float up = std::sin(a);
    const float day = smooth(-0.12f, 0.20f, up);
    const float dusk = day * (1.0f - smooth(0.04f, 0.45f, up)); // soleil bas : lumiere orange
    const float clear = std::clamp(look_.sun.x / 3.1f, 0.0f, 1.0f);
    const glm::vec3 sun = glm::normalize(glm::vec3(-std::cos(a), std::max(up, 0.08f), 0.22f + 0.1f * std::max(up, 0.0f)));
    const glm::vec3 moon = glm::normalize(glm::vec3(-0.35f, 0.78f, -0.42f));
    shown_.sunDir = glm::normalize(mixed(moon, sun, day));
    shown_.night = 1.0f - day;
    shown_.cover = std::clamp(1.25f - look_.sun.x / 2.4f, 0.12f, 1.0f);

    // Coucher de soleil : lumiere doree, horizon orange.
    shown_.sun = look_.sun * mixed(glm::vec3(1.0f), glm::vec3(1.0f, 0.62f, 0.34f), dusk);
    shown_.low = mixed(look_.low, glm::vec3(1.0f, 0.52f, 0.26f), dusk * clear * 0.8f);
    shown_.middle = mixed(look_.middle, glm::vec3(0.86f, 0.62f, 0.48f), dusk * clear * 0.5f);
    shown_.fog = mixed(look_.fog, glm::vec3(0.80f, 0.56f, 0.40f), dusk * clear * 0.4f);

    // Nuit : clair de lune, ciel sombre, lueur orange de la ville sur les nuages.
    const float night = shown_.night;
    if (night <= 0.0f)
        return;
    const float dim = 0.35f + 0.65f * clear; // nuages : moins de lune
    const glm::vec3 glow{0.075f, 0.058f, 0.048f}; // lampadaires renvoyes par les nuages
    shown_.sun = mixed(shown_.sun, glm::vec3(0.075f, 0.095f, 0.16f) * dim, night);
    shown_.sky = mixed(shown_.sky, glm::vec3(0.032f, 0.040f, 0.068f) * dim + glow * 0.4f, night);
    shown_.bounce = mixed(shown_.bounce, glm::vec3(0.07f, 0.05f, 0.035f), night);
    shown_.fog = mixed(shown_.fog, mixed(glm::vec3(0.030f, 0.036f, 0.055f), glm::vec3(0.05f, 0.052f, 0.058f), 1.0f - clear), night);
    shown_.low = mixed(shown_.low, mixed(glm::vec3(0.11f, 0.08f, 0.07f), glow * 1.1f, 1.0f - clear), night);
    shown_.middle = mixed(shown_.middle, mixed(glm::vec3(0.035f, 0.042f, 0.07f), glow * 0.9f, 1.0f - clear), night);
    shown_.high = mixed(shown_.high, mixed(glm::vec3(0.006f, 0.010f, 0.030f), glow * 0.45f, 1.0f - clear), night);
}

bool Weather::thunder()
{
    const bool was = sound_;
    sound_ = false;
    return was;
}

void Weather::update(float seconds, const std::string& wanted, float wantedHour)
{
    if (wantedHour >= 0.0f && wantedHour != hourOrder_) // la mission impose l'heure
        hour_ = wantedHour;
    hourOrder_ = wantedHour;
    hour_ = std::fmod(hour_ + seconds * pace_ / 120.0f, 24.0f); // une journee en 48 minutes
    const auto random = [this] {
        seed_ = seed_ * 1664525u + 1013904223u;
        return static_cast<float>(seed_ >> 12) / 1048576.0f;
    };
    int order = forced_;
    for (int i = 0; order < 0 && i < kKinds; ++i) {
        if (wanted == name(i))
            order = i;
    }
    if (order >= 0) {
        kind_ = static_cast<Kind>(order);
        left_ = std::max(left_, 60.0f);
    } else if ((left_ -= seconds) <= 0.0f) {
        left_ = 170.0f + 200.0f * random();
        // Ce qui vient apres chaque temps, en pour cent.
        static const int next[kKinds][kKinds] = {{20, 48, 8, 4, 10, 10}, {40, 10, 26, 8, 6, 10}, {12, 46, 10, 24, 8, 0}, {10, 45, 45, 0, 0, 0}, {45, 45, 10, 0, 0, 0}, {25, 55, 0, 0, 5, 15}};
        int draw = static_cast<int>(random() * 100.0f);
        for (int i = 0; i < kKinds; ++i) {
            draw -= next[kind_][i];
            if (draw < 0) {
                kind_ = static_cast<Kind>(i);
                break;
            }
        }
    }
    if (wanted != order_) { // debut de mission, ecran noir : tout de suite
        order_ = wanted;
        if (!wanted.empty())
            now();
    }
    // Fondu : le ciel en une vingtaine de secondes, le sol plus lentement.
    const Look goal = aim();
    const float k = 1.0f - std::exp(-seconds * 0.16f);
    const auto blend = [](auto& a, const auto& b, float t) { a += (b - a) * t; };
    blend(look_.sun, goal.sun, k);
    blend(look_.sky, goal.sky, k);
    blend(look_.bounce, goal.bounce, k);
    blend(look_.fog, goal.fog, k);
    blend(look_.haze, goal.haze, k);
    blend(look_.low, goal.low, k);
    blend(look_.middle, goal.middle, k);
    blend(look_.high, goal.high, k);
    blend(look_.rain, goal.rain, k);
    blend(look_.flakes, goal.flakes, k);
    blend(look_.wind, goal.wind, k);
    blend(look_.wet, goal.wet, 1.0f - std::exp(-seconds * (goal.wet > look_.wet ? 0.10f : 0.018f)));
    blend(look_.snow, goal.snow, 1.0f - std::exp(-seconds * (goal.snow > look_.snow ? 0.030f : 0.045f)));

    look_.flash = std::max(look_.flash - seconds * 5.0f, 0.0f);
    if (kind_ == Storm && look_.rain > 0.5f && (strike_ -= seconds) <= 0.0f) {
        strike_ = 4.0f + 11.0f * random();
        look_.flash = 1.0f;
        rumble_ = 0.5f + 2.2f * random();
    }
    if (look_.flash > 0.0f && look_.flash < 0.55f && random() < 0.12f)
        look_.flash = 0.9f; // l'eclair tremble
    if (rumble_ >= 0.0f && (rumble_ -= seconds) < 0.0f)
        sound_ = true;
    daylight();
}

}
