// gFM Core – Dezimalzahlen für Beträge, Mengen und Preise (ohne FileMaker-SDK)
//
// Beträge werden nie als double gerechnet: Wert = mantisse · 10^-scale mit 64-Bit-Mantisse, geprüft auf
// Überlauf. Rundung kaufmännisch (halb weg von null), wie EN 16931 und die Banken es verlangen.
#pragma once

#include <cstdint>
#include <string>

namespace gfm::biz {

class Decimal {
public:
    Decimal() = default;
    Decimal(long long units) : m_(units), s_(0) {}  // ganze Zahl
    static Decimal raw(long long mantissa, int scale);

    // Liest "1234.50", "-0.5", "+3", ",44", "1e3", "1234,50" (Komma nur, wenn kein Punkt vorkommt).
    // Tausendertrenner werden nicht angenommen. false bei allem anderen.
    static bool parse(const std::string& text, Decimal& out);
    // Wie parse, wirft aber Error(INVALID_PARAMETER) mit dem Feldnamen.
    static Decimal parse_or_throw(const std::string& text, const std::string& field);

    // Exakte Schreibweise ohne überflüssige Nullen, mindestens minScale Nachkommastellen ("1234.5" bzw. "1234.50").
    std::string str(int minScale = 0) const;
    // Auf scale Stellen gerundet (kaufmännisch) und genau so viele Nachkommastellen.
    std::string fixed(int scale) const;
    Decimal round(int scale) const;   // kaufmännisch
    Decimal trimmed() const;          // ohne Nullen am Ende der Nachkommastellen

    int scale() const { return s_; }
    long long mantissa() const { return m_; }
    int sign() const { return m_ > 0 ? 1 : (m_ < 0 ? -1 : 0); }
    bool is_zero() const { return m_ == 0; }
    double to_double() const;

    Decimal operator-() const;
    friend Decimal operator+(const Decimal& a, const Decimal& b);
    friend Decimal operator-(const Decimal& a, const Decimal& b);
    friend Decimal operator*(const Decimal& a, const Decimal& b);
    // Division mit scale Nachkommastellen (kaufmännisch gerundet)
    static Decimal divide(const Decimal& a, const Decimal& b, int scale);
    Decimal& operator+=(const Decimal& o) { return *this = *this + o; }
    Decimal& operator-=(const Decimal& o) { return *this = *this - o; }

    friend int compare(const Decimal& a, const Decimal& b);
    friend bool operator==(const Decimal& a, const Decimal& b) { return compare(a, b) == 0; }
    friend bool operator!=(const Decimal& a, const Decimal& b) { return compare(a, b) != 0; }
    friend bool operator<(const Decimal& a, const Decimal& b) { return compare(a, b) < 0; }
    friend bool operator>(const Decimal& a, const Decimal& b) { return compare(a, b) > 0; }
    friend bool operator<=(const Decimal& a, const Decimal& b) { return compare(a, b) <= 0; }
    friend bool operator>=(const Decimal& a, const Decimal& b) { return compare(a, b) >= 0; }

    Decimal abs() const { return m_ < 0 ? -*this : *this; }

private:
    long long m_ = 0;
    int s_ = 0;  // 0 … 18
};

}  // namespace gfm::biz
