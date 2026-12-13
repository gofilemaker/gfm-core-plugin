// gFM Core – Kindprozesse mit Pipes (POSIX: macOS, Linux; Windows: CreateProcessW und Job-Objekt)
#include "process/process.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

#include "util/util.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

namespace gfm::proc {

namespace {

// Länge einer UTF-8-Folge anhand des ersten Bytes (0 = Folgebyte)
size_t utf8_len(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 0;
}

// Anzahl Bytes, die ohne angeschnittene UTF-8-Folge am Ende ausgegeben werden können
size_t utf8_cut(const std::string& b, size_t n) {
    if (n == 0) return 0;
    size_t i = n;
    for (int back = 0; back < 4 && i > 0; ++back) {
        --i;
        const unsigned char c = static_cast<unsigned char>(b[i]);
        const size_t len = utf8_len(c);
        if (len == 0) continue;           // Folgebyte – weiter zurück
        return (i + len <= n) ? n : i;    // vollständig → alles, sonst vor dem Anfang abschneiden
    }
    return n;                             // kein gültiger Anfang in Reichweite: unverändert ausgeben
}

}  // namespace

#if defined(_WIN32)

// ================================================================== Windows
// CreateProcessW mit anonymen Pipes. Vererbt werden nur die drei Pipe-Enden des Kindes
// (PROC_THREAD_ATTRIBUTE_HANDLE_LIST), keine Handles von FileMaker. Jedes Kind läuft in einem
// Job-Objekt mit JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE: terminate() und das Freigeben beenden auch
// Enkelprozesse, und stürzt FileMaker ab, endet der ganze Baum mit. Anonyme Pipes kennen kein
// Overlapped-I/O; Lese- und Schreib-Threads blockieren und werden beim Abbau mit
// CancelSynchronousIo gelöst.

namespace {

HANDLE H(intptr_t h) { return reinterpret_cast<HANDLE>(h); }
intptr_t I(HANDLE h) { return reinterpret_cast<intptr_t>(h); }

void close_handle(intptr_t& h) {
    if (h != -1 && h != 0) ::CloseHandle(H(h));
    h = -1;
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) throw Error(err::InvalidParameter, "Text ist kein gültiges UTF-8");
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string last_error_text(DWORD e) {
    wchar_t* msg = nullptr;
    ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e,
                     0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    std::string r;
    if (msg) {
        const int n = ::WideCharToMultiByte(CP_UTF8, 0, msg, -1, nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            r.resize(static_cast<size_t>(n - 1));
            ::WideCharToMultiByte(CP_UTF8, 0, msg, -1, r.data(), n, nullptr, nullptr);
        }
        ::LocalFree(msg);
    }
    while (!r.empty() && (r.back() == '\n' || r.back() == '\r' || r.back() == ' ' || r.back() == '.')) r.pop_back();
    return r.empty() ? "Windows-Fehler " + std::to_string(e) : r;
}

// Ein Argument so in die Befehlszeile setzen, dass CommandLineToArgvW bzw. die C-Laufzeit es
// unverändert zurückliefert (Backslashes vor Anführungszeichen verdoppeln).
void append_arg(std::wstring& cmd, const std::wstring& a) {
    if (!cmd.empty()) cmd += L' ';
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        cmd += a;
        return;
    }
    cmd += L'"';
    for (size_t i = 0;; ++i) {
        size_t backslashes = 0;
        while (i < a.size() && a[i] == L'\\') {
            ++i;
            ++backslashes;
        }
        if (i == a.size()) {
            cmd.append(backslashes * 2, L'\\');
            break;
        }
        if (a[i] == L'"') {
            cmd.append(backslashes * 2 + 1, L'\\');
            cmd += L'"';
        } else {
            cmd.append(backslashes, L'\\');
            cmd += a[i];
        }
    }
    cmd += L'"';
}

bool is_absolute(const std::wstring& p) {
    if (p.size() >= 3 && ((p[0] >= L'A' && p[0] <= L'Z') || (p[0] >= L'a' && p[0] <= L'z')) && p[1] == L':' &&
        (p[2] == L'\\' || p[2] == L'/'))
        return true;
    return p.size() >= 3 && (p[0] == L'\\' || p[0] == L'/') && (p[1] == L'\\' || p[1] == L'/');  // \\server\share
}

bool same_name(const std::wstring& a, const std::wstring& b) {
    return ::CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) ==
           CSTR_EQUAL;
}

