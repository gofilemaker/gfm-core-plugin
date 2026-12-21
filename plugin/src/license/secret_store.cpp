// gFM Core – Lizenzmodul: sicherer Speicher (siehe secret_store.h)
#include "license/secret_store.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "core/settings.h"
#include "license/jws.h"
#include "util/util.h"

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#elif defined(_WIN32)
#include <windows.h>
#include <wincred.h>
#endif
#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace gfm::license {

namespace {

[[noreturn]] void store_error(const std::string& kind, const std::string& reason, const std::string& msg, long long status = 0) {
    std::vector<std::pair<std::string, std::string>> d{{"store", json::quote(kind)}, {"reason", json::quote(reason)}};
    if (status) d.emplace_back("status", json::number(status));
    throw Error(err::LicenseSecretStore, msg, json::object(d));
}

bool account_ok(const std::string& a) {
    return a.size() == 64 && std::all_of(a.begin(), a.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

// ---- Große Einträge aufteilen (Windows: höchstens 2560 Bytes je Anmeldeinformation) ---------------------------------
// Ein offener Vorgang (Anfrage samt Kopfzeilen und Rumpf) passt nicht immer in einen Eintrag. Dann trägt der erste
// Eintrag "gfm-parts:v1:<n>\n" und den ersten Teil; die übrigen Teile liegen unter abgeleiteten Konten (SHA-256 aus
// Konto und Teilnummer, gleiche Form wie jedes Konto). Kleine Einträge bleiben ein einzelner Eintrag wie bisher.
// Teile zuerst, Kopf zuletzt schreiben: ein abgebrochenes Schreiben hinterlässt höchstens verwaiste Teile.
std::string hex_sha256(const std::string& text) {
    const std::string raw = sha256(text);
    static const char* d = "0123456789abcdef";
    std::string hex;
    for (unsigned char c : raw) {
        hex += d[c >> 4];
        hex += d[c & 15];
    }
    return hex;
}

class PartedStore : public SecretStore {
public:
    PartedStore(std::unique_ptr<SecretStore> inner, std::size_t maxPart, int maxParts)
        : inner_(std::move(inner)), max_(maxPart), parts_(maxParts) {}
    std::string kind() const override { return inner_->kind(); }

    bool read(const std::string& account, std::string& value) override {
        std::string first;
        if (!inner_->read(account, first)) return false;
        int n = 0;
        std::size_t start = 0;
        if (!header(first, n, start)) {
            value = first;
            return true;
        }
        std::string out = first.substr(start);
        for (int i = 1; i < n; ++i) {
            std::string part;
            if (!inner_->read(part_account(account, i), part)) return false;  // unvollständig: gilt als nicht vorhanden
            out += part;
        }
        value = out;
        return true;
    }

    void write(const std::string& account, const std::string& value) override {
        if (value.size() <= max_) {
            inner_->write(account, value);
            erase_parts(account, 1);
            return;
        }
        for (int n = 2; n <= parts_; ++n) {
            const std::string head = "gfm-parts:v1:" + std::to_string(n) + "\n";
            const std::size_t firstLen = max_ - head.size();
            if (value.size() > firstLen + static_cast<std::size_t>(n - 1) * max_) continue;
            std::size_t pos = firstLen;
            for (int i = 1; i < n; ++i, pos += max_) inner_->write(part_account(account, i), value.substr(pos, max_));
            inner_->write(account, head + value.substr(0, firstLen));
            erase_parts(account, n);
            return;
        }
        store_error(inner_->kind(), "too_large", "Eintrag zu groß für den sicheren Speicher");
    }

    void erase(const std::string& account) override {
        inner_->erase(account);
        erase_parts(account, 1);
    }

private:
    static bool header(const std::string& s, int& n, std::size_t& start) {
        static const std::string p = "gfm-parts:v1:";
        if (s.compare(0, p.size(), p) != 0) return false;
        const std::size_t nl = s.find('\n', p.size());
        if (nl == std::string::npos || nl == p.size() || nl - p.size() > 2) return false;
        n = 0;
        for (std::size_t i = p.size(); i < nl; ++i) {
            if (s[i] < '0' || s[i] > '9') return false;
            n = n * 10 + (s[i] - '0');
        }
        start = nl + 1;
        return n >= 2;
    }
    static std::string part_account(const std::string& account, int i) {
        return hex_sha256("gfm-license-secret-part:v1\n" + account + "\n" + std::to_string(i));
    }
    void erase_parts(const std::string& account, int from) {
        for (int i = from; i < parts_; ++i) inner_->erase(part_account(account, i));
    }
    std::unique_ptr<SecretStore> inner_;
    std::size_t max_;
    int parts_;
};

// ---- Datei ----------------------------------------------------------------------------------------------------------

class FileStore : public SecretStore {
public:
    explicit FileStore(std::string dir) : dir_(std::move(dir)) {}
    std::string kind() const override { return "file"; }

    bool read(const std::string& account, std::string& value) override {
        check(account);
        std::lock_guard<std::mutex> l(m_);
        const fs::path p = fs::u8path(dir_) / (account + ".json");
        std::error_code ec;
        if (!fs::exists(p, ec)) return false;
        std::ifstream in(p, std::ios::binary);
        if (!in) store_error("file", "read", "Lizenzspeicher nicht lesbar: " + p.u8string());
        value.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        return true;
    }

    void write(const std::string& account, const std::string& value) override {
        check(account);
        std::lock_guard<std::mutex> l(m_);
        std::error_code ec;
        const fs::path dir = fs::u8path(dir_);
        fs::create_directories(dir, ec);
        if (!fs::is_directory(dir, ec)) store_error("file", "mkdir", "Ordner für den Lizenzspeicher nicht anlegbar: " + dir.u8string());
#if !defined(_WIN32)
        ::chmod(dir.c_str(), 0700);
#endif
        const fs::path target = dir / (account + ".json");
        const fs::path tmp = dir / (account + ".json." + base64url_encode(random_bytes(6)) + ".tmp");
#if defined(_WIN32)
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << value;
            if (!out) store_error("file", "write", "Lizenzspeicher nicht beschreibbar");
        }
#else
        {
            // 0600 von Anfang an, nicht erst nach dem Schreiben
            const mode_t old = ::umask(077);
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            ::umask(old);
            out << value;
            out.flush();
            if (!out) {
                fs::remove(tmp, ec);
                store_error("file", "write", "Lizenzspeicher nicht beschreibbar");
            }
        }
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
            store_error("file", "write", "Lizenzspeicher nicht beschreibbar");
        }
    }

    void erase(const std::string& account) override {
        check(account);
        std::lock_guard<std::mutex> l(m_);
        std::error_code ec;
        fs::remove(fs::u8path(dir_) / (account + ".json"), ec);
    }

private:
    static void check(const std::string& account) {
        if (!account_ok(account)) store_error("file", "account", "Konto des Lizenzspeichers ungültig");
    }
    std::string dir_;
    std::mutex m_;
};

// ---- macOS: Schlüsselbund ------------------------------------------------------------------------------------------
#if defined(__APPLE__)
constexpr const char* kService = "de.gofilemaker.gfmcore.license";

struct CF {
    CFTypeRef ref = nullptr;
    explicit CF(CFTypeRef r) : ref(r) {}
    ~CF() {
        if (ref) CFRelease(ref);
    }
    CF(const CF&) = delete;
    CF& operator=(const CF&) = delete;
};

CFStringRef cfstr(const std::string& s) {
    return CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(s.data()), static_cast<CFIndex>(s.size()),
                                   kCFStringEncodingUTF8, false);
}

