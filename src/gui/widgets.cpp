#include "widgets.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Tooltip.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <FL/Fl_Window.H>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

// ------------------------------------------------------------------ ChannelMonitor
ChannelMonitor::ChannelMonitor(int x, int y, int w, int h, const char* l) : Fl_Widget(x, y, w, h, l) {
    box(FL_DOWN_BOX);
    owner_.fill(0);
}

void ChannelMonitor::setValues(const std::array<uint8_t, 512>& v, const std::array<bool, 512>& ov,
                               const std::array<int, 512>& owner) {
    if (v == v_ && ov == ov_ && owner == owner_) return;
    v_ = v; ov_ = ov; owner_ = owner;
    redraw();
}

void ChannelMonitor::draw() {
    draw_box();
    const int X = x() + Fl::box_dx(box()), Y = y() + Fl::box_dy(box());
    const int W = w() - Fl::box_dw(box()), H = h() - Fl::box_dh(box());
    const int cols = 32, rows = 16;
    const int cw = W / cols, ch = H / rows;
    fl_push_clip(X, Y, W, H);
    fl_rectf(X, Y, W, H, fl_rgb_color(24, 24, 28));
    const int GX = X + (W - cw * cols) / 2, GY = Y + (H - ch * rows) / 2; // griglia centrata
    fl_font(FL_HELVETICA, std::max(8, std::min(ch - 4, cw / 3)));
    char buf[8];
    for (int i = 0; i < 512; ++i) {
        int cx = GX + (i % cols) * cw, cy = GY + (i / cols) * ch;
        int val = v_[i];
        Fl_Color base = owner_[i] ? ((owner_[i] & 1) ? fl_rgb_color(40, 52, 70) : fl_rgb_color(52, 44, 70)) : fl_rgb_color(34, 34, 38);
        fl_rectf(cx + 1, cy + 1, cw - 2, ch - 2, base);
        if (val) {
            int bh = (ch - 2) * val / 255;
            fl_rectf(cx + 1, cy + ch - 1 - bh, cw - 2, bh, ov_[i] ? fl_rgb_color(200, 80, 60) : fl_rgb_color(230, 160, 40));
        }
        if (i == hover_) { fl_color(FL_WHITE); fl_rect(cx, cy, cw, ch); }
        std::snprintf(buf, sizeof buf, "%d", val);
        fl_color(val > 140 ? FL_BLACK : fl_rgb_color(200, 200, 200));
        fl_draw(buf, cx, cy, cw, ch, FL_ALIGN_CENTER);
    }
    fl_pop_clip();
}

int ChannelMonitor::handle(int e) {
    switch (e) {
    case FL_ENTER: return 1;
    case FL_MOVE: {
        const int W = w() - Fl::box_dw(box()), H = h() - Fl::box_dh(box());
        const int cw = std::max(1, W / 32), ch = std::max(1, H / 16);
        const int X = x() + Fl::box_dx(box()) + (W - cw * 32) / 2, Y = y() + Fl::box_dy(box()) + (H - ch * 16) / 2;
        int dx = Fl::event_x() - X, dy = Fl::event_y() - Y;
        int c = dx < 0 ? -1 : dx / cw, r = dy < 0 ? -1 : dy / ch;
        int idx = (c >= 0 && c < 32 && r >= 0 && r < 16) ? r * 32 + c : -1;
        if (idx != hover_) {
            hover_ = idx;
            redraw();
            if (idx >= 0) {
                char b[96];
                std::snprintf(b, sizeof b, "Canale %d = %d%s%s", idx + 1, v_[idx],
                              owner_[idx] ? ("  (nodo " + std::to_string(owner_[idx]) + ")").c_str() : "",
                              ov_[idx] ? "  [manuale]" : "");
                tip_ = b;
                Fl_Tooltip::enter_area(this, X + c * cw, Y + r * ch, cw, ch, tip_.c_str());
            }
        }
        return 1;
    }
    case FL_LEAVE: hover_ = -1; redraw(); return 1;
    }
    return Fl_Widget::handle(e);
}

