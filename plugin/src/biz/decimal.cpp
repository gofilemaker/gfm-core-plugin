// gFM Core – Dezimalzahlen (siehe decimal.h)
#include "biz/decimal.h"

#include <climits>
#include <cmath>

#include "util/util.h"

namespace gfm::biz {
namespace {

constexpr int kMaxScale = 18;

[[noreturn]] void overflow() {
    throw Error(err::NumberOverflow, "Zahl zu groß für exakte Rechnung (mehr als 18 Stellen)");
}

long long mul_checked(long long a, long long b) {
    long long r;
    if (__builtin_mul_overflow(a, b, &r)) overflow();
    return r;
}
long long add_checked(long long a, long long b) {
    long long r;
    if (__builtin_add_overflow(a, b, &r)) overflow();
    return r;
}
long long pow10(int n) {
    long long r = 1;
    for (int i = 0; i < n; ++i) r = mul_checked(r, 10);
    return r;
}

// a auf scale s bringen (s >= a.scale)
long long rescale(long long m, int from, int to) { return mul_checked(m, pow10(to - from)); }

}  // namespace

Decimal Decimal::raw(long long mantissa, int scale) {
    Decimal d;
    d.m_ = mantissa;
    d.s_ = scale;
    return d;
}

bool Decimal::parse(const std::string& textIn, Decimal& out) {
    std::string t;
    for (char c : textIn)
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') t += c;
    if (t.empty()) return false;
    size_t i = 0;
    bool neg = false;
    if (t[i] == '+' || t[i] == '-') neg = t[i++] == '-';
    const bool hasDot = t.find('.') != std::string::npos;
    const char sep = hasDot ? '.' : ',';
    long long m = 0;
    int scale = 0, digits = 0, pendingZeros = 0;
    bool afterSep = false;
    // Nullen nach dem Komma erst übernehmen, wenn noch eine Ziffer folgt ("10.000000000000000000" passt sonst
    // nicht in 64 Bit); am Ende so viele wie passen, damit "1.00" seine Stellen behält.
    auto flush_zeros = [&](bool strict) {
        for (; pendingZeros > 0; --pendingZeros) {
            long long n;
            if (scale >= kMaxScale || __builtin_mul_overflow(m, 10, &n)) {
                if (strict) return false;
                pendingZeros = 0;
                break;
            }
            m = n;
            ++scale;
        }
        return true;
    };
    for (; i < t.size(); ++i) {
        const char c = t[i];
        if (c >= '0' && c <= '9') {
            if (m == 0 && c == '0' && !afterSep) { ++digits; continue; }
            if (afterSep && c == '0') { ++pendingZeros; ++digits; continue; }
            if (afterSep && !flush_zeros(true)) return false;
            if (afterSep && scale >= kMaxScale) return false;  // mehr als 18 Nachkommastellen mit Inhalt
            long long n;
            if (__builtin_mul_overflow(m, 10, &n) || __builtin_add_overflow(n, c - '0', &n)) return false;
            m = n;
            if (afterSep) ++scale;
            ++digits;
        } else if (c == sep && !afterSep) {
            afterSep = true;
        } else if ((c == 'e' || c == 'E') && digits > 0) {
            flush_zeros(false);
            ++i;
            bool eneg = false;
            if (i < t.size() && (t[i] == '+' || t[i] == '-')) eneg = t[i++] == '-';
            if (i >= t.size()) return false;
            int e = 0;
            for (; i < t.size(); ++i) {
                if (t[i] < '0' || t[i] > '9' || e > 100) return false;
                e = e * 10 + (t[i] - '0');
            }
            if (eneg) {
                scale += e;
                if (scale > kMaxScale) return false;
            } else {
                while (e > 0 && scale > 0) { --scale; --e; }
                for (; e > 0; --e)
                    if (__builtin_mul_overflow(m, 10, &m)) return false;
            }
            break;
        } else {
            return false;
        }
    }
    if (digits == 0) return false;
    flush_zeros(false);
    out.m_ = neg ? -m : m;
    out.s_ = scale;
    return true;
}

Decimal Decimal::parse_or_throw(const std::string& text, const std::string& field) {
    Decimal d;
    if (!parse(text, d))
        throw Error(err::InvalidParameter, "Keine gültige Zahl in " + field + ": " + text,
                    json::object({{"field", json::quote(field)}, {"value", json::quote(text)}}));
    return d;
}

std::string Decimal::str(int minScale) const {
    Decimal t = trimmed();
    if (t.s_ < minScale) t = raw(rescale(t.m_, t.s_, minScale), minScale);
    const bool neg = t.m_ < 0;
    unsigned long long u = neg ? 0ULL - static_cast<unsigned long long>(t.m_) : static_cast<unsigned long long>(t.m_);
    std::string digits = std::to_string(u);
    if (t.s_ > 0) {
        if (digits.size() <= static_cast<size_t>(t.s_)) digits.insert(0, static_cast<size_t>(t.s_) - digits.size() + 1, '0');
        digits.insert(digits.size() - static_cast<size_t>(t.s_), 1, '.');
    }
    return (neg ? "-" : "") + digits;
}

std::string Decimal::fixed(int scale) const { return round(scale).str(scale); }

Decimal Decimal::round(int scale) const {
    if (scale >= s_) return raw(rescale(m_, s_, scale), scale);
    const long long div = pow10(s_ - scale);
    long long q = m_ / div, r = m_ % div;
    const long long half = div / 2;
    if (r >= half && m_ > 0) ++q;
    else if (-r >= half && m_ < 0) --q;
    return raw(q, scale);
}

Decimal Decimal::trimmed() const {
    Decimal d = *this;
    while (d.s_ > 0 && d.m_ % 10 == 0) { d.m_ /= 10; --d.s_; }
    if (d.m_ == 0) d.s_ = 0;
    return d;
}

double Decimal::to_double() const { return static_cast<double>(m_) / std::pow(10.0, s_); }

Decimal Decimal::operator-() const {
    if (m_ == LLONG_MIN) overflow();
    return raw(-m_, s_);
}

Decimal operator+(const Decimal& a, const Decimal& b) {
    const int s = a.s_ > b.s_ ? a.s_ : b.s_;
    return Decimal::raw(add_checked(rescale(a.m_, a.s_, s), rescale(b.m_, b.s_, s)), s);
}
Decimal operator-(const Decimal& a, const Decimal& b) { return a + (-b); }
Decimal operator*(const Decimal& a, const Decimal& b) {
    Decimal x = a.trimmed(), y = b.trimmed();
    int s = x.s_ + y.s_;
    long long m = mul_checked(x.m_, y.m_);
    Decimal r = Decimal::raw(m, s);
    if (s > kMaxScale) r = r.round(kMaxScale);
    return r;
}

Decimal Decimal::divide(const Decimal& a, const Decimal& b, int scale) {
    if (b.is_zero()) throw Error(err::InvalidParameter, "Division durch null");
    // a / b = (a.m · 10^(scale+1+b.s)) / (b.m · 10^a.s), eine Stelle mehr für die Rundung
    Decimal x = a.trimmed(), y = b.trimmed();
    const int extra = scale + 1 + y.s_ - x.s_;
    long long num = x.m_, den = y.m_;
    if (extra >= 0) num = mul_checked(num, pow10(extra));
    else den = mul_checked(den, pow10(-extra));
    long long q = num / den;  // scale+1 Nachkommastellen
    return raw(q, scale + 1).round(scale);
}

int compare(const Decimal& a, const Decimal& b) {
    const int s = a.s_ > b.s_ ? a.s_ : b.s_;
    const long long x = rescale(a.m_, a.s_, s), y = rescale(b.m_, b.s_, s);
    return x < y ? -1 : (x > y ? 1 : 0);
}

}  // namespace gfm::biz
