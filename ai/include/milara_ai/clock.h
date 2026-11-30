// Milara — horloge du monde : une journée de jeu = 48 minutes réelles.
#pragma once
#include <cstdint>

namespace mai {

enum class DayPeriod : uint8_t { Night, Dawn, Morning, Noon, Afternoon, Evening, LateEvening };

class WorldClock {
public:
    static constexpr double kRealSecondsPerDay = 48.0 * 60.0;
    static constexpr double kGameSecondsPerDay = 86400.0;
    static constexpr double kScale = kGameSecondsPerDay / kRealSecondsPerDay; // 30

    // Démarre au jour 0 à l'heure donnée (en heures de jeu).
    explicit WorldClock(double startHour = 8.0) { setTime(0, startHour); }

    void setTime(int day, double hour) { gameSeconds_ = day * kGameSecondsPerDay + hour * 3600.0; }
    // Avance de dt secondes réelles. Renvoie le dt en secondes de jeu.
    double advance(double dtReal) {
        double g = dtReal * kScale * speed_;
        gameSeconds_ += g;
        realSeconds_ += dtReal;
        return g;
    }
    void setSpeed(double s) { speed_ = s; }

    double gameSeconds() const { return gameSeconds_; }
    double realSeconds() const { return realSeconds_; }
    int day() const { return int(gameSeconds_ / kGameSecondsPerDay); }
    int dayOfWeek() const { return day() % 7; } // 0 = lundi
    bool weekend() const { return dayOfWeek() >= 5; }
    double hour() const {
        double s = gameSeconds_ - day() * kGameSecondsPerDay;
        return s / 3600.0;
    }
    int minuteOfDay() const { return int(hour() * 60.0); }
    bool isNight() const { double h = hour(); return h >= 21.0 || h < 6.0; }
    // 0 la nuit, 1 en plein jour, transition à l'aube et au crépuscule.
    float daylight() const {
        double h = hour();
        if (h < 5.5 || h > 21.5) return 0.f;
        if (h < 7.5) return float((h - 5.5) / 2.0);
        if (h > 19.5) return float((21.5 - h) / 2.0);
        return 1.f;
    }
    DayPeriod period() const {
        double h = hour();
        if (h < 5.0) return DayPeriod::Night;
        if (h < 7.0) return DayPeriod::Dawn;
        if (h < 11.5) return DayPeriod::Morning;
        if (h < 14.0) return DayPeriod::Noon;
        if (h < 18.0) return DayPeriod::Afternoon;
        if (h < 21.0) return DayPeriod::Evening;
        if (h < 24.0) return DayPeriod::LateEvening;
        return DayPeriod::Night;
    }

private:
    double gameSeconds_ = 0, realSeconds_ = 0, speed_ = 1.0;
};

} // namespace mai
