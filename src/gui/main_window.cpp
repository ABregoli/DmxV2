#include "main_window.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Color_Chooser.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Light_Button.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Multi_Browser.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Value_Input.H>
#include <FL/Fl_Value_Slider.H>
#include <FL/Fl_Progress.H>
#include <FL/fl_ask.H>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>

namespace {
constexpr int kW = 1180, kH = 760;

struct SwatchDef { const char* name; int r, g, b, w; };
const SwatchDef kSwatches[10] = {
    {"Rosso", 255, 0, 0, 0},   {"Arancio", 255, 90, 0, 0}, {"Giallo", 255, 200, 0, 0}, {"Verde", 0, 255, 0, 0},
    {"Ciano", 0, 255, 255, 0}, {"Blu", 0, 0, 255, 0},      {"Viola", 150, 0, 255, 0},  {"Rosa", 255, 40, 120, 0},
    {"Bianco", 0, 0, 0, 255},  {"Spento", 0, 0, 0, 0},
};

// testo sicuro per Fl_Browser ("@." disattiva i codici di formattazione)
std::string cell(const std::string& s) { return "@." + s; }

Fl_Color lookColor(const Look& l) {
    auto c = [&](double v) { return (uchar)std::clamp((int)std::lround(std::min(255.0, v + l.w) * l.i / 255.0), 0, 255); };
    return fl_rgb_color(c(l.r), c(l.g), c(l.b));
}

#define CB(method) [](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->method; }
} // namespace

MainWindow::MainWindow(Show& show, DmxOutput& out, const std::string& dataDir)
    : Fl_Double_Window(kW, kH, "DMX V2 - controllo luci USB-RS485"), show_(show), out_(out), dataDir_(dataDir) {
    autosavePath_ = (std::filesystem::u8path(dataDir) / "ultimo_show.json").u8string();
    size_range(kW, kH);

    menu_ = new Fl_Menu_Bar(0, 0, kW, 25);
    menu_->add("File/Nuovo show", 0, CB(newShow()), this);
    menu_->add("File/Apri show...", FL_COMMAND + 'o', CB(openShow()), this);
    menu_->add("File/Salva show con nome...", FL_COMMAND + 's', CB(saveShowAs()), this, FL_MENU_DIVIDER);
    menu_->add("File/Esci", FL_COMMAND + 'q', [](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->do_callback(); }, this);
    menu_->add("Luci/Blackout", FL_COMMAND + 'b', [](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->show_.setBlackout(!m->show_.blackout());
        m->blackoutBtn_->value(m->show_.blackout());
    }, this);
    menu_->add("Luci/Rilascia canali manuali", 0, [](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->show_.clearOverrides();
        m->updateFaderLabels();
    }, this);
    menu_->add("Luci/Cambia profilo e indirizzi...", 0, [](Fl_Widget*, void* d) {
        static_cast<MainWindow*>(d)->reassignFixtures();
    }, this);
    menu_->add("Luci/Ricrea preimpostazioni", 0, [](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->show_.resetPresets();
        m->refreshScenes();
    }, this);
    menu_->add("Aiuto/Collegamenti DMX...", 0, [](Fl_Widget*, void*) {
        fl_message("Collegamento adattatore USB-RS485 -> proiettori (XLR):\n\n"
                   "  A (D+)  ->  XLR pin 3  (Data+)\n"
                   "  B (D-)  ->  XLR pin 2  (Data-)\n"
                   "  GND     ->  XLR pin 1  (schermo/massa)\n\n"
                   "Catena: PC -> PAR1 IN, PAR1 OUT -> PAR2 IN, ...\n"
                   "Sull'ultimo proiettore metti un terminatore da 120 ohm fra pin 2 e 3.\n"
                   "Se le luci sfarfallano o non rispondono prova a invertire A e B.\n\n"
                   "Formato: 250000 baud, 8N2, BREAK + start code 0 + 512 canali.");
    }, this);
    menu_->add("Aiuto/Informazioni", 0, [](Fl_Widget*, void*) {
        fl_message("DMX V2 %s\nControllo luci DMX512 da PC (Windows, macOS, Linux)\n"
                   "tramite adattatore USB-RS485 (FT232/CH340 + MAX485).", "2.0.0");
    }, this);

    buildToolbar();

    Fl_Tabs* tabs = new Fl_Tabs(5, 62, kW - 10, kH - 62 - 28);
    {
        int tx = 5, ty = 62 + 25, tw = kW - 10, th = kH - 62 - 28 - 25;
        Fl_Group* g1 = new Fl_Group(tx, ty, tw, th, "  Luci  ");
        buildLightsTab(tx, ty, tw, th);
        g1->end();
        Fl_Group* g3 = new Fl_Group(tx, ty, tw, th, "  Scaletta  ");
        buildCueTab(tx, ty, tw, th);
        g3->end();
        Fl_Group* g2 = new Fl_Group(tx, ty, tw, th, "  Canali  ");
        buildChannelsTab(tx, ty, tw, th);
        g2->end();
#ifdef DMXV2_START_TAB   // solo per le schermate di prova: 0 Luci, 1 Scaletta, 2 Canali
        tabs->value(tabs->child(DMXV2_START_TAB));
#else
        tabs->value(g1);
#endif
    }
    tabs->end();

    status_ = new Fl_Box(5, kH - 26, kW - 10, 24);
    status_->box(FL_THIN_DOWN_BOX);
    status_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    status_->labelsize(12);

    end();
    resizable(tabs);

    callback([](Fl_Widget* w, void*) {
        if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return; // ESC non chiude
        auto* m = static_cast<MainWindow*>(w);
        m->shutdown();
        m->hide();
    });

    out_.setSource([this](DmxOutput::Universe& u) { show_.render(u); });
    Fl::add_timeout(0.1, tickCb, this);
}

MainWindow::~MainWindow() { Fl::remove_timeout(tickCb, this); }

// ================================================================== toolbar
void MainWindow::buildToolbar() {
    int y = 30;
    portChoice_ = new Fl_Choice(55, y, 330, 26, "Porta:");
    portChoice_->tooltip("Adattatore USB-RS485 (FT232 = \"USB Serial Port\", CH340 = \"USB-SERIAL CH340\")");
    auto* refresh = new Fl_Button(390, y, 80, 26, "Aggiorna");
    refresh->callback(CB(refreshPorts()), this);
    connectBtn_ = new Fl_Light_Button(475, y, 110, 26, "Connetti");
    connectBtn_->selection_color(FL_GREEN);
    connectBtn_->callback(CB(toggleConnect()), this);

    fpsSpin_ = new Fl_Spinner(625, y, 55, 26, "fps:");
    fpsSpin_->type(FL_INT_INPUT);
    fpsSpin_->minimum(1); fpsSpin_->maximum(44); fpsSpin_->step(1); fpsSpin_->value(30);
    fpsSpin_->tooltip("Frame DMX al secondo (con 512 canali il massimo è ~44)");
    fpsSpin_->callback(CB(applyOutputSettings()), this);

    chanSpin_ = new Fl_Spinner(745, y, 65, 26, "Canali:");
    chanSpin_->type(FL_INT_INPUT);
    chanSpin_->minimum(24); chanSpin_->maximum(512); chanSpin_->step(8); chanSpin_->value(512);
    chanSpin_->tooltip("Canali inviati per frame. Alcuni PAR economici vogliono sempre 512.");
    chanSpin_->callback(CB(applyOutputSettings()), this);

    breakChoice_ = new Fl_Choice(870, y, 120, 26, "Break:");
    breakChoice_->add("Nativo");
    breakChoice_->add("Cambio baud");
    breakChoice_->value(0);
    breakChoice_->tooltip("Nativo: consigliato con FT232.\nCambio baud: se le luci non rispondono con chip CH340/PL2303.");
    breakChoice_->callback(CB(applyOutputSettings()), this);

    outInfo_ = new Fl_Box(1000, y, kW - 1005, 26);
    outInfo_->box(FL_THIN_DOWN_BOX);
    outInfo_->labelsize(12);
    outInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
}

