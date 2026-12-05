#include "show.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

struct ChName { ChType t; const char* n; };
const ChName kChNames[] = {
    {ChType::Dimmer, "dimmer"}, {ChType::Red, "red"}, {ChType::Green, "green"}, {ChType::Blue, "blue"},
    {ChType::White, "white"}, {ChType::Amber, "amber"}, {ChType::UV, "uv"}, {ChType::Strobe, "strobe"},
    {ChType::Function, "function"}, {ChType::Speed, "speed"}, {ChType::Fixed, "fixed"},
};

uint8_t clamp8(double v) {
    if (v <= 0) return 0;
    if (v >= 255) return 255;
    return (uint8_t)std::lround(v);
}

ChannelDef ch(ChType t, const char* label, uint8_t v = 0) { return ChannelDef{t, v, label}; }

Look rgbw(double r, double g, double b, double w = 0, double i = 255) {
    Look l; l.r = r; l.g = g; l.b = b; l.w = w; l.i = i; return l;
}

Look hsv(double h, double s, double v) {
    h = std::fmod(h, 360.0); if (h < 0) h += 360;
    double c = v * s, x = c * (1 - std::fabs(std::fmod(h / 60.0, 2) - 1)), m = v - c;
    double r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    return rgbw((r + m) * 255, (g + m) * 255, (b + m) * 255);
}

const char* kPresetNames[] = {"Spento", "Bianco", "Bianco caldo", "Rosso", "Verde", "Blu", "Ambra", "Viola", "Arcobaleno"};

json::Value lookToJson(const Look& l) {
    json::Value o = json::Value::object();
    o.set("r", (int)std::lround(l.r)); o.set("g", (int)std::lround(l.g)); o.set("b", (int)std::lround(l.b));
    o.set("w", (int)std::lround(l.w)); o.set("i", (int)std::lround(l.i));
    if (l.strobe) o.set("strobe", l.strobe);
    if (l.fx) o.set("fx", l.fx);
    if (l.speed) o.set("speed", l.speed);
    return o;
}

Look lookFromJson(const json::Value& o) {
    auto c = [](double v) { return std::clamp(v, 0.0, 255.0); };
    Look l = rgbw(c(o["r"].asNumber()), c(o["g"].asNumber()), c(o["b"].asNumber()), c(o["w"].asNumber()), c(o["i"].asNumber(255)));
    l.strobe = std::clamp(o["strobe"].asInt(0), 0, 255);
    l.fx = std::clamp(o["fx"].asInt(0), 0, 255);
    l.speed = std::clamp(o["speed"].asInt(0), 0, 255);
    return l;
}

// Tabella generica del canale funzione dei PAR RGBW cinesi a 8 canali (molto diffusa).
// I valori esatti cambiano da modello a modello: si correggono in profiles.json.
std::vector<FxRange> genericFunctions() {
    return {{"Nessuna (controllo DMX)", 0, 50},  {"Colore statico (scelto con Velocità)", 51, 100},
            {"Salto colori", 101, 150},          {"Pulsazione colori", 151, 200},
            {"Sfumatura colori", 201, 250},      {"Attivazione audio", 251, 255}};
}

} // namespace

const char* chTypeName(ChType t) {
    for (auto& c : kChNames) if (c.t == t) return c.n;
    return "fixed";
}

bool chTypeFromName(const std::string& s, ChType& t) {
    for (auto& c : kChNames) if (s == c.n) { t = c.t; return true; }
    return false;
}

bool Profile::has(ChType t) const {
    for (auto& c : channels) if (c.type == t) return true;
    return false;
}

Look Look::lerp(const Look& a, const Look& b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    Look o;
    o.r = a.r + (b.r - a.r) * t; o.g = a.g + (b.g - a.g) * t; o.b = a.b + (b.b - a.b) * t;
    o.w = a.w + (b.w - a.w) * t; o.i = a.i + (b.i - a.i) * t;
    o.strobe = b.strobe; o.fx = b.fx; o.speed = b.speed;
    return o;
}

Look Fixture::current(double now) const {
    if (now >= t1 || t1 <= t0) return to;
    return Look::lerp(from, to, (now - t0) / (t1 - t0));
}

double Show::now() {
    using namespace std::chrono;
    static const auto t0 = steady_clock::now();
    return duration<double>(steady_clock::now() - t0).count();
}

