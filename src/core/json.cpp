#include "json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace json {

static const Value kNull;

const Value& Value::operator[](size_t i) const {
    if (t_ != Type::Array || i >= a_.size()) return kNull;
    return a_[i];
}

void Value::push(Value v) {
    if (t_ != Type::Array) { *this = array(); }
    a_.push_back(std::move(v));
}

bool Value::has(const std::string& k) const {
    if (t_ != Type::Object) return false;
    for (auto& p : o_) if (p.first == k) return true;
    return false;
}

const Value& Value::operator[](const std::string& k) const {
    if (t_ != Type::Object) return kNull;
    for (auto& p : o_) if (p.first == k) return p.second;
    return kNull;
}

void Value::set(const std::string& k, Value v) {
    if (t_ != Type::Object) { *this = object(); }
    for (auto& p : o_) if (p.first == k) { p.second = std::move(v); return; }
    o_.emplace_back(k, std::move(v));
}

static void escapeTo(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
            else out += (char)c;
        }
    }
    out += '"';
}

void Value::dumpTo(std::string& out, bool pretty, int indent) const {
    auto nl = [&](int ind) { if (pretty) { out += '\n'; out.append(ind * 2, ' '); } };
    switch (t_) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += b_ ? "true" : "false"; break;
    case Type::Number: {
        char b[32];
        if (std::isfinite(n_) && n_ == std::floor(n_) && std::fabs(n_) < 1e15) std::snprintf(b, sizeof b, "%lld", (long long)n_);
        else std::snprintf(b, sizeof b, "%.6g", std::isfinite(n_) ? n_ : 0.0);
        out += b; break;
    }
    case Type::String: escapeTo(out, s_); break;
    case Type::Array: {
        if (a_.empty()) { out += "[]"; break; }
        // array di soli numeri su una riga
        bool flat = true;
        for (auto& v : a_) if (v.t_ == Type::Array || v.t_ == Type::Object) { flat = false; break; }
        out += '[';
        for (size_t i = 0; i < a_.size(); ++i) {
            if (i) out += flat ? ", " : ",";
            if (!flat) nl(indent + 1);
            a_[i].dumpTo(out, pretty, indent + 1);
        }
        if (!flat) nl(indent);
        out += ']';
        break;
    }
    case Type::Object: {
        if (o_.empty()) { out += "{}"; break; }
        out += '{';
        for (size_t i = 0; i < o_.size(); ++i) {
            if (i) out += ',';
            nl(indent + 1);
            escapeTo(out, o_[i].first);
            out += pretty ? ": " : ":";
            o_[i].second.dumpTo(out, pretty, indent + 1);
        }
        nl(indent);
        out += '}';
        break;
    }
    }
}

std::string Value::dump(bool pretty) const {
    std::string s;
    dumpTo(s, pretty, 0);
    return s;
}

// ---------------------------------------------------------------- parser
namespace {
struct Parser {
    const std::string& s;
    size_t p = 0;
    std::string err;

