// gFM Core – Prozess-Selbsttest für macOS, Windows und Linux
//
// Das Programm startet sich selbst als Kindprozess („--kind <modus>“) und prüft damit
// gfm::proc::Process ohne fremde Werkzeuge wie /bin/cat oder cmd.exe. Unter macOS läuft es mit
// tools/build-mac.sh; für Windows und Linux baut es tools/build-cross.sh <ziel> tests, damit die
// Bestätigung auf einem echten Rechner ein einziger Aufruf ist (docs/tests/plattformtest.md).
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "process/process.h"
#include "util/util.h"

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

namespace {

namespace fs = std::filesystem;
using gfm::proc::Process;
using gfm::proc::StartOptions;
using Clock = std::chrono::steady_clock;

int g_failed = 0;
int g_passed = 0;

void check(bool ok, const char* expr, const char* file, int line) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FEHLER %s:%d: %s\n", file, line, expr);
    }
}
#define CHECK(x) check((x), #x, __FILE__, __LINE__)
#define CHECK_EQ(a, b) check((a) == (b), #a " == " #b, __FILE__, __LINE__)

template <typename F>
bool throws_code(F f, const char* code) {
    try {
        f();
    } catch (const gfm::Error& e) {
        return e.code == code;
    }
    return false;
}

#if defined(_WIN32)
std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
#endif

// Argumente als UTF-8 (unter Windows aus der Unicode-Befehlszeile, nicht aus der ANSI-argv)
std::vector<std::string> utf8_args(int argc, char** argv) {
#if defined(_WIN32)
    (void)argc;
    (void)argv;
    std::vector<std::string> out;
    int n = 0;
    if (LPWSTR* w = ::CommandLineToArgvW(::GetCommandLineW(), &n)) {
        for (int i = 0; i < n; ++i) out.push_back(narrow(w[i]));
        ::LocalFree(w);
    }
    return out;
#else
    return std::vector<std::string>(argv, argv + argc);
#endif
}

std::string get_env(const std::string& name, bool* present) {
#if defined(_WIN32)
    const std::wstring n = widen(name);
    const DWORD len = ::GetEnvironmentVariableW(n.c_str(), nullptr, 0);
    if (len == 0) {
        *present = false;
        return {};
    }
    std::wstring v(len, L'\0');
    const DWORD got = ::GetEnvironmentVariableW(n.c_str(), v.data(), len);
    v.resize(got);
    *present = true;
    return narrow(v);
#else
    const char* v = std::getenv(name.c_str());
    *present = v != nullptr;
    return v ? v : "";
#endif
}

void set_env(const std::string& name, const std::string& value) {
#if defined(_WIN32)
    ::SetEnvironmentVariableW(widen(name).c_str(), widen(value).c_str());
#else
    ::setenv(name.c_str(), value.c_str(), 1);
#endif
}

std::string self_path(const char* argv0) {
#if defined(_WIN32)
    (void)argv0;
    std::wstring buf(32768, L'\0');
    const DWORD n = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    buf.resize(n);
    return narrow(buf);
#else
    std::error_code ec;
    if (fs::exists("/proc/self/exe", ec)) {
        const fs::path p = fs::canonical("/proc/self/exe", ec);
        if (!ec) return p.u8string();
    }
    return fs::canonical(fs::u8path(argv0)).u8string();
#endif
}

