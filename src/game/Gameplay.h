#pragma once

#include <string>

namespace milara {

// Reglages de assets/config/gameplay.json (metres, secondes, radians).
struct Gameplay {
    struct Player {
        float radius = 0.3f;
        float height = 1.8f;
        float walkSpeed = 1.6f;
        float jogSpeed = 3.6f;
        float sprintSpeed = 6.4f;
        float jogThreshold = 0.7f;   // inclinaison du stick pour trottiner
        float sprintTapTime = 0.45f; // duree du sprint apres chaque appui
        float acceleration = 16.0f;
        float braking = 22.0f;
        float turnSpeed = 11.0f;
    } player;

    struct Camera {
        float distance = 3.9f;
        float targetHeight = 1.55f;
        float shoulder = 0.35f;
        float fieldOfView = 60.0f;
        float yawSpeed = 2.7f;
        float pitchSpeed = 1.9f;
        float pitchMin = -0.55f;
        float pitchMax = 1.15f;
        float pitchStart = 0.22f;
        float radius = 0.22f;
        float returnSpeed = 3.5f;
    } camera;

    struct Cars {
        bool jolt = true; // vraie physique (Jolt) pour la voiture de Luca ; false : ancienne conduite
    } cars;

    bool load(const std::string& path); // garde les valeurs par defaut si illisible
};

}
