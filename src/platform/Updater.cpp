#include "platform/Updater.h"

#include "core/Log.h"

#include <curl/curl.h>
#include <nlohmann/json.hpp>

#include <sys/stat.h>
#include <sys/statvfs.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace milara {

namespace {

constexpr const char* kManifestAsset = "milara-maj.json";
constexpr const char* kPrefix = "switch/Milara/";

// --- Empreinte SHA-256 (circuit de la console sur Switch) ---

#ifdef __SWITCH__
class Sha256 {
public:
    Sha256() { sha256ContextCreate(&context_); }
    void add(const void* data, std::size_t size) { sha256ContextUpdate(&context_, data, size); }
    std::string hex()
    {
        unsigned char digest[SHA256_HASH_SIZE];
        sha256ContextGetHash(&context_, digest);
        return toHex(digest);
    }
    static std::string toHex(const unsigned char* digest)
    {
        static const char* digits = "0123456789abcdef";
        std::string out;
        for (int i = 0; i < 32; ++i) {
            out += digits[digest[i] >> 4];
            out += digits[digest[i] & 15];
        }
        return out;
    }

private:
    Sha256Context context_;
};
#else
class Sha256 {
public:
    void add(const void* data, std::size_t size)
    {
        const auto* bytes = static_cast<const unsigned char*>(data);
        length_ += size;
        while (size > 0) {
            const std::size_t take = std::min<std::size_t>(size, 64 - fill_);
            std::memcpy(block_ + fill_, bytes, take);
            fill_ += take;
            bytes += take;
            size -= take;
            if (fill_ == 64) {
                compress(block_);
                fill_ = 0;
            }
        }
    }
    std::string hex()
    {
        const std::uint64_t bits = length_ * 8;
        const unsigned char one = 0x80;
        const unsigned char zero = 0;
        add(&one, 1);
        while (fill_ != 56)
            add(&zero, 1);
        unsigned char size[8];
        for (int i = 0; i < 8; ++i)
            size[i] = static_cast<unsigned char>(bits >> (56 - 8 * i));
        add(size, 8);
        static const char* digits = "0123456789abcdef";
        std::string out;
        for (std::uint32_t word : state_)
            for (int shift = 28; shift >= 0; shift -= 4)
                out += digits[(word >> shift) & 15];
        return out;
    }

private:
    static std::uint32_t rotate(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void compress(const unsigned char* p)
    {
        static const std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = std::uint32_t(p[4 * i]) << 24 | std::uint32_t(p[4 * i + 1]) << 16 | std::uint32_t(p[4 * i + 2]) << 8 | p[4 * i + 3];
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        std::uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t t1 = h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const std::uint32_t t2 = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

    std::uint32_t state_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char block_[64] = {};
    std::size_t fill_ = 0;
    std::uint64_t length_ = 0;
};
#endif

// --- Fichiers ---

long long fileSize(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) ? static_cast<long long>(info.st_size) : -1;
}

// Empreinte d'un fichier, en ajoutant ses octets a sha (lecture complete).
bool hashFile(const std::string& path, Sha256& sha, const std::atomic<bool>& cancel)
{
    FILE* file = std::fopen(path.c_str(), "rb");
    if (!file)
        return false;
    std::vector<unsigned char> buffer(1 << 20);
    std::size_t got;
    while ((got = std::fread(buffer.data(), 1, buffer.size(), file)) > 0 && !cancel)
        sha.add(buffer.data(), got);
    std::fclose(file);
    return !cancel;
}

std::string hashOf(const std::string& path, const std::atomic<bool>& cancel)
{
    Sha256 sha;
    return hashFile(path, sha, cancel) ? sha.hex() : std::string();
}

void makeParents(const std::string& path)
{
    for (std::size_t at = path.find('/', path.find(":/") == std::string::npos ? 1 : path.find(":/") + 2);
         at != std::string::npos; at = path.find('/', at + 1))
        mkdir(path.substr(0, at).c_str(), 0777);
}

// Remplace dest par source. Sur la carte de la Switch, rename refuse d'ecraser.
bool replaceFile(const std::string& source, const std::string& dest)
{
    const std::string old = dest + ".ancien";
    std::remove(old.c_str());
    const bool had = fileSize(dest) >= 0;
    if (had && std::rename(dest.c_str(), old.c_str()) != 0)
        return false;
    if (std::rename(source.c_str(), dest.c_str()) != 0) {
        if (had)
            std::rename(old.c_str(), dest.c_str());
        return false;
    }
    std::remove(old.c_str());
    return true;
}

bool writeText(const std::string& path, const std::string& text)
{
    const std::string part = path + ".part";
    FILE* file = std::fopen(part.c_str(), "wb");
    if (!file)
        return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    if (std::fclose(file) != 0 || !ok)
        return false;
    return replaceFile(part, path);
}

std::string readText(const std::string& path)
{
    std::string text;
    if (FILE* file = std::fopen(path.c_str(), "rb")) {
        char buffer[4096];
        std::size_t got;
        while ((got = std::fread(buffer, 1, sizeof buffer, file)) > 0)
            text.append(buffer, got);
        std::fclose(file);
    }
    return text;
}

// Un chemin de la liste doit rester dans switch/Milara.
bool safePath(const std::string& path)
{
    return path.rfind(kPrefix, 0) == 0 && path.find("..") == std::string::npos && path.find('\\') == std::string::npos
        && path.find(':') == std::string::npos && path.back() != '/';
}

struct Entry {
    std::string path;
    std::string sha;
    std::uint64_t size = 0;
    std::string url;
};

}

// --- Telechargement ---

struct Transfer {
    Updater* owner = nullptr;
    CURL* curl = nullptr;
    FILE* file = nullptr;        // ou bien body
    std::string* body = nullptr;
    Sha256* sha = nullptr;
    std::uint64_t resumeFrom = 0;
    bool restart = false;        // le serveur renvoie le fichier entier