class KeychainStore : public SecretStore {
public:
    std::string kind() const override { return "keychain"; }

    bool read(const std::string& account, std::string& value) override {
        CF q(query(account));
        CFDictionarySetValue((CFMutableDictionaryRef)q.ref, kSecReturnData, kCFBooleanTrue);
        CFDictionarySetValue((CFMutableDictionaryRef)q.ref, kSecMatchLimit, kSecMatchLimitOne);
        CFTypeRef out = nullptr;
        const OSStatus st = SecItemCopyMatching((CFDictionaryRef)q.ref, &out);
        CF guard(out);
        if (st == errSecItemNotFound) return false;
        if (st != errSecSuccess || !out || CFGetTypeID(out) != CFDataGetTypeID()) fail("read", st);
        const CFDataRef data = static_cast<CFDataRef>(out);
        value.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), static_cast<size_t>(CFDataGetLength(data)));
        return true;
    }

    void write(const std::string& account, const std::string& value) override {
        CF data(CFDataCreate(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(value.data()), static_cast<CFIndex>(value.size())));
        CF q(query(account));
        CF attrs(CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
        CFDictionarySetValue((CFMutableDictionaryRef)attrs.ref, kSecValueData, data.ref);
        OSStatus st = SecItemUpdate((CFDictionaryRef)q.ref, (CFDictionaryRef)attrs.ref);
        if (st == errSecItemNotFound) {
            CFDictionarySetValue((CFMutableDictionaryRef)q.ref, kSecValueData, data.ref);
            CF label(cfstr("gFM Core Lizenz"));
            CFDictionarySetValue((CFMutableDictionaryRef)q.ref, kSecAttrLabel, label.ref);
            st = SecItemAdd((CFDictionaryRef)q.ref, nullptr);
        }
        if (st != errSecSuccess) fail("write", st);
    }

    void erase(const std::string& account) override {
        CF q(query(account));
        const OSStatus st = SecItemDelete((CFDictionaryRef)q.ref);
        if (st != errSecSuccess && st != errSecItemNotFound) fail("delete", st);
    }

private:
    static CFMutableDictionaryRef query(const std::string& account) {
        if (!account_ok(account)) store_error("keychain", "account", "Konto des Lizenzspeichers ungültig");
        CFMutableDictionaryRef q =
            CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CF service(cfstr(kService)), acc(cfstr(account));
        CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
        CFDictionarySetValue(q, kSecAttrService, service.ref);
        CFDictionarySetValue(q, kSecAttrAccount, acc.ref);
        return q;
    }
    [[noreturn]] static void fail(const char* what, OSStatus st) {
        std::string reason = what;
        if (st == errSecInteractionNotAllowed) reason = "locked";
        if (st == errSecAuthFailed || st == errSecUserCanceled) reason = "denied";
        if (st == errSecNoSuchKeychain || st == errSecNotAvailable) reason = "unavailable";
        store_error("keychain", reason, "Schlüsselbund: Zugriff fehlgeschlagen (" + std::string(what) + ", " + std::to_string(st) + ")", st);
    }
};
#endif

