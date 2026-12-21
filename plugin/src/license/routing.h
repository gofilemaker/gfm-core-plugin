// gFM Core – Lizenzmodul: mehrere lizenzierte Lösungen je FileMaker-Client (Block 12, M3)
//
// Je FileMaker-Sitzung können mehrere Lösungen License.Configure aufrufen. Jede Lösung (Herausgeber + Produkt) hat
// ihre eigene Konfiguration; die aufrufende Datei und die Dateien aus der Option `files` werden ihr zugeordnet.
// Jeder andere License.*-Aufruf findet seine Lösung über den Namen der aufrufenden Datei, sonst die einzige
// konfigurierte Lösung, sonst Fehler LICENSE_AMBIGUOUS (Detailplanung M3, 4.1).
#pragma once

#include <map>
#include <string>
#include <vector>

namespace gfm::license {

// Dateiname wie Get ( FileName ): ohne Pfad und ohne Endung .fmp12, getrimmt, ASCII-Kleinbuchstaben
std::string routing_file_name(const std::string& name);

class Routing {
public:
    enum class Result { File, Single, None, Ambiguous };

    // Lösung `key` (neu oder erneut) konfiguriert: aufrufende Datei und `files` zeigen auf sie. Eine Datei gehört
    // immer genau einer Lösung; der letzte Aufruf gewinnt. Leere Namen werden übergangen.
    void assign(const std::string& key, const std::string& callingFile, const std::vector<std::string>& files);
    // Lösung für die aufrufende Datei
    Result resolve(const std::string& callingFile, std::string& key) const;

    const std::vector<std::string>& keys() const { return keys_; }
    std::vector<std::string> files_of(const std::string& key) const;

private:
    std::vector<std::string> keys_;              // konfigurierte Lösungen in der Reihenfolge des ersten Aufrufs
    std::map<std::string, std::string> files_;  // normalisierter Dateiname → Lösung
};

}  // namespace gfm::license