// ================================================================== tab Luci
void MainWindow::buildLightsTab(int x, int y, int w, int h) {

    // ----- colonna sinistra: proiettori
    int lx = x + 10, ly = y + 25, lw = 390;
    auto* l1 = new Fl_Box(lx, y + 5, lw, 18, "Proiettori  (nessuna selezione = tutti)");
    l1->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    l1->labelfont(FL_HELVETICA_BOLD);
    fixBrowser_ = new Fl_Multi_Browser(lx, ly, lw, h - 120);
    static int widths[] = {26, 34, 150, 70, 0};
    fixBrowser_->column_widths(widths);
    fixBrowser_->column_char('\t');
    fixBrowser_->textsize(13);
    fixBrowser_->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        if (Fl::event_clicks() && Fl::event() == FL_RELEASE) { Fl::event_clicks(0); m->editFixture(); return; }
        m->onFixtureSelect();
    }, this);
    fixBrowser_->when(FL_WHEN_CHANGED | FL_WHEN_RELEASE_ALWAYS);

    int by = ly + h - 120 + 6, bw = 94;
    auto* bAdd = new Fl_Button(lx, by, bw, 26, "Aggiungi...");
    bAdd->callback(CB(addFixture()), this);
    auto* bEdit = new Fl_Button(lx + 99, by, bw, 26, "Modifica...");
    bEdit->callback(CB(editFixture()), this);
    auto* bDel = new Fl_Button(lx + 198, by, bw, 26, "Rimuovi");
    bDel->callback(CB(removeFixtures()), this);
    auto* bId = new Fl_Button(lx + 297, by, bw - 1, 26, "Identifica");
    bId->tooltip("Fa lampeggiare in bianco i proiettori selezionati per 4 secondi");
    bId->callback(CB(identifySelected()), this);
    auto* bAll = new Fl_Button(lx, by + 32, 140, 24, "Seleziona tutti");
    bAll->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->selectAll(true); }, this);
    auto* bNone = new Fl_Button(lx + 145, by + 32, 140, 24, "Nessuno");
    bNone->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->selectAll(false); }, this);

    // ----- colonna centrale: colore
    int cx = x + 420, cw = 400;
    auto* l2 = new Fl_Box(cx, y + 5, cw, 18, "Colore e intensità");
    l2->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    l2->labelfont(FL_HELVETICA_BOLD);
    chooser_ = new Fl_Color_Chooser(cx, y + 28, 320, 200);
    chooser_->mode(1); // valori 0-255
    chooser_->rgb(1, 1, 1);
    chooser_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyColor(true, false, false, 0); }, this);
    preview_ = new Fl_Box(cx + 330, y + 28, 70, 70);
    preview_->box(FL_DOWN_BOX);
    preview_->tooltip("Anteprima (colore + bianco, scalati per l'intensità)");
    targetInfo_ = new Fl_Box(cx + 330, y + 102, 70, 126);
    targetInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT | FL_ALIGN_WRAP);
    targetInfo_->labelsize(11);

    int sy = y + 245;
    whiteSl_ = new Fl_Value_Slider(cx + 80, sy, 320, 24, "Bianco:");
    whiteSl_->type(FL_HOR_NICE_SLIDER);
    whiteSl_->align(FL_ALIGN_LEFT);
    whiteSl_->bounds(0, 255); whiteSl_->step(1); whiteSl_->value(0);
    whiteSl_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyColor(false, true, false, 0); }, this);
    intensSl_ = new Fl_Value_Slider(cx + 80, sy + 32, 320, 24, "Intensità:");
    intensSl_->type(FL_HOR_NICE_SLIDER);
    intensSl_->align(FL_ALIGN_LEFT);
    intensSl_->bounds(0, 255); intensSl_->step(1); intensSl_->value(255);
    intensSl_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyColor(false, false, true, 0); }, this);
    fadeIn_ = new Fl_Value_Input(cx + 80, sy + 64, 80, 24, "Dissolv. ms:");
    fadeIn_->bounds(0, 60000); fadeIn_->step(100); fadeIn_->value(500);
    fadeIn_->tooltip("Durata della dissolvenza per i colori rapidi e il pulsante Applica");
    auto* apply = new Fl_Button(cx + 170, sy + 64, 230, 24, "Applica tutto con dissolvenza");
    apply->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->applyColor(true, true, true, (int)m->fadeIn_->value());
    }, this);

    auto* l3 = new Fl_Box(cx, sy + 100, cw, 18, "Colori rapidi");
    l3->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    for (int i = 0; i < 10; ++i) {
        int bx = cx + (i % 5) * 80, byy = sy + 122 + (i / 5) * 44;
        auto* b = new Fl_Button(bx, byy, 76, 40, kSwatches[i].name);
        const auto& s = kSwatches[i];
        Fl_Color c = s.w ? fl_rgb_color(255, 250, 235) : fl_rgb_color(s.r, s.g, s.b);
        b->color(c);
        b->labelcolor((s.r + s.g + s.b + s.w * 3) > 380 && i != 9 ? FL_BLACK : FL_WHITE);
        if (i == 9) b->color(fl_rgb_color(30, 30, 30));
        swatchRefs_[i] = {this, i};
        b->callback([](Fl_Widget*, void* d) { auto* r = static_cast<SwatchRef*>(d); r->mw->applySwatch(r->idx); }, &swatchRefs_[i]);
    }

    // ----- effetti del proiettore (canali strobo / funzione / velocità dei PAR a 7-8 canali)
    int ey = sy + 222;
    auto* l6 = new Fl_Box(cx, ey, cw, 18, "Effetti del proiettore (strobo, programmi interni)");
    l6->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    l6->labelfont(FL_HELVETICA_BOLD);
    strobeSl_ = new Fl_Value_Slider(cx + 80, ey + 22, 320, 22, "Strobo:");
    strobeSl_->type(FL_HOR_NICE_SLIDER);
    strobeSl_->align(FL_ALIGN_LEFT);
    strobeSl_->bounds(0, 255); strobeSl_->step(1); strobeSl_->value(0);
    strobeSl_->tooltip("0 = luce fissa. Valori più alti = lampeggio più veloce (dipende dal modello di PAR)");
    strobeSl_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyFx(true, false, false); }, this);
    fxChoice_ = new Fl_Choice(cx + 80, ey + 50, 320, 22, "Funzione:");
    fxChoice_->tooltip("Programmi interni del PAR (canale Funzione). Con \"Nessuna\" i colori si comandano dal PC.");
    fxChoice_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->onFxChoice(); }, this);
    fxSl_ = new Fl_Value_Slider(cx + 80, ey + 76, 320, 22, "Valore:");
    fxSl_->type(FL_HOR_NICE_SLIDER);
    fxSl_->align(FL_ALIGN_LEFT);
    fxSl_->bounds(0, 255); fxSl_->step(1); fxSl_->value(0);
    fxSl_->tooltip("Valore esatto del canale Funzione (alcuni PAR hanno sotto-programmi dentro ogni intervallo)");
    fxSl_->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->syncFxChoice((int)m->fxSl_->value());
        m->applyFx(false, true, false);
    }, this);
    speedSl_ = new Fl_Value_Slider(cx + 80, ey + 104, 320, 22, "Velocità:");
    speedSl_->type(FL_HOR_NICE_SLIDER);
    speedSl_->align(FL_ALIGN_LEFT);
    speedSl_->bounds(0, 255); speedSl_->step(1); speedSl_->value(0);
    speedSl_->tooltip("Velocità del programma scelto (con \"Colore statico\" di solito sceglie il colore)");
    speedSl_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyFx(false, false, true); }, this);
    auto* bReset = new Fl_Button(cx + 80, ey + 132, 150, 24, "Azzera effetti");
    bReset->tooltip("Strobo, funzione e velocità a 0: il PAR torna a seguire i colori del PC");
    bReset->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->strobeSl_->value(0); m->fxSl_->value(0); m->speedSl_->value(0);
        m->syncFxChoice(0);
        m->applyFx(true, true, true);
    }, this);
    fxInfo_ = new Fl_Box(cx + 235, ey + 132, cw - 235, 24);
    fxInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
    fxInfo_->labelsize(11);

    // ----- colonna destra: master e scenari
    int rx = x + 840, rw = w - 850;
    auto* l4 = new Fl_Box(rx, y + 5, 80, 18, "Master");
    l4->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    l4->labelfont(FL_HELVETICA_BOLD);
    masterSl_ = new Fl_Value_Slider(rx + 10, y + 28, 50, 230);
    masterSl_->type(FL_VERT_NICE_SLIDER);
    masterSl_->bounds(255, 0); masterSl_->step(1); masterSl_->value(255);
    masterSl_->callback([](Fl_Widget* w, void* d) {
        static_cast<MainWindow*>(d)->show_.setMaster((int)static_cast<Fl_Value_Slider*>(w)->value());
    }, this);
    blackoutBtn_ = new Fl_Light_Button(rx, y + 265, 80, 34, "Blackout");
    blackoutBtn_->selection_color(FL_RED);
    blackoutBtn_->callback([](Fl_Widget* w, void* d) {
        static_cast<MainWindow*>(d)->show_.setBlackout(static_cast<Fl_Light_Button*>(w)->value() != 0);
    }, this);

    int sx = rx + 95, sw = rw - 95;
    auto* l5 = new Fl_Box(sx, y + 5, sw, 18, "Scenari (doppio clic = richiama)");
    l5->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    l5->labelfont(FL_HELVETICA_BOLD);
    sceneBrowser_ = new Fl_Hold_Browser(sx, y + 28, sw, h - 230);
    sceneBrowser_->textsize(13);
    sceneBrowser_->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        int i = m->sceneBrowser_->value();
        if (i < 1 || i > (int)m->sceneNames_.size()) return;
        m->sceneName_->value(m->sceneNames_[i - 1].c_str());
        for (auto& s : m->show_.scenes()) if (s.name == m->sceneNames_[i - 1]) m->sceneFade_->value(s.fadeMs);
        if (Fl::event_clicks()) { Fl::event_clicks(0); m->recallScene(); }
    }, this);

    int qy = y + 28 + h - 230 + 8;
    sceneName_ = new Fl_Input(sx + 50, qy, sw - 50, 24, "Nome:");
    sceneName_->maximum_size(40);
    sceneFade_ = new Fl_Value_Input(sx + 50, qy + 30, 70, 24, "Fade:");
    sceneFade_->bounds(0, 60000); sceneFade_->step(100); sceneFade_->value(1000);
    auto* msl = new Fl_Box(sx + 122, qy + 30, 30, 24, "ms");
    msl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    sceneOnlySel_ = new Fl_Check_Button(sx + 150, qy + 30, sw - 150, 24, "solo sel.");
    sceneOnlySel_->tooltip("Salva nello scenario solo i proiettori selezionati");
    int bw2 = (sw - 10) / 3;
    auto* bSave = new Fl_Button(sx, qy + 62, bw2, 28, "Salva");
    bSave->tooltip("Salva lo stato attuale delle luci come scenario (stesso nome = sovrascrive)");
    bSave->callback(CB(saveScene()), this);
    auto* bRec = new Fl_Button(sx + bw2 + 5, qy + 62, bw2, 28, "Richiama");
    bRec->callback(CB(recallScene()), this);
    auto* bDelS = new Fl_Button(sx + 2 * bw2 + 10, qy + 62, bw2, 28, "Elimina");
    bDelS->callback(CB(deleteScene()), this);
}