// ---- Kindprozess -------------------------------------------------------------------------
int child(const std::vector<std::string>& a) {
#if defined(_WIN32)
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#endif
    const std::string mode = a.size() > 2 ? a[2] : "";
    if (mode == "cat") {
        std::vector<char> buf(1 << 16);
        size_t n;
        while ((n = std::fread(buf.data(), 1, buf.size(), stdin)) > 0) std::fwrite(buf.data(), 1, n, stdout);
        std::fflush(stdout);
        return 0;
    }
    if (mode == "args") {
        for (size_t i = 3; i < a.size(); ++i) std::printf("[%s]\n", a[i].c_str());
        return 0;
    }
    if (mode == "env") {
        for (size_t i = 3; i < a.size(); ++i) {
            bool present = false;
            const std::string v = get_env(a[i], &present);
            if (present) std::printf("%s=%s\n", a[i].c_str(), v.c_str());
            else std::printf("%s!\n", a[i].c_str());
        }
        return 0;
    }
    if (mode == "cwd") {
        std::printf("%s\n", fs::current_path().u8string().c_str());
        return 0;
    }
    if (mode == "exit") return a.size() > 3 ? std::atoi(a[3].c_str()) : 0;
    if (mode == "stderr") {
        std::fprintf(stderr, "fehler\n");
        std::printf("aus\r\nzweite\n");
        return 3;
    }
    if (mode == "eof") {  // liest bis EOF und endet dann mit 7
        char c[256];
        while (std::fread(c, 1, sizeof c, stdin) > 0) {
        }
        return 7;
    }
    if (mode == "hang") {  // ignoriert die Eingabe und wartet eine Minute
        std::this_thread::sleep_for(std::chrono::seconds(60));
        return 0;
    }
    std::fprintf(stderr, "unbekannter Modus: %s\n", mode.c_str());
    return 99;
}

// ---- Prüfungen -----------------------------------------------------------------------------
std::string g_self;

StartOptions self(const std::string& mode, std::vector<std::string> extra = {}) {
    StartOptions o;
    o.program = g_self;
    o.args = {"--kind", mode};
    for (auto& e : extra) o.args.push_back(std::move(e));
    return o;
}

// Liest die ganze Ausgabe bis EOF (höchstens ms)
std::string drain(Process& p, int ms) {
    std::string got;
    const auto end = Clock::now() + std::chrono::milliseconds(ms);
    while (Clock::now() < end) {
        got += p.read(0, false);
        if (p.wait_eof(50)) {
            got += p.read(0, false);
            break;
        }
    }
    return got;
}

void test_cat() {
    // 10 MB Binärdaten (alle Bytewerte, \0, \r\n) gleichzeitig schreiben und lesen
    std::string data;
    data.reserve(10u << 20);
    uint32_t x = 12345;
    while (data.size() < (10u << 20)) {
        x = x * 1103515245u + 12345u;
        data.push_back(static_cast<char>(x >> 24));
        if ((x & 0xFFF) == 0) data += "\r\n\0\r\n";
    }
    auto p = Process::start(self("cat"));
    for (size_t off = 0; off < data.size(); off += 1u << 20) p->write(data.substr(off, 1u << 20));
    p->close_input();
    const std::string got = drain(*p, 60000);
    CHECK(p->wait(5000));
    CHECK_EQ(p->exit_code(), 0);
    CHECK_EQ(got.size(), data.size());
    CHECK(got == data);
    CHECK_EQ(p->bytes_written(), static_cast<uint64_t>(data.size()));
    std::printf("   cat: %zu Bytes byte-exakt\n", got.size());
}

void test_args() {
    const std::vector<std::string> args = {"einfach", "mit Leerzeichen", "", "\"zitiert\"", "a\\b\\", "c:\\pfad mit\\",
                                           "x\\\"y", "Grüße €", "tab\there", "%PATH%", "*.txt", "a&b|c<d>e^"};
    auto p = Process::start(self("args", args));
    const std::string out = drain(*p, 10000);
    CHECK(p->wait(5000));
    std::string want;
    for (const auto& a : args) want += "[" + a + "]\n";
    CHECK_EQ(out, want);
    if (out != want) std::printf("   args erhalten:\n%s", out.c_str());
}

void test_env() {
    set_env("GFM_TEST_ERBE", "ja");
    {
        StartOptions o = self("env", {"GFM_TEST_ERBE", "NUR", "GRUSS"});
        o.env = {{"NUR", "das"}, {"GRUSS", "Grüße €"}};
        auto p = Process::start(o);
        CHECK_EQ(drain(*p, 10000), std::string("GFM_TEST_ERBE=ja\nNUR=das\nGRUSS=Grüße €\n"));
    }
    {
        StartOptions o = self("env", {"GFM_TEST_ERBE", "NUR", "PATH"});
        o.clearEnv = true;
        o.env = {{"NUR", "das"}};
        auto p = Process::start(o);
        const std::string out = drain(*p, 10000);
        CHECK(out.rfind("GFM_TEST_ERBE!\nNUR=das\nPATH=", 0) == 0);
#if defined(_WIN32)
        CHECK(out.find("System32") != std::string::npos);
#else
        CHECK(out.find("PATH=/usr/bin:/bin\n") != std::string::npos);
#endif
    }
    {
        StartOptions o = self("env");
        o.env = {{"A=B", "x"}};
        CHECK(throws_code([&] { Process::start(o); }, "INVALID_PARAMETER"));
    }
}