    void ws() {
        while (p < s.size()) {
            char c = s[p];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++p;
            else if (c == '/' && p + 1 < s.size() && s[p + 1] == '/') { // commenti // tollerati
                while (p < s.size() && s[p] != '\n') ++p;
            } else break;
        }
    }
    bool fail(const char* m) {
        if (err.empty()) {
            int line = 1;
            for (size_t i = 0; i < p && i < s.size(); ++i) if (s[i] == '\n') ++line;
            err = std::string(m) + " (riga " + std::to_string(line) + ")";
        }
        return false;
    }
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
        else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    }
    bool str(std::string& o) {
        if (s[p] != '"') return fail("atteso '\"'");
        ++p;
        while (p < s.size()) {
            char c = s[p++];
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= s.size()) break;
                char e = s[p++];
                switch (e) {
                case '"': o += '"'; break; case '\\': o += '\\'; break; case '/': o += '/'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break; case 'n': o += '\n'; break;
                case 'r': o += '\r'; break; case 't': o += '\t'; break;
                case 'u': {
                    if (p + 4 > s.size()) return fail("escape \\u incompleto");
                    unsigned cp = (unsigned)std::strtoul(s.substr(p, 4).c_str(), nullptr, 16);
                    p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= s.size() && s[p] == '\\' && s[p + 1] == 'u') {
                        unsigned lo = (unsigned)std::strtoul(s.substr(p + 2, 4).c_str(), nullptr, 16);
                        p += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(o, cp);
                    break;
                }
                default: return fail("escape non valido");
                }
            } else o += c;
        }
        return fail("stringa non chiusa");
    }
    bool val(Value& v, int depth) {
        if (depth > 64) return fail("annidamento eccessivo");
        ws();
        if (p >= s.size()) return fail("fine inattesa");
        char c = s[p];
        if (c == '{') {
            ++p; v = Value::object(); ws();
            if (p < s.size() && s[p] == '}') { ++p; return true; }
            for (;;) {
                ws();
                std::string k;
                if (p >= s.size() || !str(k)) return fail("chiave attesa");
                ws();
                if (p >= s.size() || s[p] != ':') return fail("atteso ':'");
                ++p;
                Value item;
                if (!val(item, depth + 1)) return false;
                v.set(k, std::move(item));
                ws();
                if (p < s.size() && s[p] == ',') { ++p; ws(); if (p < s.size() && s[p] == '}') { ++p; return true; } continue; }
                if (p < s.size() && s[p] == '}') { ++p; return true; }
                return fail("atteso ',' o '}'");
            }
        }
        if (c == '[') {
            ++p; v = Value::array(); ws();
            if (p < s.size() && s[p] == ']') { ++p; return true; }
            for (;;) {
                Value item;
                if (!val(item, depth + 1)) return false;
                v.push(std::move(item));
                ws();
                if (p < s.size() && s[p] == ',') { ++p; ws(); if (p < s.size() && s[p] == ']') { ++p; return true; } continue; }
                if (p < s.size() && s[p] == ']') { ++p; return true; }
                return fail("atteso ',' o ']'");
            }
        }
        if (c == '"') { std::string o; if (!str(o)) return false; v = Value(std::move(o)); return true; }
        if (s.compare(p, 4, "true") == 0) { p += 4; v = Value(true); return true; }
        if (s.compare(p, 5, "false") == 0) { p += 5; v = Value(false); return true; }
        if (s.compare(p, 4, "null") == 0) { p += 4; v = Value(); return true; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const char* b = s.c_str() + p;
            char* e = nullptr;
            double d = std::strtod(b, &e);
            if (e == b) return fail("numero non valido");
            p += (size_t)(e - b);
            v = Value(d);
            return true;
        }
        return fail("valore non valido");
    }
};
} // namespace

bool parse(const std::string& text, Value& out, std::string* err) {
    Parser ps{text, 0, {}};
    Value v;
    if (!ps.val(v, 0)) { if (err) *err = ps.err; return false; }
    ps.ws();
    if (ps.p != text.size()) { ps.fail("testo in eccesso dopo il JSON"); if (err) *err = ps.err; return false; }
    out = std::move(v);
    return true;
}

bool loadFile(const std::string& path, Value& out, std::string* err) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    if (!f) { if (err) *err = "impossibile aprire " + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string t = ss.str();
    if (t.size() >= 3 && (unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) t.erase(0, 3);
    return parse(t, out, err);
}

bool saveFile(const std::string& path, const Value& v, std::string* err) {
    namespace fs = std::filesystem;
    fs::path dst = fs::u8path(path);
    fs::path tmp = fs::u8path(path + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) { if (err) *err = "impossibile scrivere " + path; return false; }
        f << v.dump(true) << '\n';
        if (!f) { if (err) *err = "errore di scrittura su " + path; return false; }
    }
    std::error_code ec;
    fs::rename(tmp, dst, ec);
    if (ec) { if (err) *err = "impossibile salvare " + path + ": " + ec.message(); return false; }
    return true;
}

} // namespace json