Show::Show() {
    overrides_.fill(-1);
    auto add = [this](Profile p) { profileOrder_.push_back(p.key); profiles_[p.key] = std::move(p); };
    add({"dim1", "Dimmer (1 can.)", {ch(ChType::Dimmer, "Dimmer")}, {}});
    add({"rgb3", "RGB (3 can.)", {ch(ChType::Red, "R"), ch(ChType::Green, "G"), ch(ChType::Blue, "B")}, {}});
    add({"rgbw4", "RGBW (4 can.)", {ch(ChType::Red, "R"), ch(ChType::Green, "G"), ch(ChType::Blue, "B"), ch(ChType::White, "W")}, {}});
    add({"drgb4", "Dim+RGB (4 can.)", {ch(ChType::Dimmer, "Dim"), ch(ChType::Red, "R"), ch(ChType::Green, "G"), ch(ChType::Blue, "B")}, {}});
    add({"drgbw5", "Dim+RGBW (5 can.)", {ch(ChType::Dimmer, "Dim"), ch(ChType::Red, "R"), ch(ChType::Green, "G"), ch(ChType::Blue, "B"), ch(ChType::White, "W")}, {}});
    add({"par7", "PAR 7 can. (Dim RGBW Strobo Funzione)", {ch(ChType::Dimmer, "Dim"), ch(ChType::Red, "R"), ch(ChType::Green, "G"),
         ch(ChType::Blue, "B"), ch(ChType::White, "W"), ch(ChType::Strobe, "Strobo"), ch(ChType::Function, "Funzione")},
         genericFunctions()});
    add({"par8", "PAR 8 can. (Dim RGBW Strobo Funzione Velocità)", {ch(ChType::Dimmer, "Dim"), ch(ChType::Red, "R"), ch(ChType::Green, "G"),
         ch(ChType::Blue, "B"), ch(ChType::White, "W"), ch(ChType::Strobe, "Strobo"), ch(ChType::Function, "Funzione"),
         ch(ChType::Speed, "Velocità")}, genericFunctions()});
    add({"rgbwau6", "RGBWA+UV (6 can.)", {ch(ChType::Red, "R"), ch(ChType::Green, "G"), ch(ChType::Blue, "B"),
         ch(ChType::White, "W"), ch(ChType::Amber, "A"), ch(ChType::UV, "UV")}, {}});
    add({"drgbwau7", "Dim+RGBWA+UV (7 can.)", {ch(ChType::Dimmer, "Dim"), ch(ChType::Red, "R"), ch(ChType::Green, "G"), ch(ChType::Blue, "B"),
         ch(ChType::White, "W"), ch(ChType::Amber, "A"), ch(ChType::UV, "UV")}, {}});
}

// ------------------------------------------------------------------ profili
std::vector<Profile> Show::profiles() const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    std::vector<Profile> v;
    for (auto& k : profileOrder_) v.push_back(profiles_.at(k));
    return v;
}

bool Show::findProfile(const std::string& key, Profile& out) const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    auto it = profiles_.find(key);
    if (it == profiles_.end()) return false;
    out = it->second;
    return true;
}

int Show::loadProfilesFile(const std::string& path, std::string* err) {
    json::Value root;
    if (!json::loadFile(path, root, err)) return -1;
    const json::Value& arr = root.isArray() ? root : root["profiles"];
    if (!arr.isArray()) { if (err) *err = "attesa una lista di profili"; return -1; }
    std::lock_guard<std::recursive_mutex> lk(m_);
    int n = 0;
    for (auto& p : arr.items()) {
        Profile pr;
        pr.key = p["key"].asString();
        pr.label = p["label"].asString(pr.key);
        if (pr.key.empty()) continue;
        bool ok = true;
        for (auto& c : p["channels"].items()) {
            ChannelDef d;
            std::string type = c.isString() ? c.asString() : c["type"].asString();
            if (!chTypeFromName(type, d.type)) { if (err) *err = "tipo canale sconosciuto '" + type + "' nel profilo " + pr.key; ok = false; break; }
            d.value = (uint8_t)std::clamp(c["value"].asInt(0), 0, 255);
            d.label = c.isString() ? type : c["label"].asString(type);
            pr.channels.push_back(d);
        }
        for (auto& fr : p["functions"].items()) {
            FxRange r;
            r.label = fr["label"].asString();
            r.from = std::clamp(fr["from"].asInt(0), 0, 255);
            r.to = std::clamp(fr["to"].asInt(r.from), r.from, 255);
            if (!r.label.empty()) pr.functions.push_back(r);
        }
        if (pr.functions.empty() && pr.has(ChType::Function)) pr.functions = genericFunctions();
        if (!ok || pr.channels.empty() || pr.channels.size() > 64) continue;
        if (!profiles_.count(pr.key)) profileOrder_.push_back(pr.key);
        profiles_[pr.key] = pr;
        ++n;
    }
    touch();
    return n;
}

int Show::footprintOf(const std::string& profile) const {
    auto it = profiles_.find(profile);
    return it == profiles_.end() ? 0 : it->second.footprint();
}

