#pragma once

#include <glm/glm.hpp>

namespace milara {

// L'air du temps : lumiere, ciel, brume, pluie et neige. Change avec la meteo.
struct Look {
    glm::vec3 sun{3.1f, 2.56f, 2.0f};
    glm::vec3 sky{0.76f, 0.74f, 0.72f};    // lumiere du ciel
    glm::vec3 bounce{0.36f, 0.27f, 0.20f}; // lumiere renvoyee par le sol
    glm::vec3 fog{0.80f, 0.66f, 0.50f};
    float haze = 0.0000035f;               // epaisseur de la brume
    glm::vec3 low{0.92f, 0.70f, 0.48f};    // ciel, de l'horizon au zenith
    glm::vec3 middle{0.80f, 0.79f, 0.72f};
    glm::vec3 high{0.24f, 0.42f, 0.64f};
    float wet = 0.0f;   // sols mouilles
    float snow = 0.0f;  // neige au sol
    float rain = 0.0f;  // gouttes
    float flakes = 0.0f;
    float wind = 0.1f;
    float flash = 0.0f; // eclair
    bool sheltered = false; // camera sous un toit
    glm::vec3 sunDir{0.50f, 0.56f, 0.16f}; // vers le soleil (la lune la nuit), normalise par la meteo
    float night = 0.0f; // 0 le jour, 1 en pleine nuit
    float cover = 0.12f; // epaisseur des nuages
};

}