// ================================================================== tab Canali
void MainWindow::buildChannelsTab(int x, int y, int w, int h) {
    faderStart_ = new Fl_Spinner(x + 120, y + 10, 70, 26, "Primo canale:");
    faderStart_->type(FL_INT_INPUT);
    faderStart_->minimum(1); faderStart_->maximum(497); faderStart_->step(16); faderStart_->value(1);
    faderStart_->callback(CB(updateFaderLabels()), this);
    auto* rel = new Fl_Button(x + 200, y + 10, 170, 26, "Rilascia tutti i canali");
    rel->tooltip("Rimuove i valori manuali: i canali tornano a seguire proiettori e scenari");
    rel->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->show_.clearOverrides();
        m->updateFaderLabels();
    }, this);
    auto* hint = new Fl_Box(x + 380, y + 10, w - 390, 26,
                            "Muovere un fader imposta il canale a mano (rosso nel monitor). Utile per provare canali di strobo/modo.");
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
    hint->labelsize(12);

    int fw = (w - 20) / 16;
    for (int i = 0; i < 16; ++i) {
        int fx = x + 10 + i * fw;
        faderVal_[i] = new Fl_Box(fx, y + 44, fw - 4, 18);
        faderVal_[i]->labelsize(12);
        faders_[i] = new Fl_Slider(fx + (fw - 30) / 2, y + 64, 30, 170);
        faders_[i]->type(FL_VERT_NICE_SLIDER);
        faders_[i]->bounds(255, 0);
        faders_[i]->step(1);
        faderRefs_[i] = {this, i};
        faders_[i]->callback([](Fl_Widget*, void* d) { auto* r = static_cast<FaderRef*>(d); r->mw->onFader(r->idx); }, &faderRefs_[i]);
        faderNum_[i] = new Fl_Box(fx, y + 236, fw - 4, 18);
        faderNum_[i]->labelsize(12);
        faderNum_[i]->labelfont(FL_HELVETICA_BOLD);
    }
    auto* ml = new Fl_Box(x + 10, y + 262, 400, 18, "Uscita DMX (512 canali) - passa il mouse per i dettagli");
    ml->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    ml->labelfont(FL_HELVETICA_BOLD);
    monitor_ = new ChannelMonitor(x + 10, y + 282, w - 20, h - 292);
    updateFaderLabels();
}

void MainWindow::updateFaderLabels() {
    int start = (int)faderStart_->value();
    for (int i = 0; i < 16; ++i) {
        int ch = start + i;
        faderNumTxt_[i] = ch <= 512 ? std::to_string(ch) : "";
        faderNum_[i]->label(faderNumTxt_[i].c_str());
        bool ok = ch <= 512;
        if (ok) faders_[i]->activate(); else faders_[i]->deactivate();
        int ov = ok ? show_.override_(ch) : -1;
        faderNum_[i]->labelcolor(ov >= 0 ? FL_RED : FL_FOREGROUND_COLOR);
        faderNum_[i]->redraw();
    }
}

void MainWindow::onFader(int i) {
    int ch = (int)faderStart_->value() + i;
    if (ch > 512) return;
    show_.setOverride(ch, (int)faders_[i]->value());
    faderNum_[i]->labelcolor(FL_RED);
    faderNum_[i]->redraw();
}

// ================================================================== porte / uscita
void MainWindow::refreshPorts() {
    std::string current = portChoice_->value() >= 0 && portChoice_->value() < (int)ports_.size()
                              ? ports_[portChoice_->value()].path : preferredPort_;
    ports_ = SerialPort::list();
    portChoice_->clear();
    int sel = -1;
    for (size_t i = 0; i < ports_.size(); ++i) {
        std::string lab = ports_[i].path;
        if (!ports_[i].description.empty()) lab += "  -  " + ports_[i].description;
        std::string esc;
        for (char c : lab) { if (c == '/' || c == '&' || c == '_' || c == '\\') esc += '\\'; esc += c; }
        portChoice_->add(esc.c_str());
        if (ports_[i].path == current) sel = (int)i;
    }
    if (sel < 0 && !ports_.empty()) {
        // preferisce un adattatore USB riconoscibile
        for (size_t i = 0; i < ports_.size() && sel < 0; ++i) {
            const std::string& d = ports_[i].description;
            const std::string& p = ports_[i].path;
            if (d.find("USB") != std::string::npos || d.find("FTDI") != std::string::npos || d.find("CH34") != std::string::npos ||
                p.find("usbserial") != std::string::npos || p.find("ttyUSB") != std::string::npos || p.find("wchusb") != std::string::npos)
                sel = (int)i;
        }
        if (sel < 0) sel = 0;
    }
    if (sel >= 0) portChoice_->value(sel);
    if (ports_.empty()) setStatus("Nessuna porta seriale trovata: collega l'adattatore USB-RS485 e premi Aggiorna.");
    else setStatus(std::to_string(ports_.size()) + " porte seriali trovate.");
    portChoice_->redraw();
}

void MainWindow::applyOutputSettings() {
    out_.setFrameRate((int)fpsSpin_->value());
    out_.setChannelCount((int)chanSpin_->value());
    out_.setBreakMode(breakChoice_->value() == 1 ? DmxOutput::BreakMode::BaudSwitch : DmxOutput::BreakMode::Native);
}

void MainWindow::toggleConnect() {
    if (out_.running() || !out_.portName().empty()) {
        out_.stop();
        connectBtn_->value(0);
        connectBtn_->label("Connetti");
        setStatus("Uscita DMX fermata.");
        wasRunning_ = false;
        return;
    }
    int i = portChoice_->value();
    if (i < 0 || i >= (int)ports_.size()) {
        connectBtn_->value(0);
        fl_alert("Seleziona prima la porta dell'adattatore USB-RS485.");
        return;
    }
    applyOutputSettings();
    std::string err;
    if (!out_.start(ports_[i].path, err)) {
        connectBtn_->value(0);
        fl_alert("Impossibile aprire %s:\n%s", ports_[i].path.c_str(), err.c_str());
        return;
    }
    preferredPort_ = ports_[i].path;
    connectBtn_->value(1);
    connectBtn_->label("Disconnetti");
    wasRunning_ = true;
    setStatus("Uscita DMX attiva su " + ports_[i].path);
    lastChange_ = Show::now(); // salva la porta preferita
}