// ------------------------------------------------------------------ dialogo nodo
namespace {
struct DlgState {
    const Show* show;
    std::vector<Profile> profiles;
    Fl_Input* name;
    Fl_Spinner* addr;
    Fl_Spinner* count;
    Fl_Choice* profile;
    Fl_Box* info;
    bool adding;
    int editingId;
    bool ok = false;
    std::string infoText;
};

void updateInfo(DlgState* s, bool suggestAddr) {
    int pi = s->profile->value();
    if (pi < 0 || pi >= (int)s->profiles.size()) return;
    const Profile& p = s->profiles[pi];
    int fp = p.footprint();
    if (suggestAddr && s->adding) s->addr->value(s->show->nextFreeAddress(fp));
    s->addr->maximum(513 - fp);
    if (s->addr->value() > 513 - fp) s->addr->value(513 - fp);
    int a = (int)s->addr->value();
    int n = s->count ? (int)s->count->value() : 1;
    std::string t = "Canali: ";
    for (size_t i = 0; i < p.channels.size(); ++i) {
        t += std::to_string(a + (int)i) + "=" + p.channels[i].label;
        if (i + 1 < p.channels.size()) t += "  ";
    }
    if (n > 1) t += "\nUltimo nodo: " + std::to_string(a + (n - 1) * fp) + "-" + std::to_string(a + n * fp - 1);
    t += "\nImposta lo stesso indirizzo sul proiettore (menu A001 / d001 ...).";
    s->infoText = t;
    s->info->label(s->infoText.c_str());
    s->info->redraw();
}
} // namespace

bool fixtureDialog(const Show& show, FixtureForm& f, bool adding, int editingId) {
    DlgState s{};
    s.show = &show;
    s.profiles = show.profiles();
    s.adding = adding;
    s.editingId = editingId;

    Fl_Double_Window win(470, adding ? 270 : 240, adding ? "Aggiungi proiettore" : "Modifica proiettore");
    s.name = new Fl_Input(110, 15, 340, 26, "Nome:");
    s.name->value(f.name.c_str());
    s.profile = new Fl_Choice(110, 50, 340, 26, "Profilo:");
    int sel = 0;
    for (size_t i = 0; i < s.profiles.size(); ++i) {
        std::string lab = s.profiles[i].label;
        // '/' e '&' hanno significato speciale nei menu FLTK
        for (auto& ch : lab) if (ch == '/') ch = '-';
        std::string esc;
        for (char ch : lab) { if (ch == '&' || ch == '_' || ch == '\\') esc += '\\'; esc += ch; }
        s.profile->add(esc.c_str());
        if (s.profiles[i].key == f.profile) sel = (int)i;
    }
    s.profile->value(sel);
    s.addr = new Fl_Spinner(110, 85, 90, 26, "Indirizzo:");
    s.addr->type(FL_INT_INPUT);
    s.addr->minimum(1);
    s.addr->maximum(512);
    s.addr->step(1);
    s.addr->value(f.addr);
    int y = 120;
    if (adding) {
        s.count = new Fl_Spinner(320, 85, 70, 26, "Quantità:");
        s.count->type(FL_INT_INPUT);
        s.count->minimum(1);
        s.count->maximum(32);
        s.count->step(1);
        s.count->value(f.count);
        s.count->tooltip("Aggiunge più proiettori uguali con indirizzi consecutivi");
    }
    s.info = new Fl_Box(20, y, 430, 85);
    s.info->align(FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT | FL_ALIGN_WRAP);
    s.info->labelsize(12);

    auto* ok = new Fl_Return_Button(win.w() - 230, win.h() - 40, 100, 28, adding ? "Aggiungi" : "OK");
    auto* cancel = new Fl_Button(win.w() - 120, win.h() - 40, 100, 28, "Annulla");

    s.profile->callback([](Fl_Widget*, void* d) { updateInfo((DlgState*)d, true); }, &s);
    s.addr->callback([](Fl_Widget*, void* d) { updateInfo((DlgState*)d, false); }, &s);
    s.addr->when(FL_WHEN_CHANGED);
    if (s.count) {
        s.count->callback([](Fl_Widget*, void* d) { updateInfo((DlgState*)d, false); }, &s);
        s.count->when(FL_WHEN_CHANGED);
    }
    ok->callback([](Fl_Widget* w, void* d) { ((DlgState*)d)->ok = true; w->window()->hide(); }, &s);
    cancel->callback([](Fl_Widget* w, void*) { w->window()->hide(); });
    win.end();
    updateInfo(&s, false);

    win.set_modal();
    win.show();
    while (win.shown()) Fl::wait();
    if (!s.ok) return false;

    f.name = s.name->value();
    f.addr = (int)s.addr->value();
    f.profile = s.profiles[s.profile->value()].key;
    f.count = s.count ? (int)s.count->value() : 1;
    return true;
}