// ------------------------------------------------------------------ nodi
std::vector<Fixture> Show::fixtures() const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    return fixtures_;
}

int Show::overlapLocked(int id, int addr, int fp) const {
    for (auto& f : fixtures_) {
        if (f.id == id) continue;
        int ofp = footprintOf(f.profile);
        if (addr < f.addr + ofp && f.addr < addr + fp) return f.id;
    }
    return 0;
}

int Show::nextFreeAddress(int fp) const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    for (int a = 1; a + fp - 1 <= 512; ++a)
        if (!overlapLocked(0, a, fp)) return a;
    return 1;
}

int Show::addFixture(const std::string& name, int addr, const std::string& profile, bool force, std::string& err) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    int fp = footprintOf(profile);
    if (!fp) { err = "profilo sconosciuto: " + profile; return 0; }
    if (addr < 1 || addr + fp - 1 > 512) { err = "indirizzo fuori dall'universo (1-" + std::to_string(513 - fp) + ")"; return 0; }
    if (!force) {
        if (int o = overlapLocked(0, addr, fp)) { err = "canali sovrapposti con il nodo " + std::to_string(o); return 0; }
    }
    Fixture f;
    f.id = nextId_++;
    f.name = name.empty() ? "PAR " + std::to_string(f.id) : name;
    f.addr = addr;
    f.profile = profile;
    f.from = f.to = rgbw(0, 0, 0, 0, 0);
    fixtures_.push_back(f);
    ensurePresetsLocked();
    // il nuovo nodo entra negli scenari esistenti
    Profile pr = profiles_[profile];
    int idx = (int)fixtures_.size() - 1;
    for (auto& s : scenes_) {
        if (s.looks.count(f.id)) continue;
        s.looks[f.id] = rgbw(0, 0, 0, 0, 0);
        for (int k = 0; k < 9; ++k) if (s.name == kPresetNames[k]) {
            // ricalcola solo questo nodo come farebbe createPresets
            bool w = pr.has(ChType::White);
            switch (k) {
            case 1: s.looks[f.id] = w ? rgbw(0, 0, 0, 255) : rgbw(255, 255, 255); break;
            case 2: s.looks[f.id] = w ? rgbw(200, 90, 0, 255) : rgbw(255, 170, 80); break;
            case 3: s.looks[f.id] = rgbw(255, 0, 0); break;
            case 4: s.looks[f.id] = rgbw(0, 255, 0); break;
            case 5: s.looks[f.id] = rgbw(0, 0, 255); break;
            case 6: s.looks[f.id] = rgbw(255, 110, 0); break;
            case 7: s.looks[f.id] = rgbw(150, 0, 255); break;
            case 8: s.looks[f.id] = hsv(idx * 360.0 / std::max<size_t>(1, fixtures_.size()), 1, 1); break;
            default: break;
            }
        }
    }
    touch();
    return f.id;
}

bool Show::updateFixture(int id, const std::string& name, int addr, const std::string& profile, bool force, std::string& err) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    auto it = std::find_if(fixtures_.begin(), fixtures_.end(), [&](const Fixture& f) { return f.id == id; });
    if (it == fixtures_.end()) { err = "nodo inesistente"; return false; }
    int fp = footprintOf(profile);
    if (!fp) { err = "profilo sconosciuto: " + profile; return false; }
    if (addr < 1 || addr + fp - 1 > 512) { err = "indirizzo fuori dall'universo (1-" + std::to_string(513 - fp) + ")"; return false; }
    if (!force) {
        if (int o = overlapLocked(id, addr, fp)) { err = "canali sovrapposti con il nodo " + std::to_string(o); return false; }
    }
    if (!name.empty()) it->name = name;
    it->addr = addr;
    it->profile = profile;
    touch();
    return true;
}

bool Show::removeFixture(int id) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    auto it = std::find_if(fixtures_.begin(), fixtures_.end(), [&](const Fixture& f) { return f.id == id; });
    if (it == fixtures_.end()) return false;
    fixtures_.erase(it);
    for (auto& s : scenes_) s.looks.erase(id);
    for (auto& cl : cueLists_) for (auto& c : cl.cues) c.looks.erase(id);
    identifyUntil_.erase(id);
    touch();
    return true;
}

int Show::reassign(const std::vector<int>& ids, const std::string& profile, int start, std::string& err) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    int fp = footprintOf(profile);
    if (!fp) { err = "profilo sconosciuto: " + profile; return 0; }
    int n = 0;
    for (auto& f : fixtures_) if (ids.empty() || std::find(ids.begin(), ids.end(), f.id) != ids.end()) ++n;
    if (n == 0) { err = "nessun nodo"; return 0; }
    if (start < 1 || start + n * fp - 1 > 512) { err = "non c'è spazio: servono " + std::to_string(n * fp) + " canali da " + std::to_string(start); return 0; }
    int a = start;
    for (auto& f : fixtures_) {
        if (!ids.empty() && std::find(ids.begin(), ids.end(), f.id) == ids.end()) continue;
        f.profile = profile;
        f.addr = a;
        a += fp;
    }
    touch();
    return a - 1;
}