// Umgebungsblock: KEY=VALUE\0 … \0, nach Namen sortiert (ohne Beachtung der Großschreibung).
std::vector<wchar_t> environment_block(const StartOptions& o) {
    std::vector<std::pair<std::wstring, std::wstring>> vars;
    std::vector<std::wstring> drives;  // "=C:=C:\…" (aktueller Ordner je Laufwerk) bleibt unverändert
    std::vector<std::pair<std::wstring, std::wstring>> overrides;
    for (const auto& [k, v] : o.env) {
        if (k.empty() || k.find('=') != std::string::npos)
            throw Error(err::InvalidParameter, "Ungültiger Name einer Umgebungsvariablen", json::object({{"name", json::quote(k)}}));
        overrides.emplace_back(widen(k), widen(v));
    }
    auto has = [&](const std::wstring& name) {
        for (const auto& kv : vars)
            if (same_name(kv.first, name)) return true;
        return false;
    };
    std::wstring systemRoot;
    if (LPWCH cur = ::GetEnvironmentStringsW()) {
        for (const wchar_t* e = cur; *e; e += wcslen(e) + 1) {
            const std::wstring kv = e;
            if (kv[0] == L'=') {
                if (!o.clearEnv) drives.push_back(kv);
                continue;
            }
            const size_t eq = kv.find(L'=');
            const std::wstring k = eq == std::wstring::npos ? kv : kv.substr(0, eq);
            const std::wstring v = eq == std::wstring::npos ? L"" : kv.substr(eq + 1);
            if (same_name(k, L"SystemRoot")) systemRoot = v;
            if (!o.clearEnv) vars.emplace_back(k, v);
        }
        ::FreeEnvironmentStringsW(cur);
    }
    for (const auto& [k, v] : overrides) {
        bool replaced = false;
        for (auto& kv : vars)
            if (same_name(kv.first, k)) {
                kv.second = v;
                replaced = true;
            }
        if (!replaced) vars.emplace_back(k, v);
    }
    if (o.clearEnv && !systemRoot.empty()) {
        if (!has(L"SystemRoot")) vars.emplace_back(L"SystemRoot", systemRoot);
        if (!has(L"PATH")) vars.emplace_back(L"PATH", systemRoot + L"\\System32");
    }
    std::sort(vars.begin(), vars.end(), [](const auto& a, const auto& b) {
        return ::CompareStringOrdinal(a.first.data(), static_cast<int>(a.first.size()), b.first.data(),
                                      static_cast<int>(b.first.size()), TRUE) == CSTR_LESS_THAN;
    });
    std::vector<wchar_t> block;
    for (const auto& d : drives) {
        block.insert(block.end(), d.begin(), d.end());
        block.push_back(L'\0');
    }
    for (const auto& [k, v] : vars) {
        block.insert(block.end(), k.begin(), k.end());
        block.push_back(L'=');
        block.insert(block.end(), v.begin(), v.end());
        block.push_back(L'\0');
    }
    if (block.empty()) block.push_back(L'\0');
    block.push_back(L'\0');
    return block;
}

}  // namespace

