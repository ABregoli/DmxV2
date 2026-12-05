// Generatore di frame DMX512 su un adattatore USB-RS485 (FT232/CH340 + MAX485 con
// direzione automatica). Un thread invia in continuo: BREAK, MAB, start code 0x00, 512 canali.
#pragma once
#include "serial_port.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

class DmxOutput {
public:
    using Universe = std::array<uint8_t, 512>;
    // chiamata dal thread di uscita prima di ogni frame per riempire i 512 canali
    using FrameSource = std::function<void(Universe&)>;

    enum class BreakMode {
        Native,     // SetCommBreak / TIOCSBRK (consigliato con FT232)
        BaudSwitch  // invia 0x00 a ~90 kbaud: utile con chip/driver che non gestiscono il BREAK
    };

    struct Stats {
        uint64_t frames = 0;
        uint64_t errors = 0;
        double fps = 0;
    };

    DmxOutput();
    ~DmxOutput();

    bool start(const std::string& port, std::string& err);
    void stop();
    bool running() const { return running_; }
    std::string portName() const;

    void setSource(FrameSource src);
    void setFrameRate(int fps);              // 1..44 (con 512 canali il massimo teorico è ~44)
    int frameRate() const { return fps_; }
    void setBreakMode(BreakMode m) { breakMode_ = m; }
    BreakMode breakMode() const { return breakMode_; }
    void setChannelCount(int n);             // 24..512: meno canali = frame più corti e fps più alti
    int channelCount() const { return channels_; }

    Stats stats() const;
    std::string lastError() const;
    Universe lastFrame() const;              // copia dell'ultimo frame inviato (per il monitor)

private:
    void loop();
    bool sendFrame(const Universe& u);

    SerialPort port_;
    std::thread th_;
    std::atomic<bool> running_{false};
    std::atomic<bool> quit_{false};
    std::atomic<int> fps_{30};
    std::atomic<int> channels_{512};
    std::atomic<BreakMode> breakMode_{BreakMode::Native};

    mutable std::mutex mtx_;  // protegge src_, err_, last_, stats_
    FrameSource src_;
    std::string err_;
    Universe last_{};
    Stats stats_;
};

const char* breakModeName(DmxOutput::BreakMode m);