void Show::identify(int id, double seconds) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    identifyUntil_[id] = now() + seconds;
}

// ------------------------------------------------------------------ colore
void Show::set(const std::vector<int>& ids, const SetArgs& a) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    double t = now();
    for (auto& f : fixtures_) {
        if (!ids.empty() && std::find(ids.begin(), ids.end(), f.id) == ids.end()) continue;
        Look cur = f.current(t);
        Look tgt = f.to;
        if (a.hasR) tgt.r = std::clamp(a.r, 0.0, 255.0);
        if (a.hasG) tgt.g = std::clamp(a.g, 0.0, 255.0);
        if (a.hasB) tgt.b = std::clamp(a.b, 0.0, 255.0);
        if (a.hasW) tgt.w = std::clamp(a.w, 0.0, 255.0);
        if (a.hasI) tgt.i = std::clamp(a.i, 0.0, 255.0);
        if (a.hasStrobe) tgt.strobe = std::clamp(a.strobe, 0, 255);
        if (a.hasFx) tgt.fx = std::clamp(a.fx, 0, 255);
        if (a.hasSpeed) tgt.speed = std::clamp(a.speed, 0, 255);
        f.from = cur;
        f.to = tgt;
        f.t0 = t;
        f.t1 = t + std::max(0, a.fadeMs) / 1000.0;
    }
    active_.clear();
    touch();
}

bool Show::targetLook(int id, Look& out) const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    for (auto& f : fixtures_) if (f.id == id) { out = f.to; return true; }
    return false;
}

void Show::setMaster(int v) { std::lock_guard<std::recursive_mutex> lk(m_); master_ = std::clamp(v, 0, 255); touch(); }
int Show::master() const { std::lock_guard<std::recursive_mutex> lk(m_); return master_; }
void Show::setBlackout(bool on) { std::lock_guard<std::recursive_mutex> lk(m_); blackout_ = on; touch(); }
bool Show::blackout() const { std::lock_guard<std::recursive_mutex> lk(m_); return blackout_; }

void Show::setOverride(int c, int v) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (c < 1 || c > 512) return;
    overrides_[c - 1] = v < 0 ? -1 : std::min(v, 255);
}
int Show::override_(int c) const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    return (c < 1 || c > 512) ? -1 : overrides_[c - 1];
}
void Show::clearOverrides() { std::lock_guard<std::recursive_mutex> lk(m_); overrides_.fill(-1); }

// ------------------------------------------------------------------ scenari
std::vector<Scene> Show::scenes() const { std::lock_guard<std::recursive_mutex> lk(m_); return scenes_; }
std::string Show::activeScene() const { std::lock_guard<std::recursive_mutex> lk(m_); return active_; }

bool Show::saveScene(const std::string& name, int fadeMs, const std::vector<int>& ids, std::string& err) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (name.empty()) { err = "nome scenario vuoto"; return false; }
    if (fixtures_.empty()) { err = "nessun nodo da salvare"; return false; }
    Scene s;
    s.name = name;
    s.fadeMs = std::max(0, fadeMs);
    for (auto& f : fixtures_)
        if (ids.empty() || std::find(ids.begin(), ids.end(), f.id) != ids.end()) s.looks[f.id] = f.to;
    auto it = std::find_if(scenes_.begin(), scenes_.end(), [&](const Scene& x) { return x.name == name; });
    if (it != scenes_.end()) *it = s; else scenes_.push_back(s);
    active_ = name;
    touch();
    return true;
}

bool Show::recallScene(const std::string& name, int fadeOverride) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    auto it = std::find_if(scenes_.begin(), scenes_.end(), [&](const Scene& x) { return x.name == name; });
    if (it == scenes_.end()) return false;
    double t = now();
    int fade = fadeOverride >= 0 ? fadeOverride : it->fadeMs;
    for (auto& f : fixtures_) {
        auto l = it->looks.find(f.id);
        if (l == it->looks.end()) continue;
        f.from = f.current(t);
        f.to = l->second;
        f.t0 = t;
        f.t1 = t + fade / 1000.0;
    }
    blackout_ = false;
    active_ = name;
    touch();
    return true;
}

bool Show::deleteScene(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    auto it = std::find_if(scenes_.begin(), scenes_.end(), [&](const Scene& x) { return x.name == name; });
    if (it == scenes_.end()) return false;
    scenes_.erase(it);
    if (active_ == name) active_.clear();
    touch();
    return true;
}

