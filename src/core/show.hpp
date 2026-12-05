// Modello: profili canali, proiettori (nodi), scenari, master, blackout, dissolvenze.
// Tutti i metodi pubblici sono thread-safe (mutex interno): la GUI modifica, il thread
// DMX chiama render() a ogni frame.
#pragma once
#include "json.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

enum class ChType { Dimmer, Red, Green, Blue, White, Amber, UV, Strobe, Function, Speed, Fixed };

struct ChannelDef {
    ChType type = ChType::Fixed;
    uint8_t value = 0;  // valore fisso per i canali Fixed (es. modalità "DMX manuale")
    std::string label;
};

// Intervallo di valori del canale "funzione" (programmi interni del proiettore)
struct FxRange {
    std::string label;
    int from = 0, to = 0;
};

struct Profile {
    std::string key;
    std::string label;
    std::vector<ChannelDef> channels;
    std::vector<FxRange> functions;   // significato dei valori del canale funzione
    int footprint() const { return (int)channels.size(); }
    bool has(ChType t) const;
};

struct Look {
    double r = 0, g = 0, b = 0, w = 0, i = 255; // 0..255, sfumati nelle dissolvenze
    int strobe = 0;  // canale strobo (0 = luce fissa)
    int fx = 0;      // canale funzione / programma interno (0 = controllo DMX manuale)
    int speed = 0;   // canale velocità della funzione
    static Look lerp(const Look& a, const Look& b, double t); // strobo/funzione/velocità passano subito al valore di arrivo
    bool operator==(const Look& o) const {
        return r == o.r && g == o.g && b == o.b && w == o.w && i == o.i && strobe == o.strobe && fx == o.fx && speed == o.speed;
    }
};

struct Fixture {
    int id = 0;
    std::string name;
    int addr = 1;          // 1..512
    std::string profile;
    Look from, to;         // dissolvenza in corso da 'from' a 'to'
    double t0 = 0, t1 = 0; // secondi (orologio interno)
    Look current(double now) const;
};

struct Scene {
    std::string name;
    int fadeMs = 1000;
    std::map<int, Look> looks; // id nodo -> look
};

// Passo della scaletta: stato completo delle luci + come si arriva al passo successivo.
struct Cue {
    std::string name;
    int fadeMs = 1000;       // dissolvenza verso questo passo
    bool autoNext = false;   // false = aspetta GO, true = avanza da solo
    int waitMs = 5000;       // con autoNext: dopo quanto (dall'inizio del passo) parte il successivo
    std::map<int, Look> looks; // id nodo -> look
};

struct CueList {
    std::string name;
    bool loop = false;       // dopo l'ultimo passo riparte dal primo
    std::vector<Cue> cues;
};

struct PlaybackStatus {
    bool running = false;    // una scaletta è in esecuzione
    bool paused = false;
    bool finished = false;   // arrivata all'ultimo passo (senza loop)
    int list = -1, cue = -1, count = 0;
    std::string listName, cueName, nextName;
    bool autoNext = false;
    double elapsed = 0;      // s dall'inizio del passo
    double wait = 0;         // s previsti prima del passo successivo (solo autoNext)
};

class Show {
public:
    Show();

    // --- profili
    std::vector<Profile> profiles() const;
    bool findProfile(const std::string& key, Profile& out) const;
    int loadProfilesFile(const std::string& path, std::string* err); // aggiunge/sostituisce, ritorna quanti

    // --- nodi
    std::vector<Fixture> fixtures() const;
    // ritorna l'id creato, 0 se errore (err valorizzato)
    int addFixture(const std::string& name, int addr, const std::string& profile, bool force, std::string& err);
    bool updateFixture(int id, const std::string& name, int addr, const std::string& profile, bool force, std::string& err);
    bool removeFixture(int id);
    int nextFreeAddress(int footprint) const;
    // assegna a tutti i nodi indicati lo stesso profilo e indirizzi consecutivi da 'start'; ritorna l'ultimo indirizzo usato
    int reassign(const std::vector<int>& ids, const std::string& profile, int start, std::string& err);
    void identify(int id, double seconds = 4.0);