std::shared_ptr<Process> Process::start(const StartOptions& o) {
    const std::wstring program = widen(o.program);
    if (!is_absolute(program))
        throw Error(err::InvalidParameter, "Programm braucht einen absoluten Pfad",
                    json::object({{"program", json::quote(o.program)}}));
    const DWORD attr = ::GetFileAttributesW(program.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY))
        throw Error(err::FileNotFound, "Programm nicht gefunden", json::object({{"program", json::quote(o.program)}}));

    std::wstring cmd;
    append_arg(cmd, program);
    for (const auto& a : o.args) append_arg(cmd, widen(a));
    std::vector<wchar_t> env = environment_block(o);
    const std::wstring cwd = widen(o.cwd);

    SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE inR = nullptr, inW = nullptr, outR = nullptr, outW = nullptr, errR = nullptr, errW = nullptr;
    auto close_all = [&] {
        for (HANDLE* h : {&inR, &inW, &outR, &outW, &errR, &errW})
            if (*h) {
                ::CloseHandle(*h);
                *h = nullptr;
            }
    };
    if (!::CreatePipe(&inR, &inW, &sa, 0) || !::CreatePipe(&outR, &outW, &sa, 64 * 1024) ||
        !::CreatePipe(&errR, &errW, &sa, 64 * 1024)) {
        const DWORD e = ::GetLastError();
        close_all();
        throw Error(err::ProcessStartFailed, "Pipe nicht erzeugbar: " + last_error_text(e));
    }
    // Die eigenen Enden nicht vererben
    ::SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
    ::SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
    ::SetHandleInformation(errR, HANDLE_FLAG_INHERIT, 0);

    SIZE_T attrSize = 0;
    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    std::vector<unsigned char> attrBuf(attrSize);
    auto* attrList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
    HANDLE inherit[3] = {inR, outW, errW};
    if (!::InitializeProcThreadAttributeList(attrList, 1, 0, &attrSize) ||
        !::UpdateProcThreadAttribute(attrList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), nullptr,
                                     nullptr)) {
        const DWORD e = ::GetLastError();
        close_all();
        throw Error(err::ProcessStartFailed, "Startattribute nicht setzbar: " + last_error_text(e));
    }
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = inR;
    si.StartupInfo.hStdOutput = outW;
    si.StartupInfo.hStdError = errW;
    si.lpAttributeList = attrList;

    HANDLE job = ::CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        ::SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof(li));
    }

    PROCESS_INFORMATION pi{};
    const DWORD flags = CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT |
                        CREATE_NEW_PROCESS_GROUP;
    const BOOL ok = ::CreateProcessW(program.c_str(), cmd.data(), nullptr, nullptr, TRUE, flags, env.data(),
                                     cwd.empty() ? nullptr : cwd.c_str(), &si.StartupInfo, &pi);
    const DWORD startError = ok ? 0 : ::GetLastError();
    ::DeleteProcThreadAttributeList(attrList);
    // Die Enden des Kindes schließen, sonst kommt nie EOF
    for (HANDLE* h : {&inR, &outW, &errW}) {
        ::CloseHandle(*h);
        *h = nullptr;
    }
    if (!ok) {
        close_all();
        if (job) ::CloseHandle(job);
        const err::Code& code = (startError == ERROR_FILE_NOT_FOUND || startError == ERROR_PATH_NOT_FOUND) ? err::FileNotFound
                                : startError == ERROR_ACCESS_DENIED                                       ? err::AccessDenied
                                                                                                          : err::ProcessStartFailed;
        throw Error(code, "Start fehlgeschlagen: " + last_error_text(startError),
                    json::object({{"program", json::quote(o.program)},
                                  {"error", json::number(static_cast<long long>(startError))}}));
    }
    if (job && !::AssignProcessToJobObject(job, pi.hProcess)) {
        // Sehr selten (Richtlinie verbietet Jobs): dann beendet terminate() nur den Prozess selbst.
        ::CloseHandle(job);
        job = nullptr;
    }
    ::ResumeThread(pi.hThread);
    ::CloseHandle(pi.hThread);

    std::shared_ptr<Process> p(new Process());
    p->pid_ = static_cast<long>(pi.dwProcessId);
    p->program_ = o.program;
    p->in_ = I(inW);
    p->out_ = I(outR);
    p->err_ = I(errR);
    p->process_ = I(pi.hProcess);
    p->job_ = job ? I(job) : -1;
    Process* raw = p.get();
    p->outThread_ = std::thread([raw] { raw->reader_loop(raw->out_, false); });
    p->errThread_ = std::thread([raw] { raw->reader_loop(raw->err_, true); });
    p->inThread_ = std::thread([raw] { raw->writer_loop(); });
    p->waitThread_ = std::thread([raw] { raw->waiter_loop(); });
    return p;
}