void Show::ensurePresetsLocked() {
    if (scenes_.empty() && !fixtures_.empty()) createPresetsLocked();
}

void Show::createPresetsLocked() {
    for (int k = 0; k < 9; ++k) {
        Scene s;
        s.name = kPresetNames[k];
        s.fadeMs = 1000;
        for (size_t n = 0; n < fixtures_.size(); ++n) {
            auto& f = fixtures_[n];
            bool w = profiles_[f.profile].has(ChType::White);
            Look l;
            switch (k) {
            case 0: l = rgbw(0, 0, 0, 0, 0); break;
            case 1: l = w ? rgbw(0, 0, 0, 255) : rgbw(255, 255, 255); break;
            case 2: l = w ? rgbw(200, 90, 0, 255) : rgbw(255, 170, 80); break;
            case 3: l = rgbw(255, 0, 0); break;
            case 4: l = rgbw(0, 255, 0); break;
            case 5: l = rgbw(0, 0, 255); break;
            case 6: l = rgbw(255, 110, 0); break;
            case 7: l = rgbw(150, 0, 255); break;
            case 8: l = hsv(n * 360.0 / fixtures_.size(), 1, 1); break;
            }
            s.looks[f.id] = l;
        }
        auto it = std::find_if(scenes_.begin(), scenes_.end(), [&](const Scene& x) { return x.name == s.name; });
        if (it != scenes_.end()) *it = s; else scenes_.push_back(s);
    }
}

void Show::resetPresets() {
    std::lock_guard<std::recursive_mutex> lk(m_);
    createPresetsLocked();
    touch();
}

// ------------------------------------------------------------------ rendering
void Show::render(std::array<uint8_t, 512>& u) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    u.fill(0);
    double t = now();
    tickLocked(t);
    for (auto& f : fixtures_) {
        auto pit = profiles_.find(f.profile);
        if (pit == profiles_.end()) continue;
        const Profile& p = pit->second;
        Look l = f.current(t);

        auto idf = identifyUntil_.find(f.id);
        if (idf != identifyUntil_.end()) {
            if (t < idf->second) {
                bool on = std::fmod(t, 0.5) < 0.25; // lampeggio 2 Hz bianco pieno
                l = on ? rgbw(255, 255, 255, 255, 255) : rgbw(0, 0, 0, 0, 0);
            }
        }

        const bool identifying = idf != identifyUntil_.end() && t < idf->second;
        double inten = l.i * (identifying ? 255 : master_) / 255.0;
        bool hasDim = p.has(ChType::Dimmer);
        double k = hasDim ? 1.0 : inten / 255.0;
        double r = l.r, g = l.g, b = l.b, w = l.w;
        if (!p.has(ChType::White)) { r = std::min(255.0, r + w); g = std::min(255.0, g + w); b = std::min(255.0, b + w); w = 0; }

        for (int c = 0; c < p.footprint(); ++c) {
            int ch = f.addr - 1 + c;
            if (ch < 0 || ch >= 512) break;
            const ChannelDef& d = p.channels[c];
            double v = 0;
            switch (d.type) {
            case ChType::Dimmer: v = inten; break;
            case ChType::Red: v = r * k; break;
            case ChType::Green: v = g * k; break;
            case ChType::Blue: v = b * k; break;
            case ChType::White: v = w * k; break;
            case ChType::Amber: v = 0; break;
            case ChType::UV: v = 0; break;
            case ChType::Strobe: v = identifying ? 0 : l.strobe; break;
            case ChType::Function: v = identifying ? 0 : l.fx; break;
            case ChType::Speed: v = l.speed; break;
            case ChType::Fixed: v = d.value; break;
            }
            u[ch] = clamp8(v);
        }
    }
    // pulizia identificazioni scadute
    for (auto it = identifyUntil_.begin(); it != identifyUntil_.end();)
        it = (t >= it->second) ? identifyUntil_.erase(it) : std::next(it);

    for (int c = 0; c < 512; ++c) if (overrides_[c] >= 0) u[c] = (uint8_t)overrides_[c];
    if (blackout_) u.fill(0);
}

// ------------------------------------------------------------------ persistenza
uint64_t Show::revision() const { std::lock_guard<std::recursive_mutex> lk(m_); return rev_; }