// ================================================================== nodi
void MainWindow::refreshFixtures(bool keepSelection) {
    std::vector<int> sel = keepSelection ? selectedIds() : std::vector<int>{};
    auto fx = show_.fixtures();
    fixBrowser_->clear();
    for (auto& f : fx) {
        Profile p;
        show_.findProfile(f.profile, p);
        char col[24];
        std::snprintf(col, sizeof col, "@B%u@.", (unsigned)lookColor(f.to));
        std::string line = std::string(col) + " \t" + cell(std::to_string(f.id)) + "\t" + cell(f.name) + "\t" +
                           cell(std::to_string(f.addr) + "-" + std::to_string(f.addr + p.footprint() - 1)) + "\t" + cell(f.profile) +
                           (f.to.fx ? "  [FX]" : "") + (f.to.strobe ? "  [S]" : "");
        fixBrowser_->add(line.c_str(), (void*)(intptr_t)f.id);
        if (std::find(sel.begin(), sel.end(), f.id) != sel.end()) fixBrowser_->select(fixBrowser_->size(), 1);
    }
    shownRev_ = show_.revision();
}

std::vector<int> MainWindow::selectedIds() const {
    std::vector<int> ids;
    for (int i = 1; i <= fixBrowser_->size(); ++i)
        if (fixBrowser_->selected(i)) ids.push_back((int)(intptr_t)fixBrowser_->data(i));
    return ids;
}

void MainWindow::selectAll(bool on) {
    for (int i = 1; i <= fixBrowser_->size(); ++i) fixBrowser_->select(i, on ? 1 : 0);
    onFixtureSelect();
}

void MainWindow::onFixtureSelect() {
    refreshFxControls();
    auto ids = selectedIds();
    Look l;
    if (!ids.empty() && show_.targetLook(ids.front(), l)) loadLookIntoControls(l);
    else updatePreview();
}

void MainWindow::loadLookIntoControls(const Look& l) {
    chooser_->rgb(l.r / 255.0, l.g / 255.0, l.b / 255.0);
    whiteSl_->value(std::lround(l.w));
    intensSl_->value(std::lround(l.i));
    if (strobeSl_) {
        strobeSl_->value(l.strobe);
        fxSl_->value(l.fx);
        speedSl_->value(l.speed);
        syncFxChoice(l.fx);
    }
    updatePreview();
}

void MainWindow::updatePreview() {
    Look l;
    l.r = chooser_->r() * 255; l.g = chooser_->g() * 255; l.b = chooser_->b() * 255;
    l.w = whiteSl_->value(); l.i = intensSl_->value();
    preview_->color(lookColor(l));
    preview_->redraw();
    auto ids = selectedIds();
    char b[160];
    std::snprintf(b, sizeof b, "R %d\nG %d\nB %d\nW %d\nInt %d\n%s", (int)std::lround(l.r), (int)std::lround(l.g),
                  (int)std::lround(l.b), (int)l.w, (int)l.i,
                  ids.empty() ? "-> tutti" : ("-> " + std::to_string(ids.size()) + " sel.").c_str());
    targetTxt_ = b;
    targetInfo_->label(targetTxt_.c_str());
    targetInfo_->redraw();
}

void MainWindow::addFixture() {
    FixtureForm f;
    auto fx = show_.fixtures();
    f.profile = fx.empty() ? "par7" : fx.back().profile;
    Profile p;
    show_.findProfile(f.profile, p);
    f.addr = show_.nextFreeAddress(p.footprint());
    f.name = "";
    if (!fixtureDialog(show_, f, true, 0)) return;
    show_.findProfile(f.profile, p);
    int added = 0;
    for (int n = 0; n < f.count; ++n) {
        int addr = f.addr + n * p.footprint();
        std::string name = f.name;
        if (!name.empty() && f.count > 1) name += " " + std::to_string(n + 1);
        std::string err;
        int id = show_.addFixture(name, addr, f.profile, false, err);
        if (!id) {
            int r = fl_choice("Nodo all'indirizzo %d: %s.", "Salta", "Aggiungi comunque", "Interrompi", addr, err.c_str());
            if (r == 1) id = show_.addFixture(name, addr, f.profile, true, err);
            if (!id && r == 1) fl_alert("%s", err.c_str());
            if (r == 2) break;
        }
        if (id) ++added;
    }
    refreshFixtures();
    refreshScenes();
    setStatus(std::to_string(added) + " proiettori aggiunti.");
}

void MainWindow::editFixture() {
    auto ids = selectedIds();
    if (ids.size() != 1) { fl_message("Seleziona un solo proiettore da modificare."); return; }
    for (auto& fx : show_.fixtures()) {
        if (fx.id != ids[0]) continue;
        FixtureForm f;
        f.name = fx.name; f.addr = fx.addr; f.profile = fx.profile;
        if (!fixtureDialog(show_, f, false, fx.id)) return;
        std::string err;
        if (!show_.updateFixture(fx.id, f.name, f.addr, f.profile, false, err)) {
            if (fl_choice("%s.", "Annulla", "Salva comunque", nullptr, err.c_str()) == 1)
                show_.updateFixture(fx.id, f.name, f.addr, f.profile, true, err);
        }
        refreshFixtures();
        return;
    }
}

void MainWindow::removeFixtures() {
    auto ids = selectedIds();
    if (ids.empty()) { fl_message("Seleziona i proiettori da rimuovere."); return; }
    if (fl_choice("Rimuovere %d proiettori? Vengono tolti anche dagli scenari.", "Annulla", "Rimuovi", nullptr, (int)ids.size()) != 1) return;
    for (int id : ids) show_.removeFixture(id);
    refreshFixtures(false);
}

void MainWindow::identifySelected() {
    auto ids = selectedIds();
    if (ids.empty()) { fl_message("Seleziona i proiettori da identificare."); return; }
    for (int id : ids) show_.identify(id, 4.0);
    if (!out_.running()) setStatus("Attenzione: uscita DMX non connessa.");
}

// ================================================================== colore
void MainWindow::applyColor(bool rgb, bool white, bool intensity, int fadeMs) {
    Show::SetArgs a;
    if (rgb) { a.hasR = a.hasG = a.hasB = true; a.r = chooser_->r() * 255; a.g = chooser_->g() * 255; a.b = chooser_->b() * 255; }
    if (white) { a.hasW = true; a.w = whiteSl_->value(); }
    if (intensity) { a.hasI = true; a.i = intensSl_->value(); }
    a.fadeMs = fadeMs;
    show_.set(selectedIds(), a);
    updatePreview();
}

void MainWindow::applySwatch(int idx) {
    const SwatchDef& s = kSwatches[idx];
    Show::SetArgs a;
    a.hasR = a.hasG = a.hasB = a.hasW = a.hasI = true;
    a.r = s.r; a.g = s.g; a.b = s.b; a.w = s.w;
    if (idx == 9) a.i = 0;
    else {
        if (intensSl_->value() < 1) intensSl_->value(255);
        a.i = intensSl_->value();
    }
    a.fadeMs = (int)fadeIn_->value();
    show_.set(selectedIds(), a);
    Look l; l.r = a.r; l.g = a.g; l.b = a.b; l.w = a.w; l.i = a.i;
    loadLookIntoControls(l);
}

// ================================================================== scenari
void MainWindow::refreshScenes() {
    int keep = sceneBrowser_->value();
    auto sc = show_.scenes();
    std::string active = show_.activeScene();
    sceneBrowser_->clear();
    sceneNames_.clear();
    for (auto& s : sc) {
        std::string line = (s.name == active ? "@b" : "") + cell(s.name + "   (" + std::to_string(s.fadeMs) + " ms, " +
                                                                 std::to_string(s.looks.size()) + " nodi)");
        sceneBrowser_->add(line.c_str());
        sceneNames_.push_back(s.name);
    }
    if (keep > 0 && keep <= sceneBrowser_->size()) sceneBrowser_->value(keep);
    if (sceneChoice_) {
        int k2 = sceneChoice_->value();
        sceneChoice_->clear();
        for (auto& s : sc) {
            std::string esc;
            for (char c : s.name) { if (c == '/' || c == '&' || c == '_' || c == '\\') esc += '\\'; esc += c; }
            sceneChoice_->add(esc.c_str());
        }
        sceneChoice_->value(k2 >= 0 && k2 < (int)sc.size() ? k2 : (sc.empty() ? -1 : 0));
    }
}

void MainWindow::saveScene() {
    std::string name = sceneName_->value();
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.empty()) { fl_message("Scrivi un nome per lo scenario."); return; }
    for (auto& s : show_.scenes())
        if (s.name == name && fl_choice("Lo scenario \"%s\" esiste già. Sovrascriverlo?", "Annulla", "Sovrascrivi", nullptr, name.c_str()) != 1)
            return;
    std::vector<int> ids;
    if (sceneOnlySel_->value()) {
        ids = selectedIds();
        if (ids.empty()) { fl_message("Nessun proiettore selezionato."); return; }
    }
    std::string err;
    if (!show_.saveScene(name, (int)sceneFade_->value(), ids, err)) { fl_alert("%s", err.c_str()); return; }
    refreshScenes();
    setStatus("Scenario \"" + name + "\" salvato.");
}

