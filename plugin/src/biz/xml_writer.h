// gFM Core – kleiner XML-Schreiber für erzeugte Dateien (SEPA, E-Rechnung)
//
// Schreibt UTF-8, maskiert & < > " und entfernt in XML 1.0 verbotene Steuerzeichen. Einrückung mit zwei
// Leerzeichen; leere optionale Elemente schreibt der Aufrufer gar nicht erst (opt()).
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace gfm::biz {

class XmlWriter {
public:
    explicit XmlWriter(bool pretty = true) : pretty_(pretty) { out_ = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"; }

    using Attrs = std::vector<std::pair<std::string, std::string>>;

    XmlWriter& open(const std::string& name, const Attrs& attrs = {}) {
        indent();
        out_ += "<" + name;
        for (const auto& a : attrs) out_ += " " + a.first + "=\"" + escape(a.second) + "\"";
        out_ += ">";
        newline();
        stack_.push_back(name);
        justOpened_ = true;
        return *this;
    }
    XmlWriter& close() {
        const std::string name = stack_.back();
        stack_.pop_back();
        if (justOpened_) {  // ohne Inhalt: <a></a> in einer Zeile, kein Leerraum (Schemas mit leerem Inhaltstyp)
            if (pretty_ && !out_.empty() && out_.back() == '\n') out_.pop_back();
        } else {
            indent();
        }
        justOpened_ = false;
        out_ += "</" + name + ">";
        newline();
        return *this;
    }
    // <name attrs>text</name> (auch bei leerem Text)
    XmlWriter& leaf(const std::string& name, const std::string& text, const Attrs& attrs = {}) {
        indent();
        out_ += "<" + name;
        for (const auto& a : attrs) out_ += " " + a.first + "=\"" + escape(a.second) + "\"";
        out_ += ">" + escape(text) + "</" + name + ">";
        newline();
        justOpened_ = false;
        return *this;
    }
    // nur wenn text nicht leer
    XmlWriter& opt(const std::string& name, const std::string& text, const Attrs& attrs = {}) {
        if (!text.empty()) leaf(name, text, attrs);
        return *this;
    }
    size_t depth() const { return stack_.size(); }
    std::string str() const { return out_; }

    static std::string escape(const std::string& s) {
        std::string o;
        o.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(s[i]);
            switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            default:
                if (c < 0x20 && c != '\t' && c != '\n' && c != '\r') break;  // in XML 1.0 verboten
                if (c == '\r') { o += "&#13;"; break; }
                o += static_cast<char>(c);
            }
        }
        return o;
    }

private:
    void indent() {
        if (pretty_) out_.append(stack_.size() * 2, ' ');
    }
    void newline() {
        if (pretty_) out_ += '\n';
    }
    bool pretty_;
    bool justOpened_ = false;
    std::string out_;
    std::vector<std::string> stack_;
};

}  // namespace gfm::biz
