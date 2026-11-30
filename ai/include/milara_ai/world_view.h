// Milara — WorldView : tout ce que le jeu fournit à l'IA.
// Le jeu implémente cette interface (rayons, sol, lumière, joueur, caméra, météo)
// et pousse ses événements (bruits, coups, bousculades, tirs) dans un GameEvent.
// L'IA ne lit jamais directement le moteur : c'est la seule porte d'entrée.
#pragma once
#include "math.h"
#include <cstdint>

namespace mai {

using EntityId = uint32_t;
constexpr EntityId kNoEntity = 0xffffffffu;
constexpr EntityId kPlayerId = 0; // Luca

enum class Weather : uint8_t { Sun, Cloudy, Rain, Storm, Fog, Snow };

struct WeatherState {
    Weather kind = Weather::Sun;
    float intensity = 0.f;   // 0..1
    float visibility = 1.f;  // 1 = normal, 0.3 = brouillard épais
};

enum class WeaponClass : uint8_t { None, Melee, Pistol, Rifle, Shotgun, Explosive };

struct PlayerState {
    Vec3 position;
    Vec2 velocity;
    float heading = 0;
    float health = 1.f;           // 0..1
    bool inVehicle = false;
    EntityId vehicle = kNoEntity; // voiture conduite (id IA si c'est une voiture de l'IA)
    WeaponClass weapon = WeaponClass::None;
    bool weaponDrawn = false;
    bool aiming = false;
    EntityId aimTarget = kNoEntity; // PNJ visé, s'il y en a un
    bool crouching = false;
    bool sprinting = false;
    uint16_t outfitId = 0;        // tenue : sert au signalement des témoins
    uint16_t vehicleLookId = 0;   // modèle + couleur du véhicule : idem
    bool masked = false;          // cagoule : les témoins ne peuvent pas le décrire
};

// Événements que le jeu signale à l'IA. Le jeu les met dans une file ; l'IA les lit
// au début de chaque mise à jour.
enum class EventType : uint8_t {
    Gunshot,        // tir : source, position, arme
    Explosion,
    Scream,
    Horn,
    EngineRev,
    Bump,           // bousculade : source pousse cible avec une force
    Punch,          // coup au corps à corps
    Shot,           // un PNJ est touché par balle
    VehicleHit,     // un véhicule percute un PNJ ou un autre véhicule
    VehicleJacked,  // quelqu'un sort le conducteur de sa voiture
    Death,
    WeaponAimed,    // le joueur vise un PNJ
    PropertyDamage, // vitrine, voiture garée...
    PlayerEnteredVehicle,
    PlayerExitedVehicle,
    Custom,         // pour les missions
};

struct GameEvent {
    EventType type = EventType::Custom;
    EntityId source = kNoEntity;  // qui l'a causé (kPlayerId pour Luca)
    EntityId target = kNoEntity;  // qui le subit (PNJ ou véhicule de l'IA)
    Vec3 position;
    float strength = 1.f;         // force du choc, dégâts, volume (0..1+)
    WeaponClass weapon = WeaponClass::None;
    uint32_t custom = 0;
};

// Réponse d'un lancer de rayon.
struct RayResult {
    bool blocked = false;
    float distance = 0;
};

class WorldView {
public:
    virtual ~WorldView() = default;

    // Ligne de vue entre deux points (murs, voitures si le jeu le veut).
    virtual RayResult raycast(const Vec3& from, const Vec3& to) const = 0;
    // Hauteur du sol (trottoir, pont, colline).
    virtual float groundHeight(float x, float z) const = 0;
    // Lumière au point donné, 0 = noir complet, 1 = plein jour (lampadaires compris).
    virtual float lightLevel(const Vec3& p) const = 0;
    // Position et état de Luca.
    virtual PlayerState player() const = 0;
    // Le point est-il visible par la caméra du joueur ? (pour apparaître/disparaître sans être vu)
    virtual bool visibleToCamera(const Vec3& p, float radius) const = 0;
    virtual WeatherState weather() const = 0;
    // Événements de cette image. Copie au plus maxCount événements dans out et
    // renvoie leur nombre ; la file du jeu se vide.
    virtual int drainEvents(GameEvent* out, int maxCount) = 0;
};

// File d'événements prête à l'emploi pour le jeu (taille fixe, aucune allocation).
template <int N>
class EventQueue {
public:
    bool push(const GameEvent& e) {
        if (count_ >= N) return false;
        items_[count_++] = e;
        return true;
    }
    int drain(GameEvent* out, int maxCount) {
        int n = count_ < maxCount ? count_ : maxCount;
        for (int i = 0; i < n; ++i) out[i] = items_[i];
        // Garde ce qui n'a pas été lu pour l'image suivante.
        for (int i = n; i < count_; ++i) items_[i - n] = items_[i];
        count_ -= n;
        return n;
    }
    int size() const { return count_; }

private:
    GameEvent items_[N];
    int count_ = 0;
};

} // namespace mai
