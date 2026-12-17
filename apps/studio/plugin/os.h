#pragma once
// What the shell asks of the system, Windows and Linux: where its own file is, a private copy of the core loaded, a wake-up for its thread.
// (The editor's window: editor.cpp on Windows, editor_x11.cpp on Linux. The core's clipboard: core.cpp, clipboard_x11.cpp.)
#include <cstdio>
#include <filesystem>
#include <string>
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <cstdlib>
#include <ctime>
#include <dlfcn.h>
#include <semaphore.h>
#include <unistd.h>
#endif

namespace os {
namespace fs = std::filesystem;

#ifdef _WIN32
/* ---------------- Windows ---------------- */

constexpr char kCoreFile[] = "studio_core.dll", kCorePlace[] = "Sevenist\\studio_core.dll";

inline HINSTANCE module() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&module), &m);
    return m;
}

inline fs::path module_file() {
    wchar_t file[MAX_PATH] = L"";
    GetModuleFileNameW(module(), file, MAX_PATH);
    return file;
}

// The folder of the core under `dir`, a folder above the plugin's file.
inline fs::path core_under(const fs::path &dir) { return dir / "Sevenist"; }

// A copy of the core, loaded: %TEMP%/Sevenist/core_<process>_<instance>.dll, deleted when the instance ends.
class CoreCopy {
public:
    // False: why is in `error`.
    bool load(const fs::path &file, std::string &error) {
        delete_old();
        char name[64];
        std::snprintf(name, sizeof name, "core_%lu_%p.dll", static_cast<unsigned long>(GetCurrentProcessId()), static_cast<void *>(this));
        std::error_code ec;
        path_ = folder() / name;
        if (!fs::copy_file(file, path_, fs::copy_options::overwrite_existing, ec)) { error = "Cannot copy " + file.string(); path_.clear(); return false; }
        dll_ = LoadLibraryW(path_.c_str());
        if (!dll_) { error = "Cannot load " + file.string(); drop(); }
        return dll_ != nullptr;
    }
    void *symbol(const char *name) const { return dll_ ? reinterpret_cast<void *>(GetProcAddress(dll_, name)) : nullptr; }
    void drop() {
        if (dll_) FreeLibrary(dll_);
        dll_ = nullptr;
        std::error_code ec;
        if (!path_.empty()) fs::remove(path_, ec);
    }

private:
    static fs::path folder() {
        std::error_code ec;
        const fs::path dir = fs::temp_directory_path(ec) / "Sevenist";
        fs::create_directories(dir, ec);
        return dir;
    }
    static void delete_old() {                  // (a DAW that crashed left its own)
        std::error_code ec;
        for (fs::directory_iterator e(folder(), ec), end; !ec && e != end; e.increment(ec)) {
            unsigned long pid = 0;
            if (std::sscanf(e->path().filename().string().c_str(), "core_%lu_", &pid) != 1) continue;
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (p) CloseHandle(p);
            else if (GetLastError() == ERROR_INVALID_PARAMETER) DeleteFileW(e->path().c_str());        // (no such process)
        }
    }
    HMODULE dll_ = nullptr;
    fs::path path_;
};

// One thread waits, any other wakes it (the audio thread too).
class Wake {
public:
    Wake() : event_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {}
    ~Wake() { CloseHandle(event_); }
    Wake(const Wake &) = delete;
    Wake &operator=(const Wake &) = delete;
    void set() { SetEvent(event_); }
    void wait(int ms) { WaitForSingleObject(event_, static_cast<DWORD>(ms)); }

private:
    HANDLE event_;
};

using ThreadId = DWORD;
inline ThreadId this_thread() { return GetCurrentThreadId(); }

#else
/* ---------------- Linux ---------------- */

constexpr char kCoreFile[] = "studio_core.so", kCorePlace[] = "~/.local/share/Sevenist/studio_core.so";

inline fs::path module_file() {
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void *>(&module_file), &info) || !info.dli_fname) return {};
    std::error_code ec;
    return fs::absolute(info.dli_fname, ec);
}

// (~/.clap and ~/.vst3 are in the home folder: the core is not put beside them in the open)
inline fs::path core_under(const fs::path &dir) { return dir / ".local/share/Sevenist"; }

// A copy of the core, loaded: in a folder of its own in the temp folder, gone again as soon as it is loaded (the program keeps what it has open):
// a DAW that crashes leaves nothing. A new name each time: one the loader knows already would give the copy that is there.
class CoreCopy {
public:
    bool load(const fs::path &file, std::string &error) {
        std::error_code ec;
        fs::path temp = fs::temp_directory_path(ec);
        if (ec) temp = "/tmp";
        std::string dir = (temp / ("sevenist_core_" + std::to_string(getpid()) + "_XXXXXX")).string();
        if (!mkdtemp(dir.data())) { error = "Cannot make a folder in " + temp.string(); return false; }     // (the user's alone)
        const fs::path copy = fs::path(dir) / kCoreFile;
        if (!fs::copy_file(file, copy, ec)) error = "Cannot copy " + file.string();
        else if (!(dll_ = dlopen(copy.c_str(), RTLD_NOW | RTLD_LOCAL))) {
            const char *why = dlerror();
            error = "Cannot load " + file.string() + (why ? std::string(": ") + why : "");
        }
        fs::remove_all(dir, ec);
        return dll_ != nullptr;
    }
    void *symbol(const char *name) const { return dll_ ? dlsym(dll_, name) : nullptr; }
    void drop() {
        if (dll_) dlclose(dll_);
        dll_ = nullptr;
    }

private:
    void *dll_ = nullptr;
};

class Wake {
public:
    Wake() { sem_init(&sem_, 0, 0); }
    ~Wake() { sem_destroy(&sem_); }
    Wake(const Wake &) = delete;
    Wake &operator=(const Wake &) = delete;
    void set() { sem_post(&sem_); }
    void wait(int ms) {
        timespec until{};
        clock_gettime(CLOCK_MONOTONIC, &until);
        until.tv_nsec += ms * 1000000L;
        until.tv_sec += until.tv_nsec / 1000000000L;
        until.tv_nsec %= 1000000000L;
        while (sem_clockwait(&sem_, CLOCK_MONOTONIC, &until) != 0 && errno == EINTR) {}
        while (sem_trywait(&sem_) == 0) {}      // (woken several times: once)
    }

private:
    sem_t sem_;
};

using ThreadId = pthread_t;
inline ThreadId this_thread() { return pthread_self(); }
#endif
}  // namespace os