void test_cwd_exit_stderr() {
    {
        const fs::path dir = fs::temp_directory_path();
        StartOptions o = self("cwd");
        o.cwd = dir.u8string();
        auto p = Process::start(o);
        std::string out = drain(*p, 10000);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        std::error_code ec;
        CHECK(fs::equivalent(fs::u8path(out), dir, ec));
    }
    {
        auto p = Process::start(self("exit", {"42"}));
        CHECK(p->wait(10000));
        CHECK_EQ(p->exit_code(), 42);
        CHECK(!p->running());
    }
    {
        auto p = Process::start(self("stderr"));
        CHECK(p->wait(10000));
        CHECK(p->wait_eof(5000));
        CHECK_EQ(p->exit_code(), 3);
        CHECK_EQ(p->read_error(0, true), std::string("fehler\n"));
        std::string line;
        CHECK(p->read_line(line));
        CHECK_EQ(line, std::string("aus\r"));  // "\r" vor "\n" bleibt erhalten
        CHECK(p->read_line(line));
        CHECK_EQ(line, std::string("zweite"));
        CHECK(!p->read_line(line));
    }
}

void test_terminate() {
    {
        // Freundlich: POSIX SIGTERM (143); Windows schließt die Eingabe, das Kind endet selbst mit 7
        auto p = Process::start(self("eof"));
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        CHECK(p->running());
        p->terminate(false, 3000);
        CHECK(!p->running());
#if defined(_WIN32)
        CHECK_EQ(p->exit_code(), 7);
#else
        CHECK_EQ(p->exit_code(), 128 + 15);
#endif
    }
    {
        // Hart: das Kind ignoriert Eingabe und Signale nicht – sofort beenden ergibt 137 (128 + SIGKILL)
        auto p = Process::start(self("hang"));
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const auto t0 = Clock::now();
        p->terminate(true);
        CHECK(!p->running());
        CHECK_EQ(p->exit_code(), 137);
        CHECK(Clock::now() - t0 < std::chrono::seconds(5));
        CHECK(p->wait_eof(3000));
    }
    {
        // Freigeben eines laufenden Prozesses beendet ihn (Windows: Job-Objekt) und blockiert nicht lange
        const auto t0 = Clock::now();
        {
            auto p = Process::start(self("hang"));
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        CHECK(Clock::now() - t0 < std::chrono::seconds(10));
    }
    {
        // Kind endet, ohne zu lesen: Schreiben bringt den Elternprozess nicht zu Fall
        auto p = Process::start(self("exit", {"0"}));
        CHECK(p->wait(10000));
        try {
            p->write(std::string(1 << 20, 'x'));
        } catch (const gfm::Error&) {
        }
        p->close_input();
        CHECK_EQ(p->exit_code(), 0);
    }
}

void test_start_errors() {
    StartOptions o;
#if defined(_WIN32)
    o.program = "C:\\gibt\\es\\nicht.exe";
    CHECK(throws_code([&] { Process::start(o); }, "FILE_NOT_FOUND"));
    o.program = "gibt\\es\\nicht.exe";
    CHECK(throws_code([&] { Process::start(o); }, "INVALID_PARAMETER"));
#else
    o.program = "/gibt/es/nicht";
    CHECK(throws_code([&] { Process::start(o); }, "FILE_NOT_FOUND"));
    o.program = "gibt/es/nicht";
    CHECK(throws_code([&] { Process::start(o); }, "INVALID_PARAMETER"));
#endif
    o.program = fs::temp_directory_path().u8string();  // Ordner statt Programm
    CHECK(throws_code([&] { Process::start(o); }, "FILE_NOT_FOUND"));
}

void test_unpack() {
    // Eingebettete Dateien auspacken (so kommen unter Windows/Linux die Engines aus der Plugin-Datei)
    const fs::path dir = fs::temp_directory_path() / ("gfm-unpack-test-" + std::to_string(
#if defined(_WIN32)
        ::GetCurrentProcessId()
#else
        ::getpid()
#endif
    )) / "engines" / "1.2.3";
    std::error_code ec;
    fs::remove_all(dir.parent_path().parent_path(), ec);
    static const unsigned char a[] = "Engine A\r\n\0mit Nullbyte";
    std::string big(3u << 20, 'b');
    for (size_t i = 0; i < big.size(); i += 4093) big[i] = static_cast<char>(i);
    const auto* bb = reinterpret_cast<const unsigned char*>(big.data());
    const std::vector<gfm::proc::EmbeddedFile> files = {{"engine-a.exe", a, a + sizeof a}, {"Engine Ü", bb, bb + big.size()}};
    CHECK_EQ(gfm::proc::unpack_files(dir.u8string(), files), size_t(2));
    auto read_all = [](const fs::path& p) {
        std::FILE* f = nullptr;
#if defined(_WIN32)
        f = ::_wfopen(p.wstring().c_str(), L"rb");
#else
        f = std::fopen(p.c_str(), "rb");
#endif
        std::string s;
        if (!f) return s;
        char buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
        std::fclose(f);
        return s;
    };
    CHECK(read_all(dir / "engine-a.exe") == std::string(reinterpret_cast<const char*>(a), sizeof a));
    CHECK(read_all(dir / fs::u8path("Engine Ü")) == big);
#if !defined(_WIN32)
    CHECK((fs::status(dir / "engine-a.exe").permissions() & fs::perms::all) == fs::perms::owner_all);
#endif
    CHECK_EQ(gfm::proc::unpack_files(dir.u8string(), files), size_t(0));  // unverändert: nichts schreiben
    {
        std::FILE* f = std::fopen((dir / "engine-a.exe").u8string().c_str(), "ab");
        if (f) {
            std::fputs("manipuliert", f);
            std::fclose(f);
        }
    }
    CHECK_EQ(gfm::proc::unpack_files(dir.u8string(), files), size_t(1));  // abweichend: ersetzen
    CHECK(read_all(dir / "engine-a.exe") == std::string(reinterpret_cast<const char*>(a), sizeof a));
    // Keine Reste der Zwischendateien
    size_t entries = 0;
    for (const auto& e : fs::directory_iterator(dir)) {
        (void)e;
        ++entries;
    }
    CHECK_EQ(entries, size_t(2));
    // Ausgepackte Datei als Programm starten (die Engines laufen genau so)
    {
#if defined(_WIN32)
        const fs::path copy = dir / "selbst.exe";
#else
        const fs::path copy = dir / "selbst";
#endif
        const std::string me = read_all(fs::u8path(g_self));
        const auto* mb = reinterpret_cast<const unsigned char*>(me.data());
        CHECK_EQ(gfm::proc::unpack_files(dir.u8string(), {{copy.filename().u8string(), mb, mb + me.size()}}), size_t(1));
        StartOptions o;
        o.program = copy.u8string();
        o.args = {"--kind", "exit", "5"};
        auto p = Process::start(o);
        CHECK(p->wait(10000));
        CHECK_EQ(p->exit_code(), 5);
    }
    fs::remove_all(dir.parent_path().parent_path(), ec);
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> a = utf8_args(argc, argv);
    if (a.size() > 2 && a[1] == "--kind") return child(a);
    g_self = self_path(argv[0]);
    std::printf("gFM Core Prozess-Selbsttest (%s)\n",
#if defined(_WIN32)
                "Windows"
#elif defined(__APPLE__)
                "macOS"
#else
                "Linux"
#endif
    );
    test_cat();
    test_args();
    test_env();
    test_cwd_exit_stderr();
    test_terminate();
    test_start_errors();
    test_unpack();
    std::printf("%d Prüfungen bestanden, %d fehlgeschlagen\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