    // --- colore / intensità (ids vuoto = tutti)
    struct SetArgs {
        bool hasR = false, hasG = false, hasB = false, hasW = false, hasI = false;
        bool hasStrobe = false, hasFx = false, hasSpeed = false;
        double r = 0, g = 0, b = 0, w = 0, i = 0;
        int strobe = 0, fx = 0, speed = 0;
        int fadeMs = 0;
    };
    void set(const std::vector<int>& ids, const SetArgs& a);
    bool targetLook(int id, Look& out) const;

    void setMaster(int v);
    int master() const;
    void setBlackout(bool on);
    bool blackout() const;

    // override manuali dei canali (tab "Canali"): -1 = nessuno
    void setOverride(int ch /*1..512*/, int value);
    int override_(int ch) const;
    void clearOverrides();

    // --- scenari
    std::vector<Scene> scenes() const;
    bool saveScene(const std::string& name, int fadeMs, const std::vector<int>& ids /*vuoto=tutti*/, std::string& err);
    bool recallScene(const std::string& name, int fadeMsOverride = -1);
    bool deleteScene(const std::string& name);
    std::string activeScene() const;
    void resetPresets();

    // --- scaletta (cue list)
    std::vector<CueList> cueLists() const;
    int addCueList(const std::string& name);                       // ritorna l'indice
    bool renameCueList(int li, const std::string& name);
    bool deleteCueList(int li);
    bool setCueListLoop(int li, bool loop);
    // inserisce dopo 'after' (-1 = in fondo) un passo con lo stato attuale delle luci; ritorna l'indice
    int addCueFromCurrent(int li, int after, const std::string& name, int fadeMs, bool autoNext, int waitMs);
    int addCueFromScene(int li, int after, const std::string& scene, bool autoNext, int waitMs);
    bool updateCueInfo(int li, int ci, const std::string& name, int fadeMs, bool autoNext, int waitMs);
    bool recaptureCue(int li, int ci);                             // sostituisce le luci del passo con quelle attuali
    bool deleteCue(int li, int ci);
    int moveCue(int li, int ci, int dir);                          // ritorna il nuovo indice
    int duplicateCue(int li, int ci);
    bool previewCue(int li, int ci, int fadeMs = -1);              // mostra il passo senza avviare la scaletta

    // esecuzione
    bool go(int li);                 // se ferma: parte dal primo passo; se in corso: passo successivo
    bool goTo(int li, int ci);
    bool back();                     // passo precedente
    void stopPlayback();             // ferma la scaletta (le luci restano come sono)
    void setPaused(bool p);          // sospende il conteggio dei passi automatici
    PlaybackStatus playback() const;
    void tick();                     // avanza i passi automatici (chiamata anche da render)

    // --- rendering (thread DMX)
    void render(std::array<uint8_t, 512>& u);

    // --- persistenza
    json::Value toJson() const;
    bool fromJson(const json::Value& v, std::string& err);
    void clear();

    // contatore modifiche (per autosalvataggio / refresh GUI)
    uint64_t revision() const;

    static double now(); // secondi monotoni

private:
    int footprintOf(const std::string& profile) const;
    int overlapLocked(int id, int addr, int footprint) const;
    void ensurePresetsLocked();
    void createPresetsLocked();
    void touch() { ++rev_; }
    void applyCueLocked(int li, int ci, double t, int fadeOverride = -1);
    void tickLocked(double t);
    bool validCueLocked(int li, int ci) const;

    mutable std::recursive_mutex m_;
    std::map<std::string, Profile> profiles_;
    std::vector<std::string> profileOrder_;
    std::vector<Fixture> fixtures_;
    std::vector<Scene> scenes_;
    std::array<int, 512> overrides_;
    std::map<int, double> identifyUntil_;
    int nextId_ = 1;
    int master_ = 255;
    bool blackout_ = false;
    std::string active_;
    uint64_t rev_ = 1;

    std::vector<CueList> cueLists_;
    bool pbRunning_ = false, pbPaused_ = false, pbFinished_ = false;
    int pbList_ = -1, pbCue_ = -1;
    double pbStart_ = 0, pbPausedAt_ = 0;
};

const char* chTypeName(ChType t);
bool chTypeFromName(const std::string& s, ChType& t);
