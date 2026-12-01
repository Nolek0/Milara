#pragma once

#include <glm/glm.hpp>

#include <array>
#include <mutex>
#include <vector>

namespace milara {

// Les sons du jeu, tous fabriques par le calcul : aucun fichier.
class Audio {
public:
    enum class Sound { DoorOpen, DoorClose, Start, Crash, Punch, Horn, Count };

    // Un moteur a entendre. Le plus important en premier.
    struct Engine {
        unsigned id = 0;      // garde la meme voix d'une image a l'autre
        glm::vec3 place{0.0f};
        float rpm = 0.0f;
        float redline = 6500.0f;
        float load = 0.0f;    // 0 a 1
        float skid = 0.0f;    // crissement des pneus
        float speed = 0.0f;   // vent et roulement, m/s
        int cylinders = 4;
        bool truck = false;
        bool race = false;
        bool mine = false;    // Luca est dedans
        bool inside = false;  // camera dans l'habitacle
    };

    bool init();
    void shutdown();
    void listen(const glm::vec3& ear, const glm::vec3& forward);
    void engines(const std::vector<Engine>& list);
    void play(Sound sound, const glm::vec3& place, float volume = 1.0f);
    void horn(bool on, const glm::vec3& place, bool deep);
    void setVolume(float volume) { volume_ = volume; }
    // Fabrique quelques images de son sans materiel (verification). Renvoie le niveau maximal.
    float test(int frames);

private:
    static constexpr int kVoices = 5;
    static constexpr int kShots = 8;

    struct Voice {
        Engine now;
        bool used = false;
        float gain = 0.0f; // volume en cours, pour ne pas claquer
        float left = 0.0f;
        float right = 0.0f;
        float rpm = 800.0f;
        float load = 0.0f;
        float skid = 0.0f;
        float speed = 0.0f;
        double phase = 0.0;   // en explosions
        float rough = 1.0f;   // force de l'explosion en cours
        float low1 = 0.0f, low2 = 0.0f, band = 0.0f, body1 = 0.0f, body2 = 0.0f;
        float squeal = 0.0f, hiss = 0.0f, wind = 0.0f;
        int beat = 0;
    };
    struct Shot {
        const std::vector<float>* data = nullptr;
        std::size_t at = 0;
        float left = 0.0f;
        float right = 0.0f;
    };

    static void callback(void* self, unsigned char* stream, int bytes);
    void mix(float* out, int frames);
    void pan(const glm::vec3& place, float reach, float& left, float& right) const;
    float noise();

    std::mutex mutex_;
    std::array<Voice, kVoices> voices_;
    std::array<Shot, kShots> shots_;
    std::array<std::vector<float>, static_cast<std::size_t>(Sound::Count)> bank_;
    glm::vec3 ear_{0.0f};
    glm::vec3 forward_{0.0f, 0.0f, 1.0f};
    unsigned device_ = 0;
    float rate_ = 48000.0f;
    float volume_ = 0.8f;
    bool hornOn_ = false;
    bool hornDeep_ = false;
    float hornGain_ = 0.0f;
    float hornLeft_ = 0.0f, hornRight_ = 0.0f;
    double hornPhase_ = 0.0;
    unsigned seed_ = 12345;
    bool placed_ = false;
};

}