    static size_t write(char* data, size_t size, size_t count, void* self)
    {
        auto* t = static_cast<Transfer*>(self);
        long code = 0;
        curl_easy_getinfo(t->curl, CURLINFO_RESPONSE_CODE, &code);
        const size_t bytes = size * count;
        if (code >= 300 && code < 400)
            return bytes; // corps d'une redirection
        if (t->resumeFrom > 0 && code == 200) {
            t->restart = true;
            return 0;
        }
        if (t->file && std::fwrite(data, 1, bytes, t->file) != bytes)
            return 0;
        if (t->body) {
            if (t->body->size() + bytes > (16u << 20))
                return 0;
            t->body->append(data, bytes);
        }
        if (t->sha)
            t->sha->add(data, bytes);
        if (t->file && t->owner)
            t->owner->done_ += bytes;
        return bytes;
    }

    static int progress(void* self, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
    {
        return static_cast<Transfer*>(self)->owner->cancel_ ? 1 : 0;
    }
};

namespace {

// GET simple. Rend le code HTTP, 0 si le reseau a echoue (erreur dans failure).
long get(Transfer& t, const std::string& url, const std::string& key, bool binary, std::string& failure)
{
    CURL* curl = curl_easy_init();
    if (!curl) {
        failure = "curl indisponible";
        return 0;
    }
    t.curl = curl;
    curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, binary ? "Accept: application/octet-stream" : "Accept: application/vnd.github+json");
    headers = curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28");
    // curl ne renvoie pas cet en-tete vers un autre site apres une redirection
    // (le stockage des fichiers de GitHub, qui a deja sa propre signature).
    std::string auth;
    if (!key.empty()) {
        auth = "Authorization: Bearer " + key;
        headers = curl_slist_append(headers, auth.c_str());
    }
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Milara-Switch");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &Transfer::write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &t);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, &Transfer::progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &t);
    if (t.resumeFrom > 0)
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, static_cast<curl_off_t>(t.resumeFrom));
    const CURLcode result = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    t.curl = nullptr;
    if (result == CURLE_RANGE_ERROR)
        t.restart = true; // le serveur ne sait pas reprendre : on recommence le fichier
    if (result == CURLE_OK)
        return code;
    if (code >= 400)
        return code;
    failure = curl_easy_strerror(result);
    return 0;
}

std::string explain(long code, bool keyed)
{
    if (code == 401)
        return "La clé GitHub est refusée : elle a sans doute expiré. Mets-en une nouvelle sur la carte SD.";
    if (code == 403)
        return "GitHub refuse l'accès pour l'instant (trop de demandes). Réessaie plus tard.";
    if (code == 404)
        return keyed ? "La clé GitHub n'a pas accès au dépôt Milara."
                     : "Pas de clé GitHub sur la carte SD (switch/Milara/cle-github.txt).";
    return "GitHub a répondu " + std::to_string(code) + ".";
}

}

Updater::~Updater()
{
    cancel();
    wait();
}

bool Updater::online()
{
#ifdef __SWITCH__
    if (R_FAILED(nifmInitialize(NifmServiceType_User)))
        return false;
    NifmInternetConnectionType type;
    u32 strength = 0;
    NifmInternetConnectionStatus status;
    const bool connected = R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &status))
        && status == NifmInternetConnectionStatus_Connected;
    nifmExit();
    return connected;
