#ifdef _WIN32
#include "serial_port.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <initguid.h>
#include <devguid.h>
#include <setupapi.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#pragma comment(lib, "setupapi.lib")

static std::string winError(const char* what) {
    DWORD e = GetLastError();
    char buf[256] = {0};
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, buf, sizeof buf, nullptr);
    std::string m(buf);
    while (!m.empty() && (m.back() == '\n' || m.back() == '\r' || m.back() == ' ')) m.pop_back();
    return std::string(what) + ": " + m + " (" + std::to_string(e) + ")";
}

SerialPort::SerialPort() = default;
SerialPort::~SerialPort() { close(); }

std::vector<PortInfo> SerialPort::list() {
    std::vector<PortInfo> out;
    HDEVINFO devs = SetupDiGetClassDevsA(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (devs != INVALID_HANDLE_VALUE) {
        SP_DEVINFO_DATA info;
        info.cbSize = sizeof info;
        for (DWORD i = 0; SetupDiEnumDeviceInfo(devs, i, &info); ++i) {
            HKEY key = SetupDiOpenDevRegKey(devs, &info, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
            if (key == INVALID_HANDLE_VALUE) continue;
            char name[64] = {0};
            DWORD sz = sizeof name - 1, type = 0;
            LONG r = RegQueryValueExA(key, "PortName", nullptr, &type, (LPBYTE)name, &sz);
            RegCloseKey(key);
            if (r != ERROR_SUCCESS || std::strncmp(name, "COM", 3) != 0) continue;
            char friendly[256] = {0};
            DWORD fsz = 0;
            SetupDiGetDeviceRegistryPropertyA(devs, &info, SPDRP_FRIENDLYNAME, nullptr, (PBYTE)friendly, sizeof friendly - 1, &fsz);
            out.push_back({name, friendly});
        }
        SetupDiDestroyDeviceInfoList(devs);
    }
    std::sort(out.begin(), out.end(), [](const PortInfo& a, const PortInfo& b) {
        return std::atoi(a.path.c_str() + 3) < std::atoi(b.path.c_str() + 3);
    });
    return out;
}

bool SerialPort::open(const std::string& path, int baud) {
    close();
    std::string dev = path;
    if (dev.rfind("\\\\.\\", 0) != 0) dev = "\\\\.\\" + dev; // necessario per COM10+
    HANDLE h = CreateFileA(dev.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err_ = winError(("apertura " + path).c_str()); return false; }
    h_ = h;
    path_ = path;
    SetupComm(h, 4096, 4096);
    COMMTIMEOUTS to = {};
    to.ReadIntervalTimeout = MAXDWORD;   // letture non bloccanti (non usate)
    to.WriteTotalTimeoutConstant = 500;  // un frame DMX dura ~23 ms
    to.WriteTotalTimeoutMultiplier = 0;
    SetCommTimeouts(h, &to);
    if (!configure(baud)) { std::string e = err_; close(); err_ = e; return false; }
    PurgeComm(h, PURGE_TXCLEAR | PURGE_RXCLEAR);
    return true;
}

bool SerialPort::configure(int baud) {
    HANDLE h = (HANDLE)h_;
    DCB dcb = {};
    dcb.DCBlength = sizeof dcb;
    if (!GetCommState(h, &dcb)) { err_ = winError("GetCommState"); return false; }
    dcb.BaudRate = (DWORD)baud;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = TWOSTOPBITS;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fNull = FALSE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fAbortOnError = FALSE;
    if (!SetCommState(h, &dcb)) { err_ = winError(("SetCommState " + std::to_string(baud) + " baud").c_str()); return false; }
    return true;
}

void SerialPort::close() {
    if (h_) { CloseHandle((HANDLE)h_); h_ = nullptr; }
}

bool SerialPort::isOpen() const { return h_ != nullptr; }

bool SerialPort::setBaud(int baud) { return isOpen() && configure(baud); }

bool SerialPort::setBreak(bool on) {
    if (!isOpen()) return false;
    BOOL ok = on ? SetCommBreak((HANDLE)h_) : ClearCommBreak((HANDLE)h_);
    if (!ok) { err_ = winError("SetCommBreak"); return false; }
    return true;
}

bool SerialPort::write(const uint8_t* data, size_t len) {
    if (!isOpen()) return false;
    DWORD done = 0;
    if (!WriteFile((HANDLE)h_, data, (DWORD)len, &done, nullptr)) { err_ = winError("WriteFile"); return false; }
    if (done != len) { err_ = "scrittura incompleta (" + std::to_string(done) + "/" + std::to_string(len) + ")"; return false; }
    return true;
}

void SerialPort::drain() {
    if (isOpen()) FlushFileBuffers((HANDLE)h_);
}

#endif
