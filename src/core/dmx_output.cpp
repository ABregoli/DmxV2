#include "dmx_output.hpp"

#include <algorithm>
#include <chrono>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")
#endif

using Clock = std::chrono::steady_clock;

namespace {
constexpr int kDmxBaud = 250000;
constexpr int kBreakBaud = 90000;    // 0x00 a 90 kbaud = 9 bit bassi = ~100 us di BREAK
constexpr int kBreakUs = 176;        // BREAK nominale (minimo DMX 88 us)
constexpr int kMabUs = 16;           // Mark After Break (minimo 8/12 us)
constexpr double kUsPerByte = 44.0;  // 11 bit (start + 8 + 2 stop) a 250 kbaud

// attesa precisa: sleep per la parte lunga, poi attesa attiva
void preciseWait(Clock::time_point until) {
    for (;;) {
        auto now = Clock::now();
        if (now >= until) return;
        auto left = std::chrono::duration_cast<std::chrono::microseconds>(until - now).count();
        if (left > 2500) std::this_thread::sleep_for(std::chrono::microseconds(left - 2000));
        else if (left > 200) std::this_thread::yield();
    }
}
void waitUs(int us) { preciseWait(Clock::now() + std::chrono::microseconds(us)); }
} // namespace

const char* breakModeName(DmxOutput::BreakMode m) {
    return m == DmxOutput::BreakMode::Native ? "nativo" : "cambio baud";
}

DmxOutput::DmxOutput() = default;
DmxOutput::~DmxOutput() { stop(); }

bool DmxOutput::start(const std::string& port, std::string& err) {
    stop();
    if (!port_.open(port, kDmxBaud)) {
        err = port_.lastError();
        std::lock_guard<std::mutex> lk(mtx_);
        err_ = err;
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(mtx_);
        err_.clear();
        stats_ = Stats{};
    }
#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    quit_ = false;
    running_ = true;
    th_ = std::thread(&DmxOutput::loop, this);
    return true;
}

void DmxOutput::stop() {
    quit_ = true;
    if (th_.joinable()) th_.join();
    if (port_.isOpen()) {
#ifdef _WIN32
        timeEndPeriod(1);
#endif
        port_.close();
    }
    running_ = false;
}

std::string DmxOutput::portName() const { return port_.isOpen() ? port_.path() : std::string(); }

void DmxOutput::setSource(FrameSource src) {
    std::lock_guard<std::mutex> lk(mtx_);
    src_ = std::move(src);
}

void DmxOutput::setFrameRate(int fps) { fps_ = std::clamp(fps, 1, 44); }
void DmxOutput::setChannelCount(int n) { channels_ = std::clamp(n, 24, 512); }

DmxOutput::Stats DmxOutput::stats() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return stats_;
}

std::string DmxOutput::lastError() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return err_;
}

DmxOutput::Universe DmxOutput::lastFrame() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return last_;
}

bool DmxOutput::sendFrame(const Universe& u) {
    const int n = channels_;
    uint8_t buf[513];
    buf[0] = 0x00; // start code DMX
    std::copy(u.begin(), u.begin() + n, buf + 1);

    if (breakMode_ == BreakMode::Native) {
        if (!port_.setBreak(true)) return false;
        waitUs(kBreakUs);
        if (!port_.setBreak(false)) return false;
        waitUs(kMabUs);
    } else {
        if (!port_.setBaud(kBreakBaud)) return false;
        const uint8_t zero = 0;
        if (!port_.write(&zero, 1)) return false;
        port_.drain();
        waitUs(140); // 12 bit a 90 kbaud: BREAK + stop bit (= MAB)
        if (!port_.setBaud(kDmxBaud)) return false;
    }

    auto t0 = Clock::now();
    if (!port_.write(buf, (size_t)n + 1)) return false;
    port_.drain();
    // Alcuni driver USB ritornano prima che l'ultimo byte sia uscito dall'UART:
    // si aspetta comunque il tempo fisico del frame, altrimenti il BREAK successivo lo tronca.
    preciseWait(t0 + std::chrono::microseconds((long long)((n + 1) * kUsPerByte) + 150));
    return true;
}

void DmxOutput::loop() {
    Universe u{};
    auto next = Clock::now();
    auto fpsT0 = Clock::now();
    uint64_t fpsCount = 0;
    int consecutiveErrors = 0;

    while (!quit_) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            if (src_) src_(u);
        }
        bool ok = sendFrame(u);
        {
            std::lock_guard<std::mutex> lk(mtx_);
            if (ok) {
                ++stats_.frames;
                last_ = u;
                consecutiveErrors = 0;
            } else {
                ++stats_.errors;
                err_ = port_.lastError();
                ++consecutiveErrors;
            }
            ++fpsCount;
            auto now = Clock::now();
            double el = std::chrono::duration<double>(now - fpsT0).count();
            if (el >= 1.0) {
                stats_.fps = fpsCount / el;
                fpsCount = 0;
                fpsT0 = now;
            }
        }
        if (consecutiveErrors >= 20) { // adattatore scollegato
            std::lock_guard<std::mutex> lk(mtx_);
            err_ = "uscita fermata: " + err_;
            break;
        }
        if (!ok) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); continue; }

        next += std::chrono::microseconds(1000000 / std::max(1, (int)fps_));
        auto now = Clock::now();
        if (next < now) next = now; // in ritardo: si riparte senza accumulare
        else preciseWait(next);
    }
    running_ = false;
}