json::Value Show::toJson() const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    json::Value root = json::Value::object();
    root.set("app", "DmxV2");
    root.set("version", 1);
    root.set("master", master_);
    json::Value fx = json::Value::array();
    for (auto& f : fixtures_) {
        json::Value o = json::Value::object();
        o.set("id", f.id); o.set("name", f.name); o.set("addr", f.addr); o.set("profile", f.profile);
        o.set("look", lookToJson(f.to));
        fx.push(o);
    }
    root.set("fixtures", fx);
    json::Value sc = json::Value::array();
    for (auto& s : scenes_) {
        json::Value o = json::Value::object();
        o.set("name", s.name); o.set("fade", s.fadeMs);
        json::Value looks = json::Value::array();
        for (auto& kv : s.looks) { json::Value l = lookToJson(kv.second); l.set("id", kv.first); looks.push(l); }
        o.set("looks", looks);
        sc.push(o);
    }
    root.set("scenes", sc);
    json::Value cls = json::Value::array();
    for (auto& cl : cueLists_) {
        json::Value o = json::Value::object();
        o.set("name", cl.name);
        o.set("loop", cl.loop);
        json::Value cues = json::Value::array();
        for (auto& c : cl.cues) {
            json::Value q = json::Value::object();
            q.set("name", c.name); q.set("fade", c.fadeMs);
            q.set("trigger", c.autoNext ? "auto" : "go"); q.set("wait", c.waitMs);
            json::Value looks = json::Value::array();
            for (auto& kv : c.looks) { json::Value l = lookToJson(kv.second); l.set("id", kv.first); looks.push(l); }
            q.set("looks", looks);
            cues.push(q);
        }
        o.set("cues", cues);
        cls.push(o);
    }
    root.set("cuelists", cls);
    return root;
}

void Show::clear() {
    std::lock_guard<std::recursive_mutex> lk(m_);
    fixtures_.clear(); scenes_.clear(); identifyUntil_.clear(); overrides_.fill(-1);
    nextId_ = 1; master_ = 255; blackout_ = false; active_.clear();
    cueLists_.clear();
    pbRunning_ = pbPaused_ = pbFinished_ = false; pbList_ = pbCue_ = -1;
    touch();
}

bool Show::fromJson(const json::Value& root, std::string& err) {
    if (!root.isObject() || !root["fixtures"].isArray()) { err = "file show non valido (manca 'fixtures')"; return false; }
    std::lock_guard<std::recursive_mutex> lk(m_);
    std::vector<Fixture> fx;
    int maxId = 0;
    for (auto& o : root["fixtures"].items()) {
        Fixture f;
        f.id = o["id"].asInt();
        f.name = o["name"].asString();
        f.addr = o["addr"].asInt(1);
        f.profile = o["profile"].asString();
        if (f.id <= 0 || !profiles_.count(f.profile)) {
            err = "nodo '" + f.name + "': profilo sconosciuto '" + f.profile + "'";
            return false;
        }
        f.from = f.to = lookFromJson(o["look"]);
        maxId = std::max(maxId, f.id);
        fx.push_back(f);
    }
    std::vector<Scene> sc;
    for (auto& o : root["scenes"].items()) {
        Scene s;
        s.name = o["name"].asString();
        s.fadeMs = std::max(0, o["fade"].asInt(1000));
        for (auto& l : o["looks"].items()) s.looks[l["id"].asInt()] = lookFromJson(l);
        if (!s.name.empty()) sc.push_back(s);
    }
    std::vector<CueList> cls;
    for (auto& o : root["cuelists"].items()) {
        CueList cl;
        cl.name = o["name"].asString();
        cl.loop = o["loop"].asBool(false);
        for (auto& q : o["cues"].items()) {
            Cue c;
            c.name = q["name"].asString();
            c.fadeMs = std::max(0, q["fade"].asInt(1000));
            c.autoNext = q["trigger"].asString("go") == "auto";
            c.waitMs = std::max(0, q["wait"].asInt(5000));
            for (auto& l : q["looks"].items()) c.looks[l["id"].asInt()] = lookFromJson(l);
            cl.cues.push_back(c);
        }
        if (!cl.name.empty()) cls.push_back(cl);
    }
    fixtures_ = fx;
    scenes_ = sc;
    cueLists_ = cls;
    pbRunning_ = pbPaused_ = pbFinished_ = false; pbList_ = pbCue_ = -1;
    nextId_ = maxId + 1;
    master_ = std::clamp(root["master"].asInt(255), 0, 255);
    blackout_ = false;
    active_.clear();
    identifyUntil_.clear();
    overrides_.fill(-1);
    touch();
    return true;
}

// ------------------------------------------------------------------ scaletta
std::vector<CueList> Show::cueLists() const { std::lock_guard<std::recursive_mutex> lk(m_); return cueLists_; }

bool Show::validCueLocked(int li, int ci) const {
    return li >= 0 && li < (int)cueLists_.size() && ci >= 0 && ci < (int)cueLists_[li].cues.size();
}