Process::~Process() {
    {
        std::unique_lock<std::mutex> l(m_);
        if (!exited_) {
            l.unlock();
            terminate(false, 1000);
        }
    }
    {
        std::lock_guard<std::mutex> l(m_);
        stopping_ = true;
    }
    cv_.notify_all();
    // Blockierende ReadFile/WriteFile lösen (z. B. wenn ein Enkel die Pipe noch offen hält)
    for (std::thread* t : {&outThread_, &errThread_, &inThread_}) {
        if (!t->joinable()) continue;
        HANDLE th = reinterpret_cast<HANDLE>(t->native_handle());
        for (int i = 0; i < 100; ++i) {
            if (::WaitForSingleObject(th, 0) == WAIT_OBJECT_0) break;
            ::CancelSynchronousIo(th);
            ::WaitForSingleObject(th, 20);
        }
    }
    for (std::thread* t : {&outThread_, &errThread_, &inThread_, &waitThread_})
        if (t->joinable()) t->join();
    close_handle(in_);
    close_handle(out_);
    close_handle(err_);
    close_handle(process_);
    close_handle(job_);  // KILL_ON_JOB_CLOSE: was noch läuft, endet hier
}

void Process::reader_loop(intptr_t h, bool isError) {
    char buf[65536];
    for (;;) {
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stopping_ || (isError ? errBuf_.size() : outBuf_.size()) < kMaxBuffer; });
            if (stopping_) break;
        }
        DWORD n = 0;
        if (!::ReadFile(H(h), buf, sizeof buf, &n, nullptr)) break;  // ERROR_BROKEN_PIPE = EOF oder abgebrochen
        if (n == 0) continue;
        std::lock_guard<std::mutex> l(m_);
        (isError ? errBuf_ : outBuf_).append(buf, static_cast<size_t>(n));
        ++generation_;
        cv_.notify_all();
    }
    std::lock_guard<std::mutex> l(m_);
    (isError ? errEof_ : outEof_) = true;
    ++generation_;
    cv_.notify_all();
}

void Process::writer_loop() {
    std::string chunk;
    size_t off = 0;
    for (;;) {
        if (off >= chunk.size()) {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stopping_ || !inQueue_.empty() || inClosing_ || exited_; });
            if (stopping_) break;
            if (inQueue_.empty()) {
                if (inClosing_ || exited_) break;
                continue;
            }
            chunk = std::move(inQueue_.front());
            inQueue_.pop_front();
            off = 0;
        }
        const DWORD want = static_cast<DWORD>(std::min<size_t>(chunk.size() - off, size_t(1) << 20));
        DWORD n = 0;
        if (!::WriteFile(H(in_), chunk.data() + off, want, &n, nullptr)) break;  // Kind liest nicht mehr
        if (n > 0) {
            off += n;
            std::lock_guard<std::mutex> l(m_);
            inQueued_ -= n;
            written_ += n;
            cv_.notify_all();
        }
    }
    std::lock_guard<std::mutex> l(m_);
    inClosed_ = true;
    inQueue_.clear();
    inQueued_ = 0;
    close_handle(in_);
    cv_.notify_all();
}

void Process::waiter_loop() {
    for (;;) {
        const DWORD w = ::WaitForSingleObject(H(process_), 200);
        if (w == WAIT_OBJECT_0) break;
        std::lock_guard<std::mutex> l(m_);
        if (stopping_ || w == WAIT_FAILED) {
            exited_ = true;
            exitCode_ = 255;
            ++generation_;
            cv_.notify_all();
            return;
        }
    }
    DWORD code = 255;
    ::GetExitCodeProcess(H(process_), &code);
    std::lock_guard<std::mutex> l(m_);
    exited_ = true;
    exitCode_ = static_cast<int>(code);
    ++generation_;
    cv_.notify_all();
}

void Process::terminate(bool force, int graceMs) {
    {
        std::lock_guard<std::mutex> l(m_);
        if (exited_) return;
    }
    if (!force) {
        close_input();  // Windows kennt kein SIGTERM: EOF auf der Eingabe ist das freundliche Signal
        if (wait(graceMs)) return;
    }
    if (job_ != -1) ::TerminateJobObject(H(job_), 137);
    else ::TerminateProcess(H(process_), 137);
    wait(5000);
}

#else

// ================================================================== POSIX

