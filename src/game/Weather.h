#pragma once

#include "render/Look.h"

#include <string>

namespace milara {

// La meteo de Milara : elle change toute seule, ou suit la mission.
class Weather {
public:
    enum Kind { Sun, Cloudy, Rain, Storm, Fog, Snow, kKinds };

    void update(float seconds, const std::string& wanted, float wantedHour = -1.0f); // wanted : "pluie", "orage"... ou vide
    void force(int kind) { forced_ = kind; }                // menu : -1 pour laisser faire
    int forced() const { return forced_; }
    Kind kind() const { return kind_; }
    const Look& look() const { return shown_; }
    float hour() const { return hour_; }       // 0 a 24
    void setHour(float hour) { hour_ = hour; daylight(); }
    float& pace() { return pace_; }            // vitesse du temps (1 : 48 minutes par jour)
    bool thunder(); // vrai une fois : le tonnerre arrive apres l'eclair
    float grip() const { return 1.0f - 0.22f * look_.wet - 0.42f * look_.snow; }
    void now(); // sans fondu (essais)
    static const char* name(int kind);

private:
    Look aim() const;
    void daylight(); // ajoute l'heure (soleil, lune, nuit) a la meteo

    Kind kind_ = Sun;
    Look look_;   // la meteo seule
    Look shown_;  // meteo et heure
    float hour_ = 16.5f;
    float pace_ = 1.0f;
    float hourOrder_ = -1.0f;
    int forced_ = -1;
    float left_ = 150.0f; // avant de changer
    float strike_ = 6.0f;
    float rumble_ = -1.0f;
    bool sound_ = false;
    std::string order_;
    unsigned seed_ = 4021u;
};

}