void MainWindow::recallScene() {
    int i = sceneBrowser_->value();
    if (i < 1 || i > (int)sceneNames_.size()) { fl_message("Seleziona uno scenario."); return; }
    show_.recallScene(sceneNames_[i - 1], (int)sceneFade_->value());
    blackoutBtn_->value(0);
    refreshScenes();
    refreshFixtures();
    onFixtureSelect();
    setStatus("Scenario \"" + sceneNames_[i - 1] + "\" richiamato.");
}

void MainWindow::deleteScene() {
    int i = sceneBrowser_->value();
    if (i < 1 || i > (int)sceneNames_.size()) { fl_message("Seleziona uno scenario."); return; }
    std::string n = sceneNames_[i - 1];
    if (fl_choice("Eliminare lo scenario \"%s\"?", "Annulla", "Elimina", nullptr, n.c_str()) != 1) return;
    show_.deleteScene(n);
    refreshScenes();
}

// ================================================================== file
json::Value MainWindow::settingsJson() const {
    json::Value s = json::Value::object();
    s.set("port", preferredPort_);
    s.set("fps", (int)fpsSpin_->value());
    s.set("channels", (int)chanSpin_->value());
    s.set("break", breakChoice_->value() == 1 ? "baud" : "native");
    s.set("fade", (int)fadeIn_->value());
    return s;
}

void MainWindow::applySettingsJson(const json::Value& s) {
    if (!s.isObject()) return;
    preferredPort_ = s["port"].asString(preferredPort_);
    fpsSpin_->value(std::clamp(s["fps"].asInt(30), 1, 44));
    chanSpin_->value(std::clamp(s["channels"].asInt(512), 24, 512));
    breakChoice_->value(s["break"].asString("native") == "baud" ? 1 : 0);
    fadeIn_->value(std::clamp(s["fade"].asInt(500), 0, 60000));
    applyOutputSettings();
}

bool MainWindow::saveTo(const std::string& path, bool quiet) {
    json::Value v = show_.toJson();
    v.set("settings", settingsJson());
    std::string err;
    if (!json::saveFile(path, v, &err)) {
        if (!quiet) fl_alert("Salvataggio non riuscito:\n%s", err.c_str());
        return false;
    }
    return true;
}

bool MainWindow::loadFrom(const std::string& path, bool quiet) {
    json::Value v;
    std::string err;
    if (!json::loadFile(path, v, &err) || !show_.fromJson(v, err)) {
        if (!quiet) fl_alert("Impossibile aprire lo show:\n%s", err.c_str());
        return false;
    }
    applySettingsJson(v["settings"]);
    masterSl_->value(show_.master());
    blackoutBtn_->value(0);
    refreshFixtures(false);
    refreshScenes();
    refreshCueLists(0);
    updateFaderLabels();
    onFixtureSelect();
    return true;
}

void MainWindow::newShow() {
    if (fl_choice("Creare un nuovo show vuoto? Proiettori e scenari attuali verranno rimossi\n"
                  "(salvali prima con File > Salva show con nome se ti servono).", "Annulla", "Nuovo", nullptr) != 1) return;
    show_.clear();
    currentFile_.clear();
    masterSl_->value(255);
    blackoutBtn_->value(0);
    refreshFixtures(false);
    refreshScenes();
    refreshCueLists(-1);
    updateFaderLabels();
}

void MainWindow::openShow() {
    Fl_Native_File_Chooser fc;
    fc.title("Apri show DMX");
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    fc.filter("Show DMX\t*.json");
    if (fc.show() != 0) return;
    if (loadFrom(fc.filename(), false)) {
        currentFile_ = fc.filename();
        setStatus("Aperto " + currentFile_);
    }
}

void MainWindow::saveShowAs() {
    Fl_Native_File_Chooser fc;
    fc.title("Salva show DMX");
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.filter("Show DMX\t*.json");
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
    fc.preset_file(currentFile_.empty() ? "show.json" : std::filesystem::u8path(currentFile_).filename().u8string().c_str());
    if (fc.show() != 0) return;
    std::string path = fc.filename();
    if (std::filesystem::u8path(path).extension().empty()) path += ".json";
    if (saveTo(path, false)) {
        currentFile_ = path;
        setStatus("Salvato " + path);
    }
}

void MainWindow::loadStartup() {
    refreshPorts();
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::u8path(autosavePath_), ec)) loadFrom(autosavePath_, true);
    refreshPorts(); // riseleziona la porta preferita letta dalle impostazioni
    refreshFixtures(false);
    refreshScenes();
    refreshCueLists(0);
    savedRev_ = show_.revision();
    if (show_.fixtures().empty())
        setStatus("Inizia aggiungendo i proiettori (Aggiungi...) con lo stesso indirizzo DMX impostato sui PAR.");
}

void MainWindow::shutdown() {
    if (closing_) return;
    closing_ = true;
    saveTo(autosavePath_, true);
    out_.stop(); // all'arresto i proiettori mantengono l'ultimo frame o si spengono, a seconda del modello
}

// ================================================================== timer
void MainWindow::tickCb(void* d) {
    auto* m = static_cast<MainWindow*>(d);
    m->tick();
    Fl::repeat_timeout(0.1, tickCb, d);
}

void MainWindow::tick() {
    show_.tick();
    updatePlaybackUi();
    // stato uscita
    if (wasRunning_ && !out_.running()) {
        wasRunning_ = false;
        std::string e = out_.lastError();
        out_.stop();
        connectBtn_->value(0);
        connectBtn_->label("Connetti");
        setStatus("Uscita DMX interrotta: " + e);
        fl_beep();
    }
    char b[128];
    if (out_.running()) {
        auto s = out_.stats();
        std::snprintf(b, sizeof b, "%.1f fps  frame %llu  err %llu", s.fps, (unsigned long long)s.frames, (unsigned long long)s.errors);
    } else {
        std::snprintf(b, sizeof b, "Non connesso (anteprima)");
    }
    if (outInfoTxt_ != b) { outInfoTxt_ = b; outInfo_->label(outInfoTxt_.c_str()); outInfo_->redraw(); }

    // monitor: frame inviato, oppure rendering locale quando non connesso
    DmxOutput::Universe u{};
    if (out_.running()) u = out_.lastFrame();
    else show_.render(u);
    std::array<bool, 512> ov{};
    for (int c = 0; c < 512; ++c) ov[c] = show_.override_(c + 1) >= 0;
    std::array<int, 512> owner{};
    owner.fill(0);
    for (auto& f : show_.fixtures()) {
        Profile p;
        if (!show_.findProfile(f.profile, p)) continue;
        for (int c = 0; c < p.footprint() && f.addr - 1 + c < 512; ++c) owner[f.addr - 1 + c] = f.id;
    }
    if (monitor_->visible_r()) monitor_->setValues(u, ov, owner);

    // fader: mostrano il valore in uscita se non sono in manuale
    if (faders_[0]->visible_r()) {
        int start = (int)faderStart_->value();
        for (int i = 0; i < 16; ++i) {
            int ch = start + i;
            if (ch > 512) { faderValTxt_[i].clear(); faderVal_[i]->label(""); continue; }
            if (show_.override_(ch) < 0 && Fl::pushed() != faders_[i]) faders_[i]->value(u[ch - 1]);
            std::string t = std::to_string(u[ch - 1]);
            if (t != faderValTxt_[i]) { faderValTxt_[i] = t; faderVal_[i]->label(faderValTxt_[i].c_str()); faderVal_[i]->redraw(); }
        }
    }

    // aggiorna i quadratini colore dei proiettori (dopo fade/scenari)
    uint64_t rev = show_.revision();
    if (rev != shownRev_ && Fl::pushed() == nullptr) {
        auto fx = show_.fixtures();
        if ((int)fx.size() == fixBrowser_->size()) {
            for (size_t i = 0; i < fx.size(); ++i) {
                Profile p;
                show_.findProfile(fx[i].profile, p);
                char col[24];
                std::snprintf(col, sizeof col, "@B%u@.", (unsigned)lookColor(fx[i].to));
                std::string line = std::string(col) + " \t" + cell(std::to_string(fx[i].id)) + "\t" + cell(fx[i].name) + "\t" +
                                   cell(std::to_string(fx[i].addr) + "-" + std::to_string(fx[i].addr + p.footprint() - 1)) + "\t" +
                                   cell(fx[i].profile) + (fx[i].to.fx ? "  [FX]" : "") + (fx[i].to.strobe ? "  [S]" : "");
                if (line != fixBrowser_->text((int)i + 1)) fixBrowser_->text((int)i + 1, line.c_str());
            }
            shownRev_ = rev;
        } else refreshFixtures();
        std::string act = show_.activeScene();
        static std::string lastAct;
        if (act != lastAct) { lastAct = act; refreshScenes(); }
    }

    // autosalvataggio 3 s dopo l'ultima modifica
    if (rev != savedRev_) {
        if (lastChange_ == 0) lastChange_ = Show::now();
        if (Show::now() - lastChange_ > 3.0 && Fl::pushed() == nullptr) {
            if (saveTo(autosavePath_, true)) savedRev_ = rev;
            lastChange_ = 0;
        }
    } else if (lastChange_ != 0 && Show::now() - lastChange_ > 3.0) {
        saveTo(autosavePath_, true); // impostazioni (porta, fps...) cambiate
        lastChange_ = 0;
    }
}