namespace {

void set_cloexec(int fd) {
    const int f = fcntl(fd, F_GETFD);
    if (f >= 0) fcntl(fd, F_SETFD, f | FD_CLOEXEC);
}

void set_nonblock(int fd) {
    const int f = fcntl(fd, F_GETFL);
    if (f >= 0) fcntl(fd, F_SETFL, f | O_NONBLOCK);
}

void close_fd(int& fd) {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

void close_fd(intptr_t& fd) {
    if (fd >= 0) {
        ::close(static_cast<int>(fd));
        fd = -1;
    }
}

}  // namespace

std::shared_ptr<Process> Process::start(const StartOptions& o) {
    if (o.program.empty() || o.program[0] != '/')
        throw Error(err::InvalidParameter, "Programm braucht einen absoluten Pfad",
                    json::object({{"program", json::quote(o.program)}}));
    struct stat st{};
    if (::stat(o.program.c_str(), &st) != 0 || !S_ISREG(st.st_mode))
        throw Error(err::FileNotFound, "Programm nicht gefunden", json::object({{"program", json::quote(o.program)}}));
    if (::access(o.program.c_str(), X_OK) != 0)
        throw Error(err::AccessDenied, "Programm nicht ausführbar", json::object({{"program", json::quote(o.program)}}));

    int pin[2] = {-1, -1}, pout[2] = {-1, -1}, perr[2] = {-1, -1};
    auto cleanup = [&] {
        for (int* p : {pin, pout, perr}) { close_fd(p[0]); close_fd(p[1]); }
    };
    if (::pipe(pin) != 0 || ::pipe(pout) != 0 || ::pipe(perr) != 0) {
        cleanup();
        throw Error(err::ProcessStartFailed, std::string("Pipe nicht erzeugbar: ") + std::strerror(errno));
    }
    for (int* p : {pin, pout, perr}) { set_cloexec(p[0]); set_cloexec(p[1]); }

    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    posix_spawn_file_actions_init(&fa);
    posix_spawnattr_init(&at);
    posix_spawn_file_actions_adddup2(&fa, pin[0], 0);
    posix_spawn_file_actions_adddup2(&fa, pout[1], 1);
    posix_spawn_file_actions_adddup2(&fa, perr[1], 2);
    if (!o.cwd.empty()) posix_spawn_file_actions_addchdir_np(&fa, o.cwd.c_str());
    short flags = POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
#if defined(__APPLE__)
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;  // keine Handles von FileMaker vererben
#endif
    posix_spawnattr_setflags(&at, flags);
    posix_spawnattr_setpgroup(&at, 0);
    sigset_t none, defs;
    sigemptyset(&none);
    posix_spawnattr_setsigmask(&at, &none);
    sigemptyset(&defs);
    for (int s : {SIGPIPE, SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGCHLD}) sigaddset(&defs, s);
    posix_spawnattr_setsigdefault(&at, &defs);

    std::vector<std::string> argStore;
    argStore.push_back(o.program);
    for (const auto& a : o.args) argStore.push_back(a);
    std::vector<char*> argv;
    for (auto& a : argStore) argv.push_back(a.data());
    argv.push_back(nullptr);

    std::vector<std::string> envStore;
    if (!o.clearEnv) {
        for (char** e = environ; e && *e; ++e) {
            const std::string kv = *e;
            const size_t eq = kv.find('=');
            const std::string k = eq == std::string::npos ? kv : kv.substr(0, eq);
            bool overridden = false;
            for (const auto& [ok, ov] : o.env) if (ok == k) { overridden = true; break; }
            if (!overridden) envStore.push_back(kv);
        }
    } else {
        bool hasPath = false;
        for (const auto& kv : o.env) if (kv.first == "PATH") hasPath = true;
        if (!hasPath) envStore.push_back("PATH=/usr/bin:/bin");
    }
    for (const auto& [k, v] : o.env) {
        if (k.empty() || k.find('=') != std::string::npos)
            { posix_spawn_file_actions_destroy(&fa); posix_spawnattr_destroy(&at); cleanup();
              throw Error(err::InvalidParameter, "Ungültiger Name einer Umgebungsvariablen", json::object({{"name", json::quote(k)}})); }
        envStore.push_back(k + "=" + v);
    }
    std::vector<char*> envp;
    for (auto& e : envStore) envp.push_back(e.data());
    envp.push_back(nullptr);

    pid_t pid = -1;
    const int rc = ::posix_spawn(&pid, o.program.c_str(), &fa, &at, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    close_fd(pin[0]);
    close_fd(pout[1]);
    close_fd(perr[1]);
    if (rc != 0) {
        cleanup();
        throw Error(err::ProcessStartFailed, std::string("Start fehlgeschlagen: ") + std::strerror(rc),
                    json::object({{"program", json::quote(o.program)}, {"errno", json::number(rc)}}));
    }

    std::shared_ptr<Process> p(new Process());
    p->pid_ = pid;
    p->program_ = o.program;
    p->in_ = pin[1];
    p->out_ = pout[0];
    p->err_ = perr[0];
#if defined(__APPLE__)
    fcntl(pin[1], F_SETNOSIGPIPE, 1);  // Schreiben in eine geschlossene Pipe liefert EPIPE statt SIGPIPE
#endif
    set_nonblock(pin[1]);
    set_nonblock(pout[0]);
    set_nonblock(perr[0]);
    Process* raw = p.get();
    p->outThread_ = std::thread([raw] { raw->reader_loop(raw->out_, false); });
    p->errThread_ = std::thread([raw] { raw->reader_loop(raw->err_, true); });
    p->inThread_ = std::thread([raw] { raw->writer_loop(); });
    p->waitThread_ = std::thread([raw] { raw->waiter_loop(); });
    return p;
}

Process::~Process() {
    {
        std::unique_lock<std::mutex> l(m_);
        if (!exited_) {
            l.unlock();
            terminate(false, 1000);
        }
    }
    {
        std::lock_guard<std::mutex> l(m_);
        stopping_ = true;
    }
    cv_.notify_all();
    for (std::thread* t : {&outThread_, &errThread_, &inThread_, &waitThread_})
        if (t->joinable()) t->join();
    close_fd(in_);
    close_fd(out_);
    close_fd(err_);
}

void Process::reader_loop(intptr_t h, bool isError) {
    const int fd = static_cast<int>(h);
    char buf[65536];
    for (;;) {
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stopping_ || (isError ? errBuf_.size() : outBuf_.size()) < kMaxBuffer; });
            if (stopping_) break;
        }
        pollfd pfd{fd, POLLIN, 0};
        const int pr = ::poll(&pfd, 1, 200);
        if (pr < 0 && errno == EINTR) continue;
        if (pr == 0) continue;
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            std::lock_guard<std::mutex> l(m_);
            (isError ? errBuf_ : outBuf_).append(buf, static_cast<size_t>(n));
            ++generation_;
            cv_.notify_all();
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        break;  // EOF oder Fehler
    }
    std::lock_guard<std::mutex> l(m_);
    (isError ? errEof_ : outEof_) = true;
    ++generation_;
    cv_.notify_all();
}

