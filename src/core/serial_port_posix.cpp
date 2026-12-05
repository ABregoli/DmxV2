#ifndef _WIN32
#include "serial_port.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#ifdef __APPLE__
#include <IOKit/serial/ioss.h>
#endif

#ifdef __linux__
#include <climits>
#include <cstdlib>
// definita in serial_linux_baud.cpp (termios2: velocità arbitrarie come 250000)
extern "C" int dmx_linux_set_custom_baud(int fd, int baud);
#endif

static std::string sysError(const std::string& what) {
    return what + ": " + std::strerror(errno);
}

SerialPort::SerialPort() = default;
SerialPort::~SerialPort() { close(); }

std::vector<PortInfo> SerialPort::list() {
    std::vector<PortInfo> out;
#ifdef __APPLE__
    const char* dir = "/dev";
#else
    const char* dir = "/dev";
#endif
    if (DIR* d = opendir(dir)) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
#ifdef __APPLE__
            bool ok = n.rfind("cu.", 0) == 0 && n.find("Bluetooth") == std::string::npos &&
                      n.find("debug-console") == std::string::npos;
#else
            bool ok = n.rfind("ttyUSB", 0) == 0 || n.rfind("ttyACM", 0) == 0 || n.rfind("ttyAMA", 0) == 0;
#endif
            if (ok) out.push_back({std::string(dir) + "/" + n, ""});
        }
        closedir(d);
    }
#ifdef __linux__
    // nomi leggibili da /dev/serial/by-id (es. usb-FTDI_FT232R_USB_UART_A10K...-if00-port0)
    if (DIR* d = opendir("/dev/serial/by-id")) {
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            std::string link = std::string("/dev/serial/by-id/") + e->d_name;
            char real[PATH_MAX];
            if (realpath(link.c_str(), real)) {
                for (auto& p : out) if (p.path == real) p.description = e->d_name;
            }
        }
        closedir(d);
    }
#endif
    std::sort(out.begin(), out.end(), [](const PortInfo& a, const PortInfo& b) { return a.path < b.path; });
    return out;
}

bool SerialPort::open(const std::string& path, int baud) {
    close();
    int fd = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        err_ = sysError("apertura " + path);
#ifdef __linux__
        if (errno == EACCES) err_ += " (aggiungi l'utente al gruppo 'dialout' e riaccedi)";
#endif
        return false;
    }
    fd_ = fd;
    path_ = path;
    // ritorna in modalità bloccante per le scritture
    int fl = fcntl(fd, F_GETFL);
    fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
#ifdef TIOCEXCL
    ioctl(fd, TIOCEXCL);
#endif
    if (!configure(baud)) { std::string e = err_; close(); err_ = e; return false; }
    tcflush(fd, TCIOFLUSH);
    return true;
}

bool SerialPort::configure(int baud) {
    termios tio;
    if (tcgetattr(fd_, &tio) != 0) { err_ = sysError("tcgetattr"); return false; }
    cfmakeraw(&tio);
    tio.c_cflag &= ~(CSIZE | PARENB | CRTSCTS);
    tio.c_cflag |= CS8 | CSTOPB | CLOCAL | CREAD; // 8N2
    tio.c_iflag &= ~(IXON | IXOFF | IXANY);
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 0;
    // velocità provvisoria standard; quella vera viene impostata dopo
    cfsetispeed(&tio, B38400);
    cfsetospeed(&tio, B38400);
    if (tcsetattr(fd_, TCSANOW, &tio) != 0) { err_ = sysError("tcsetattr"); return false; }
#if defined(__APPLE__)
    speed_t sp = (speed_t)baud;
    if (ioctl(fd_, IOSSIOSPEED, &sp) != 0) { err_ = sysError("IOSSIOSPEED " + std::to_string(baud)); return false; }
#elif defined(__linux__)
    if (dmx_linux_set_custom_baud(fd_, baud) != 0) { err_ = sysError("TCSETS2 " + std::to_string(baud)); return false; }
#else
    err_ = "piattaforma non supportata per baud " + std::to_string(baud);
    return false;
#endif
    return true;
}

void SerialPort::close() {
    if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
}

bool SerialPort::isOpen() const { return fd_ >= 0; }

bool SerialPort::setBaud(int baud) { return isOpen() && configure(baud); }

bool SerialPort::setBreak(bool on) {
    if (!isOpen()) return false;
    if (ioctl(fd_, on ? TIOCSBRK : TIOCCBRK) != 0) { err_ = sysError("TIOCSBRK"); return false; }
    return true;
}

bool SerialPort::write(const uint8_t* data, size_t len) {
    if (!isOpen()) return false;
    size_t done = 0;
    while (done < len) {
        ssize_t n = ::write(fd_, data + done, len - done);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            err_ = sysError("write");
            return false;
        }
        done += (size_t)n;
    }
    return true;
}

void SerialPort::drain() {
    if (isOpen()) tcdrain(fd_);
}

#endif
