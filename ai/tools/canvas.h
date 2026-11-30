// Milara — dessin vu du dessus pour montrer la simulation (outil, pas dans le jeu).
// Écrit des PNG sans bibliothèque externe.
#pragma once
#include "milara_ai/math.h"
#include <cstdint>
#include <string>
#include <vector>

namespace mai {

struct Color {
    uint8_t r, g, b;
};

class Canvas {
public:
    // Fenêtre du monde [minX,maxX] x [minZ,maxZ] dessinée sur width pixels de large.
    Canvas(int width, float minX, float minZ, float maxX, float maxZ, Color background);

    int width() const { return w_; }
    int height() const { return h_; }
    float pixelsPerMeter() const { return scale_; }

    // Monde -> pixel (le nord, -Z, en haut de l'image).
    float px(float x) const { return (x - minX_) * scale_; }
    float py(float z) const { return (z - minZ_) * scale_; }

    void pixel(int x, int y, Color c, float alpha = 1.f);
    void line(Vec2 a, Vec2 b, float widthMeters, Color c, float alpha = 1.f);
    void linePx(Vec2 a, Vec2 b, float widthPx, Color c, float alpha = 1.f);
    void disc(Vec2 center, float radiusMeters, Color c, float alpha = 1.f);
    void discPx(Vec2 center, float radiusPx, Color c, float alpha = 1.f);
    void ring(Vec2 center, float radiusMeters, float widthPx, Color c, float alpha = 1.f);
    void polygon(const std::vector<Vec2>& pts, Color c, float alpha = 1.f);
    void arrow(Vec2 from, Vec2 dir, float lenMeters, float widthPx, Color c);
    void cone(Vec2 apex, float heading, float halfAngle, float range, Color c, float alpha);
    // Texte en pixels (police 3x5 maison, majuscules), taille = facteur d'agrandissement.
    void text(int x, int y, const std::string& s, int size, Color c);
    void rectPx(int x0, int y0, int x1, int y1, Color c, float alpha = 1.f);

    // Copie une autre image à la position (x, y) en pixels.
    void blit(const Canvas& src, int x, int y);

    bool savePng(const std::string& path) const;

private:
    int w_, h_;
    float minX_, minZ_, scale_;
    std::vector<uint8_t> rgb_;
};

} // namespace mai