void MainWindow::setStatus(const std::string& s) {
    statusTxt_ = "  " + s;
    status_->label(statusTxt_.c_str());
    status_->redraw();
}

// ================================================================== tab Scaletta
namespace {
std::string menuEscape(const std::string& in) {
    std::string esc;
    for (char c : in) { if (c == '/' || c == '&' || c == '_' || c == '\\') esc += '\\'; esc += c; }
    return esc;
}
std::string secs(int ms) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f s", ms / 1000.0);
    return b;
}
} // namespace

void MainWindow::buildCueTab(int x, int y, int w, int h) {
    // ----- colonna sinistra: scalette e passi
    int lx = x + 10, lw = 640;
    listChoice_ = new Fl_Choice(lx + 70, y + 8, 220, 26, "Scaletta:");
    listChoice_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshCues(0); }, this);
    auto* bNew = new Fl_Button(lx + 295, y + 8, 70, 26, "Nuova");
    bNew->callback(CB(cueNewList()), this);
    auto* bRen = new Fl_Button(lx + 368, y + 8, 80, 26, "Rinomina");
    bRen->callback(CB(cueRenameList()), this);
    auto* bDelL = new Fl_Button(lx + 451, y + 8, 70, 26, "Elimina");
    bDelL->callback(CB(cueDeleteList()), this);
    loopChk_ = new Fl_Check_Button(lx + 530, y + 8, 110, 26, "Ripeti (loop)");
    loopChk_->tooltip("Dopo l'ultimo passo la scaletta riparte dal primo");
    loopChk_->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        m->show_.setCueListLoop(m->currentList(), m->loopChk_->value() != 0);
        m->refreshCues(-2);
    }, this);

    const int listH = h - 290; // sotto: pulsanti e timeline
    cueBrowser_ = new Fl_Hold_Browser(lx, y + 42, lw, listH);
    static int widths[] = {22, 34, 200, 66, 150, 20, 20, 20, 20, 20, 20, 20, 20, 0};
    cueBrowser_->column_widths(widths);
    cueBrowser_->column_char('\t');
    cueBrowser_->textsize(13);
    cueBrowser_->callback([](Fl_Widget*, void* d) {
        auto* m = static_cast<MainWindow*>(d);
        if (Fl::event_clicks() && Fl::event() == FL_RELEASE) {
            Fl::event_clicks(0);
            int ci = m->selectedCue();
            if (ci >= 0) m->show_.goTo(m->currentList(), ci); // doppio clic: va a quel passo
            return;
        }
        m->onCueSelect();
    }, this);
    cueBrowser_->when(FL_WHEN_CHANGED | FL_WHEN_RELEASE_ALWAYS);

    int by = y + 42 + listH + 6;
    auto* bRec = new Fl_Button(lx, by, 160, 28, "Registra passo");
    bRec->tooltip("Aggiunge, dopo il passo selezionato, un passo con lo stato attuale di TUTTE le luci.\n"
                  "Dissolvenza e avvio vengono presi dai campi a destra.");
    bRec->callback(CB(cueRecord()), this);
    auto* bUpd = new Fl_Button(lx + 165, by, 160, 28, "Aggiorna luci passo");
    bUpd->tooltip("Sostituisce le luci del passo selezionato con lo stato attuale");
    bUpd->callback(CB(cueRecapture()), this);
    sceneChoice_ = new Fl_Choice(lx + 410, by, 150, 28, "Scenario:");
    auto* bSc = new Fl_Button(lx + 565, by, 75, 28, "Aggiungi");
    bSc->tooltip("Aggiunge un passo con le luci dello scenario scelto");
    bSc->callback(CB(cueFromScene()), this);

    int bw = 124;
    auto* bUp = new Fl_Button(lx, by + 34, bw, 26, "Su");
    bUp->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->cueMove(-1); }, this);
    auto* bDn = new Fl_Button(lx + (bw + 5), by + 34, bw, 26, "Giù");
    bDn->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->cueMove(1); }, this);
    auto* bDup = new Fl_Button(lx + 2 * (bw + 5), by + 34, bw, 26, "Duplica");
    bDup->callback(CB(cueDuplicate()), this);
    auto* bPrev = new Fl_Button(lx + 3 * (bw + 5), by + 34, bw, 26, "Anteprima");
    bPrev->tooltip("Mostra le luci del passo senza avviare la scaletta");
    bPrev->callback(CB(cuePreview()), this);
    auto* bDelC = new Fl_Button(lx + 4 * (bw + 5), by + 34, lw - 4 * (bw + 5), 26, "Elimina passo");
    bDelC->callback(CB(cueDelete()), this);

    // ----- colonna destra: passo selezionato + esecuzione
    int rx = x + 670, rw = w - 680;
    auto* l1 = new Fl_Box(rx, y + 8, rw, 20, "Passo selezionato");
    l1->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    l1->labelfont(FL_HELVETICA_BOLD);
    cueName_ = new Fl_Input(rx + 110, y + 32, rw - 110, 26, "Nome:");
    cueFade_ = new Fl_Value_Input(rx + 110, y + 62, 80, 26, "Dissolvenza s:");
    cueFade_->bounds(0, 600); cueFade_->step(0.1); cueFade_->value(1.0);
    cueTrigger_ = new Fl_Choice(rx + 110, y + 92, rw - 110, 26, "Avvio succ.:");
    cueTrigger_->add("Con GO (a comando)");
    cueTrigger_->add("Automatico dopo...");
    cueTrigger_->value(0);
    cueTrigger_->tooltip("Come si passa dal passo selezionato al successivo");
    cueWait_ = new Fl_Value_Input(rx + 110, y + 122, 80, 26, "Dopo s:");
    cueWait_->bounds(0.1, 86400); cueWait_->step(0.5); cueWait_->value(5.0);
    cueWait_->tooltip("Secondi dall'inizio di questo passo (dissolvenza compresa) al passo successivo");
    auto* bApply = new Fl_Button(rx + 200, y + 122, rw - 200, 26, "Salva modifiche passo");
    bApply->callback(CB(cueEditApply()), this);
    for (Fl_Widget* wdg : {(Fl_Widget*)cueFade_, (Fl_Widget*)cueTrigger_, (Fl_Widget*)cueWait_}) {
        wdg->callback([](Fl_Widget*, void* d) {
            auto* m = static_cast<MainWindow*>(d);
            if (m->cueTrigger_->value() == 1) m->cueWait_->activate(); else m->cueWait_->deactivate();
        }, this);
    }
    cueWait_->deactivate();
    auto* hint = new Fl_Box(rx, y + 152, rw, 52,
                            "Per creare un passo: imposta le luci nella scheda Luci (o con gli scenari), "
                            "poi torna qui e premi Registra passo.");
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT | FL_ALIGN_WRAP);
    hint->labelsize(12);

    auto* l2 = new Fl_Box(rx, y + 212, rw, 20, "Esecuzione");
    l2->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    l2->labelfont(FL_HELVETICA_BOLD);
    goBtn_ = new Fl_Button(rx, y + 236, rw, 80, "GO   (barra spaziatrice)");
    goBtn_->labelsize(22);
    goBtn_->labelfont(FL_HELVETICA_BOLD);
    goBtn_->color(fl_rgb_color(40, 150, 60));
    goBtn_->labelcolor(FL_WHITE);
    goBtn_->tooltip("Ferma: parte dal passo selezionato (o dal primo).\nIn esecuzione: passa al passo successivo.");
    goBtn_->callback(CB(cueGo()), this);
    int b3 = (rw - 10) / 3;
    auto* bBack = new Fl_Button(rx, y + 322, b3, 30, "@<  Indietro");
    bBack->callback(CB(cueBack()), this);
    pauseBtn_ = new Fl_Light_Button(rx + b3 + 5, y + 322, b3, 30, "Pausa");
    pauseBtn_->selection_color(FL_YELLOW);
    pauseBtn_->tooltip("Ferma il conteggio dei passi automatici (le luci restano come sono)");
    pauseBtn_->callback(CB(cuePause()), this);
    auto* bStop = new Fl_Button(rx + 2 * (b3 + 5), y + 322, rw - 2 * (b3 + 5), 30, "Stop");
    bStop->tooltip("Ferma la scaletta. Le luci restano come sono: per spegnere usa Blackout o lo scenario Spento.");
    bStop->callback(CB(cueStop()), this);

    pbInfo_ = new Fl_Box(rx, y + 360, rw, 80);
    pbInfo_->box(FL_THIN_DOWN_BOX);
    pbInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT | FL_ALIGN_WRAP);
    pbInfo_->labelsize(14);
    pbProgress_ = new Fl_Progress(rx, y + 446, rw, 24);
    pbProgress_->minimum(0);
    pbProgress_->maximum(1);
    pbProgress_->value(0);
    pbProgress_->selection_color(fl_rgb_color(60, 120, 220));
    pbProgress_->labelsize(12);

    // ----- timeline su tutta la larghezza
    int ty = y + 42 + listH + 6 + 34 + 26 + 10;
    auto* tl = new Fl_Box(x + 10, ty, 600, 18,
                          "Timeline  (clic = seleziona, doppio clic = vai al passo, trascina il bordo destro di un passo automatico = durata)");
    tl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    tl->labelfont(FL_HELVETICA_BOLD);
    tl->labelsize(12);
    timeline_ = new CueTimeline(x + 10, ty + 20, w - 20, y + h - 8 - (ty + 20));
    timeline_->onSelect = [this](int ci) {
        cueBrowser_->value(ci + 1);
        onCueSelect();
    };
    timeline_->onActivate = [this](int ci) {
        int li = currentList();
        if (li >= 0) show_.goTo(li, ci);
        blackoutBtn_->value(0);
        updatePlaybackUi();
    };
    timeline_->onWaitChanged = [this](int ci, int ms) {
        int li = currentList();
        auto cls = show_.cueLists();
        if (li < 0 || ci >= (int)cls[li].cues.size()) return;
        const Cue& c = cls[li].cues[ci];
        show_.updateCueInfo(li, ci, c.name, c.fadeMs, true, ms);
        refreshCues(ci);
        setStatus("Passo " + std::to_string(ci + 1) + ": passa al successivo dopo " + secs(ms) + ".");
    };
}