void Process::writer_loop() {
#if !defined(__APPLE__)
    sigset_t s;
    sigemptyset(&s);
    sigaddset(&s, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &s, nullptr);  // SIGPIPE trifft nur diesen Thread und bleibt blockiert
#endif
    std::string chunk;
    size_t off = 0;
    for (;;) {
        if (off >= chunk.size()) {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stopping_ || !inQueue_.empty() || inClosing_ || exited_; });
            if (stopping_) break;
            if (inQueue_.empty()) {
                if (inClosing_ || exited_) break;
                continue;
            }
            chunk = std::move(inQueue_.front());
            inQueue_.pop_front();
            off = 0;
        }
        pollfd pfd{static_cast<int>(in_), POLLOUT, 0};
        const int pr = ::poll(&pfd, 1, 200);
        if (pr < 0 && errno == EINTR) continue;
        if (pr == 0) {
            std::lock_guard<std::mutex> l(m_);
            if (stopping_) break;
            continue;
        }
        const ssize_t n = ::write(static_cast<int>(in_), chunk.data() + off, chunk.size() - off);
        if (n > 0) {
            off += static_cast<size_t>(n);
            std::lock_guard<std::mutex> l(m_);
            inQueued_ -= static_cast<size_t>(n);
            written_ += static_cast<uint64_t>(n);
            cv_.notify_all();
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        break;  // EPIPE: Kind liest nicht mehr
    }
    std::lock_guard<std::mutex> l(m_);
    inClosed_ = true;
    inQueue_.clear();
    inQueued_ = 0;
    close_fd(in_);
    cv_.notify_all();
}

