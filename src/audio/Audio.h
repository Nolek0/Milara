#pragma once

#include "audio/SoundFile.h"

#include <glm/glm.hpp>

#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <vector>

namespace milara {

// Les sons du jeu. Voix, musiques et sons des voitures sont lus (.son, enregistrements) ;
// le reste est calcule, comme les sons des voitures si leurs fichiers manquent.
class Audio {
public:
    enum class Sound { DoorOpen, DoorClose, Start, Crash, Punch, Horn, Step, StepWet, StepSnow, Scrape, Metal, Explosion, Thunder, Shift, Backfire, Glass, Count };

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
    // Une phrase. place : qui parle ; flat : au telephone ou a la television.
    bool speak(const std::string& file, const glm::vec3& place, bool flat);
    void hush(); // coupe la phrase
    bool speaking() const { return speaking_; }
    float mouth() const { return mouth_; } // ouverture de la bouche, 0 a 1
    // Musique de fond ; "" : silence. radio : son d'autoradio.
    void music(const std::string& name, float volume, bool radio);
    // Bruit de fond : pluie, vent, ville, tous de 0 a 1 ; inside : etouffe par les murs.
    void ambience(float rain, float wind, float city, bool inside);
    void fire(float strength, const glm::vec3& place);
    void setVolume(float volume) { volume_ = volume; }
    // Fabrique quelques images de son sans materiel (verification). Renvoie le niveau maximal.
    float test(int frames, std::vector<float>* keep = nullptr); // keep : les instants, gauche puis droite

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
        // Sons enregistres : ou en est la lecture de chaque boucle.
        std::array<double, 12> at{};
        std::array<float, 12> weight{};
        std::array<double, 12> step{};
        double tyreAt = 0.0, roadAt = 0.0;
        float treble = 0.0f;
        int kind = 0;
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

    void mixMusic(float* out, int frames);
    void mixAmbience(float* out, int frames);
    std::shared_ptr<const SoundFile> file(const std::string& name);

    // --- Sons des voitures enregistres (audio/voiture/voiture.json) ---
    struct Loop {
        std::vector<float> pcm;
        float rpm = 1000.0f;
        float load = 0.0f;
        bool inside = false;
    };
    struct EngineSound {
        std::vector<Loop> loops; // par regime croissant
        float volume = 1.0f;
        float offTreble = 0.6f; // aigus gardes pied leve
        float exponent = 1.0f;  // hauteur = (regime / regime de la boucle) ^ exposant
    };
    struct CarKind {
        int engine = -1; // -1 : moteur calcule
        float pitch = 1.0f;
        float volume = 1.0f;
        float rumble = 0.0f; // part du moteur calcule, pour le grondement d'un V8
    };
    bool loadCarSounds();
    void weigh(Voice& v, const EngineSound& sound, bool inside) const;
    std::vector<EngineSound> engineSounds_;
    std::array<CarKind, 4> kinds_; // normale, sportive, v8, camion
    std::vector<float> tyresLoop_, roadLoop_, hornLoop_;
    float tyresVolume_ = 0.55f, roadVolume_ = 0.5f, hornVolume_ = 0.8f, hornLow_ = 0.7f;
    float loopRate_ = 32000.0f;
    std::array<std::vector<std::vector<float>>, static_cast<std::size_t>(Sound::Count)> recorded_;
    std::array<float, static_cast<std::size_t>(Sound::Count)> recordedVolume_{};
    double hornAt_ = 0.0;

    std::map<std::string, std::shared_ptr<const SoundFile>> files_;
    SoundReader voice_;
    float voiceLeft_ = 0.0f, voiceRight_ = 0.0f, voiceLow_ = 0.0f, voiceHigh_ = 0.0f;
    bool voiceFlat_ = false;
    std::atomic<bool> speaking_{false};
    std::atomic<float> mouth_{0.0f};
    struct Deck {
        SoundReader reader;
        std::string name;
        float gain = 0.0f;
        float wanted = 0.0f;
        bool radio = false;
        float low = 0.0f, high = 0.0f;
    };
    std::array<Deck, 2> decks_;
    int deck_ = 0;
    float duck_ = 1.0f;
    float rainWanted_ = 0.0f, windWanted_ = 0.0f, cityWanted_ = 0.0f, fireWanted_ = 0.0f;
    float rain_ = 0.0f, wind_ = 0.0f, city_ = 0.0f, fire_ = 0.0f;
    float fireLeft_ = 0.0f, fireRight_ = 0.0f;
    float muffle_ = 1.0f, muffleWanted_ = 1.0f;
    float amb_[12] = {};
    float ambClock_ = 0.0f;
    float drop_ = 0.0f, crackle_ = 0.0f;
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
