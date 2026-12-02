// The board on a COM port: see board_link.h.
#include "board_link.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
// The "Ports (COM & LPT)" device class (devguid.h's GUID_DEVCLASS_PORTS, which MinGW's libraries do not define)
static const GUID kPortsClass = {0x4D36E978, 0xE325, 0x11CE, {0xBF, 0xC1, 0x08, 0x00, 0x2B, 0xE1, 0x03, 0x18}};
#endif

namespace studio::board {

namespace {

std::atomic<bool> g_busy{false};
std::mutex g_mx;
bool g_have = false, g_ok = false;
std::string g_msg;

#ifdef _WIN32
// One open port: the board's lines as they come, writes of whole lines.
struct Serial {
    HANDLE h = INVALID_HANDLE_VALUE;
    std::string buf;
    bool open(const std::string &port, std::string &err) {
        const std::string path = "\\\\.\\" + port;
        h = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            err = GetLastError() == ERROR_ACCESS_DENIED ? port + " is in use (a serial monitor? close it)" : "cannot open " + port;
            return false;
        }
        DCB d{};
        d.DCBlength = sizeof d;
        GetCommState(h, &d);
        d.BaudRate = 115200; d.ByteSize = 8; d.Parity = NOPARITY; d.StopBits = ONESTOPBIT;
        d.fBinary = TRUE; d.fOutxCtsFlow = FALSE; d.fOutxDsrFlow = FALSE; d.fOutX = FALSE; d.fInX = FALSE;
        d.fDtrControl = DTR_CONTROL_DISABLE;        // (DTR / RTS asserted can reset the ESP32: its auto-reset circuit)
        d.fRtsControl = RTS_CONTROL_DISABLE;
        if (!SetCommState(h, &d)) { err = "cannot set up " + port; return false; }
        COMMTIMEOUTS t{};
        t.ReadIntervalTimeout = MAXDWORD; t.ReadTotalTimeoutConstant = 20;   // a read returns what came within 20 ms
        t.WriteTotalTimeoutConstant = 500;
        SetCommTimeouts(h, &t);
        PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
        return true;
    }
    ~Serial() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    bool line_out(const std::string &s) {
        const std::string l = s + "\n";
        DWORD n = 0;
        return WriteFile(h, l.data(), static_cast<DWORD>(l.size()), &n, nullptr) && n == l.size();
    }
    // The next line that starts with `prefix` within `ms` (true), the others skipped.
    bool wait(const char *prefix, int ms, std::string &got) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        for (;;) {
            size_t nl;
            while ((nl = buf.find('\n')) != std::string::npos) {
                std::string l = buf.substr(0, nl);
                buf.erase(0, nl + 1);
                if (!l.empty() && l.back() == '\r') l.pop_back();
                if (l.compare(0, std::strlen(prefix), prefix) == 0) { got = l; return true; }
            }
            if (std::chrono::steady_clock::now() > end) return false;
            char tmp[512];
            DWORD n = 0;
            if (ReadFile(h, tmp, sizeof tmp, &n, nullptr) && n) buf.append(tmp, n);
        }
    }
};
#endif

bool transfer(const std::string &port, const std::string &name, const std::string &text, std::string &msg) {
#ifdef _WIN32
    if (port.empty()) { msg = "no board port: plug the board in (its USB port), then pick it"; return false; }
    Serial s;
    if (!s.open(port, msg)) return false;
    std::string got;
    s.line_out("pput begin");
    if (!s.wait("[CMD] pput begin", 1500, got)) {
        msg = "no answer on " + port + ": not a Ritual Machine, or a firmware without pput (DEV_SERIAL_CMD, 2026-12-02 on)";
        return false;
    }
    size_t at = 0;
    while (at < text.size()) {
        size_t nl = text.find('\n', at);
        if (nl == std::string::npos) nl = text.size();
        const std::string l = text.substr(at, nl - at);
        at = nl + 1;
        if (l.empty()) continue;
        if (l.size() > 300) { msg = "a line of the preset is too long for the board (300 characters)"; return false; }
        if (!s.line_out("pput " + l)) { msg = "the write to " + port + " failed"; return false; }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));      // (the board's receive buffer)
    }
    const std::string head = "[CMD] pput " + name + ":";
    s.line_out("pput end " + name);
    if (!s.wait(head.c_str(), 8000, got)) { msg = "the board did not answer the end of the preset"; return false; }
    const std::string answer = got.substr(6);                            // ("pput NAME: N bytes, loaded")
    if (answer.find("NOT") != std::string::npos || answer.find("loaded") == std::string::npos) {
        msg = "the board: " + answer.substr(5);
        return false;
    }
    msg = "On the board (" + port + "): presets/" + name + ".preset, playing";
    return true;
#else
    (void)port; (void)name; (void)text;
    msg = "sending to the board needs Windows' COM ports";
    return false;
#endif
}

}  // namespace

std::vector<Port> ports() {
    std::vector<Port> out;
#ifdef _WIN32
    HDEVINFO set = SetupDiGetClassDevsA(&kPortsClass, nullptr, nullptr, DIGCF_PRESENT);
    if (set == INVALID_HANDLE_VALUE) return out;
    SP_DEVINFO_DATA d{};
    d.cbSize = sizeof d;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &d); i++) {
        char friendly[256] = {}, hwid[512] = {};
        SetupDiGetDeviceRegistryPropertyA(set, &d, SPDRP_FRIENDLYNAME, nullptr, reinterpret_cast<BYTE *>(friendly), sizeof friendly - 1, nullptr);
        SetupDiGetDeviceRegistryPropertyA(set, &d, SPDRP_HARDWAREID, nullptr, reinterpret_cast<BYTE *>(hwid), sizeof hwid - 1, nullptr);
        const char *com = std::strstr(friendly, "(COM");
        if (!com) continue;
        Port p;
        p.name = std::string(com + 1, std::strcspn(com + 1, ")"));
        p.desc = friendly;
        p.esp = std::strstr(hwid, "VID_303A") != nullptr;
        if (std::strstr(hwid, "BTHENUM")) continue;                       // (a Bluetooth link: opening it waits for a phone)
        out.insert(p.esp ? out.begin() : out.end(), p);
    }
    SetupDiDestroyDeviceInfoList(set);
#endif
    return out;
}

bool busy() { return g_busy.load(); }

bool send(const std::string &port, const std::string &name, const std::string &text) {
    bool expect = false;
    if (!g_busy.compare_exchange_strong(expect, true)) return false;
    std::thread([port, name, text] {
        std::string msg;
        const bool ok = transfer(port, name, text, msg);
        {
            std::lock_guard<std::mutex> lk(g_mx);
            g_have = true; g_ok = ok; g_msg = msg;
        }
        g_busy.store(false);
    }).detach();
    return true;
}

bool poll(bool &ok, std::string &msg) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_have) return false;
    g_have = false;
    ok = g_ok;
    msg = g_msg;
    return true;
}

bool send_now(const std::string &port, const std::string &name, const std::string &text, std::string &msg) {
    return transfer(port, name, text, msg);
}

}  // namespace studio::board