void Process::waiter_loop() {
    int status = 0;
    pid_t r;
    do {
        r = ::waitpid(static_cast<pid_t>(pid_), &status, 0);
    } while (r < 0 && errno == EINTR);
    std::lock_guard<std::mutex> l(m_);
    exited_ = true;
    if (r == static_cast<pid_t>(pid_)) {
        if (WIFEXITED(status)) exitCode_ = WEXITSTATUS(status);
        else if (WIFSIGNALED(status)) exitCode_ = 128 + WTERMSIG(status);
        else exitCode_ = 255;
    } else {
        exitCode_ = 255;
    }
    ++generation_;
    cv_.notify_all();
}

void Process::terminate(bool force, int graceMs) {
    {
        std::lock_guard<std::mutex> l(m_);
        if (exited_) return;
    }
    const pid_t pg = static_cast<pid_t>(pid_);
    if (!force) {
        ::kill(-pg, SIGTERM);
        ::kill(pg, SIGTERM);
        if (wait(graceMs)) return;
    }
    ::kill(-pg, SIGKILL);
    ::kill(pg, SIGKILL);
    wait(5000);
}

#endif

// ================================================================== gemeinsam

size_t Process::write(const std::string& bytes) {
    std::lock_guard<std::mutex> l(m_);
    if (inClosing_ || inClosed_ || exited_)
        throw Error(err::ProcessInputClosed, "Eingabe des Prozesses ist geschlossen");
    if (inQueued_ + bytes.size() > kMaxBuffer)
        throw Error(err::ProcessBufferFull, "Schreibpuffer voll (Prozess liest nicht)",
                    json::object({{"queued", json::number(static_cast<long long>(inQueued_))}}));
    if (!bytes.empty()) {
        inQueue_.push_back(bytes);
        inQueued_ += bytes.size();
        cv_.notify_all();
    }
    return bytes.size();
}

void Process::close_input() {
    std::lock_guard<std::mutex> l(m_);
    inClosing_ = true;
    cv_.notify_all();
}

std::string Process::take(std::string& buf, size_t max, bool utf8Whole) {
    size_t n = (max == 0 || max > buf.size()) ? buf.size() : max;
    const bool ended = (&buf == &outBuf_) ? outEof_ : errEof_;
    if (utf8Whole && !(ended && n == buf.size())) n = utf8_cut(buf, n);
    std::string r = buf.substr(0, n);
    buf.erase(0, n);
    cv_.notify_all();  // Leser darf weiterlesen
    return r;
}

std::string Process::read(size_t max, bool utf8Whole) {
    std::lock_guard<std::mutex> l(m_);
    return take(outBuf_, max, utf8Whole);
}

std::string Process::read_error(size_t max, bool utf8Whole) {
    std::lock_guard<std::mutex> l(m_);
    return take(errBuf_, max, utf8Whole);
}

bool Process::read_line(std::string& line) {
    std::lock_guard<std::mutex> l(m_);
    const size_t nl = outBuf_.find('\n');
    if (nl != std::string::npos) {
        line = outBuf_.substr(0, nl);
        outBuf_.erase(0, nl + 1);
        cv_.notify_all();
        return true;
    }
    if (outEof_ && !outBuf_.empty()) {
        line.swap(outBuf_);
        outBuf_.clear();
        cv_.notify_all();
        return true;
    }
    return false;
}

size_t Process::available() const {
    std::lock_guard<std::mutex> l(m_);
    return outBuf_.size();
}

size_t Process::available_error() const {
    std::lock_guard<std::mutex> l(m_);
    return errBuf_.size();
}

bool Process::running() const {
    std::lock_guard<std::mutex> l(m_);
    return !exited_;
}

bool Process::wait(int ms) {
    std::unique_lock<std::mutex> l(m_);
    if (ms < 0) {
        cv_.wait(l, [&] { return exited_; });
        return true;
    }
    return cv_.wait_for(l, std::chrono::milliseconds(ms), [&] { return exited_; });
}

int Process::exit_code() const {
    std::lock_guard<std::mutex> l(m_);
    return exited_ ? exitCode_ : -1;
}

bool Process::wait_eof(int ms) {
    std::unique_lock<std::mutex> l(m_);
    return cv_.wait_for(l, std::chrono::milliseconds(ms < 0 ? 0 : ms), [&] { return outEof_ && errEof_; });
}

