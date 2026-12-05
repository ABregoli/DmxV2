// Test del core (senza hardware): rendering, scenari, salvataggio JSON.
#include "../src/core/json.hpp"
#include "../src/core/show.hpp"

#include <cstdio>
#include <string>
#include <chrono>
#include <thread>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALLITO %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    Show s;
    std::string err;
    int a = s.addFixture("PAR A", 1, "par7", false, err);
    int b = s.addFixture("PAR B", 8, "rgb3", false, err);
    CHECK(a == 1 && b == 2);
    CHECK(s.addFixture("X", 5, "rgb3", false, err) == 0); // sovrapposto
    CHECK(err.find("sovrapposti") != std::string::npos);
    CHECK(s.nextFreeAddress(7) == 11);
    CHECK(s.scenes().size() == 9); // preimpostazioni create

    Show::SetArgs x;
    x.hasR = x.hasG = x.hasB = x.hasW = x.hasI = true;
    x.r = 255; x.g = 128; x.b = 0; x.w = 10; x.i = 200;
    s.set({}, x);
    std::array<uint8_t, 512> u{};
    s.render(u);
    // par7: Dim R G B W Strobo Modo -> il dimmer porta l'intensità, i colori restano pieni
    CHECK(u[0] == 200 && u[1] == 255 && u[2] == 128 && u[3] == 0 && u[4] == 10 && u[5] == 0 && u[6] == 0);
    // rgb3 senza bianco e senza dimmer: w sommato, poi scalato per 200/255
    CHECK(u[7] == 200 && u[8] == 108 && u[9] == 8);

    s.setMaster(128);
    s.render(u);
    CHECK(u[0] == 100);
    s.setBlackout(true);
    s.render(u);
    CHECK(u[0] == 0 && u[1] == 0 && u[7] == 0);
    s.setBlackout(false);
    s.setMaster(255);

    // override canale
    s.setOverride(300, 77);
    s.render(u);
    CHECK(u[299] == 77);
    s.clearOverrides();

    // scenario con dissolvenza
    CHECK(s.recallScene("Blu", 200));
    s.render(u);
    CHECK(u[3] < 255); // a metà strada
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    s.render(u);
    CHECK(u[0] == 255 && u[1] == 0 && u[3] == 255 && u[9] == 255);
    CHECK(s.activeScene() == "Blu");

    // salvataggio / caricamento
    CHECK(s.saveScene("Mio", 500, {a}, err));
    std::string text = s.toJson().dump();
    json::Value v;
    CHECK(json::parse(text, v, &err));
    Show s2;
    CHECK(s2.fromJson(v, err));
    CHECK(s2.fixtures().size() == 2 && s2.scenes().size() == 10);
    CHECK(s2.fixtures()[0].name == "PAR A");
    // nuovo nodo dopo il caricamento: id successivo e inserito negli scenari
    int c = s2.addFixture("PAR C", 20, "drgbw5", false, err);
    CHECK(c == 3);
    CHECK(s2.scenes()[3].looks.count(3) == 1);

    // JSON: escape e unicode
    json::Value j;
    CHECK(json::parse("{\"a\":\"\\u00e8 \\\"x\\\"\",\"n\":[1,2.5,-3]}", j, &err));
    CHECK(j["a"].asString() == "\xC3\xA8 \"x\"");
    CHECK(j["n"][1].asNumber() == 2.5);
    CHECK(!json::parse("{\"a\":}", j, &err));

    // ---- PAR 8 canali: strobo, funzione, velocità
    {
        Show q;
        std::string e;
        int p1 = q.addFixture("P1", 1, "par8", false, e);
        int p2 = q.addFixture("P2", 9, "par8", false, e);
        Profile pr;
        CHECK(q.findProfile("par8", pr) && pr.footprint() == 8 && pr.functions.size() == 6);
        Show::SetArgs a;
        a.hasR = a.hasI = true; a.r = 255; a.i = 200;
        a.hasStrobe = true; a.strobe = 120;
        a.hasFx = true; a.fx = 110;
        a.hasSpeed = true; a.speed = 77;
        a.fadeMs = 1000;
        q.set({p1}, a);
        std::array<uint8_t, 512> u{};
        q.render(u);
        // strobo/funzione/velocità arrivano subito anche durante la dissolvenza
        CHECK(u[5] == 120 && u[6] == 110 && u[7] == 77);
        CHECK(u[13] == 0 && u[14] == 0 && u[15] == 0); // P2 invariato
        // salvati negli scenari e nel file
        CHECK(q.saveScene("FX", 0, {}, e));
        json::Value v3;
        CHECK(json::parse(q.toJson().dump(), v3, &e));
        Show q3;
        CHECK(q3.fromJson(v3, e));
        Look l3;
        CHECK(q3.targetLook(p1, l3) && l3.strobe == 120 && l3.fx == 110 && l3.speed == 77);
        // riassegnazione profilo e indirizzi consecutivi
        Show q4;
        for (int i = 0; i < 4; ++i) q4.addFixture("", 1 + i * 4, "rgbw4", false, e);
        CHECK(q4.reassign({}, "par8", 1, e) == 32);
        auto fx4 = q4.fixtures();
        CHECK(fx4[0].addr == 1 && fx4[1].addr == 9 && fx4[2].addr == 17 && fx4[3].addr == 25 && fx4[3].profile == "par8");
        CHECK(q4.reassign({}, "par8", 500, e) == 0); // non c'è spazio
        (void)p2;
    }

    // ---- scaletta
    {
        Show q;
        std::string e;
        int f1 = q.addFixture("A", 1, "rgbw4", false, e);
        q.addFixture("B", 5, "rgbw4", false, e);
        int li = q.addCueList("Concerto");
        CHECK(li == 0);
        Show::SetArgs red; red.hasR = red.hasG = red.hasB = red.hasW = red.hasI = true; red.r = 255; red.i = 255;
        q.set({}, red);
        CHECK(q.addCueFromCurrent(li, -1, "Rosso", 0, false, 0) == 0);       // passo 1: aspetta GO
        Show::SetArgs blue = red; blue.r = 0; blue.b = 255;
        q.set({}, blue);
        CHECK(q.addCueFromCurrent(li, -1, "Blu", 0, true, 150) == 1);        // passo 2: avanza da solo dopo 150 ms
        CHECK(q.addCueFromScene(li, -1, "Verde", false, 0) == 2);            // passo 3 da scenario
        CHECK(q.addCueFromCurrent(li, 0, "Inserito", 0, false, 0) == 1);     // inserito dopo il primo
        CHECK(q.deleteCue(li, 1));
        CHECK(q.cueLists()[0].cues.size() == 3);

        std::array<uint8_t, 512> u{};
        CHECK(q.go(li));                         // parte dal primo
        q.render(u);
        CHECK(u[0] == 255 && u[2] == 0);         // rosso
        auto st = q.playback();
        CHECK(st.running && st.cue == 0 && st.nextName == "Blu" && !st.autoNext);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        q.render(u);
        CHECK(q.playback().cue == 0);            // manuale: non avanza da solo
        CHECK(q.go(li));                         // GO -> Blu
        q.render(u);
        CHECK(u[0] == 0 && u[2] == 255);
        CHECK(q.playback().autoNext);
        q.setPaused(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        q.render(u);
        CHECK(q.playback().cue == 1);            // in pausa resta su Blu
        q.setPaused(false);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        q.render(u);
        CHECK(q.playback().cue == 2 && q.playback().cueName == "Verde"); // avanzato da solo (dissolvenza 1 s in corso)
        CHECK(!q.go(li));                         // ultimo passo senza loop
        CHECK(q.playback().finished);
        q.setCueListLoop(li, true);
        CHECK(q.goTo(li, 2) && q.go(li) && q.playback().cue == 0); // con loop riparte dal primo
        CHECK(q.back() && q.playback().cue == 2);
        CHECK(q.moveCue(li, 2, -1) == 1 && q.playback().cue == 1);
        int d = q.duplicateCue(li, 0);
        CHECK(d == 1 && q.cueLists()[0].cues[1].name == "Rosso (copia)");
        // salvataggio
        json::Value v2;
        CHECK(json::parse(q.toJson().dump(), v2, &e));
        Show q2;
        CHECK(q2.fromJson(v2, e));
        auto cl = q2.cueLists();
        CHECK(cl.size() == 1 && cl[0].loop && cl[0].cues.size() == 4 && cl[0].cues[3].name == "Blu" && cl[0].cues[3].autoNext &&
              cl[0].cues[3].waitMs == 150);
        // rimozione nodo: sparisce dai passi
        q.removeFixture(f1);
        CHECK(q.cueLists()[0].cues[0].looks.count(f1) == 0);
        q.stopPlayback();
        CHECK(!q.playback().running);
    }

    s.removeFixture(a);
    CHECK(s.fixtures().size() == 1 && s.scenes()[0].looks.count(a) == 0);

    std::printf(g_fail ? "%d test falliti\n" : "Tutti i test superati\n", g_fail);
    return g_fail ? 1 : 0;
}
