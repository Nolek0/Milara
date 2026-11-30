#pragma once

#include "render/Model.h"

#include <SDL.h>

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace milara {

// Lit les modeles dans un fil separe. L'envoi a la carte graphique reste dans le fil du jeu.
class ModelStreamer {
public:
    struct Result {
        std::size_t index = 0;
        std::unique_ptr<ModelData> data; // vide si le fichier est illisible
        std::unique_ptr<GroundData> ground;
    };

    ModelStreamer();
    ~ModelStreamer();
    ModelStreamer(const ModelStreamer&) = delete;
    ModelStreamer& operator=(const ModelStreamer&) = delete;

    void request(std::size_t index, const std::string& path, const std::string& ground);
    bool take(Result& out); // faux s'il n'y a rien de pret

private:
    struct Job {
        std::size_t index;
        std::string path;
        std::string ground;
    };

    static Result read(const Job& job);
    static int entry(void* self);
    void run();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Job> jobs_;
    std::deque<Result> done_;
    SDL_Thread* thread_ = nullptr;
    bool quit_ = false;
};

}