bool Process::wait_readable(int ms) {
    std::unique_lock<std::mutex> l(m_);
    return cv_.wait_for(l, std::chrono::milliseconds(ms < 0 ? 0 : ms), [&] { return !outBuf_.empty() || outEof_; });
}

bool Process::wait_change(uint64_t since, int ms) {
    std::unique_lock<std::mutex> l(m_);
    return cv_.wait_for(l, std::chrono::milliseconds(ms < 0 ? 0 : ms), [&] { return generation_ != since; });
}

// ---- Eingebettete Dateien auspacken -------------------------------------------------------
namespace {

struct Seen {
    std::uintmax_t size;
    long long mtime;
    std::string hash;
};

std::string hash_bytes(const unsigned char* b, const unsigned char* e) {
    Sha256 h;
    h.update(b, static_cast<size_t>(e - b));
    return h.hex_digest();
}

std::string hash_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    Sha256 h;
    std::vector<char> buf(1 << 20);
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize n = in.gcount();
        if (n > 0) h.update(buf.data(), static_cast<size_t>(n));
    }
    return h.hex_digest();
}

long long pid_number() {
#if defined(_WIN32)
    return static_cast<long long>(::GetCurrentProcessId());
#else
    return static_cast<long long>(::getpid());
#endif
}

}  // namespace

size_t unpack_files(const std::string& dirUtf8, const std::vector<EmbeddedFile>& files) {
    namespace fs = std::filesystem;
    static std::mutex mu;
    static std::map<const unsigned char*, std::string> embedded;  // Hash je eingebetteter Datei
    static std::map<std::string, Seen> seen;                       // geprüfte Dateien auf der Platte
    std::lock_guard<std::mutex> l(mu);
    const fs::path dir = fs::u8path(dirUtf8);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir, ec))
        throw Error(err::AccessDenied, "Ordner für die Engines lässt sich nicht anlegen", json::object({{"path", json::quote(dirUtf8)}}));
    size_t written = 0;
    for (const EmbeddedFile& f : files) {
        auto it = embedded.find(f.begin);
        if (it == embedded.end()) it = embedded.emplace(f.begin, hash_bytes(f.begin, f.end)).first;
        const std::string& want = it->second;
        const fs::path target = dir / fs::u8path(f.name);
        const std::string key = target.u8string();
        std::uintmax_t size = fs::file_size(target, ec);
        bool current = false;
        if (!ec) {
            const auto t = fs::last_write_time(target, ec);
            const long long mtime = ec ? -1 : static_cast<long long>(t.time_since_epoch().count());
            const auto s = seen.find(key);
            if (s != seen.end() && s->second.size == size && s->second.mtime == mtime) {
                current = s->second.hash == want;
            } else {
                const std::string have = hash_file(target);
                seen[key] = {size, mtime, have};
                current = have == want;
            }
        }
        if (current) continue;
        const fs::path tmp = dir / fs::u8path(f.name + ".tmp-" + std::to_string(pid_number()));
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(f.begin), static_cast<std::streamsize>(f.end - f.begin));
            out.close();
            if (!out) {
                fs::remove(tmp, ec);
                throw Error(err::AccessDenied, "Datei lässt sich nicht schreiben", json::object({{"path", json::quote(tmp.u8string())}}));
            }
        }
#if !defined(_WIN32)
        fs::permissions(tmp, fs::perms::owner_all, fs::perm_options::replace, ec);
#endif
        fs::rename(tmp, target, ec);
        if (ec) {
            std::error_code ec2;
            fs::remove(tmp, ec2);
            throw Error(err::AccessDenied, "Datei lässt sich nicht ersetzen (läuft sie noch?)",
                        json::object({{"path", json::quote(key)}, {"error", json::quote(ec.message())}}));
        }
        size = fs::file_size(target, ec);
        const auto t = fs::last_write_time(target, ec);
        seen[key] = {size, ec ? -1 : static_cast<long long>(t.time_since_epoch().count()), want};
        ++written;
    }
    return written;
}

uint64_t Process::generation() const {
    std::lock_guard<std::mutex> l(m_);
    return generation_;
}

uint64_t Process::bytes_written() const {
    std::lock_guard<std::mutex> l(m_);
    return written_;
}

}  // namespace gfm::proc
