// Milara — carte des obstacles à pied : murs, eau, voitures garées, mobilier.
// Une case de 0,5 m par bit, déjà élargie de la largeur d'un piéton.
#pragma once
#include "milara_ai/math.h"
#include <cstdint>
#include <string>
#include <vector>

namespace mai {

class ObstacleMap {
public:
    bool load(const std::string& path);
    void create(float x0, float z0, float cell, int size); // carte vide (tests)
    void block(Vec2 low, Vec2 high);                       // rectangle plein (tests)
    bool empty() const { return bits_.empty(); }

    bool blocked(Vec2 p) const;
    bool lineFree(Vec2 a, Vec2 b) const;
    // Le point libre le plus proche (p s'il l'est déjà, ou si rien n'est libre à moins de reach).
    Vec2 nearestFree(Vec2 p, float reach) const;
    // Chemin qui contourne les obstacles. Renvoie le nombre de points écrits (0 : aucun chemin).
    // Si l'arrivée est inaccessible, va au plus près.
    int detour(Vec2 from, Vec2 to, Vec2* out, int maxCount) const;

private:
    bool cellBlocked(int i, int j) const;
    float x0_ = 0, z0_ = 0, cell_ = 0.5f;
    int size_ = 0;
    std::vector<uint8_t> bits_;
};

} // namespace mai
