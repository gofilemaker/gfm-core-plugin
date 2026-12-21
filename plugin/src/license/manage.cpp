// gFM Core – Lizenzmodul: Verwaltung des Lizenzservers ohne Netz (Block 12, M3), siehe manage.h
#include "license/manage.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

#include "gfm/errors.h"
#include "license/jws.h"
#include "license/protocol.h"
#include "license/sales.h"

namespace gfm::license {
namespace fs = std::filesystem;
using T = json::Value::Type;

namespace {

Error invalid(const std::string& field, const std::string& message) {
    return Error(err::LicenseAdminInvalid, message, json::object({{"field", json::quote(field)}}));
}

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// wie PHP rawurldecode(str_replace('+', ' ', s)): ungültige %-Folgen bleiben stehen
std::string url_decode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '+') {
            out += ' ';
        } else if (c == '%' && i + 2 < s.size() && hex_value(s[i + 1]) >= 0 && hex_value(s[i + 2]) >= 0) {
            out += static_cast<char>(hex_value(s[i + 1]) * 16 + hex_value(s[i + 2]));
            i += 2;
        } else {
            out += c;
        }
    }
    return out;
}

using Pairs = std::vector<std::pair<std::string, std::string>>;

Pairs query_pairs(const std::string& raw) {
    Pairs pairs;
    size_t start = 0;
    while (start <= raw.size()) {
        const size_t amp = raw.find('&', start);
        const std::string part = raw.substr(start, amp == std::string::npos ? std::string::npos : amp - start);
        if (!part.empty()) {
            const size_t eq = part.find('=');
            const std::string name = eq == std::string::npos ? part : part.substr(0, eq);
            const std::string value = eq == std::string::npos ? std::string() : part.substr(eq + 1);
            pairs.emplace_back(rfc3986(url_decode(name)), rfc3986(url_decode(value)));
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return pairs;
}

std::string join(Pairs pairs) {
    std::sort(pairs.begin(), pairs.end());
    std::string out;
    for (const auto& [k, v] : pairs) {
        if (!out.empty()) out += '&';
        out += k + "=" + v;
    }
    return out;
}

std::string hex(const std::string& bytes) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (unsigned char c : bytes) {
        out += digits[c >> 4];
        out += digits[c & 15];
    }
    return out;
}

std::string text_of(const json::Value* v) {
    if (!v || !v->is(T::String)) return {};
    return v->s;
}

}  // namespace

std::string manage_query(const std::string& raw) { return join(query_pairs(raw)); }

std::string manage_canonical(const std::string& method, const std::string& path, const std::string& rawQuery,
                             const std::string& body, long long timestamp, const std::string& nonce, const std::string& deviceId) {
    std::string m = method;
    std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return std::string(kManageSignature) + "\n" + m + "\n" + path + "\n" + manage_query(rawQuery) + "\n" + hex(sha256(body)) + "\n" +
           std::to_string(timestamp) + "\n" + nonce + "\n" + deviceId;
}

