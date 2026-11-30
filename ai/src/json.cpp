#include "milara_ai/json.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mai {

const Json& Json::null() {
    static const Json n;
    return n;
}

const Json& Json::operator[](const char* key) const {
    for (size_t k = 0; k < keys_.size(); ++k)
        if (keys_[k] == key) return items_[k];
    return null();
}

bool Json::has(const char* key) const {
    for (const auto& k : keys_)
        if (k == key) return true;
    return false;
}

class JsonParser {
public:
    JsonParser(const char* t, size_t n) : p_(t), end_(t + n), begin_(t) {}

    bool parseValue(Json& out, int depth) {
        if (depth > 64) return fail("trop d'imbrication");
        skipWs();
        if (p_ >= end_) return fail("fin inattendue");
        char c = *p_;
        if (c == '{') return parseObject(out, depth);
        if (c == '[') return parseArray(out, depth);
        if (c == '"') { out.type_ = Json::Type::String; return parseString(out.string_); }
        if (c == 't') return literal("true", out, Json::Type::Bool, true);
        if (c == 'f') return literal("false", out, Json::Type::Bool, false);
        if (c == 'n') return literal("null", out, Json::Type::Null, false);
        return parseNumber(out);
    }

    bool finish() {
        skipWs();
        return p_ == end_ ? true : fail("texte en trop après la valeur");
    }

    std::string error;

private:
    const char* p_;
    const char* end_;
    const char* begin_;

    bool fail(const char* msg) {
        if (error.empty()) {
            int line = 1;
            for (const char* q = begin_; q < p_ && q < end_; ++q)
                if (*q == '\n') ++line;
            char buf[160];
            std::snprintf(buf, sizeof buf, "JSON ligne %d : %s", line, msg);
            error = buf;
        }
        return false;
    }
    void skipWs() {
        while (p_ < end_) {
            char c = *p_;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { ++p_; continue; }
            // Commentaires // tolérés dans nos fichiers de réglages.
            if (c == '/' && p_ + 1 < end_ && p_[1] == '/') {
                while (p_ < end_ && *p_ != '\n') ++p_;
                continue;
            }
            break;
        }
    }
    bool literal(const char* word, Json& out, Json::Type t, bool v) {
        size_t n = std::strlen(word);
        if (size_t(end_ - p_) < n || std::strncmp(p_, word, n) != 0) return fail("mot inconnu");
        p_ += n;
        out.type_ = t;
        out.bool_ = v;
        return true;
    }
    bool parseNumber(Json& out) {
        char buf[64];
        size_t n = 0;
        while (p_ < end_ && n < sizeof(buf) - 1) {
            char c = *p_;
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
                buf[n++] = c;
                ++p_;
            } else break;
        }
        if (n == 0) return fail("valeur attendue");
        buf[n] = 0;
        char* e = nullptr;
        out.number_ = std::strtod(buf, &e);
        if (e != buf + n) return fail("nombre invalide");
        out.type_ = Json::Type::Number;
        return true;
    }
    static void appendUtf8(std::string& s, unsigned cp) {
        if (cp < 0x80) s += char(cp);
        else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
        else { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
    }
    bool parseHex4(unsigned& v) {
        if (end_ - p_ < 4) return fail("\\u incomplet");
        v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = *p_++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= unsigned(c - '0');
            else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
            else return fail("\\u invalide");
        }
        return true;
    }
    bool parseString(std::string& s) {
        ++p_; // "
        while (p_ < end_) {
            char c = *p_++;
            if (c == '"') return true;
            if (c != '\\') { s += c; continue; }
            if (p_ >= end_) break;
            char esc = *p_++;
            switch (esc) {
                case '"': s += '"'; break;
                case '\\': s += '\\'; break;
                case '/': s += '/'; break;
                case 'b': s += '\b'; break;
                case 'f': s += '\f'; break;
                case 'n': s += '\n'; break;
                case 'r': s += '\r'; break;
                case 't': s += '\t'; break;
                case 'u': {
                    unsigned cp;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
                        p_ += 2;
                        unsigned lo;
                        if (!parseHex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    appendUtf8(s, cp);
                    break;
                }
                default: return fail("échappement inconnu");
            }
        }
        return fail("texte non fermé");
    }
    bool parseArray(Json& out, int depth) {
        ++p_;
        out.type_ = Json::Type::Array;
        skipWs();
        if (p_ < end_ && *p_ == ']') { ++p_; return true; }
        for (;;) {
            out.items_.emplace_back();
            if (!parseValue(out.items_.back(), depth + 1)) return false;
            skipWs();
            if (p_ >= end_) return fail("tableau non fermé");
            if (*p_ == ',') { ++p_; continue; }
            if (*p_ == ']') { ++p_; return true; }
            return fail("',' ou ']' attendu");
        }
    }
    bool parseObject(Json& out, int depth) {
        ++p_;
        out.type_ = Json::Type::Object;
        skipWs();
        if (p_ < end_ && *p_ == '}') { ++p_; return true; }
        for (;;) {
            skipWs();
            if (p_ >= end_ || *p_ != '"') return fail("clé attendue");
            out.keys_.emplace_back();
            if (!parseString(out.keys_.back())) return false;
            skipWs();
            if (p_ >= end_ || *p_ != ':') return fail("':' attendu");
            ++p_;
            out.items_.emplace_back();
            if (!parseValue(out.items_.back(), depth + 1)) return false;
            skipWs();
            if (p_ >= end_) return fail("objet non fermé");
            if (*p_ == ',') { ++p_; continue; }
            if (*p_ == '}') { ++p_; return true; }
            return fail("',' ou '}' attendu");
        }
    }
};

Json Json::parse(const char* text, size_t len, std::string* error) {
    Json out;
    JsonParser p(text, len);
    if (!p.parseValue(out, 0) || !p.finish()) {
        if (error) *error = p.error;
        return Json();
    }
    if (error) error->clear();
    return out;
}

Json Json::loadFile(const std::string& path, std::string* error) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        if (error) *error = "impossible d'ouvrir " + path;
        return Json();
    }
    std::string data;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) data.append(buf, n);
    std::fclose(f);
    std::string err;
    Json j = parse(data, &err);
    if (!err.empty() && error) *error = path + " : " + err;
    else if (error) error->clear();
    return j;
}

} // namespace mai