int MainWindow::currentList() const {
    auto n = (int)show_.cueLists().size();
    int v = listChoice_ ? listChoice_->value() : -1;
    return (v >= 0 && v < n) ? v : -1;
}

int MainWindow::selectedCue() const {
    int v = cueBrowser_->value();
    return v >= 1 ? v - 1 : -1;
}

void MainWindow::refreshCueLists(int select) {
    auto cl = show_.cueLists();
    int keep = select == -2 ? listChoice_->value() : select;
    listChoice_->clear();
    for (auto& l : cl) listChoice_->add(menuEscape(l.name).c_str());
    if (cl.empty()) listChoice_->value(-1);
    else listChoice_->value(std::clamp(keep < 0 ? 0 : keep, 0, (int)cl.size() - 1));
    listChoice_->redraw();
    refreshCues(0);
}

void MainWindow::refreshCues(int selectCue) {
    int li = currentList();
    int keep = selectCue == -2 ? selectedCue() : selectCue;
    cueBrowser_->clear();
    auto cls = show_.cueLists();
    auto fx = show_.fixtures();
    auto pb = show_.playback();
    if (li >= 0) {
        const CueList& cl = cls[li];
        loopChk_->value(cl.loop ? 1 : 0);
        for (size_t i = 0; i < cl.cues.size(); ++i) {
            const Cue& c = cl.cues[i];
            bool cur = pb.running && pb.list == li && pb.cue == (int)i;
            std::string trig = c.autoNext ? "auto dopo " + secs(c.waitMs) : "attende GO";
            std::string line = std::string(cur ? "@b@C2@." + std::string(">") : "@. ") + "\t" + cell(std::to_string(i + 1)) + "\t" +
                               (cur ? "@b" : "") + cell(c.name) + "\t" + cell(secs(c.fadeMs)) + "\t" + cell(trig);
            int n = 0;
            for (auto& f : fx) {
                if (n >= 8) break;
                auto it = c.looks.find(f.id);
                char col[24];
                if (it == c.looks.end()) std::snprintf(col, sizeof col, "@.");
                else std::snprintf(col, sizeof col, "@B%u@.", (unsigned)lookColor(it->second));
                line += std::string("\t") + col + " ";
                ++n;
            }
            line += "\t@. "; // colonna vuota finale: l'ultimo quadratino non si allunga fino al bordo
            cueBrowser_->add(line.c_str());
        }
        loopChk_->activate();
    } else {
        loopChk_->value(0);
        loopChk_->deactivate();
    }
    if (keep >= 0 && keep < cueBrowser_->size()) cueBrowser_->value(keep + 1);
    else if (cueBrowser_->size() > 0) cueBrowser_->value(cueBrowser_->size());
    if (timeline_) {
        std::vector<int> ids;
        for (auto& f : fx) ids.push_back(f.id);
        if (li >= 0) timeline_->setCues(cls[li].cues, ids, cls[li].loop);
        else timeline_->setCues({}, ids, false);
        timeline_->setSelected(selectedCue());
    }
    cueRev_ = show_.revision();
    shownList_ = pb.running ? pb.list : -1;
    shownCue_ = pb.running ? pb.cue : -1;
    onCueSelect();
}

void MainWindow::onCueSelect() {
    int li = currentList(), ci = selectedCue();
    if (timeline_) timeline_->setSelected(ci);
    auto cls = show_.cueLists();
    if (li >= 0 && ci >= 0 && ci < (int)cls[li].cues.size()) {
        const Cue& c = cls[li].cues[ci];
        cueName_->value(c.name.c_str());
        cueFade_->value(c.fadeMs / 1000.0);
        cueTrigger_->value(c.autoNext ? 1 : 0);
        cueWait_->value(c.waitMs / 1000.0);
    }
    if (cueTrigger_->value() == 1) cueWait_->activate(); else cueWait_->deactivate();
}

void MainWindow::cueNewList() {
    const char* n = fl_input("Nome della nuova scaletta:", ("Scaletta " + std::to_string(show_.cueLists().size() + 1)).c_str());
    if (!n || !*n) return;
    int li = show_.addCueList(n);
    refreshCueLists(li);
    setStatus(std::string("Scaletta \"") + n + "\" creata: imposta le luci e premi Registra passo.");
}

void MainWindow::cueRenameList() {
    int li = currentList();
    if (li < 0) { fl_message("Crea prima una scaletta con Nuova."); return; }
    const char* n = fl_input("Nuovo nome:", show_.cueLists()[li].name.c_str());
    if (!n || !*n) return;
    show_.renameCueList(li, n);
    refreshCueLists(li);
}

void MainWindow::cueDeleteList() {
    int li = currentList();
    if (li < 0) return;
    std::string n = show_.cueLists()[li].name;
    if (fl_choice("Eliminare la scaletta \"%s\" con tutti i suoi passi?", "Annulla", "Elimina", nullptr, n.c_str()) != 1) return;
    show_.deleteCueList(li);
    refreshCueLists(li - 1);
}

void MainWindow::cueRecord() {
    int li = currentList();
    if (li < 0) {
        li = show_.addCueList("Scaletta 1");
        refreshCueLists(li);
    }
    if (show_.fixtures().empty()) { fl_message("Aggiungi prima i proiettori nella scheda Luci."); return; }
    int pos = show_.addCueFromCurrent(li, selectedCue(), "", (int)std::lround(cueFade_->value() * 1000),
                                      cueTrigger_->value() == 1, (int)std::lround(cueWait_->value() * 1000));
    refreshCues(pos);
    setStatus("Passo " + std::to_string(pos + 1) + " registrato con lo stato attuale delle luci.");
}

void MainWindow::cueRecapture() {
    int li = currentList(), ci = selectedCue();
    if (li < 0 || ci < 0) { fl_message("Seleziona il passo da aggiornare."); return; }
    show_.recaptureCue(li, ci);
    refreshCues(ci);
    setStatus("Luci del passo " + std::to_string(ci + 1) + " aggiornate.");
}

void MainWindow::cueFromScene() {
    int si = sceneChoice_->value();
    auto sc = show_.scenes();
    if (si < 0 || si >= (int)sc.size()) { fl_message("Non ci sono scenari: salvane uno nella scheda Luci."); return; }
    int li = currentList();
    if (li < 0) {
        li = show_.addCueList("Scaletta 1");
        refreshCueLists(li);
    }
    int pos = show_.addCueFromScene(li, selectedCue(), sc[si].name, cueTrigger_->value() == 1,
                                    (int)std::lround(cueWait_->value() * 1000));
    refreshCues(pos);
}

void MainWindow::cueMove(int dir) {
    int li = currentList(), ci = selectedCue();
    if (li < 0 || ci < 0) return;
    refreshCues(show_.moveCue(li, ci, dir));
}

void MainWindow::cueDuplicate() {
    int li = currentList(), ci = selectedCue();
    if (li < 0 || ci < 0) return;
    refreshCues(show_.duplicateCue(li, ci));
}

