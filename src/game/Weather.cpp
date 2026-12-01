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
}

bool Weather::thunder()
{
    const bool was = sound_;
    sound_ = false;
    return was;
}

void Weather::update(float seconds, const std::string& wanted)
{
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
}

}
