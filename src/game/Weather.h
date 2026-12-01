#pragma once

#include "render/Look.h"

#include <string>

namespace milara {

// La meteo de Milara : elle change toute seule, ou suit la mission.
class Weather {
public:
    enum Kind { Sun, Cloudy, Rain, Storm, Fog, Snow, kKinds };

    void update(float seconds, const std::string& wanted); // wanted : "pluie", "orage"... ou vide
    void force(int kind) { forced_ = kind; }                // menu : -1 pour laisser faire
    int forced() const { return forced_; }
    Kind kind() const { return kind_; }
    const Look& look() const { return look_; }
    bool thunder(); // vrai une fois : le tonnerre arrive apres l'eclair
    float grip() const { return 1.0f - 0.22f * look_.wet - 0.42f * look_.snow; }
    void now(); // sans fondu (essais)
    static const char* name(int kind);

private:
    Look aim() const;

    Kind kind_ = Sun;
    Look look_;
    int forced_ = -1;
    float left_ = 150.0f; // avant de changer
    float strike_ = 6.0f;
    float rumble_ = -1.0f;
    bool sound_ = false;
    std::string order_;
    unsigned seed_ = 4021u;
};

}
