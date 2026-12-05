#pragma once
#include "show.hpp"

#include <FL/Fl_Widget.H>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Griglia 32x16 con i valori dei 512 canali in uscita.
class ChannelMonitor : public Fl_Widget {
public:
    ChannelMonitor(int x, int y, int w, int h, const char* l = nullptr);
    void setValues(const std::array<uint8_t, 512>& v, const std::array<bool, 512>& overridden,
                   const std::array<int, 512>& owner /*id nodo o 0*/);
    void draw() override;
    int handle(int e) override;

private:
    std::array<uint8_t, 512> v_{};
    std::array<bool, 512> ov_{};
    std::array<int, 512> owner_{};
    int hover_ = -1;
    std::string tip_;
};

// Timeline grafica della scaletta: un blocco per passo, largo in proporzione alla durata,
// una corsia per proiettore con i colori del passo e la dissolvenza sfumata dal passo precedente.
class CueTimeline : public Fl_Widget {
public:
    CueTimeline(int x, int y, int w, int h, const char* l = nullptr);
    void setCues(const std::vector<Cue>& cues, const std::vector<int>& fixtureIds, bool loop);
    void setPlayhead(bool running, int cue, double elapsed, bool paused);
    void setSelected(int ci);
    int selected() const { return sel_; }

    std::function<void(int)> onSelect;             // clic su un passo
    std::function<void(int)> onActivate;           // doppio clic: vai al passo
    std::function<void(int, int)> onWaitChanged;   // trascinamento bordo: (passo, nuova attesa ms)

    void draw() override;
    int handle(int e) override;

private:
    static double nominal(const Cue& c);   // durata disegnata (s)
    void layout(std::vector<double>& x0, std::vector<double>& x1, double& pps) const;
    int hitBlock(int mx, bool* nearEdge) const;
    int areaX() const { return x() + 8; }
    int areaW() const { return w() - 16; }

    std::vector<Cue> cues_;
    std::vector<int> ids_;
    bool loop_ = false;
    bool running_ = false, paused_ = false;
    int pbCue_ = -1;
    double pbElapsed_ = 0;
    int sel_ = -1;
    // trascinamento
    int drag_ = -1;
    double dragPps_ = 0, dragX0_ = 0, dragSec_ = 0;
    bool edgeCursor_ = false;
};

struct FixtureForm {
    std::string name;
    int addr = 1;
    std::string profile = "par7";
    int count = 1; // solo in aggiunta: quanti nodi consecutivi
};

// Finestra modale: stesso profilo e indirizzi consecutivi a 'count' proiettori.
bool reassignDialog(const Show& show, int count, std::string& profile, int& start);

// Finestra modale di aggiunta/modifica nodo. Ritorna true se confermata.
bool fixtureDialog(const Show& show, FixtureForm& f, bool adding, int editingId);
