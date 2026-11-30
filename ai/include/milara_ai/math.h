// Milara — IA des PNJ : petites maths sans dépendance.
// Repère du jeu : X vers la droite, Y = hauteur, Z = -y de la carte.
// L'IA raisonne surtout à plat, sur (x, z).
#pragma once
#include <cmath>
#include <cstdint>

namespace mai {

constexpr float kPi = 3.14159265358979f;

struct Vec2 {
    float x = 0, z = 0;
    Vec2() = default;
    constexpr Vec2(float x_, float z_) : x(x_), z(z_) {}
    Vec2 operator+(Vec2 o) const { return {x + o.x, z + o.z}; }
    Vec2 operator-(Vec2 o) const { return {x - o.x, z - o.z}; }
    Vec2 operator*(float s) const { return {x * s, z * s}; }
    Vec2 operator/(float s) const { return {x / s, z / s}; }
    Vec2 operator-() const { return {-x, -z}; }
    Vec2& operator+=(Vec2 o) { x += o.x; z += o.z; return *this; }
    Vec2& operator-=(Vec2 o) { x -= o.x; z -= o.z; return *this; }
    Vec2& operator*=(float s) { x *= s; z *= s; return *this; }
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
};

inline Vec2 flat(Vec3 v) { return {v.x, v.z}; }
inline Vec3 lift(Vec2 v, float y = 0) { return {v.x, y, v.z}; }

inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.z * b.z; }
inline float cross(Vec2 a, Vec2 b) { return a.x * b.z - a.z * b.x; }
inline float lengthSq(Vec2 a) { return dot(a, a); }
inline float length(Vec2 a) { return std::sqrt(dot(a, a)); }
inline float distSq(Vec2 a, Vec2 b) { return lengthSq(a - b); }
inline float dist(Vec2 a, Vec2 b) { return length(a - b); }
inline Vec2 perpLeft(Vec2 a) { return {-a.z, a.x}; }
// Dans le repère du jeu (X à l'est, Z au sud), le côté droit de quelqu'un qui regarde vers d.
// (C'est la même rotation que perpLeft : le Z du jeu pointe vers le sud.)
inline Vec2 rightOf(Vec2 d) { return {-d.z, d.x}; }
inline Vec2 normalizeOr(Vec2 a, Vec2 fallback) {
    float l = length(a);
    return l > 1e-6f ? a / l : fallback;
}
inline Vec2 clampLength(Vec2 a, float maxLen) {
    float l2 = lengthSq(a);
    if (l2 > maxLen * maxLen && l2 > 0) return a * (maxLen / std::sqrt(l2));
    return a;
}
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clampf(v, 0.f, 1.f); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline Vec2 lerp(Vec2 a, Vec2 b, float t) { return a + (b - a) * t; }
inline float minf(float a, float b) { return a < b ? a : b; }
inline float maxf(float a, float b) { return a > b ? a : b; }

// Angle de cap : 0 = vers +X, sens trigonométrique vu du dessus de la carte.
inline float headingOf(Vec2 d) { return std::atan2(d.z, d.x); }
inline Vec2 dirOf(float heading) { return {std::cos(heading), std::sin(heading)}; }
inline float wrapAngle(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

// Point le plus proche sur le segment [a,b], t en sortie dans [0,1].
inline Vec2 closestOnSegment(Vec2 p, Vec2 a, Vec2 b, float* tOut = nullptr) {
    Vec2 ab = b - a;
    float l2 = lengthSq(ab);
    float t = l2 > 1e-9f ? clampf(dot(p - a, ab) / l2, 0.f, 1.f) : 0.f;
    if (tOut) *tOut = t;
    return a + ab * t;
}

// Intersection de deux segments (sans les extrémités communes). Renvoie t et u.
inline bool segmentIntersect(Vec2 a, Vec2 b, Vec2 c, Vec2 d, float* t, float* u) {
    Vec2 r = b - a, s = d - c;
    float den = cross(r, s);
    if (std::fabs(den) < 1e-9f) return false;
    float tt = cross(c - a, s) / den;
    float uu = cross(c - a, r) / den;
    if (tt < 0 || tt > 1 || uu < 0 || uu > 1) return false;
    *t = tt;
    *u = uu;
    return true;
}

} // namespace mai
