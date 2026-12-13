// gFM Core – Kontoauszüge lesen: camt.052/053/054 (alle Versionen) und MT940/MT942 (siehe payment.h)
//
// Ergebnis für beide Formate gleich: Auszüge mit Konto, Salden und Buchungen. Sammelbuchungen (mehrere
// TxDtls) werden in einzelne Umsätze zerlegt, damit gFM jede Zahlung einer Rechnung zuordnen kann.
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>

#include "biz/decimal.h"
#include "biz/json_access.h"
#include "biz/payment.h"
#include "biz/xml_reader.h"

namespace gfm::biz {
namespace {

using Obj = std::vector<std::pair<std::string, std::string>>;

void put(Obj& o, const char* key, const std::string& value) {
    if (!value.empty()) o.emplace_back(key, json::quote(value));
}
void put_raw(Obj& o, const char* key, const std::string& raw) {
    if (!raw.empty()) o.emplace_back(key, raw);
}
std::string obj_or_empty(const Obj& o) { return o.empty() ? "" : json::object(o); }

std::string amount_json(const std::string& text, bool negative, const std::string& field) {
    Decimal d = Decimal::parse_or_throw(text, field);
    if (negative) d = -d.abs();
    return d.str(2);
}

// ---------------------------------------------------------------- camt
std::string date_of(const xr::Node& n) {
    // <BookgDt><Dt>…</Dt></BookgDt> oder <DtTm>…</DtTm>
    std::string d = n.text("Dt");
    if (d.empty()) d = n.text("DtTm");
    return d;
}

std::string party_name(const xr::Node& p) {
    // .02–.06: <Dbtr><Nm>; ab .08: <Dbtr><Pty><Nm>
    std::string n = p.text("Nm");
    if (n.empty()) n = p.text("Pty/Nm");
    return n;
}
std::string party_id(const xr::Node& p) {
    std::string id = p.text("Id/PrvtId/Othr/Id");
    if (id.empty()) id = p.text("Pty/Id/PrvtId/Othr/Id");
    return id;
}
std::string agent_bic(const xr::Node& a) {
    std::string b = a.text("FinInstnId/BICFI");
    if (b.empty()) b = a.text("FinInstnId/BIC");
    return b;
}
std::string account_iban(const xr::Node& a) { return a.text("Id/IBAN"); }

std::string camt_balance(const xr::Node& b) {
    Obj o;
    const std::string amt = b.text("Amt");
    put_raw(o, "amount", amount_json(amt, b.text("CdtDbtInd") == "DBIT", "Bal/Amt"));
    put(o, "currency", b.child("Amt").attr("Ccy"));
    put(o, "date", date_of(b.child("Dt")));
    return json::object(o);
}

std::string tx_code(const xr::Node& c) {
    Obj o;
    put(o, "domain", c.text("Domn/Cd"));
    put(o, "family", c.text("Domn/Fmly/Cd"));
    put(o, "subFamily", c.text("Domn/Fmly/SubFmlyCd"));
    const std::string prop = c.text("Prtry/Cd");
    put(o, "proprietary", prop);
    // Deutsche Kreditwirtschaft: "NTRF+166+9310" → GVC 166
    const size_t plus = prop.find('+');
    if (plus != std::string::npos && prop.size() >= plus + 4) {
        const std::string gvc = prop.substr(plus + 1, 3);
        if (gvc.find_first_not_of("0123456789") == std::string::npos) put(o, "gvc", gvc);
    }
    put(o, "issuer", c.text("Prtry/Issr"));
    return obj_or_empty(o);
}

std::string camt_entry(const xr::Node& e, const xr::Node* tx, size_t index, size_t count) {
    Obj o;
    const bool debit = e.text("CdtDbtInd") == "DBIT";
    std::string amt, ccy;
    if (tx) {
        xr::Node a = tx->child("Amt");
        if (!a) a = tx->at("AmtDtls/TxAmt/Amt");
        if (a) { amt = a.text(); ccy = a.attr("Ccy"); }
    }
    if (amt.empty() || count == 1) {
        amt = e.text("Amt");
        ccy = e.child("Amt").attr("Ccy");
    }
    put_raw(o, "amount", amount_json(amt, debit, "Ntry/Amt"));
    put(o, "creditDebit", debit ? "DBIT" : "CRDT");
    put(o, "currency", ccy);
    put(o, "bookingDate", date_of(e.child("BookgDt")));
    put(o, "valueDate", date_of(e.child("ValDt")));
    std::string status = e.text("Sts/Cd");
    if (status.empty()) status = e.text("Sts");
    put(o, "status", status);
    if (e.text("RvslInd") == "true") put_raw(o, "reversal", "true");
    put(o, "entryReference", e.text("NtryRef"));
    put(o, "bankReference", e.text("AcctSvcrRef"));
    std::string code = tx ? tx_code(tx->child("BkTxCd")) : "";
    if (code.empty()) code = tx_code(e.child("BkTxCd"));
    put_raw(o, "transactionCode", code);
    put(o, "bookingText", e.text("AddtlNtryInf"));
    if (tx) {
        const xr::Node refs = tx->child("Refs");
        const std::string e2e = refs.text("EndToEndId");
        if (e2e != "NOTPROVIDED") put(o, "endToEndId", e2e);
        put(o, "mandateId", refs.text("MndtId"));
        put(o, "instructionId", refs.text("InstrId"));
        put(o, "paymentInformationId", refs.text("PmtInfId"));
        put(o, "transactionId", refs.text("TxId"));
        if (!refs.text("AcctSvcrRef").empty()) put(o, "transactionBankReference", refs.text("AcctSvcrRef"));
        const xr::Node parties = tx->child("RltdPties");
        const xr::Node agents = tx->child("RltdAgts");
        // Gegenseite: bei Gutschrift der Zahler (Dbtr), bei Belastung der Empfänger (Cdtr)
        const char* side = debit ? "Cdtr" : "Dbtr";
        Obj cp;
        put(cp, "name", party_name(parties.child(side)));
        put(cp, "iban", account_iban(parties.child(debit ? "CdtrAcct" : "DbtrAcct")));
        put(cp, "account", parties.text(std::string(debit ? "CdtrAcct" : "DbtrAcct") + "/Id/Othr/Id"));
        put(cp, "bic", agent_bic(agents.child(debit ? "CdtrAgt" : "DbtrAgt")));
        put(cp, "ultimateName", party_name(parties.child(debit ? "UltmtCdtr" : "UltmtDbtr")));
        put_raw(o, "counterparty", obj_or_empty(cp));
        // Gläubiger-ID bei Lastschriften
        std::string cid = party_id(parties.child("Cdtr"));
        if (cid.empty()) cid = tx->text("RltdPties/Cdtr/Id/PrvtId/Othr/Id");
        put(o, "creditorId", cid);
        put(o, "purposeCode", tx->text("Purp/Cd"));
        std::string ustrd;
        for (const xr::Node& u : tx->all("RmtInf/Ustrd")) ustrd += (ustrd.empty() ? "" : " ") + u.text();
        put(o, "remittance", ustrd);
        put(o, "reference", tx->text("RmtInf/Strd/CdtrRefInf/Ref"));
        std::string rr = tx->text("RtrInf/Rsn/Cd");
        put(o, "returnReason", rr);
        put(o, "additionalInfo", tx->text("AddtlTxInf"));
    }
    if (count > 1) {
        Obj b;
        put_raw(b, "index", std::to_string(index + 1));
        put_raw(b, "count", std::to_string(count));
        put_raw(b, "total", amount_json(e.text("Amt"), debit, "Ntry/Amt"));
        put(b, "reference", e.text("AcctSvcrRef"));
        put_raw(o, "batch", json::object(b));
    }
    return json::object(o);
}

std::string read_camt(const xr::Doc& doc) {
    const xr::Node root = doc.root();
    const std::string ns = root.ns();  // urn:iso:std:iso:20022:tech:xsd:camt.053.001.08
    const size_t p = ns.rfind(':');
    const std::string format = p == std::string::npos ? "camt" : ns.substr(p + 1);
    xr::Node msg = root.child("BkToCstmrStmt");
    const char* stmtName = "Stmt";
    if (!msg) { msg = root.child("BkToCstmrAcctRpt"); stmtName = "Rpt"; }
    if (!msg) { msg = root.child("BkToCstmrDbtCdtNtfctn"); stmtName = "Ntfctn"; }
    if (!msg) throw Error(err::BankStatementFormat, "XML ist kein camt.052/053/054");
    std::vector<std::string> statements;
    for (const xr::Node& s : msg.children(stmtName)) {
        Obj st;
        put(st, "id", s.text("Id"));
        put(st, "number", s.text("LglSeqNb"));
        put(st, "sequence", s.text("ElctrncSeqNb"));
        put(st, "created", s.text("CreDtTm"));
        put(st, "from", s.text("FrToDt/FrDtTm"));
        put(st, "to", s.text("FrToDt/ToDtTm"));
        const xr::Node acct = s.child("Acct");
        Obj a;
        put(a, "iban", acct.text("Id/IBAN"));
        put(a, "number", acct.text("Id/Othr/Id"));
        put(a, "currency", acct.text("Ccy"));
        put(a, "name", acct.text("Nm"));
        put(a, "owner", party_name(acct.child("Ownr")));
        put(a, "bic", agent_bic(acct.child("Svcr")));
        put_raw(st, "account", obj_or_empty(a));
        Obj bal;
        for (const xr::Node& b : s.children("Bal")) {
            const std::string t = b.text("Tp/CdOrPrtry/Cd");
            const char* key = t == "OPBD" || t == "PRCD" ? "opening"
                              : t == "CLBD"              ? "closing"
                              : t == "CLAV"              ? "available"
                              : t == "ITBD"              ? "interim"
                              : t == "ITAV"              ? "interimAvailable"
                              : t == "FWAV"              ? "forwardAvailable"
                                                         : nullptr;
            if (!key) continue;
            if (t == "PRCD") {  // Vortag-Schlusssaldo nur, wenn kein OPBD folgt
                bool hasOpbd = false;
                for (const xr::Node& b2 : s.children("Bal"))
                    if (b2.text("Tp/CdOrPrtry/Cd") == "OPBD") hasOpbd = true;
                if (hasOpbd) continue;
            }
            bal.emplace_back(key, camt_balance(b));
        }
        put_raw(st, "balances", obj_or_empty(bal));
        std::vector<std::string> entries;
        for (const xr::Node& e : s.children("Ntry")) {
            std::vector<xr::Node> txs = e.all("NtryDtls/TxDtls");
            if (txs.empty()) entries.push_back(camt_entry(e, nullptr, 0, 1));
            for (size_t i = 0; i < txs.size(); ++i) entries.push_back(camt_entry(e, &txs[i], i, txs.size()));
        }
        put_raw(st, "entries", json::array(entries));
        statements.push_back(json::object(st));
    }
    Obj out;
    put(out, "format", format);
    put(out, "messageId", msg.text("GrpHdr/MsgId"));
    put(out, "created", msg.text("GrpHdr/CreDtTm"));
    put_raw(out, "statements", json::array(statements));
    return json::object(out);
}

// ---------------------------------------------------------------- MT940/MT942
struct Field {
    std::string tag, value;
};

std::string yymmdd(const std::string& s) {
    if (s.size() < 6) return {};
    const int yy = std::stoi(s.substr(0, 2));
    return std::to_string(yy < 80 ? 2000 + yy : 1900 + yy) + "-" + s.substr(2, 2) + "-" + s.substr(4, 2);
}

std::string mt_amount(const std::string& s, bool negative) {
    std::string t = s;
    for (char& c : t)
        if (c == ',') c = '.';
    if (!t.empty() && t.back() == '.') t.pop_back();
    return amount_json(t, negative, "MT940-Betrag");
}

// :60F:C230101EUR1234,56
std::string mt_balance(const std::string& v) {
    if (v.size() < 11) return {};
    Obj o;
    const bool debit = v[0] == 'D';
    put(o, "date", yymmdd(v.substr(1, 6)));
    put(o, "currency", v.substr(7, 3));
    put_raw(o, "amount", mt_amount(v.substr(10), debit));
    return json::object(o);
}

// SEPA-Schlüsselwörter im Verwendungszweck (DK-Format)
std::map<std::string, std::string> sepa_keywords(const std::string& purpose, std::string& rest) {
    static const char* keys[] = {"EREF+", "KREF+", "MREF+", "CRED+", "DEBT+", "COAM+", "OAMT+", "SVWZ+",
                                 "ABWA+", "ABWE+", "IBAN+", "BIC+"};
    std::vector<std::pair<size_t, std::string>> hits;
    for (const char* k : keys) {
        size_t p = 0;
        while ((p = purpose.find(k, p)) != std::string::npos) {
            hits.emplace_back(p, k);
            p += std::strlen(k);
        }
    }
    std::sort(hits.begin(), hits.end());
    std::map<std::string, std::string> out;
    rest = hits.empty() ? purpose : purpose.substr(0, hits.front().first);
    for (size_t i = 0; i < hits.size(); ++i) {
        const size_t s = hits[i].first + hits[i].second.size();
        const size_t e = i + 1 < hits.size() ? hits[i + 1].first : purpose.size();
        std::string v = purpose.substr(s, e - s);
        while (!v.empty() && v.back() == ' ') v.pop_back();
        out[hits[i].second.substr(0, hits[i].second.size() - 1)] = v;
    }
    return out;
}

std::string mt_entry(const std::string& line61, const std::string& f86, const std::string& stmtYearDate) {
    Obj o;
    // :61: JJMMTT [MMTT] [R]C|D [Währungsbuchstabe] Betrag N Code Kundenreferenz [//Bankreferenz] [\nZusatz]
    std::string first = line61, extra;
    const size_t nl = line61.find('\n');
    if (nl != std::string::npos) { first = line61.substr(0, nl); extra = line61.substr(nl + 1); }
    size_t i = 0;
    const std::string valueDate = yymmdd(first.substr(0, 6));
    i = 6;
    std::string bookingDate;
    if (first.size() >= 10 && std::isdigit(static_cast<unsigned char>(first[6])) && std::isdigit(static_cast<unsigned char>(first[9]))) {
        int y = std::stoi(valueDate.substr(0, 4));
        const int vm = std::stoi(valueDate.substr(5, 2)), bm = std::stoi(first.substr(6, 2));
        if (vm == 12 && bm == 1) ++y;
        else if (vm == 1 && bm == 12) --y;
        bookingDate = std::to_string(y) + "-" + first.substr(6, 2) + "-" + first.substr(8, 2);
        i = 10;
    }
    (void)stmtYearDate;
    bool reversal = false;
    if (i < first.size() && first[i] == 'R') { reversal = true; ++i; }
    const bool debit = i < first.size() && first[i] == 'D';
    ++i;
    if (i < first.size() && std::isalpha(static_cast<unsigned char>(first[i]))) ++i;  // Währungsbuchstabe
    size_t a = i;
    while (i < first.size() && (std::isdigit(static_cast<unsigned char>(first[i])) || first[i] == ',')) ++i;
    const std::string amount = first.substr(a, i - a);
    // Reversal: RC = Storno einer Belastung (Gutschrift), RD = Storno einer Gutschrift (Belastung)
    put_raw(o, "amount", mt_amount(amount, debit));
    put(o, "creditDebit", debit ? "DBIT" : "CRDT");
    if (reversal) put_raw(o, "reversal", "true");
    put(o, "bookingDate", bookingDate.empty() ? valueDate : bookingDate);
    put(o, "valueDate", valueDate);
    put(o, "status", "BOOK");
    std::string swiftCode, custRef, bankRef;
    if (i + 4 <= first.size()) { swiftCode = first.substr(i, 4); i += 4; }
    const std::string refs = first.substr(std::min(i, first.size()));
    const size_t dd = refs.find("//");
    custRef = dd == std::string::npos ? refs : refs.substr(0, dd);
    if (dd != std::string::npos) bankRef = refs.substr(dd + 2);
    if (custRef != "NONREF") put(o, "customerReference", custRef);
    put(o, "bankReference", bankRef);
    // :86:
    Obj code;
    put(code, "swift", swiftCode);
    std::string bookingText, purpose, remittance;
    Obj cp;
    std::map<std::string, std::string> kw;
    if (f86.size() >= 4 && std::isdigit(static_cast<unsigned char>(f86[0])) && std::isdigit(static_cast<unsigned char>(f86[1])) &&
        std::isdigit(static_cast<unsigned char>(f86[2])) && (f86[3] == '?' || f86[3] == '/')) {
        put(code, "gvc", f86.substr(0, 3));
        const char sep = f86[3];
        std::map<int, std::string> sub;
        size_t p = 3;
        while (p < f86.size()) {
            if (f86[p] != sep || p + 2 >= f86.size()) { ++p; continue; }
            const int num = (f86[p + 1] - '0') * 10 + (f86[p + 2] - '0');
            size_t e = f86.find(sep, p + 3);
            while (e != std::string::npos && (e + 2 >= f86.size() || !std::isdigit(static_cast<unsigned char>(f86[e + 1])) ||
                                              !std::isdigit(static_cast<unsigned char>(f86[e + 2]))))
                e = f86.find(sep, e + 1);
            sub[num] += f86.substr(p + 3, (e == std::string::npos ? f86.size() : e) - p - 3);
            p = e == std::string::npos ? f86.size() : e;
        }
        bookingText = sub[0];
        for (int k = 20; k <= 29; ++k) purpose += sub[k];
        for (int k = 60; k <= 63; ++k) purpose += sub[k];
        put(cp, "name", sub[32] + sub[33]);
        const std::string acct = sub[31], bank = sub[30];
        if (acct.size() >= 15 && std::isalpha(static_cast<unsigned char>(acct[0]))) put(cp, "iban", acct);
        else put(cp, "account", acct);
        if (bank.size() == 8 || bank.size() == 11) {
            if (std::isalpha(static_cast<unsigned char>(bank[0]))) put(cp, "bic", bank);
            else put(cp, "bankCode", bank);
        } else {
            put(cp, "bankCode", bank);
        }
        put(o, "primaNota", sub[10]);
        put(code, "textKeyExtension", sub[34]);
    } else {
        purpose = f86;
    }
    std::string rest;
    kw = sepa_keywords(purpose, rest);
    if (kw.count("SVWZ")) remittance = kw["SVWZ"];
    else remittance = rest;
    while (!remittance.empty() && remittance.back() == ' ') remittance.pop_back();
    put_raw(o, "transactionCode", obj_or_empty(code));
    put(o, "bookingText", bookingText);
    if (kw.count("IBAN") && !kw["IBAN"].empty()) put(cp, "iban", kw["IBAN"]);
    if (kw.count("BIC") && !kw["BIC"].empty()) put(cp, "bic", kw["BIC"]);
    if (kw.count("ABWA")) put(cp, "ultimateName", kw["ABWA"]);
    if (kw.count("ABWE") && !kw.count("ABWA")) put(cp, "ultimateName", kw["ABWE"]);
    put_raw(o, "counterparty", obj_or_empty(cp));
    if (kw.count("EREF") && kw["EREF"] != "NOTPROVIDED") put(o, "endToEndId", kw["EREF"]);
    if (kw.count("MREF")) put(o, "mandateId", kw["MREF"]);
    if (kw.count("CRED")) put(o, "creditorId", kw["CRED"]);
    if (kw.count("KREF")) put(o, "customerReference", kw["KREF"]);
    put(o, "remittance", remittance);
    put(o, "additionalInfo", extra);
    return json::object(o);
}

std::string read_mt94x(const std::string& textIn) {
    // Zeilen normalisieren; Blöcke {1:…}{2:…}{4: entfernen
    std::string t;
    for (size_t i = 0; i < textIn.size(); ++i) {
        if (textIn[i] == '\r') {
            if (i + 1 < textIn.size() && textIn[i + 1] == '\n') continue;
            t += '\n';
        } else {
            t += textIn[i];
        }
    }
    std::vector<std::string> lines;
    size_t s = 0;
    while (s <= t.size()) {
        size_t e = t.find('\n', s);
        std::string l = t.substr(s, e == std::string::npos ? std::string::npos : e - s);
        if (l.rfind("{1:", 0) == 0 || l.rfind("{2:", 0) == 0) {
            const size_t b4 = l.find("{4:");
            l = b4 == std::string::npos ? "" : l.substr(b4 + 3);
        }
        if (l == "-}" || l == "}") l = "-";
        lines.push_back(l);
        if (e == std::string::npos) break;
        s = e + 1;
    }
    // Felder sammeln, Auszüge an "-" trennen
    std::vector<std::vector<Field>> msgs(1);
    for (const std::string& l : lines) {
        if (l == "-" || l.rfind("-}", 0) == 0) { msgs.emplace_back(); continue; }
        if (l.size() > 3 && l[0] == ':' && l.find(':', 1) != std::string::npos && l.find(':', 1) <= 5) {
            const size_t c = l.find(':', 1);
            msgs.back().push_back({l.substr(1, c - 1), l.substr(c + 1)});
        } else if (!msgs.back().empty()) {
            Field& f = msgs.back().back();
            // :86: wird bei 65 Zeichen umbrochen → ohne Trenner anfügen; :61: Zusatzzeile mit \n
            f.value += (f.tag == "61" ? "\n" : "") + l;
        }
    }
    bool mt942 = false;
    std::vector<std::string> statements;
    for (const auto& m : msgs) {
        if (m.empty()) continue;
        Obj st;
        Obj acct, bal;
        std::vector<std::string> entries;
        std::string pending61;
        auto flush = [&](const std::string& f86) {
            if (!pending61.empty()) entries.push_back(mt_entry(pending61, f86, ""));
            pending61.clear();
        };
        for (const Field& f : m) {
            if (f.tag == "20") put(st, "id", f.value);
            else if (f.tag == "25") {
                std::string v = f.value;
                const size_t slash = v.find('/');
                if (slash != std::string::npos) {
                    put(acct, "bankCode", v.substr(0, slash));
                    put(acct, "number", v.substr(slash + 1));
                } else {
                    // IBAN, ggf. mit Währung am Ende
                    if (v.size() > 3 && std::isalpha(static_cast<unsigned char>(v[v.size() - 1])) &&
                        std::isalpha(static_cast<unsigned char>(v[v.size() - 3])) && v.size() >= 18) {
                        put(acct, "currency", v.substr(v.size() - 3));
                        v = v.substr(0, v.size() - 3);
                    }
                    put(acct, std::isalpha(static_cast<unsigned char>(v[0])) ? "iban" : "number", v);
                }
            } else if (f.tag == "28C" || f.tag == "28") {
                const size_t slash = f.value.find('/');
                put(st, "number", f.value.substr(0, slash));
                if (slash != std::string::npos) put(st, "sequence", f.value.substr(slash + 1));
            } else if (f.tag == "60F" || f.tag == "60M") {
                bal.emplace_back("opening", mt_balance(f.value));
                if (!f.value.empty() && f.value.size() >= 10) put(acct, "currency", f.value.substr(7, 3));
            } else if (f.tag == "62F" || f.tag == "62M") {
                bal.emplace_back("closing", mt_balance(f.value));
            } else if (f.tag == "64") {
                bal.emplace_back("available", mt_balance(f.value));
            } else if (f.tag == "65") {
                bal.emplace_back("forwardAvailable", mt_balance(f.value));
            } else if (f.tag == "13D" || f.tag == "34F" || f.tag == "90D" || f.tag == "90C") {
                mt942 = true;
                if (f.tag == "13D") put(st, "created", f.value);
            } else if (f.tag == "61") {
                flush("");
                pending61 = f.value;
            } else if (f.tag == "86") {
                flush(f.value);
            }
        }
        flush("");
        if (st.empty() && entries.empty() && bal.empty()) continue;
        put_raw(st, "account", obj_or_empty(acct));
        put_raw(st, "balances", obj_or_empty(bal));
        put_raw(st, "entries", json::array(entries));
        statements.push_back(json::object(st));
    }
    if (statements.empty()) throw Error(err::BankStatementFormat, "Kein MT940/MT942-Auszug gefunden");
    Obj out;
    put(out, "format", mt942 ? "mt942" : "mt940");
    put_raw(out, "statements", json::array(statements));
    return json::object(out);
}

}  // namespace

std::string read_bank_statement(const std::string& contentIn, const json::Value*) {
    std::string content = contentIn;
    size_t i = 0;
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF && static_cast<unsigned char>(content[1]) == 0xBB)
        i = 3;
    while (i < content.size() && std::strchr(" \t\r\n", content[i])) ++i;
    if (i < content.size() && content[i] == '<') {
        const xr::Doc doc = xr::Doc::parse(content, err::BankStatementParse);
        return read_camt(doc);
    }
    // MT940/942 sind meist ISO-8859-1/Windows-1252
    if (!utf::is_valid_utf8(content)) {
        std::string u;
        for (unsigned char c : content) {
            if (c < 0x80) u += static_cast<char>(c);
            else { u += static_cast<char>(0xC0 | (c >> 6)); u += static_cast<char>(0x80 | (c & 0x3F)); }
        }
        content = u;
    }
    if (content.find(":20:") == std::string::npos && content.find(":61:") == std::string::npos)
        throw Error(err::BankStatementFormat, "Weder camt-XML noch MT940/MT942");
    try {
        return read_mt94x(content);
    } catch (const std::invalid_argument&) {
        throw Error(err::BankStatementParse, "MT940/MT942 nicht lesbar (Datum oder Betrag)");
    } catch (const std::out_of_range&) {
        throw Error(err::BankStatementParse, "MT940/MT942 nicht lesbar (Datum oder Betrag)");
    }
}

}  // namespace gfm::biz
