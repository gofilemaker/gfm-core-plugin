// gFM Core – Archive entpacken (ZIP, TAR, TAR.GZ), SDK-unabhängig und ohne FileMaker testbar
//
// Ersetzt MBS Archive.Extract, z. B. für eingebettete Laufzeitpakete. Unterstützt:
//   ZIP  – Methoden 0 (gespeichert) und 8 (Deflate), ZIP64, UTF-8- und CP437-Namen; keine Verschlüsselung
//   TAR  – ustar, GNU (lange Namen), pax (path, linkpath, size); gzip-komprimiert (.tar.gz/.tgz)
// Schutz: Absolute Pfade, Laufwerksangaben und ".." werden abgelehnt (kein „Zip Slip“); symbolische Links
// nur mit relativem Ziel, das im Zielordner bleibt (nicht unter Windows); harte Links und Gerätedateien
// werden abgelehnt. Unix-Rechte aus dem Archiv werden übernommen (ohne setuid/setgid/sticky).
// Einträge unter "__MACOSX/" (Finder-Metadaten) werden übersprungen.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gfm::archive {

struct Options {
    // Nur diese Einträge (Pfad im Archiv, "/" als Trenner); leer = alle.
    std::vector<std::string> only;
    // Obergrenze der entpackten Daten insgesamt (Schutz vor Archivbomben).
    uint64_t maxTotalBytes = 4ull * 1024 * 1024 * 1024;
    // Bestehende Dateien ersetzen (Ordner bleiben, symbolische Links werden ersetzt, nicht verfolgt).
    bool overwrite = true;
};

struct Result {
    size_t files = 0;
    size_t folders = 0;
    size_t links = 0;
    uint64_t bytes = 0;
    std::string format;  // "zip", "tar", "tar.gz"
};

// Erkennt das Format am Inhalt und entpackt nach dest (wird angelegt). Wirft gfm::Error:
// ARCHIVE_UNSUPPORTED (Format/Methode/Verschlüsselung), ARCHIVE_CORRUPT (Aufbau, CRC, Größe),
// ARCHIVE_UNSAFE_PATH (Pfad verlässt den Zielordner), IO_ERROR/ACCESS_DENIED beim Schreiben.
Result extract(const uint8_t* data, size_t size, const std::filesystem::path& dest, const Options& options = {});

// Prüft einen Pfad aus einem Archiv und liefert ihn bereinigt ("a/./b/" → "a/b"); leer für "." bzw. "/".
// Wirft ARCHIVE_UNSAFE_PATH bei absoluten Pfaden, Laufwerken, ".." und Steuerzeichen.
std::string safe_relative(const std::string& name);

}  // namespace gfm::archive
