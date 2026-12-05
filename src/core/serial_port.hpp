// Porta seriale multipiattaforma (Windows / macOS / Linux) per adattatori USB-RS485.
// Configurazione DMX512: 250000 baud, 8 bit, nessuna parità, 2 stop bit (8N2).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct PortInfo {
    std::string path;        // "COM5", "/dev/cu.usbserial-A10KXYZ", "/dev/ttyUSB0"
    std::string description; // nome leggibile (se disponibile)
};

class SerialPort {
public:
    SerialPort();
    ~SerialPort();
    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    static std::vector<PortInfo> list();

    bool open(const std::string& path, int baud = 250000);
    void close();
    bool isOpen() const;

    bool setBaud(int baud);           // cambio velocità mantenendo 8N2
    bool setBreak(bool on);           // linea in stato BREAK (0 logico) / rilascio
    bool write(const uint8_t* data, size_t len);
    void drain();                     // attende lo svuotamento del buffer di trasmissione del driver

    const std::string& lastError() const { return err_; }
    const std::string& path() const { return path_; }

private:
    bool configure(int baud);
    std::string err_;
    std::string path_;
#ifdef _WIN32
    void* h_ = nullptr; // HANDLE
#else
    int fd_ = -1;
#endif
};
