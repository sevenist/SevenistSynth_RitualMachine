// The board on a serial port: see board_link.h.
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
#else
#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <poll.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace studio::board {

namespace {

std::atomic<bool> g_busy{false};
std::mutex g_mx;
bool g_have = false, g_ok = false;
std::string g_msg;

// One open port: the board's lines as they come, writes of whole lines.
struct Serial {
#ifdef _WIN32
    HANDLE h = INVALID_HANDLE_VALUE;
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
    size_t read_some(char *to, size_t size) {               // what came within 20 ms
        DWORD n = 0;
        return ReadFile(h, to, static_cast<DWORD>(size), &n, nullptr) ? n : 0;
    }
#else
    int fd = -1;
    bool open(const std::string &port, std::string &err) {
        fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            err = errno == EBUSY ? port + " is in use (a serial monitor? close it)"
                : errno == EACCES ? "no access to " + port + ": add yourself to the group dialout, then log in again"
                                  : "cannot open " + port;
            return false;
        }
        if (flock(fd, LOCK_EX | LOCK_NB) != 0) { err = port + " is in use (a serial monitor? close it)"; return false; }
        termios t{};
        if (tcgetattr(fd, &t) != 0) { err = "cannot set up " + port; return false; }
        cfmakeraw(&t);
        t.c_cflag |= CLOCAL | CREAD;
        t.c_cflag &= ~static_cast<tcflag_t>(CRTSCTS | CSTOPB | HUPCL);
        cfsetispeed(&t, B115200);
        cfsetospeed(&t, B115200);
        if (tcsetattr(fd, TCSANOW, &t) != 0) { err = "cannot set up " + port; return false; }
        int lines = TIOCM_DTR | TIOCM_RTS;                  // (asserted they can reset the ESP32: its auto-reset circuit)
        ioctl(fd, TIOCMBIC, &lines);
        tcflush(fd, TCIOFLUSH);
        return true;
    }
    ~Serial() { if (fd >= 0) ::close(fd); }
    bool line_out(const std::string &s) {
        const std::string l = s + "\n";
        size_t at = 0;
        while (at < l.size()) {
            pollfd p{fd, POLLOUT, 0};
            if (::poll(&p, 1, 500) <= 0) return false;
            const ssize_t n = ::write(fd, l.data() + at, l.size() - at);
            if (n > 0) at += static_cast<size_t>(n);
            else if (errno != EAGAIN && errno != EINTR) return false;
        }
        return true;
    }
    size_t read_some(char *to, size_t size) {               // what came within 20 ms
        pollfd p{fd, POLLIN, 0};
        if (::poll(&p, 1, 20) <= 0) return 0;
        const ssize_t n = ::read(fd, to, size);
        if (n <= 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));      // (unplugged: poll returns at once)
        return n > 0 ? static_cast<size_t>(n) : 0;
    }
#endif
    std::string buf;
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
            buf.append(tmp, read_some(tmp, sizeof tmp));
        }
    }
};

bool transfer(const std::string &port, const std::string &name, const std::string &text, std::string &msg) {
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
#else
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const char *kind : {"ttyACM", "ttyUSB"})
        for (int i = 0; i < 32; i++) {
            const std::string tty = kind + std::to_string(i);
            fs::path dev = fs::canonical("/sys/class/tty/" + tty + "/device", ec);
            if (ec) continue;
            // the USB device is one to three folders above its serial interface
            for (int up = 0; up < 4 && !fs::exists(dev / "idVendor", ec); up++) dev = dev.parent_path();
            std::string vid, product;
            std::ifstream(dev / "idVendor") >> vid;
            std::getline(std::ifstream(dev / "product") >> std::ws, product);
            Port p;
            p.name = "/dev/" + tty;
            p.desc = (product.empty() ? "USB serial" : product) + " (" + tty + ")";
            p.esp = vid == "303a";
            out.insert(p.esp ? out.begin() : out.end(), p);
        }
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
