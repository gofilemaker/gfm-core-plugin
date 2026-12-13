// gFM Core – Kindprozesse mit Pipes (SDK-unabhängig, ohne FileMaker testbar)
//
// Start ohne Shell mit Argumentliste, eigener Prozessgruppe und ohne geerbte Handles.
// Ein-/Ausgabe laufen in Hintergrund-Threads: Schreiben und Lesen blockieren FileMaker nie,
// und ein beendetes Kind kann FileMaker nicht über SIGPIPE beenden. Bytes bleiben unverändert.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace gfm::proc {

// Eine in die Bibliothek eingebettete Datei (Windows/Linux: die Engines, siehe tools/build-cross.sh).
struct EmbeddedFile {
    std::string name;                   // Dateiname im Zielordner
    const unsigned char* begin = nullptr;
    const unsigned char* end = nullptr;
};

// Packt die Dateien nach dir aus, wenn sie fehlen oder vom eingebetteten Stand abweichen (SHA-256;
// geprüfte Dateien merkt sich der Prozess nach Größe und Änderungszeit). Neu geschriebene Dateien
// entstehen als „<name>.tmp-<pid>“ und werden dann umbenannt; unter POSIX Rechte 0700.
// Gibt die Anzahl neu geschriebener Dateien zurück. Wirft gfm::Error (ACCESS_DENIED).
size_t unpack_files(const std::string& dir, const std::vector<EmbeddedFile>& files);

struct StartOptions {
    std::string program;                 // absoluter Pfad (Windows: C:\… oder \\server\…), keine Suche über PATH
    std::vector<std::string> args;       // ohne argv[0]
    std::string cwd;                     // leer = unverändert
    std::vector<std::pair<std::string, std::string>> env;  // überschreibt/ergänzt die Umgebung
    bool clearEnv = false;               // nur env übergeben (plus PATH=/usr/bin:/bin bzw. unter Windows SystemRoot und PATH=System32)
};

class Process {
public:
    static constexpr size_t kMaxBuffer = 256u * 1024u * 1024u;  // je Ausgabestrom, danach Gegendruck

    // Wirft gfm::Error (PROCESS_START_FAILED).
    static std::shared_ptr<Process> start(const StartOptions& o);
    ~Process();
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    // Hängt Bytes an die Eingabe an (nicht blockierend). Wirft PROCESS_INPUT_CLOSED bzw. PROCESS_BUFFER_FULL.
    size_t write(const std::string& bytes);
    void close_input();                       // EOF für das Kind, sobald alles geschrieben ist

    // Gelesene Bytes (höchstens max; 0 = alles). utf8Whole: unvollständige UTF-8-Folge am Ende bleibt liegen.
    std::string read(size_t max, bool utf8Whole);
    std::string read_error(size_t max, bool utf8Whole);
    // Nächste vollständige Zeile ohne "\n" (ein "\r" davor bleibt erhalten). false, wenn keine da ist;
    // nach Prozessende liefert es den Rest ohne Zeilenende als letzte Zeile.
    bool read_line(std::string& line);
    size_t available() const;                 // Bytes in der Standardausgabe
    size_t available_error() const;

    bool running() const;
    bool wait(int ms);                        // true, wenn beendet (ms < 0: unbegrenzt)
    int exit_code() const;                    // -1 solange er läuft; Signal n → 128 + n
    // Wartet, bis beide Ausgabeströme geschlossen sind (EOF). true, wenn erreicht.
    bool wait_eof(int ms);
    // Wartet, bis Ausgabe vorliegt oder der Strom endet. true, wenn etwas zu lesen ist bzw. EOF.
    bool wait_readable(int ms);
    // Wartet, bis sich generation() gegenüber since ändert (neue Daten oder Ende). true bei Änderung.
    bool wait_change(uint64_t since, int ms);
    // Beendet den Prozess samt Kindprozessen. POSIX: Prozessgruppe SIGTERM, nach graceMs SIGKILL.
    // Windows: Eingabe schließen (EOF), nach graceMs das Job-Objekt beenden (Exit-Code 137).
    // force: sofort hart beenden.
    void terminate(bool force, int graceMs = 2000);

    long pid() const { return pid_; }
    const std::string& program() const { return program_; }
    // Zähler, der bei neuen Ausgabedaten und beim Prozessende steigt (für Rückrufe).
    uint64_t generation() const;
    uint64_t bytes_written() const;

private:
    Process() = default;
    void reader_loop(intptr_t h, bool isError);
    void writer_loop();
    void waiter_loop();
    std::string take(std::string& buf, size_t max, bool utf8Whole);

    long pid_ = -1;
    std::string program_;
    // POSIX: Dateideskriptoren; Windows: HANDLE der Pipes (-1 = keiner).
    intptr_t in_ = -1, out_ = -1, err_ = -1;
#if defined(_WIN32)
    intptr_t process_ = -1, job_ = -1;  // Prozess- und Job-Handle
#endif

    mutable std::mutex m_;
    std::condition_variable cv_;       // Daten/Ende/Platz frei
    std::string outBuf_, errBuf_;
    std::deque<std::string> inQueue_;
    size_t inQueued_ = 0;
    bool inClosing_ = false, inClosed_ = false;
    bool outEof_ = false, errEof_ = false;
    bool exited_ = false;
    int exitCode_ = -1;
    uint64_t generation_ = 0;
    uint64_t written_ = 0;
    bool stopping_ = false;

    std::thread outThread_, errThread_, inThread_, waitThread_;
};

}  // namespace gfm::proc
