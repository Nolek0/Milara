// Fait jouer les sons des voitures par le vrai mixeur du jeu et les ecrit dans des .wav.
// Mesure aussi les claquements et la saturation. Lancer depuis la racine du depot.
#include "audio/Audio.h"
#include "platform/Paths.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace milara;

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    std::printf("  %s %s\n", ok ? "ok    " : "ECHEC ", what.c_str());
    if (!ok)
        ++failures;
}

void writeWav(const std::string& path, const std::vector<float>& lr, int rate)
{
    std::FILE* f = std::fopen(path.c_str(), "wb");
    const std::uint32_t data = static_cast<std::uint32_t>(lr.size() * 2);
    const std::uint32_t riff = 36 + data, fmt = 16, byteRate = static_cast<std::uint32_t>(rate) * 4;
    const std::uint16_t pcm = 1, channels = 2, align = 4, bits = 16;
    const std::uint32_t r = static_cast<std::uint32_t>(rate);
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmt, 4, 1, f); std::fwrite(&pcm, 2, 1, f); std::fwrite(&channels, 2, 1, f);
    std::fwrite(&r, 4, 1, f); std::fwrite(&byteRate, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
    for (const float v : lr) {
        const std::int16_t s = static_cast<std::int16_t>(std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f));
        std::fwrite(&s, 2, 1, f);
    }
    std::fclose(f);
}

struct Drive {
    bool truck = false, race = false, inside = false;
    int cylinders = 4;
    float idle = 850.0f, redline = 6500.0f;
};

// Un petit trajet : portieres, demarrage, ralenti, pleine accel avec deux vitesses, lever de pied, glisse, choc, klaxon.
std::vector<float> scenario(const Drive& d, const char* name)
{
    Audio audio;
    audio.init();
    audio.listen({0, 1.5f, -4.0f}, {0, 0, 1});
    std::vector<float> out;
    const int rate = 48000, block = 1024;
    const float dt = static_cast<float>(block) / rate;
    float rpm = 0.0f, load = 0.0f, speed = 0.0f, skid = 0.0f;
    int gear = 1;
    bool running = false;
    float lastRpm = 0.0f;
    float worstJump = 0.0f; // montee du regime d'un bloc au suivant
    for (float t = 0.0f; t < 24.0f; t += dt) {
        const auto at = [&](float when) { return t <= when && t + dt > when; };
        if (at(0.2f)) audio.play(Audio::Sound::DoorOpen, {0, 1, 0});
        if (at(1.0f)) audio.play(Audio::Sound::DoorClose, {0, 1, 0});
        if (at(1.6f)) { audio.play(Audio::Sound::Start, {0, 1, 0}); }
        if (at(2.4f)) { running = true; rpm = d.idle * 1.3f; }
        float wantRpm = d.idle, wantLoad = 0.0f;
        if (t > 5.0f && t < 13.0f) { // pleine accel
            wantLoad = 1.0f;
            const float top = d.redline * 0.95f;
            rpm += (gear == 1 ? 2400.0f : gear == 2 ? 1500.0f : 1000.0f) * dt * (d.truck ? 0.4f : 1.0f);
            if (rpm > top && gear < 3) {
                rpm *= 0.62f;
                ++gear;
                audio.play(Audio::Sound::Shift, {0, 1, 0});
            }
            rpm = std::min(rpm, top);
            speed += 4.0f * dt;
            wantRpm = rpm;
        } else if (t >= 13.0f && t < 17.0f) { // pied leve
            if (at(13.0f) && (d.race || d.cylinders >= 8)) audio.play(Audio::Sound::Backfire, {0, 0.4f, -2});
            rpm += (d.idle * 1.6f - rpm) * 0.6f * dt;
            wantRpm = rpm;
            speed *= std::exp(-0.25f * dt);
        } else if (t >= 17.0f && t < 20.0f) { // glisse au frein a main
            skid = 0.85f;
            wantLoad = 0.6f;
            rpm += (d.redline * 0.55f - rpm) * 2.0f * dt;
            wantRpm = rpm;
        } else {
            skid = 0.0f;
            if (t >= 20.0f) speed *= std::exp(-1.5f * dt);
            if (running) { rpm += (d.idle - rpm) * 2.5f * dt; wantRpm = rpm; }
        }
        if (at(20.2f)) { audio.play(Audio::Sound::Crash, {0, 1, 1}); audio.play(Audio::Sound::Glass, {0, 1, 1}); }
        audio.horn(t > 22.0f && t < 23.0f, {0, 1, 0}, d.truck);
        load += (wantLoad - load) * std::min(1.0f, 12.0f * dt);
        if (running) {
            Audio::Engine e;
            e.id = 7; e.place = {0, 0.5f, 0}; e.rpm = wantRpm; e.redline = d.redline; e.load = load; e.skid = skid; e.speed = speed;
            e.cylinders = d.cylinders; e.truck = d.truck; e.race = d.race; e.mine = true; e.inside = d.inside;
            audio.engines({e});
            if (lastRpm > 0.0f) worstJump = std::max(worstJump, std::fabs(wantRpm - lastRpm));
            lastRpm = wantRpm;
        }
        audio.test(block, &out);
    }
    // Mesures : saturation, claquements (saut brusque entre deux instants), niveau.
    float peak = 0.0f, jump = 0.0f, sum = 0.0f;
    int clipped = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        peak = std::max(peak, std::fabs(out[i]));
        clipped += std::fabs(out[i]) > 0.985f;
        if (i >= 2) jump = std::max(jump, std::fabs(out[i] - out[i - 2]));
        sum += out[i] * out[i];
    }
    const float rms = std::sqrt(sum / static_cast<float>(out.size()));
    std::printf("%s : pic %.2f, niveau moyen %.1f dB, plus grand saut %.2f, %d instants satures\n", name, peak, 20.0 * std::log10(rms + 1e-9), jump, clipped);
    check(peak > 0.15f, "on entend quelque chose");
    check(clipped < static_cast<int>(out.size() / 2000), "presque pas de saturation");
    // Moteur seul pendant l'accel (5,5 a 12 s) : pas de saut sec (claquement).
    float engineJump = 0.0f;
    for (std::size_t i = static_cast<std::size_t>(5.5f * rate) * 2; i < static_cast<std::size_t>(12.0f * rate) * 2; ++i)
        engineJump = std::max(engineJump, std::fabs(out[i] - out[i - 2]));
    check(engineJump < 0.35f, "le moteur ne claque pas pendant l'accel (saut " + std::to_string(engineJump) + ")");
    return out;
}

}

int main(int argc, char** argv)
{
    paths::init();
    const std::string where = argc > 1 ? argv[1] : ".";
    Drive car;
    writeWav(where + "/berline_dehors.wav", scenario(car, "Berline, camera dehors"), 48000);
    car.inside = true;
    writeWav(where + "/berline_dedans.wav", scenario(car, "Berline, dans l'habitacle"), 48000);
    Drive v8;
    v8.cylinders = 8; v8.race = true; v8.idle = 750; v8.redline = 7000;
    writeWav(where + "/v8.wav", scenario(v8, "V8 sportive"), 48000);
    Drive truck;
    truck.truck = true; truck.cylinders = 6; truck.idle = 600; truck.redline = 2800;
    writeWav(where + "/camion.wav", scenario(truck, "Camion"), 48000);
    std::printf(failures ? "%d ECHEC(S)\n" : "Tout est bon.\n", failures);
    return failures ? 1 : 0;
}
