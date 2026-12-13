// gFM Core – XML lesen nach lokalen Namen (libxml2-Baum), für Kontoauszüge und E-Rechnungen
//
// Namensräume werden bei der Suche ignoriert (nur der lokale Name zählt), weil camt- und E-Rechnungs-Dateien
// dieselben Strukturen mit wechselnden Präfixen und Versionen liefern. Sicherheit wie gfm::xml: kein Netz,
// keine externen Entitäten, keine DTD.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "util/util.h"

struct _xmlNode;
struct _xmlDoc;

namespace gfm::biz::xr {

class Node {
public:
    Node() = default;
    explicit Node(_xmlNode* n) : n_(n) {}
    explicit operator bool() const { return n_ != nullptr; }
    std::string name() const;   // lokaler Name
    std::string ns() const;     // Namensraum-URI
    // erstes Kind-Element mit lokalem Namen (nullptr-Knoten, wenn keins)
    Node child(const char* local) const;
    std::vector<Node> children(const char* local = nullptr) const;
    // Pfad aus lokalen Namen, "A/B/C"; "*" passt auf jedes Element
    Node at(const std::string& path) const;
    // alle Knoten, die auf den Pfad passen (jede Stufe darf mehrfach vorkommen)
    std::vector<Node> all(const std::string& path) const;
    // Textinhalt (alle Textknoten), Leerraum am Rand entfernt
    std::string text() const;
    std::string text(const std::string& path) const { return at(path).text(); }
    std::string attr(const char* name) const;
    Node parent() const;
    // Inhalt als XML (für Fehlermeldungen/Anhänge)
    _xmlNode* raw() const { return n_; }

private:
    _xmlNode* n_ = nullptr;
};

class Doc {
public:
    // Wirft Error(code) mit der Meldung von libxml2, wenn das XML nicht wohlgeformt ist.
    static Doc parse(const std::string& xml, const err::Code& code);
    Node root() const;
    Doc(Doc&&) noexcept = default;
    Doc& operator=(Doc&&) noexcept = default;
    ~Doc();

private:
    Doc() = default;
    struct Free {
        void operator()(_xmlDoc* d) const;
    };
    std::unique_ptr<_xmlDoc, Free> doc_;
};

}  // namespace gfm::biz::xr
