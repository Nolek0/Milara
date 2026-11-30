// Milara — petit lecteur JSON pour les réglages de l'IA (assets/ai/*.json).
// Utilisé seulement au chargement : il alloue, mais jamais pendant la boucle de jeu.
// Sans exceptions : en cas d'erreur, ok() est faux et error() explique où.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mai {

class Json {
public:
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };

    Json() = default;
    static Json parse(const char* text, size_t len, std::string* error = nullptr);
    static Json parse(const std::string& s, std::string* error = nullptr) { return parse(s.data(), s.size(), error); }
    static Json loadFile(const std::string& path, std::string* error = nullptr);

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }
    bool isBool() const { return type_ == Type::Bool; }

    double num(double fallback = 0) const { return type_ == Type::Number ? number_ : (type_ == Type::Bool ? (bool_ ? 1 : 0) : fallback); }
    float f(float fallback = 0) const { return float(num(fallback)); }
    int i(int fallback = 0) const { return int(num(fallback)); }
    bool b(bool fallback = false) const { return type_ == Type::Bool ? bool_ : (type_ == Type::Number ? number_ != 0 : fallback); }
    const std::string& str() const { return string_; }

    size_t size() const { return items_.size(); }
    const Json& operator[](size_t idx) const { return idx < items_.size() ? items_[idx] : null(); }
    const Json& operator[](const char* key) const;
    bool has(const char* key) const;
    const std::string& keyAt(size_t idx) const { return keys_[idx]; }
    const std::vector<Json>& items() const { return items_; }

    // Raccourcis avec valeur par défaut.
    float getF(const char* key, float fallback) const { const Json& j = (*this)[key]; return j.isNumber() ? j.f() : fallback; }
    int getI(const char* key, int fallback) const { const Json& j = (*this)[key]; return j.isNumber() ? j.i() : fallback; }
    bool getB(const char* key, bool fallback) const { const Json& j = (*this)[key]; return j.isBool() ? j.b() : fallback; }
    std::string getS(const char* key, const char* fallback) const { const Json& j = (*this)[key]; return j.isString() ? j.str() : std::string(fallback); }

    static const Json& null();

private:
    friend class JsonParser;
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    std::vector<std::string> keys_;
    std::vector<Json> items_;
};

} // namespace mai
