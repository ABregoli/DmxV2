// dmxcli - prova rapida dell'adattatore USB-RS485 da riga di comando.
#include "../core/dmx_output.hpp"
#include "../core/show.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static std::atomic<bool> g_quit{false};
static void onSig(int) { g_quit = true; }

static void usage() {
    std::printf(
        "dmxcli - prova uscita DMX512 su adattatore USB-RS485\n\n"
        "  dmxcli list\n"
        "  dmxcli set   <porta> <can>=<val> [<can>=<val> ...]   (es. 1=255 2=128)\n"
        "  dmxcli chase <porta> [primo] [quanti]                (un canale alla volta al 100%%)\n"
        "  dmxcli rgb   <porta> <indirizzo> [profilo]           (cicla rosso/verde/blu/bianco su un PAR)\n"
        "  dmxcli profiles\n\n"
        "Opzioni (dopo il comando): --fps N (default 30)  --break baud  --seconds N\n"
        "Ctrl+C per uscire (all'uscita viene inviato un frame tutto a zero).\n");
}

struct Opts { int fps = 30; bool baudBreak = false; double seconds = 0; };

static std::vector<std::string> parseOpts(int argc, char** argv, int from, Opts& o) {
    std::vector<std::string> pos;
    for (int i = from; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--fps" && i + 1 < argc) o.fps = std::atoi(argv[++i]);
        else if (a == "--break" && i + 1 < argc) o.baudBreak = std::string(argv[++i]) == "baud";
        else if (a == "--seconds" && i + 1 < argc) o.seconds = std::atof(argv[++i]);
        else pos.push_back(a);
    }
    return pos;
}

static bool startOut(DmxOutput& out, const std::string& port, const Opts& o) {
    out.setFrameRate(o.fps);
    out.setBreakMode(o.baudBreak ? DmxOutput::BreakMode::BaudSwitch : DmxOutput::BreakMode::Native);
    std::string err;
    if (!out.start(port, err)) { std::fprintf(stderr, "Errore: %s\n", err.c_str()); return false; }
    std::printf("Uscita DMX attiva su %s (%d fps, break %s). Ctrl+C per uscire.\n", port.c_str(), o.fps,
                breakModeName(out.breakMode()));
    return true;
}

static void runFor(DmxOutput& out, double seconds, const std::function<void(double)>& tick = nullptr) {
    auto t0 = std::chrono::steady_clock::now();
    auto lastPrint = t0;
    while (!g_quit && out.running()) {
        auto now = std::chrono::steady_clock::now();
        double el = std::chrono::duration<double>(now - t0).count();
        if (seconds > 0 && el >= seconds) break;
        if (tick) tick(el);
        if (now - lastPrint > std::chrono::seconds(1)) {
            auto s = out.stats();
            std::printf("\rframe %llu  errori %llu  %.1f fps   ", (unsigned long long)s.frames, (unsigned long long)s.errors, s.fps);
            std::fflush(stdout);
            lastPrint = now;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::printf("\n");
    if (!out.running()) std::fprintf(stderr, "%s\n", out.lastError().c_str());
}

static void blackoutAndStop(DmxOutput& out) {
    if (out.running()) {
        out.setSource([](DmxOutput::Universe& u) { u.fill(0); });
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
    out.stop();
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 1; }
    std::signal(SIGINT, onSig);
    std::signal(SIGTERM, onSig);
    std::string cmd = argv[1];
    Opts o;
    auto pos = parseOpts(argc, argv, 2, o);

    if (cmd == "list") {
        auto ports = SerialPort::list();
        if (ports.empty()) std::printf("Nessuna porta seriale trovata.\n");
        for (auto& p : ports) std::printf("%-28s %s\n", p.path.c_str(), p.description.c_str());
        return 0;
    }
    if (cmd == "profiles") {
        Show show;
        for (auto& p : show.profiles()) {
            std::printf("%-10s %-40s ", p.key.c_str(), p.label.c_str());
            for (auto& c : p.channels) std::printf("%s ", c.label.c_str());
            std::printf("\n");
        }
        return 0;
    }
    if (pos.empty()) { usage(); return 1; }
    const std::string port = pos[0];
    DmxOutput out;

    if (cmd == "set") {
        DmxOutput::Universe u{};
        for (size_t i = 1; i < pos.size(); ++i) {
            int c = 0, v = 0;
            if (std::sscanf(pos[i].c_str(), "%d=%d", &c, &v) != 2 || c < 1 || c > 512 || v < 0 || v > 255) {
                std::fprintf(stderr, "Argomento non valido: %s (atteso canale=valore, 1-512 = 0-255)\n", pos[i].c_str());
                return 1;
            }
            u[c - 1] = (uint8_t)v;
        }
        out.setSource([u](DmxOutput::Universe& dst) { dst = u; });
        if (!startOut(out, port, o)) return 2;
        runFor(out, o.seconds);
        blackoutAndStop(out);
        return 0;
    }
    if (cmd == "chase") {
        int first = pos.size() > 1 ? std::atoi(pos[1].c_str()) : 1;
        int count = pos.size() > 2 ? std::atoi(pos[2].c_str()) : 8;
        if (first < 1 || first > 512 || count < 1) { usage(); return 1; }
        std::mutex m;
        int cur = first;
        out.setSource([&](DmxOutput::Universe& u) { std::lock_guard<std::mutex> lk(m); u.fill(0); u[cur - 1] = 255; });
        if (!startOut(out, port, o)) return 2;
        int last = -1;
        runFor(out, o.seconds, [&](double el) {
            int step = (int)(el / 0.5) % count;
            if (step != last) {
                last = step;
                std::lock_guard<std::mutex> lk(m);
                cur = std::min(512, first + step);
                std::printf("\rcanale %3d al 100%%                                  ", cur);
                std::fflush(stdout);
            }
        });
        blackoutAndStop(out);
        return 0;
    }
    if (cmd == "rgb") {
        if (pos.size() < 2) { usage(); return 1; }
        int addr = std::atoi(pos[1].c_str());
        std::string prof = pos.size() > 2 ? pos[2] : "par7";
        Show show;
        std::string err;
        int id = show.addFixture("test", addr, prof, true, err);
        if (!id) { std::fprintf(stderr, "Errore: %s\n", err.c_str()); return 1; }
        out.setSource([&show](DmxOutput::Universe& u) { show.render(u); });
        if (!startOut(out, port, o)) return 2;
        const char* names[] = {"rosso", "verde", "blu", "bianco"};
        int last = -1;
        runFor(out, o.seconds, [&](double el) {
            int step = (int)(el / 1.5) % 4;
            if (step == last) return;
            last = step;
            Show::SetArgs a;
            a.hasR = a.hasG = a.hasB = a.hasW = a.hasI = true;
            a.i = 255;
            a.r = step == 0 ? 255 : 0; a.g = step == 1 ? 255 : 0; a.b = step == 2 ? 255 : 0; a.w = step == 3 ? 255 : 0;
            a.fadeMs = 300;
            show.set({}, a);
            std::printf("\r%-8s                                          ", names[step]);
            std::fflush(stdout);
        });
        blackoutAndStop(out);
        return 0;
    }
    usage();
    return 1;
}
