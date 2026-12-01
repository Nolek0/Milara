#pragma once

#include <string>

namespace milara {

enum class Model { Pc, Original, V2, Lite, Oled, Unknown };

// Materiel reconnu : console, ecran, dock, manette.
class Console {
public:
    void init();
    void shutdown();
    void update(); // une fois par image
    void keepAwake(bool on); // empeche la mise en veille pendant une mesure

    Model model() const { return model_; }
    const char* modelName() const;
    float screenInches() const; // 0 si inconnu (TV, ecran de PC)
    bool docked() const { return docked_; }
    const std::string& firmware() const { return firmware_; }
    int battery() const { return battery_; } // -1 si inconnue
    const std::string& controller() const { return controller_; } // vide si inconnue
    int controllerBattery() const { return controllerBattery_; } // 0 a 4, -1 si inconnue
    int displayWidth() const { return displayWidth_; }
    int displayHeight() const { return displayHeight_; }

    // Agrandit un peu les textes sur le petit ecran de la Lite.
    float uiScale() const;

private:
    Model model_ = Model::Unknown;
    bool docked_ = false;
    bool psmReady_ = false;
    bool apmReady_ = false;
    int battery_ = -1;
    int controllerBattery_ = -1;
    int displayWidth_ = 0;
    int displayHeight_ = 0;
    int frame_ = 0;
    std::string firmware_ = "?";
    std::string controller_;
};

}