// ------------------------------------------------------------------ CueTimeline
namespace {
Fl_Color tlColor(const Look& l) {
    auto c = [&](double v) { return (uchar)std::max(0, std::min(255, (int)std::lround(std::min(255.0, v + l.w) * l.i / 255.0))); };
    return fl_rgb_color(c(l.r), c(l.g), c(l.b));
}
Look tlLerp(const Look& a, const Look& b, double t) { return Look::lerp(a, b, t); }
double niceStep(double pps) {
    const double steps[] = {0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};
    for (double s : steps) if (s * pps >= 55) return s;
    return 7200;
}
std::string mmss(double s, bool minutes = true) {
    char b[32];
    int t = (int)std::lround(s);
    if (t >= 3600) std::snprintf(b, sizeof b, "%d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
    else if (minutes) std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
    else std::snprintf(b, sizeof b, "%.1fs", s);
    return b;
}
} // namespace

CueTimeline::CueTimeline(int x, int y, int w, int h, const char* l) : Fl_Widget(x, y, w, h, l) {
    box(FL_DOWN_BOX);
    color(fl_rgb_color(30, 30, 34));
}

double CueTimeline::nominal(const Cue& c) {
    // passi automatici: la loro durata reale; passi a comando: durata indicativa (dissolvenza + 2 s)
    return c.autoNext ? std::max(0.2, c.waitMs / 1000.0) : std::max(2.0, c.fadeMs / 1000.0 + 2.0);
}

void CueTimeline::setCues(const std::vector<Cue>& cues, const std::vector<int>& ids, bool loop) {
    cues_ = cues;
    ids_ = ids;
    loop_ = loop;
    if (sel_ >= (int)cues_.size()) sel_ = (int)cues_.size() - 1;
    redraw();
}

void CueTimeline::setPlayhead(bool running, int cue, double elapsed, bool paused) {
    if (running == running_ && cue == pbCue_ && paused == paused_ && std::fabs(elapsed - pbElapsed_) < 0.02) return;
    running_ = running;
    pbCue_ = cue;
    pbElapsed_ = elapsed;
    paused_ = paused;
    redraw();
}

void CueTimeline::setSelected(int ci) {
    if (ci != sel_) { sel_ = ci; redraw(); }
}

void CueTimeline::layout(std::vector<double>& x0, std::vector<double>& x1, double& pps) const {
    double total = 0;
    for (auto& c : cues_) total += nominal(c);
    pps = total > 0 ? areaW() / total : 1;
    if (drag_ >= 0 && dragPps_ > 0) pps = dragPps_; // scala bloccata durante il trascinamento
    double acc = areaX();
    x0.clear(); x1.clear();
    for (size_t i = 0; i < cues_.size(); ++i) {
        double d = (drag_ == (int)i) ? dragSec_ : nominal(cues_[i]);
        x0.push_back(acc);
        acc += d * pps;
        x1.push_back(acc);
    }
}

int CueTimeline::hitBlock(int mx, bool* nearEdge) const {
    std::vector<double> x0, x1;
    double pps;
    layout(x0, x1, pps);
    if (nearEdge) *nearEdge = false;
    for (size_t i = 0; i < x0.size(); ++i) {
        if (nearEdge && cues_[i].autoNext && std::fabs(mx - x1[i]) <= 4) { *nearEdge = true; return (int)i; }
    }
    for (size_t i = 0; i < x0.size(); ++i)
        if (mx >= x0[i] && mx < x1[i]) return (int)i;
    return -1;
}

void CueTimeline::draw() {
    draw_box();
    const int X = x() + Fl::box_dx(box()), Y = y() + Fl::box_dy(box());
    const int W = w() - Fl::box_dw(box()), H = h() - Fl::box_dh(box());
    fl_push_clip(X, Y, W, H);
    fl_rectf(X, Y, W, H, color());

    const int rulerH = 18, nameH = 18;
    const int laneY = Y + rulerH, laneH = H - rulerH - nameH;
    fl_font(FL_HELVETICA, 11);

    if (cues_.empty()) {
        fl_color(fl_rgb_color(170, 170, 170));
        fl_draw("Timeline vuota: registra dei passi per vederli qui.", X, Y, W, H, FL_ALIGN_CENTER);
        fl_pop_clip();
        return;
    }

    std::vector<double> x0, x1;
    double pps;
    layout(x0, x1, pps);

    // righello (tempo cumulativo, partendo con GO subito sui passi a comando)
    double totalAuto = 0;
    int manual = 0;
    for (auto& c : cues_) { if (c.autoNext) totalAuto += c.waitMs / 1000.0; else ++manual; }
    double step = niceStep(pps);
    double endSec = (x1.back() - areaX()) / pps;
    const bool useMin = endSec >= 10 || step >= 1;
    std::string info = "Passi automatici: " + mmss(totalAuto, totalAuto >= 10);
    if (manual) info += "  +  " + std::to_string(manual) + " a comando (GO)";
    if (loop_) info += "  (ripete)";
    int infoW = (int)fl_width(info.c_str()) + 12;
    int infoX = X + W - infoW;
    fl_color(fl_rgb_color(90, 90, 100));
    for (double t = 0; t <= endSec + 1e-6; t += step) {
        int px = areaX() + (int)std::lround(t * pps);
        fl_line(px, Y + rulerH - 6, px, Y + rulerH - 1);
        std::string lab = mmss(t, useMin);
        if (px + 2 + (int)fl_width(lab.c_str()) < infoX) { // i numeri non finiscono sotto la scritta del totale
            fl_color(fl_rgb_color(160, 160, 170));
            fl_draw(lab.c_str(), px + 2, Y + 11);
        }
        fl_color(fl_rgb_color(90, 90, 100));
    }
    fl_rectf(infoX, Y, infoW, rulerH - 6, color());
    fl_color(fl_rgb_color(200, 200, 120));
    fl_draw(info.c_str(), infoX, Y, infoW - 6, rulerH - 4, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);

    // corsie: una per proiettore (massimo 12 visibili)
    int nl = std::max<int>(1, std::min<int>(12, (int)ids_.size()));
    double lh = (double)laneH / nl;
    for (size_t i = 0; i < cues_.size(); ++i) {
        const Cue& c = cues_[i];
        int bx0 = (int)std::lround(x0[i]), bx1 = (int)std::lround(x1[i]);
        int bw = std::max(1, bx1 - bx0);
        double dur = (drag_ == (int)i) ? dragSec_ : nominal(c);
        double fadeFrac = dur > 0 ? std::min(1.0, c.fadeMs / 1000.0 / dur) : 0;
        int fw = (int)std::lround(bw * fadeFrac);
        int prevIdx = (int)i - 1;
        if (prevIdx < 0) prevIdx = loop_ ? (int)cues_.size() - 1 : -1;
        for (int l = 0; l < nl; ++l) {
            int ly0 = laneY + (int)std::lround(l * lh), ly1 = laneY + (int)std::lround((l + 1) * lh);
            int id = ids_.empty() ? -1 : ids_[l];
            auto it = c.looks.find(id);
            if (it == c.looks.end()) {
                // proiettore non presente nel passo: tratteggio grigio
                fl_rectf(bx0, ly0, bw, ly1 - ly0, fl_rgb_color(50, 50, 55));
                continue;
            }
            Look cur = it->second;
            Look prev = cur;
            if (prevIdx >= 0) {
                auto pit = cues_[prevIdx].looks.find(id);
                if (pit != cues_[prevIdx].looks.end()) prev = pit->second;
            } else {
                prev = Look{0, 0, 0, 0, 0};
            }
            // sfumatura della dissolvenza
            for (int px = 0; px < fw; px += 2) {
                Look m = tlLerp(prev, cur, (px + 1.0) / std::max(1, fw));
                fl_rectf(bx0 + px, ly0, std::min(2, fw - px), ly1 - ly0, tlColor(m));
            }
            fl_rectf(bx0 + fw, ly0, bw - fw, ly1 - ly0, tlColor(cur));
            if ((cur.fx || cur.strobe) && bw > 22 && ly1 - ly0 >= 10) {
                // programma interno o strobo attivo: etichetta sul blocco
                const char* tag = cur.fx ? (cur.strobe ? "FX+S" : "FX") : "S";
                fl_font(FL_HELVETICA_BOLD, std::min(11, ly1 - ly0 - 1));
                fl_color(FL_BLACK);
                fl_draw(tag, bx1 - 31, ly0, 30, ly1 - ly0, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
                fl_color(FL_WHITE);
                fl_draw(tag, bx1 - 32, ly0 - 1, 30, ly1 - ly0, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
                fl_font(FL_HELVETICA, 11);
            }
        }
        // separatori fra corsie
        fl_color(fl_rgb_color(20, 20, 24));
        for (int l = 1; l < nl; ++l) {
            int ly = laneY + (int)std::lround(l * lh);
            fl_line(bx0, ly, bx1 - 1, ly);
        }
        // passo a comando: bandierina GO sul bordo destro
        if (!c.autoNext) {
            fl_color(fl_rgb_color(255, 200, 40));
            fl_line_style(FL_DASH, 2);
            fl_line(bx1 - 1, laneY, bx1 - 1, laneY + laneH);
            fl_line_style(0);
            fl_polygon(bx1 - 1, laneY, bx1 - 1, laneY + 12, bx1 - 14, laneY + 6);
        }
        // bordo del blocco
        fl_color(fl_rgb_color(15, 15, 18));
        fl_rect(bx0, laneY, bw, laneH);
        // nome sotto
        fl_color((int)i == sel_ ? fl_rgb_color(255, 230, 120) : fl_rgb_color(200, 200, 205));
        std::string lab = std::to_string(i + 1) + " " + c.name;
        fl_push_clip(bx0, laneY + laneH, bw, nameH);
        fl_draw(lab.c_str(), bx0 + 3, laneY + laneH, bw - 4, nameH, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        fl_pop_clip();
        // durata in corso di trascinamento
        if (drag_ == (int)i) {
            char b[32];
            std::snprintf(b, sizeof b, " %.1f s ", dragSec_);
            fl_font(FL_HELVETICA_BOLD, 12);
            int tw = (int)fl_width(b) + 4;
            fl_rectf(bx1 - tw, laneY + 2, tw, 16, FL_YELLOW);
            fl_color(FL_BLACK);
            fl_draw(b, bx1 - tw, laneY + 2, tw, 16, FL_ALIGN_CENTER);
            fl_font(FL_HELVETICA, 11);
        }
    }
    // passo selezionato
    if (sel_ >= 0 && sel_ < (int)cues_.size()) {
        int bx0 = (int)std::lround(x0[sel_]), bx1 = (int)std::lround(x1[sel_]);
        fl_color(fl_rgb_color(255, 230, 120));
        fl_line_style(FL_SOLID, 3);
        fl_rect(bx0 + 1, laneY + 1, std::max(2, bx1 - bx0 - 2), laneH - 2);
        fl_line_style(0);
    }
    // indicatore di esecuzione
    if (running_ && pbCue_ >= 0 && pbCue_ < (int)cues_.size()) {
        const Cue& c = cues_[pbCue_];
        double d = nominal(c);
        double e = std::min(pbElapsed_, c.autoNext ? d : d - 0.05); // sui passi a comando si ferma prima della bandierina
        int px = (int)std::lround(x0[pbCue_] + std::max(0.0, e) * pps);
        Fl_Color pc = paused_ ? FL_YELLOW : fl_rgb_color(255, 60, 60);
        fl_color(pc);
        fl_line_style(FL_SOLID, 2);
        fl_line(px, Y + 2, px, laneY + laneH);
        fl_line_style(0);
        fl_polygon(px - 6, Y + 1, px + 6, Y + 1, px, Y + 9);
    }
    fl_pop_clip();
}

int CueTimeline::handle(int e) {
    switch (e) {
    case FL_ENTER: return 1;
    case FL_LEAVE:
        if (edgeCursor_ && window()) { window()->cursor(FL_CURSOR_DEFAULT); edgeCursor_ = false; }
        return 1;
    case FL_MOVE: {
        bool edge = false;
        hitBlock(Fl::event_x(), &edge);
        if (edge != edgeCursor_ && window()) {
            window()->cursor(edge ? FL_CURSOR_WE : FL_CURSOR_DEFAULT);
            edgeCursor_ = edge;
        }
        return 1;
    }
    case FL_PUSH: {
        bool edge = false;
        int i = hitBlock(Fl::event_x(), &edge);
        if (i < 0) return 1;
        if (edge && Fl::event_button() == FL_LEFT_MOUSE) {
            std::vector<double> x0, x1;
            double pps;
            layout(x0, x1, pps);
            drag_ = i;
            dragPps_ = pps;
            dragX0_ = x0[i];
            dragSec_ = nominal(cues_[i]);
            redraw();
            return 1;
        }
        if (Fl::event_clicks()) {
            Fl::event_clicks(0);
            if (onActivate) onActivate(i);
        } else {
            sel_ = i;
            redraw();
            if (onSelect) onSelect(i);
        }
        return 1;
    }
    case FL_DRAG:
        if (drag_ >= 0) {
            double s = (Fl::event_x() - dragX0_) / dragPps_;
            s = std::max(0.2, std::round(s * 10) / 10.0); // passo 0,1 s
            if (s != dragSec_) { dragSec_ = s; redraw(); }
            return 1;
        }
        return 1;
    case FL_RELEASE:
        if (drag_ >= 0) {
            int i = drag_;
            int ms = (int)std::lround(dragSec_ * 1000);
            drag_ = -1;
            dragPps_ = 0;
            if (onWaitChanged) onWaitChanged(i, ms);
            redraw();
        }
        return 1;
    }
    return Fl_Widget::handle(e);
}

// ------------------------------------------------------------------ dialogo riassegnazione
namespace {
struct ReaState {
    std::vector<Profile> profiles;
    Fl_Choice* profile;
    Fl_Spinner* start;
    Fl_Box* info;
    int count;
    bool ok = false;
    std::string txt;
};
void reaUpdate(ReaState* s) {
    int pi = s->profile->value();
    if (pi < 0) return;
    int fp = s->profiles[pi].footprint();
    s->start->maximum(std::max(1, 513 - fp * s->count));
    if (s->start->value() > s->start->maximum()) s->start->value(s->start->maximum());
    int a = (int)s->start->value();
    s->txt = "Indirizzi da impostare sui PAR (" + std::to_string(fp) + " canali ciascuno):\n";
    for (int i = 0; i < s->count; ++i) {
        char b[24];
        std::snprintf(b, sizeof b, "%sA%03d", i ? "   " : "", a + i * fp);
        s->txt += b;
    }
    s->info->label(s->txt.c_str());
    s->info->redraw();
}
} // namespace

bool reassignDialog(const Show& show, int count, std::string& profile, int& start) {
    ReaState s;
    s.profiles = show.profiles();
    s.count = count;
    Fl_Double_Window win(500, 210, "Cambia profilo e indirizzi");
    auto* hdr = new Fl_Box(15, 8, 470, 34, nullptr);
    std::string h = std::to_string(count) + (count == 1 ? " proiettore" : " proiettori (selezionati, o tutti se nessuno è selezionato)") +
                    ": stesso profilo e indirizzi consecutivi.";
    hdr->copy_label(h.c_str());
    hdr->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
    hdr->labelsize(12);
    s.profile = new Fl_Choice(110, 46, 375, 26, "Profilo:");
    int sel = 0;
    for (size_t i = 0; i < s.profiles.size(); ++i) {
        std::string lab = s.profiles[i].label, esc;
        for (char c : lab) { if (c == '/' || c == '&' || c == '_' || c == '\\') esc += '\\'; esc += c; }
        s.profile->add(esc.c_str());
        if (s.profiles[i].key == profile) sel = (int)i;
    }
    s.profile->value(sel);
    s.start = new Fl_Spinner(110, 80, 80, 26, "Dal canale:");
    s.start->type(FL_INT_INPUT);
    s.start->minimum(1); s.start->maximum(512); s.start->step(1); s.start->value(start);
    s.info = new Fl_Box(15, 112, 470, 50);
    s.info->align(FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT | FL_ALIGN_WRAP);
    s.info->labelsize(12);
    auto* ok = new Fl_Return_Button(win.w() - 230, win.h() - 38, 100, 28, "Applica");
    auto* cancel = new Fl_Button(win.w() - 120, win.h() - 38, 100, 28, "Annulla");
    s.profile->callback([](Fl_Widget*, void* d) { reaUpdate((ReaState*)d); }, &s);
    s.start->callback([](Fl_Widget*, void* d) { reaUpdate((ReaState*)d); }, &s);
    s.start->when(FL_WHEN_CHANGED);
    ok->callback([](Fl_Widget* w, void* d) { ((ReaState*)d)->ok = true; w->window()->hide(); }, &s);
    cancel->callback([](Fl_Widget* w, void*) { w->window()->hide(); });
    win.end();
    reaUpdate(&s);
    win.set_modal();
    win.show();
    while (win.shown()) Fl::wait();
    if (!s.ok) return false;
    profile = s.profiles[s.profile->value()].key;
    start = (int)s.start->value();
    return true;
}