ManageTarget manage_target(const std::string& pathWithQuery, const json::Value* query) {
    const size_t q = pathWithQuery.find('?');
    std::string path = q == std::string::npos ? pathWithQuery : pathWithQuery.substr(0, q);
    const std::string raw = q == std::string::npos ? std::string() : pathWithQuery.substr(q + 1);
    if (raw.find('#') != std::string::npos) throw invalid("pfad", "pfad: kein Fragment (#)");
    if (path.rfind(kManagePrefix, 0) == 0) path = path.substr(std::string(kManagePrefix).size());
    if (path.empty() || path[0] != '/') path = "/" + path;
    while (path.size() > 1 && path.back() == '/') path.pop_back();
    const bool chars = std::all_of(path.begin(), path.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
               c == ':' || c == '/';
    });
    if (path == "/" || path.size() > 300 || !chars || path.find("//") != std::string::npos ||
        path.find("/./") != std::string::npos || path.find("/../") != std::string::npos ||
        (path.size() >= 3 && path.compare(path.size() - 3, 3, "/..") == 0) || (path.size() >= 2 && path.compare(path.size() - 2, 2, "/.") == 0))
        throw invalid("pfad", "pfad: Endpunkt unter /v1/manage, z. B. /licenses oder /changes?since=0");
    Pairs pairs = query_pairs(raw);
    if (query && !query->is(T::Null)) {
        if (!query->is(T::Object)) throw invalid("query", "query muss ein JSON-Objekt sein");
        for (const auto& [k, v] : query->members) {
            std::string value;
            if (v.is(T::String) || v.is(T::Number)) value = v.s;
            else if (v.is(T::Bool)) value = v.b ? "1" : "0";
            else if (v.is(T::Null)) continue;
            else throw invalid("query", "query: Werte sind Text, Zahl oder Wahrheitswert");
            pairs.emplace_back(rfc3986(k), rfc3986(value));
        }
    }
    for (const auto& [k, v] : pairs)
        if (k.empty()) throw invalid("query", "query: Parameter ohne Namen");
    std::sort(pairs.begin(), pairs.end());
    for (size_t i = 1; i < pairs.size(); ++i)
        if (pairs[i].first == pairs[i - 1].first) throw invalid("query", "query: Parameter " + pairs[i].first + " doppelt");
    const std::string joined = join(pairs);
    if (joined.size() > 2048) throw invalid("query", "query: zu lang");
    return {std::string(kManagePrefix) + path, joined};
}

std::string manage_server_base(const std::string& url) {
    std::string u = url;
    while (!u.empty() && (u.back() == ' ' || u.back() == '\t')) u.pop_back();
    size_t lead = 0;
    while (lead < u.size() && (u[lead] == ' ' || u[lead] == '\t')) ++lead;
    u = u.substr(lead);
    while (!u.empty() && u.back() == '/') u.pop_back();
    std::string scheme;
    if (u.size() > 8 && utf::to_lower_ascii(u.substr(0, 8)) == "https://") scheme = "https://";
    else if (u.size() > 7 && utf::to_lower_ascii(u.substr(0, 7)) == "http://") scheme = "http://";
    else throw invalid("serverURL", "serverURL: https://… (Klartext nur zu http://127.0.0.1)");
    std::string rest = u.substr(scheme.size());
    if (rest.empty() || rest.size() > 400 ||
        rest.find_first_of("?#@\\ \t\r\n") != std::string::npos || rest.find("//") != std::string::npos)
        throw invalid("serverURL", "serverURL: Adresse ohne Abfrage, Fragment und Anmeldedaten");
    const size_t slash = rest.find('/');
    std::string host = utf::to_lower_ascii(slash == std::string::npos ? rest : rest.substr(0, slash));
    const std::string path = slash == std::string::npos ? std::string() : rest.substr(slash);
    if (path.find("/../") != std::string::npos || path.find("/./") != std::string::npos ||
        (path.size() >= 3 && path.compare(path.size() - 3, 3, "/..") == 0))
        throw invalid("serverURL", "serverURL: Pfad ungültig");
    if (scheme == "http://" && host.rfind("127.0.0.1", 0) != 0)
        throw invalid("serverURL", "serverURL: Klartext (http) nur zum lokalen Testserver 127.0.0.1, sonst https");
    if (path.size() >= std::string(kManagePrefix).size() && path.find(kManagePrefix) != std::string::npos)
        throw invalid("serverURL", "serverURL: nur die Adresse des Servers, ohne /v1/manage");
    return scheme + host + path;
}

bool is_connection_name(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    auto alnum = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
    if (!alnum(name[0])) return false;
    return std::all_of(name.begin(), name.end(), [&](char c) { return alnum(c) || c == '.' || c == '_' || c == '-' || c == ' '; });
}

std::string new_manage_nonce() { return base64url_encode(random_bytes(16)); }
std::string new_key_id() { return hex(random_bytes(16)); }

// ---- Verbindungsdatei -------------------------------------------------------------------------------------------------

