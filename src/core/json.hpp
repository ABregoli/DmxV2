// Mini JSON (nessuna dipendenza esterna) - sufficiente per show e profili.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : t_(Type::Bool), b_(b) {}
    Value(int n) : t_(Type::Number), n_(n) {}
    Value(double n) : t_(Type::Number), n_(n) {}
    Value(const char* s) : t_(Type::String), s_(s) {}
    Value(std::string s) : t_(Type::String), s_(std::move(s)) {}

    static Value array() { Value v; v.t_ = Type::Array; return v; }
    static Value object() { Value v; v.t_ = Type::Object; return v; }

    Type type() const { return t_; }
    bool isNull() const { return t_ == Type::Null; }
    bool isBool() const { return t_ == Type::Bool; }
    bool isNumber() const { return t_ == Type::Number; }
    bool isString() const { return t_ == Type::String; }
    bool isArray() const { return t_ == Type::Array; }
    bool isObject() const { return t_ == Type::Object; }

    bool asBool(bool def = false) const { return t_ == Type::Bool ? b_ : def; }
    double asNumber(double def = 0) const { return t_ == Type::Number ? n_ : def; }
    int asInt(int def = 0) const { return t_ == Type::Number ? (int)(n_ < 0 ? n_ - 0.5 : n_ + 0.5) : def; }
    const std::string& asString() const { static const std::string e; return t_ == Type::String ? s_ : e; }
    std::string asString(const std::string& def) const { return t_ == Type::String ? s_ : def; }

    // Array
    size_t size() const { return t_ == Type::Array ? a_.size() : (t_ == Type::Object ? o_.size() : 0); }
    const Value& operator[](size_t i) const;
    void push(Value v);
    const std::vector<Value>& items() const { return a_; }

    // Object (ordine di inserimento conservato)
    bool has(const std::string& k) const;
    const Value& operator[](const std::string& k) const;
    const Value& operator[](const char* k) const { return (*this)[std::string(k)]; }
    void set(const std::string& k, Value v);
    const std::vector<std::pair<std::string, Value>>& members() const { return o_; }

    std::string dump(bool pretty = true) const;

private:
    void dumpTo(std::string& out, bool pretty, int indent) const;
    Type t_ = Type::Null;
    bool b_ = false;
    double n_ = 0;
    std::string s_;
    std::vector<Value> a_;
    std::vector<std::pair<std::string, Value>> o_;
};

// Ritorna false e riempie err in caso di errore di sintassi.
bool parse(const std::string& text, Value& out, std::string* err = nullptr);

bool loadFile(const std::string& path, Value& out, std::string* err = nullptr);
bool saveFile(const std::string& path, const Value& v, std::string* err = nullptr);

} // namespace json
