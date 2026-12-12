#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace milara {

// Mise a jour par Internet : lit la liste milara-maj.json de la derniere
// version publiee sur GitHub (tools/publier.py), compare avec la carte SD et
// telecharge seulement les fichiers changes. Tout se passe dans un fil a part.
struct UpdateConfig {
    std::string root = "sdmc:/";                 // racine de la carte (finit par /)
    std::string api = "https://api.github.com";  // remplace par un faux serveur pour les tests
    std::string repo;                            // "proprietaire/depot"
    std::string key;                             // cle GitHub en lecture seule, vide si aucune
    bool verbose = false;                        // detail des connexions dans le journal (nxlink)
};

class Updater {
public:
    enum class State { Checking, Downloading, Installing, Ready, UpToDate, Offline, Cancelled, Failed };

    struct Progress {
        State state = State::Checking;
        std::string version;   // version proposee
        std::string message;   // explication en cas d'echec
        std::uint64_t done = 0;
        std::uint64_t total = 0;
        int files = 0;
        int filesTotal = 0;
    };

    ~Updater();
    static bool online(); // la console est connectee a Internet
    void start(const UpdateConfig& config);
    void cancel(); // sans effet pendant l'installation
    void wait();
    Progress progress() const;
    bool finished() const;

private:
    void run();
    void set(State state, const std::string& message = {});

    UpdateConfig config_;
#ifdef __SWITCH__
    Thread thread_{};       // pile de 1 Mo : curl et le HTTPS en demandent beaucoup
    bool started_ = false;
#else
    std::thread thread_;
#endif
    mutable std::mutex mutex_;
    Progress progress_;
    std::atomic<bool> cancel_{false};
    std::atomic<std::uint64_t> done_{0};

    friend struct Transfer;
};

}