std::vector<ManageConnection> read_connections(const std::string& file) {
    std::vector<ManageConnection> out;
    std::error_code ec;
    const fs::path p = fs::u8path(file);
    if (!fs::exists(p, ec)) return out;
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    if (!in.good() && !in.eof()) throw Error(err::LicenseAdminStore, "Verbindungsdatei nicht lesbar");
    json::Value doc;
    try {
        doc = json::parse(ss.str());
    } catch (const Error&) {
        throw Error(err::LicenseAdminStore, "Verbindungsdatei beschädigt (kein JSON)", json::object({{"file", json::quote(file)}}));
    }
    const json::Value* list = doc.get("connections");
    if (!doc.get("format") || doc.get("format")->s != "gfm-licenseadmin-connections" || !list || !list->is(T::Array))
        throw Error(err::LicenseAdminStore, "Verbindungsdatei hat ein unbekanntes Format", json::object({{"file", json::quote(file)}}));
    for (const json::Value& c : list->items) {
        ManageConnection m;
        m.name = text_of(c.get("name"));
        m.server = text_of(c.get("server"));
        m.deviceId = text_of(c.get("deviceId"));
        m.keyId = text_of(c.get("keyId"));
        m.deviceName = text_of(c.get("deviceName"));
        m.environment = text_of(c.get("environment"));
        m.pairedAt = text_of(c.get("pairedAt"));
        m.lastUsedAt = text_of(c.get("lastUsedAt"));
        if (const json::Value* o = c.get("clockOffset")) m.clockOffset = o->integer(0);
        if (is_connection_name(m.name) && !m.server.empty() && !m.deviceId.empty() && !m.keyId.empty()) out.push_back(m);
    }
    return out;
}

void write_connections(const std::string& file, const std::vector<ManageConnection>& list) {
    std::vector<std::string> items;
    for (const ManageConnection& c : list)
        items.push_back(json::object({{"name", json::quote(c.name)},
                                      {"server", json::quote(c.server)},
                                      {"deviceId", json::quote(c.deviceId)},
                                      {"keyId", json::quote(c.keyId)},
                                      {"deviceName", json::quote(c.deviceName)},
                                      {"environment", json::quote(c.environment)},
                                      {"pairedAt", json::quote(c.pairedAt)},
                                      {"lastUsedAt", json::quote(c.lastUsedAt)},
                                      {"clockOffset", json::number(c.clockOffset)}}));
    const std::string text = json::object({{"format", json::quote("gfm-licenseadmin-connections")},
                                           {"version", json::number(1)},
                                           {"connections", json::array(items)}});
    std::error_code ec;
    const fs::path target = fs::u8path(file);
    const fs::path dir = target.parent_path();
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir, ec)) throw Error(err::LicenseAdminStore, "Ordner für die Verbindungsdatei nicht anlegbar");
#if !defined(_WIN32)
    ::chmod(dir.c_str(), 0700);
#endif
    const fs::path tmp = dir / ("connections.json." + base64url_encode(random_bytes(6)) + ".tmp");
    {
#if !defined(_WIN32)
        const mode_t old = ::umask(077);
#endif
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
#if !defined(_WIN32)
        ::umask(old);
#endif
        out << text;
        out.flush();
        if (!out) {
            fs::remove(tmp, ec);
            throw Error(err::LicenseAdminStore, "Verbindungsdatei nicht beschreibbar");
        }
    }
#if !defined(_WIN32)
    ::chmod(tmp.c_str(), 0600);
#endif
    fs::rename(tmp, target, ec);
    if (ec) {
        std::error_code ec2;
        fs::remove(target, ec2);
        fs::rename(tmp, target, ec);
    }
    if (ec) {
        fs::remove(tmp, ec);
        throw Error(err::LicenseAdminStore, "Verbindungsdatei nicht beschreibbar");
    }
}

std::string connection_json(const ManageConnection& c) {
    return json::object({{"name", json::quote(c.name)},
                         {"server", json::quote(c.server)},
                         {"deviceId", json::quote(c.deviceId)},
                         {"deviceName", json::quote(c.deviceName)},
                         {"environment", json::quote(c.environment)},
                         {"pairedAt", c.pairedAt.empty() ? "null" : json::quote(c.pairedAt)},
                         {"lastUsedAt", c.lastUsedAt.empty() ? "null" : json::quote(c.lastUsedAt)}});
}

}  // namespace gfm::license