int Show::addCueList(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    CueList cl;
    cl.name = name.empty() ? "Scaletta " + std::to_string(cueLists_.size() + 1) : name;
    cueLists_.push_back(cl);
    touch();
    return (int)cueLists_.size() - 1;
}

bool Show::renameCueList(int li, const std::string& name) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (li < 0 || li >= (int)cueLists_.size() || name.empty()) return false;
    cueLists_[li].name = name;
    touch();
    return true;
}

bool Show::deleteCueList(int li) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (li < 0 || li >= (int)cueLists_.size()) return false;
    if (pbList_ == li) { pbRunning_ = pbPaused_ = pbFinished_ = false; pbList_ = pbCue_ = -1; }
    else if (pbList_ > li) --pbList_;
    cueLists_.erase(cueLists_.begin() + li);
    touch();
    return true;
}

bool Show::setCueListLoop(int li, bool loop) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (li < 0 || li >= (int)cueLists_.size()) return false;
    cueLists_[li].loop = loop;
    touch();
    return true;
}

static int insertCue(std::vector<Cue>& v, int after, Cue c) {
    int pos = (after < 0 || after >= (int)v.size()) ? (int)v.size() : after + 1;
    v.insert(v.begin() + pos, std::move(c));
    return pos;
}

int Show::addCueFromCurrent(int li, int after, const std::string& name, int fadeMs, bool autoNext, int waitMs) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (li < 0 || li >= (int)cueLists_.size()) return -1;
    Cue c;
    c.name = name.empty() ? "Passo " + std::to_string(cueLists_[li].cues.size() + 1) : name;
    c.fadeMs = std::max(0, fadeMs);
    c.autoNext = autoNext;
    c.waitMs = std::max(0, waitMs);
    for (auto& f : fixtures_) c.looks[f.id] = f.to;
    int pos = insertCue(cueLists_[li].cues, after, c);
    if (pbList_ == li && pbCue_ >= pos) ++pbCue_;
    touch();
    return pos;
}

int Show::addCueFromScene(int li, int after, const std::string& scene, bool autoNext, int waitMs) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (li < 0 || li >= (int)cueLists_.size()) return -1;
    auto it = std::find_if(scenes_.begin(), scenes_.end(), [&](const Scene& x) { return x.name == scene; });
    if (it == scenes_.end()) return -1;
    Cue c;
    c.name = it->name;
    c.fadeMs = it->fadeMs;
    c.autoNext = autoNext;
    c.waitMs = std::max(0, waitMs);
    c.looks = it->looks;
    int pos = insertCue(cueLists_[li].cues, after, c);
    if (pbList_ == li && pbCue_ >= pos) ++pbCue_;
    touch();
    return pos;
}

bool Show::updateCueInfo(int li, int ci, const std::string& name, int fadeMs, bool autoNext, int waitMs) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!validCueLocked(li, ci)) return false;
    Cue& c = cueLists_[li].cues[ci];
    if (!name.empty()) c.name = name;
    c.fadeMs = std::max(0, fadeMs);
    c.autoNext = autoNext;
    c.waitMs = std::max(0, waitMs);
    touch();
    return true;
}

bool Show::recaptureCue(int li, int ci) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!validCueLocked(li, ci)) return false;
    Cue& c = cueLists_[li].cues[ci];
    c.looks.clear();
    for (auto& f : fixtures_) c.looks[f.id] = f.to;
    touch();
    return true;
}

bool Show::deleteCue(int li, int ci) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!validCueLocked(li, ci)) return false;
    auto& v = cueLists_[li].cues;
    v.erase(v.begin() + ci);
    if (pbList_ == li) {
        if (v.empty()) { pbRunning_ = pbPaused_ = pbFinished_ = false; pbCue_ = -1; pbList_ = -1; }
        else if (pbCue_ > ci) --pbCue_;
        else if (pbCue_ == ci) pbCue_ = std::min(ci, (int)v.size() - 1);
    }
    touch();
    return true;
}

int Show::moveCue(int li, int ci, int dir) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!validCueLocked(li, ci)) return ci;
    auto& v = cueLists_[li].cues;
    int nj = ci + (dir < 0 ? -1 : 1);
    if (nj < 0 || nj >= (int)v.size()) return ci;
    std::swap(v[ci], v[nj]);
    if (pbList_ == li) {
        if (pbCue_ == ci) pbCue_ = nj;
        else if (pbCue_ == nj) pbCue_ = ci;
    }
    touch();
    return nj;
}

int Show::duplicateCue(int li, int ci) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!validCueLocked(li, ci)) return -1;
    Cue c = cueLists_[li].cues[ci];
    c.name += " (copia)";
    int pos = insertCue(cueLists_[li].cues, ci, c);
    if (pbList_ == li && pbCue_ >= pos) ++pbCue_;
    touch();
    return pos;
}