#else
    return true;
#endif
}

void Updater::start(const UpdateConfig& config)
{
    config_ = config;
    cancel_ = false;
    thread_ = std::thread([this] { run(); });
}

void Updater::cancel()
{
    cancel_ = true;
}

void Updater::wait()
{
    if (thread_.joinable())
        thread_.join();
}

Updater::Progress Updater::progress() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    Progress copy = progress_;
    copy.done = done_;
    return copy;
}

bool Updater::finished() const
{
    const State state = progress().state;
    return state != State::Checking && state != State::Downloading && state != State::Installing;
}

void Updater::set(State state, const std::string& message)
{
    std::lock_guard<std::mutex> lock(mutex_);
    progress_.state = state;
    progress_.message = message;
    if (state == State::Failed)
        log::error("Mise a jour : %s", message.c_str());
}

void Updater::run()
{
    if (!online()) {
        set(State::Offline);
        return;
    }
#ifdef __SWITCH__
    const bool sockets = R_SUCCEEDED(socketInitializeDefault());
#endif
    curl_global_init(CURL_GLOBAL_DEFAULT);
    const bool keyed = !config_.key.empty();
    const std::string base = config_.root + kPrefix;
    std::string failure;

    [&] {
        // 1. La derniere version publiee qui contient une liste de fichiers.
        std::string body;
        Transfer t;
        t.owner = this;
        t.body = &body;
        long code = get(t, config_.api + "/repos/" + config_.repo + "/releases?per_page=20", config_.key, false, failure);
        if (cancel_)
            return set(State::Cancelled);
        if (code == 0)
            return set(State::Failed, "Pas de réponse de GitHub (" + failure + ").");
        if (code != 200)
            return set(State::Failed, explain(code, keyed));
        const auto releases = nlohmann::json::parse(body, nullptr, false);
        std::string listUrl;
        std::string version;
        if (releases.is_array()) {
            for (const auto& release : releases) {
                if (!release.is_object() || release.value("draft", false))
                    continue;
                for (const auto& asset : release.value("assets", nlohmann::json::array()))
                    if (asset.is_object() && asset.value("name", "") == kManifestAsset)
                        listUrl = asset.value("url", "");
                if (!listUrl.empty()) {
                    version = release.value("tag_name", "");
                    break;
                }
            }
        }
        if (listUrl.empty()) {
            log::info("Mise a jour : aucune version publiee avec %s", kManifestAsset);
            return set(State::UpToDate);
        }

        // 2. La liste des fichiers de cette version.
        body.clear();
        Transfer list;
        list.owner = this;
        list.body = &body;
        code = get(list, listUrl, config_.key, true, failure);
        if (cancel_)
            return set(State::Cancelled);
        if (code != 200)
            return set(State::Failed, code == 0 ? "Liste des fichiers impossible à lire (" + failure + ")." : explain(code, keyed));
        const auto manifest = nlohmann::json::parse(body, nullptr, false);
        if (!manifest.is_object() || !manifest.contains("fichiers") || !manifest["fichiers"].is_array())
            return set(State::Failed, "Liste des fichiers abîmée.");
        version = manifest.value("version", version);
        std::vector<Entry> entries;
        for (const auto& item : manifest["fichiers"]) {
            Entry entry;
            if (!item.is_object())
                return set(State::Failed, "Liste des fichiers abîmée.");
            entry.path = item.value("chemin", "");
            entry.sha = item.value("sha256", "");
            entry.size = item.value("taille", std::uint64_t(0));
            entry.url = item.value("url", "");
            if (!safePath(entry.path) || entry.sha.size() != 64 || entry.url.empty())
                return set(State::Failed, "Liste des fichiers abîmée (" + entry.path + ").");
            entries.push_back(entry);
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.version = version;
        }

        // 3. Ce qui manque ou a change sur la carte (meme liste que tools/installer.py).
        const std::string manifestPath = base + "manifest.json";
        auto local = nlohmann::json::parse(readText(manifestPath), nullptr, false);
        if (!local.is_object())
            local = nlohmann::json::object();
        nlohmann::json fresh = nlohmann::json::object();
        std::vector<Entry> needed;
        std::uint64_t total = 0;
        for (const Entry& entry : entries) {
            const std::string place = config_.root + entry.path;
            const long long size = fileSize(place);
            bool same = size >= 0 && static_cast<std::uint64_t>(size) == entry.size;
            if (same && local.value(entry.path, "") != entry.sha)
                same = hashOf(place, cancel_) == entry.sha; // pas note, ou note autrement
            if (cancel_)
                return set(State::Cancelled);
            if (same) {
                fresh[entry.path] = entry.sha;
            } else {
                needed.push_back(entry);
                total += entry.size;
            }
        }
        if (needed.empty()) {
            if (fresh != local)
                writeText(manifestPath, fresh.dump(1));
            log::info("Mise a jour : deja a jour (%s)", version.c_str());
            return set(State::UpToDate);
        }
        log::info("Mise a jour : %s, %d fichier(s), %.1f Mo", version.c_str(), static_cast<int>(needed.size()),
            static_cast<double>(total) / 1e6);
        struct statvfs disk;
        if (statvfs(config_.root.c_str(), &disk) == 0) {
            const std::uint64_t free = static_cast<std::uint64_t>(disk.f_bavail) * disk.f_frsize;
            if (free < total + (50ull << 20))
                return set(State::Failed, "Pas assez de place sur la carte SD : il faut "
                        + std::to_string((total >> 20) + 50) + " Mo libres.");
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.total = total;
            progress_.filesTotal = static_cast<int>(needed.size());
            progress_.state = State::Downloading;
        }

        // 4. Telechargement dans des fichiers .part, verifies un par un.
        //    Un .part deja commence (coupure precedente) reprend ou il en etait.
        for (const Entry& entry : needed) {
            const std::string part = config_.root + entry.path + ".part";
            makeParents(part);
            bool ok = false;
            for (int attempt = 0; attempt < 4 && !ok && !cancel_; ++attempt) {
                const std::uint64_t before = done_;
                Sha256 sha;
                long long have = fileSize(part);
                if (have > static_cast<long long>(entry.size) || (have > 0 && !hashFile(part, sha, cancel_))) {
                    std::remove(part.c_str());
                    sha = Sha256();
                    have = 0;
                }
                if (have < 0)
                    have = 0;
                done_ += static_cast<std::uint64_t>(have);
                long code = 200;
                if (static_cast<std::uint64_t>(have) < entry.size || entry.size == 0) {
                    FILE* file = std::fopen(part.c_str(), have > 0 ? "ab" : "wb");
                    if (!file)
                        return set(State::Failed, "Écriture impossible sur la carte SD.");
                    Transfer t;
                    t.owner = this;
                    t.file = file;
                    t.sha = &sha;
                    t.resumeFrom = static_cast<std::uint64_t>(have);
                    code = get(t, entry.url, config_.key, true, failure);
                    std::fclose(file);
                    if (t.restart || code == 416) {
                        std::remove(part.c_str());
                        code = 0;
                    }
                }
                if (cancel_)
                    break;
                ok = code >= 200 && code < 300 && static_cast<std::uint64_t>(fileSize(part)) == entry.size
                    && sha.hex() == entry.sha;
                if (!ok) {
                    log::error("Mise a jour : essai %d rate pour %s (code %ld, %s)", attempt + 1, entry.path.c_str(),
                        code, failure.c_str());
                    if (code >= 200 && code < 300)
                        std::remove(part.c_str()); // fichier entier mais abime
                    done_ = before;
                    if (code == 401 || code == 403 || code == 404)
                        return set(State::Failed, explain(code, keyed));
                }
            }
            if (cancel_)
                return set(State::Cancelled);
            if (!ok)
                return set(State::Failed, "Téléchargement impossible : " + entry.path.substr(std::strlen(kPrefix))
                        + (failure.empty() ? "." : " (" + failure + ")."));
            std::lock_guard<std::mutex> lock(mutex_);
            ++progress_.files;
        }

        // 5. Tout est la et verifie : on remplace, puis on note la nouvelle liste.
        set(State::Installing);
        for (const Entry& entry : needed) {
            const std::string place = config_.root + entry.path;
            if (!replaceFile(place + ".part", place))
                return set(State::Failed, "Remplacement impossible : " + entry.path + ".");
            fresh[entry.path] = entry.sha;
        }
        // Anciennes donnees que la nouvelle version n'a plus.
        const std::string data = std::string(kPrefix) + "data/";
        for (auto it = local.begin(); it != local.end(); ++it) {
            if (it.key().rfind(data, 0) == 0 && safePath(it.key()) && !fresh.contains(it.key()))
                std::remove((config_.root + it.key()).c_str());
        }
        if (!writeText(manifestPath, fresh.dump(1)))
            log::error("Mise a jour : manifest.json non ecrit");
        writeText(base + "version.txt", version + "\n");
        log::info("Mise a jour : %s installee", version.c_str());
        set(State::Ready);
    }();

    curl_global_cleanup();
#ifdef __SWITCH__
    if (sockets)
        socketExit();
#endif
}

}
