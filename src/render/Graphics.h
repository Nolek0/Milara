#pragma once

namespace milara {

// Effets qu'on peut couper. Valeurs de depart dans assets/config/settings.json.
struct Graphics {
    bool shadows = true;
    bool bloom = true;
    bool grading = true;
    bool fog = true;
    bool reflections = true;
    bool antialiasing = true;
    int resolution = 0; // 0 = automatique, sinon pourcentage fixe
    float view = 450.0f; // metres : au-dela, la brume cache tout (rien ne s'affiche en arrivant)
};

// Distances d'affichage, baissees quand la console ne suit plus.
struct Quality {
    float distance = 1.0f; // objets et ombres
    float detail = 1.0f;   // versions de pres
    float people = 1.0f;   // passants dessines
};

// Protege les 30 FPS : baisse les distances par paliers, les remonte doucement.
class AutoQuality {
public:
    void update(float workMs, float totalMs, int targetFps);
    Quality quality() const;
    int level() const { return level_; }

private:
    static constexpr int kWindow = 30;
    int level_ = 0; // 0 = tout, 4 = le minimum
    float workSum_ = 0.0f;
    int late_ = 0;
    int count_ = 0;
    int calm_ = 0;
};

// Baisse la resolution quand la carte graphique ne suit plus, la remonte ensuite.
class DynamicResolution {
public:
    // gpuMs : 0 si la mesure n'existe pas, on se sert alors du temps total.
    void update(float gpuMs, float totalMs, int targetFps, bool docked);
    float scale() const { return scale_; }

    static float minimum(bool docked) { return docked ? 900.0f / 1080.0f : 540.0f / 720.0f; }

private:
    static constexpr int kWindow = 15; // images entre deux decisions
    float scale_ = 1.0f;
    float gpuSum_ = 0.0f;
    int late_ = 0;
    int count_ = 0;
    int calm_ = 0;
};

}