void Show::applyCueLocked(int li, int ci, double t, int fadeOverride) {
    const Cue& c = cueLists_[li].cues[ci];
    int fade = fadeOverride >= 0 ? fadeOverride : c.fadeMs;
    for (auto& f : fixtures_) {
        auto l = c.looks.find(f.id);
        if (l == c.looks.end()) continue; // nodo non presente nel passo: resta com'è
        f.from = f.current(t);
        f.to = l->second;
        f.t0 = t;
        f.t1 = t + fade / 1000.0;
    }
    blackout_ = false;
    active_.clear();
    touch();
}

bool Show::previewCue(int li, int ci, int fadeMs) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!validCueLocked(li, ci)) return false;
    applyCueLocked(li, ci, now(), fadeMs);
    return true;
}

bool Show::goTo(int li, int ci) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!validCueLocked(li, ci)) return false;
    double t = now();
    applyCueLocked(li, ci, t);
    pbRunning_ = true;
    pbPaused_ = false;
    pbFinished_ = false;
    pbList_ = li;
    pbCue_ = ci;
    pbStart_ = t;
    return true;
}

bool Show::go(int li) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (li < 0 || li >= (int)cueLists_.size() || cueLists_[li].cues.empty()) return false;
    if (!pbRunning_ || pbList_ != li) return goTo(li, 0);
    int n = (int)cueLists_[li].cues.size();
    int next = pbCue_ + 1;
    if (next >= n) {
        if (!cueLists_[li].loop) { pbFinished_ = true; touch(); return false; }
        next = 0;
    }
    return goTo(li, next);
}

bool Show::back() {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!pbRunning_ || !validCueLocked(pbList_, pbCue_)) return false;
    int prev = pbCue_ - 1;
    if (prev < 0) prev = cueLists_[pbList_].loop ? (int)cueLists_[pbList_].cues.size() - 1 : 0;
    return goTo(pbList_, prev);
}

void Show::stopPlayback() {
    std::lock_guard<std::recursive_mutex> lk(m_);
    pbRunning_ = pbPaused_ = pbFinished_ = false;
    pbList_ = pbCue_ = -1;
    touch();
}

void Show::setPaused(bool p) {
    std::lock_guard<std::recursive_mutex> lk(m_);
    if (!pbRunning_ || p == pbPaused_) return;
    double t = now();
    if (p) pbPausedAt_ = t;
    else pbStart_ += t - pbPausedAt_; // il tempo in pausa non conta
    pbPaused_ = p;
    touch();
}

PlaybackStatus Show::playback() const {
    std::lock_guard<std::recursive_mutex> lk(m_);
    PlaybackStatus s;
    if (!pbRunning_ || !validCueLocked(pbList_, pbCue_)) return s;
    const CueList& cl = cueLists_[pbList_];
    const Cue& c = cl.cues[pbCue_];
    double t = pbPaused_ ? pbPausedAt_ : now();
    s.running = true;
    s.paused = pbPaused_;
    s.finished = pbFinished_ || (!cl.loop && pbCue_ == (int)cl.cues.size() - 1 && !c.autoNext);
    s.list = pbList_;
    s.cue = pbCue_;
    s.count = (int)cl.cues.size();
    s.listName = cl.name;
    s.cueName = c.name;
    int next = pbCue_ + 1 < (int)cl.cues.size() ? pbCue_ + 1 : (cl.loop ? 0 : -1);
    if (next >= 0) s.nextName = cl.cues[next].name;
    s.autoNext = c.autoNext && next >= 0;
    s.elapsed = t - pbStart_;
    s.wait = c.waitMs / 1000.0;
    return s;
}

void Show::tick() {
    std::lock_guard<std::recursive_mutex> lk(m_);
    tickLocked(now());
}

void Show::tickLocked(double t) {
    if (!pbRunning_ || pbPaused_ || pbFinished_ || !validCueLocked(pbList_, pbCue_)) return;
    const CueList& cl = cueLists_[pbList_];
    const Cue& c = cl.cues[pbCue_];
    if (!c.autoNext || t - pbStart_ < c.waitMs / 1000.0) return;
    int next = pbCue_ + 1;
    if (next >= (int)cl.cues.size()) {
        if (!cl.loop) { pbFinished_ = true; touch(); return; }
        next = 0;
    }
    // il passo successivo parte esattamente allo scadere dell'attesa (niente deriva sui cicli lunghi)
    double start = pbStart_ + c.waitMs / 1000.0;
    applyCueLocked(pbList_, next, t);
    pbCue_ = next;
    pbStart_ = std::min(start, t);
}
