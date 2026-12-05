// DMX V2 - controllo luci DMX512 da PC con adattatore USB-RS485.
#include "dmx_output.hpp"
#include "main_window.hpp"
#include "show.hpp"

#include <FL/Fl.H>
#include <FL/fl_ask.H>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

static fs::path dataDir() {
    fs::path p;
#ifdef _WIN32
    if (const char* a = std::getenv("APPDATA")) p = fs::path(a) / "DmxV2";
#elif defined(__APPLE__)
    if (const char* h = std::getenv("HOME")) p = fs::path(h) / "Library" / "Application Support" / "DmxV2";
#else
    if (const char* x = std::getenv("XDG_CONFIG_HOME")) p = fs::path(x) / "dmxv2";
    else if (const char* h = std::getenv("HOME")) p = fs::path(h) / ".config" / "dmxv2";
#endif
    if (p.empty()) p = fs::current_path();
    std::error_code ec;
    fs::create_directories(p, ec);
    return p;
}

static fs::path exeDir(const char* argv0) {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return fs::path(buf).parent_path();
#endif
    std::error_code ec;
#ifdef __linux__
    // lanciato dal PATH argv[0] è solo "DmxV2": il percorso vero è in /proc/self/exe
    fs::path self = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !self.empty()) return self.parent_path();
    ec.clear();
#endif
    fs::path p = fs::absolute(argv0 ? argv0 : ".", ec);
    return p.parent_path();
}

int main(int argc, char** argv) {
    Fl::scheme("gtk+");
    Fl::visible_focus(0); // i pulsanti non prendono il focus: la barra spaziatrice resta il GO della scaletta
    fl_message_title_default("DMX V2");

    Show show;
    // profili personalizzati: accanto all'eseguibile e nella cartella dati (quest'ultima vince)
    std::string perr;
    fs::path dd = dataDir();
    for (const fs::path& p : {exeDir(argc > 0 ? argv[0] : nullptr) / "profiles.json",
                              exeDir(argc > 0 ? argv[0] : nullptr) / ".." / "Resources" / "profiles.json",
                              exeDir(argc > 0 ? argv[0] : nullptr) / ".." / "share" / "dmxv2" / "profiles.json", // Linux installato
                              dd / "profiles.json"}) {
        std::error_code ec;
        if (fs::exists(p, ec) && show.loadProfilesFile(p.u8string(), &perr) < 0)
            fl_alert("Errore nel file profili %s:\n%s", p.u8string().c_str(), perr.c_str());
    }

    DmxOutput out;
    MainWindow win(show, out, dd.u8string());
    win.show(argc, argv);
    // Con il ridimensionamento di Windows al 125-150% la finestra può superare lo schermo
    // e la parte bassa (timeline della scaletta) resta fuori: in quel caso si riduce la scala FLTK.
    {
        int sx, sy, sw, sh;
        Fl::screen_work_area(sx, sy, sw, sh, win.screen_num());
        float fit = std::min(sw / (float)win.w(), (sh - 40) / (float)win.h());
        if (fit < 0.999f) {
            int n = win.screen_num();
            Fl::screen_scale(n, Fl::screen_scale(n) * std::max(0.5f, fit));
            win.position(sx, sy);
        }
    }
    win.loadStartup();
    int r = Fl::run();
    win.shutdown();
    return r;
}