// ---- Windows: Anmeldeinformationsverwaltung ---------------------------------------------------------------------------
#if defined(_WIN32)
class CredentialStore : public SecretStore {
public:
    std::string kind() const override { return "credential"; }

    bool read(const std::string& account, std::string& value) override {
        PCREDENTIALW cred = nullptr;
        if (!CredReadW(target(account).c_str(), CRED_TYPE_GENERIC, 0, &cred)) {
            if (GetLastError() == ERROR_NOT_FOUND) return false;
            fail("read");
        }
        value.assign(reinterpret_cast<const char*>(cred->CredentialBlob), cred->CredentialBlobSize);
        CredFree(cred);
        return true;
    }

    void write(const std::string& account, const std::string& value) override {
        if (value.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE) store_error("credential", "too_large", "Eintrag zu groß für die Anmeldeinformationsverwaltung");
        std::wstring t = target(account);
        std::wstring user = L"gFM Core";
        CREDENTIALW c{};
        c.Type = CRED_TYPE_GENERIC;
        c.TargetName = &t[0];
        c.CredentialBlobSize = static_cast<DWORD>(value.size());
        c.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(value.data()));
        c.Persist = CRED_PERSIST_LOCAL_MACHINE;
        c.UserName = &user[0];
        if (!CredWriteW(&c, 0)) fail("write");
    }

    void erase(const std::string& account) override {
        if (!CredDeleteW(target(account).c_str(), CRED_TYPE_GENERIC, 0) && GetLastError() != ERROR_NOT_FOUND) fail("delete");
    }

private:
    static std::wstring target(const std::string& account) {
        if (!account_ok(account)) store_error("credential", "account", "Konto des Lizenzspeichers ungültig");
        std::wstring t = L"gFM Core License/";
        for (char c : account) t.push_back(static_cast<wchar_t>(c));
        return t;
    }
    [[noreturn]] static void fail(const char* what) {
        const DWORD e = GetLastError();
        store_error("credential", what, "Anmeldeinformationsverwaltung: Zugriff fehlgeschlagen (" + std::string(what) + ", " + std::to_string(e) + ")",
                    static_cast<long long>(e));
    }
};
#endif

}  // namespace

std::unique_ptr<SecretStore> open_file_store(const std::string& dir) {
    std::string d = dir;
    if (d.empty()) {
        const std::string cfg = settings::config_dir();
        if (cfg.empty()) store_error("file", "unavailable", "Einstellungsordner unbekannt (HOME bzw. LOCALAPPDATA fehlt)");
        d = (fs::u8path(cfg) / "license").u8string();
    }
    return std::unique_ptr<SecretStore>(new FileStore(d));
}

std::unique_ptr<SecretStore> open_system_store() {
#if defined(__APPLE__)
    return std::unique_ptr<SecretStore>(new KeychainStore());
#elif defined(_WIN32)
    return parted_store(std::unique_ptr<SecretStore>(new CredentialStore()), CRED_MAX_CREDENTIAL_BLOB_SIZE, 8);
#else
    store_error("keychain", "unavailable", "Unter Linux gibt es nur den Dateispeicher (store = file)");
#endif
}

std::unique_ptr<SecretStore> open_secret_store(const std::string& wanted, bool serverProcess, const std::string& fileDir) {
    if (wanted == "file") return open_file_store(fileDir);
    // keychain und credential meinen beide den Speicher des Systems (macOS: Schlüsselbund, Windows: Anmeldeinformations-
    // verwaltung); so lässt sich der Wert, den License.Configure meldet, auf jeder Plattform wieder übergeben (FT7).
    if (wanted == "keychain" || wanted == "credential") return open_system_store();
    if (!wanted.empty() && wanted != "auto")
        throw Error(err::InvalidParameter, "store muss auto, keychain, credential oder file sein", json::object({{"field", json::quote("store")}}));
#if defined(__APPLE__) || defined(_WIN32)
    if (!serverProcess) return open_system_store();
#else
    (void)serverProcess;
#endif
    return open_file_store(fileDir);
}

std::unique_ptr<SecretStore> parted_store(std::unique_ptr<SecretStore> inner, std::size_t maxPart, int maxParts) {
    return std::unique_ptr<SecretStore>(new PartedStore(std::move(inner), maxPart, maxParts));
}

std::string secret_account(const std::string& issuer, const std::string& product, const std::string& installationId) {
    return hex_sha256("gfm-license-secret:v1\n" + issuer + "\n" + product + "\n" + installationId);
}

}  // namespace gfm::license