void MainWindow::cueDelete() {
    int li = currentList(), ci = selectedCue();
    if (li < 0 || ci < 0) return;
    if (fl_choice("Eliminare il passo %d?", "Annulla", "Elimina", nullptr, ci + 1) != 1) return;
    show_.deleteCue(li, ci);
    refreshCues(std::max(0, ci - 1));
}

void MainWindow::cuePreview() {
    int li = currentList(), ci = selectedCue();
    if (li < 0 || ci < 0) return;
    show_.previewCue(li, ci);
    onFixtureSelect();
}

void MainWindow::cueEditApply() {
    int li = currentList(), ci = selectedCue();
    if (li < 0 || ci < 0) { fl_message("Seleziona un passo."); return; }
    show_.updateCueInfo(li, ci, cueName_->value(), (int)std::lround(cueFade_->value() * 1000), cueTrigger_->value() == 1,
                        (int)std::lround(std::max(0.1, cueWait_->value()) * 1000));
    refreshCues(ci);
}

void MainWindow::cueGo() {
    int li = currentList();
    if (li < 0 || show_.cueLists()[li].cues.empty()) {
        setStatus("Nessun passo da eseguire: crea una scaletta e registra i passi.");
        return;
    }
    auto pb = show_.playback();
    bool ok;
    if (!pb.running || pb.list != li) {
        int ci = selectedCue();
        ok = show_.goTo(li, ci >= 0 ? ci : 0);
    } else {
        ok = show_.go(li);
    }
    if (!ok && show_.playback().finished) setStatus("Fine della scaletta (attiva \"Ripeti\" per ricominciare dal primo passo).");
    pauseBtn_->value(0);
    blackoutBtn_->value(0);
    updatePlaybackUi();
}

void MainWindow::cueBack() {
    show_.back();
    updatePlaybackUi();
}

void MainWindow::cueStop() {
    show_.stopPlayback();
    pauseBtn_->value(0);
    updatePlaybackUi();
}

void MainWindow::cuePause() {
    show_.setPaused(pauseBtn_->value() != 0);
}

void MainWindow::updatePlaybackUi() {
    if (!pbInfo_) return;
    auto pb = show_.playback();
    std::string txt, prog;
    double frac = 0;
    if (!pb.running) {
        txt = "Scaletta ferma.\nPremi GO per partire dal passo selezionato.";
    } else {
        txt = pb.listName + "  -  passo " + std::to_string(pb.cue + 1) + "/" + std::to_string(pb.count) + ":  " + pb.cueName;
        if (pb.paused) txt += "   [IN PAUSA]";
        if (pb.nextName.empty()) txt += "\nUltimo passo.";
        else if (pb.autoNext) {
            double left = std::max(0.0, pb.wait - pb.elapsed);
            char b[64];
            std::snprintf(b, sizeof b, "%.1f s", left);
            txt += "\nSuccessivo: " + pb.nextName + "  tra " + b;
            frac = pb.wait > 0 ? std::clamp(pb.elapsed / pb.wait, 0.0, 1.0) : 1.0;
            prog = b;
        } else {
            txt += "\nSuccessivo: " + pb.nextName + "  (premi GO)";
        }
    }
    if (txt != pbInfoTxt_) { pbInfoTxt_ = txt; pbInfo_->label(pbInfoTxt_.c_str()); pbInfo_->redraw(); }
    if (prog != pbProgTxt_) { pbProgTxt_ = prog; pbProgress_->label(pbProgTxt_.c_str()); }
    if (std::fabs(pbProgress_->value() - frac) > 0.001) pbProgress_->value((float)frac);
    if (pauseBtn_->value() != (pb.paused ? 1 : 0)) pauseBtn_->value(pb.paused ? 1 : 0);
    if (timeline_) timeline_->setPlayhead(pb.running && pb.list == currentList(), pb.cue, pb.elapsed, pb.paused);

    // evidenzia il passo in corso quando cambia (anche se avanzato da solo)
    int curList = pb.running ? pb.list : -1, curCue = pb.running ? pb.cue : -1;
    if (curList != shownList_ || curCue != shownCue_) {
        if (curList >= 0 && curList == currentList()) refreshCues(curCue);
        else refreshCues(-2);
    }
}

int MainWindow::handle(int e) {
    // barra spaziatrice = GO, da qualunque scheda (non mentre si scrive in un campo di testo)
    if (e == FL_SHORTCUT && Fl::event_key() == ' ' && !(Fl::event_state() & (FL_CTRL | FL_ALT | FL_META))) {
        Fl_Widget* f = Fl::focus();
        if (!f || !dynamic_cast<Fl_Input_*>(f)) {
            cueGo();
            return 1;
        }
    }
    return Fl_Double_Window::handle(e);
}

// ================================================================== effetti
void MainWindow::refreshFxControls() {
    if (!strobeSl_) return;
    auto ids = selectedIds();
    auto fx = show_.fixtures();
    Profile p;
    bool found = false;
    for (auto& f : fx) {
        if (!ids.empty() && f.id != ids.front()) continue;
        found = show_.findProfile(f.profile, p);
        break;
    }
    bool hasS = found && p.has(ChType::Strobe), hasF = found && p.has(ChType::Function), hasV = found && p.has(ChType::Speed);
    if (hasS) strobeSl_->activate(); else strobeSl_->deactivate();
    if (hasF) { fxChoice_->activate(); fxSl_->activate(); } else { fxChoice_->deactivate(); fxSl_->deactivate(); }
    if (hasV) speedSl_->activate(); else speedSl_->deactivate();
    std::vector<FxRange> ranges = hasF ? p.functions : std::vector<FxRange>{};
    bool same = ranges.size() == fxRanges_.size();
    for (size_t i = 0; same && i < ranges.size(); ++i)
        same = ranges[i].label == fxRanges_[i].label && ranges[i].from == fxRanges_[i].from && ranges[i].to == fxRanges_[i].to;
    if (!same) {
        fxRanges_ = ranges;
        fxChoice_->clear();
        for (auto& r : fxRanges_) {
            std::string lab = r.label + "  (" + std::to_string(r.from) + "-" + std::to_string(r.to) + ")";
            std::string esc;
            for (char c : lab) { if (c == '/' || c == '&' || c == '_' || c == '\\') esc += '\\'; esc += c; }
            fxChoice_->add(esc.c_str());
        }
        syncFxChoice((int)fxSl_->value());
    }
    if (!found) fxInfoTxt_ = "Nessun proiettore.";
    else if (!hasS && !hasF && !hasV)
        fxInfoTxt_ = "Il profilo " + p.key + " non ha canali effetto: usa un profilo a 7-8 canali (Luci > Cambia profilo).";
    else fxInfoTxt_ = "Profilo " + p.key + ". Valori da verificare sul manuale del PAR.";
    fxInfo_->label(fxInfoTxt_.c_str());
    fxInfo_->redraw();
}

void MainWindow::syncFxChoice(int value) {
    if (!fxChoice_) return;
    int sel = -1;
    for (size_t i = 0; i < fxRanges_.size(); ++i)
        if (value >= fxRanges_[i].from && value <= fxRanges_[i].to) { sel = (int)i; break; }
    fxChoice_->value(sel);
    fxChoice_->redraw();
}

void MainWindow::onFxChoice() {
    int i = fxChoice_->value();
    if (i < 0 || i >= (int)fxRanges_.size()) return;
    fxSl_->value(fxRanges_[i].from);
    applyFx(false, true, false);
}

void MainWindow::applyFx(bool strobe, bool fx, bool speed) {
    Show::SetArgs a;
    if (strobe) { a.hasStrobe = true; a.strobe = (int)strobeSl_->value(); }
    if (fx) { a.hasFx = true; a.fx = (int)fxSl_->value(); }
    if (speed) { a.hasSpeed = true; a.speed = (int)speedSl_->value(); }
    show_.set(selectedIds(), a);
}

void MainWindow::reassignFixtures() {
    auto ids = selectedIds();
    auto fx = show_.fixtures();
    if (fx.empty()) { fl_message("Non ci sono proiettori."); return; }
    int count = ids.empty() ? (int)fx.size() : (int)ids.size();
    std::string profile = "par8";
    int start = 1;
    for (auto& f : fx) if (ids.empty() || f.id == ids.front()) { start = f.addr; break; }
    if (!reassignDialog(show_, count, profile, start)) return;
    std::string err;
    if (!show_.reassign(ids, profile, start, err)) { fl_alert("%s", err.c_str()); return; }
    refreshFixtures();
    onFixtureSelect();
    setStatus("Profilo " + profile + " assegnato a " + std::to_string(count) +
              " proiettori: imposta sui PAR gli stessi indirizzi e la stessa modalità canali.");
}
