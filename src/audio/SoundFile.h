#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace milara {

// Son compresse en memoire (.son, fabrique par tools/son.py).
struct SoundFile {
    unsigned rate = 24000;
    unsigned channels = 1;
    unsigned frames = 0;
    std::vector<unsigned char> data;

    static std::shared_ptr<const SoundFile> load(const std::string& path)
    {
        std::ifstream file(path, std::ios::binary);
        char magic[4] = {};
        std::uint32_t head[4] = {}; // version, frequence, canaux, instants
        if (!file.read(magic, 4) || !file.read(reinterpret_cast<char*>(head), sizeof(head)) || std::memcmp(magic, "MILS", 4) != 0 || head[0] != 1 || head[1] < 8000u || head[1] > 96000u
            || head[2] < 1u || head[2] > 2u || head[3] > 60000000u)
            return nullptr;
        auto sound = std::make_shared<SoundFile>();
        sound->rate = head[1];
        sound->channels = head[2];
        sound->frames = head[3];
        sound->data.resize(head[2] == 2u ? head[3] : (head[3] + 1u) / 2u);
        if (!file.read(reinterpret_cast<char*>(sound->data.data()), static_cast<std::streamsize>(sound->data.size())))
            return nullptr;
        return sound;
    }
    float seconds() const { return static_cast<float>(frames) / static_cast<float>(rate); }
};

// Lit un son, a n'importe quelle vitesse. Dans le fil du son.
class SoundReader {
public:
    void start(std::shared_ptr<const SoundFile> file, bool loop)
    {
        file_ = std::move(file);
        loop_ = loop;
        rewind();
        part_ = 1.0f;
        for (int c = 0; c < 2; ++c)
            before_[c] = after_[c] = 0.0f;
    }
    void stop() { file_.reset(); }
    bool on() const { return file_ != nullptr; }

    void next(float step, float& left, float& right) // step : instants du fichier par instant de sortie
    {
        left = right = 0.0f;
        if (!file_)
            return;
        part_ += step;
        while (part_ >= 1.0f) {
            part_ -= 1.0f;
            before_[0] = after_[0];
            before_[1] = after_[1];
            if (at_ >= file_->frames) {
                if (!loop_) {
                    file_.reset();
                    return;
                }
                rewind();
            }
            decode();
        }
        left = before_[0] + (after_[0] - before_[0]) * part_;
        right = file_->channels == 2 ? before_[1] + (after_[1] - before_[1]) * part_ : left;
    }
    float rate() const { return file_ ? static_cast<float>(file_->rate) : 48000.0f; }

private:
    void rewind()
    {
        at_ = 0;
        for (int c = 0; c < 2; ++c)
            value_[c] = index_[c] = 0;
    }
    void decode()
    {
        static const int kSteps[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253,
            279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
            7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
        static const int kMoves[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
        const bool stereo = file_->channels == 2;
        for (unsigned c = 0; c < file_->channels; ++c) {
            const unsigned char byte = stereo ? file_->data[at_] : file_->data[at_ / 2];
            const int code = (stereo ? c == 1 : at_ % 2 == 1) ? byte >> 4 : byte & 15;
            const int step = kSteps[index_[c]];
            int change = step >> 3;
            if (code & 4)
                change += step;
            if (code & 2)
                change += step >> 1;
            if (code & 1)
                change += step >> 2;
            value_[c] = std::clamp(value_[c] + (code & 8 ? -change : change), -32768, 32767);
            index_[c] = std::clamp(index_[c] + kMoves[code], 0, 88);
            after_[c] = static_cast<float>(value_[c]) / 32768.0f;
        }
        ++at_;
    }

    std::shared_ptr<const SoundFile> file_;
    bool loop_ = false;
    unsigned at_ = 0;
    float part_ = 1.0f;
    int value_[2] = {};
    int index_[2] = {};
    float before_[2] = {};
    float after_[2] = {};
};

}
