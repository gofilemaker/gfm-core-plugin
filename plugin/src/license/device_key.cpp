// gFM Core – Lizenzmodul: Geräteschlüssel der Verwaltung (Block 12, M3), siehe device_key.h
#include "license/device_key.h"

#include "gfm/errors.h"
#include "license/jws.h"
#include "util/util.h"

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <ncrypt.h>
#endif

namespace gfm::license {

namespace {

[[noreturn, maybe_unused]] void key_error(const std::string& op, long status, const std::string& message) {
    throw Error(err::LicenseAdminKey, message,
                json::object({{"op", json::quote(op)}, {"status", json::number(static_cast<long long>(status))}}));
}

[[maybe_unused]] bool key_id_ok(const std::string& id) {
    if (id.size() != 32) return false;
    for (char c : id)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

[[maybe_unused]] void check_id(const std::string& id) {
    if (!key_id_ok(id)) throw Error(err::LicenseAdminKey, "Kennung des Geräteschlüssels ungültig");
}

}  // namespace

#if defined(__APPLE__)

namespace {

struct CF {
    CFTypeRef ref = nullptr;
    explicit CF(CFTypeRef r) : ref(r) {}
    ~CF() {
        if (ref) CFRelease(ref);
    }
    CF(const CF&) = delete;
    CF& operator=(const CF&) = delete;
};

CFDataRef cfdata(const std::string& s) {
    return CFDataCreate(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(s.data()), static_cast<CFIndex>(s.size()));
}
CFStringRef cfstr(const std::string& s) {
    return CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(s.data()), static_cast<CFIndex>(s.size()),
                                   kCFStringEncodingUTF8, false);
}
std::string tag_of(const std::string& id) { return "de.gofilemaker.gfmcore.licenseadmin." + id; }

CFMutableDictionaryRef dict() {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

// Abfrage nach Schlüsseln mit diesem Etikett im Datei-Schlüsselbund
CFMutableDictionaryRef key_query(const std::string& id, bool privateOnly) {
    CFMutableDictionaryRef q = dict();
    CF tag(cfdata(tag_of(id)));
    CFDictionarySetValue(q, kSecClass, kSecClassKey);
    CFDictionarySetValue(q, kSecAttrApplicationTag, tag.ref);
    CFDictionarySetValue(q, kSecUseDataProtectionKeychain, kCFBooleanFalse);
    if (privateOnly) CFDictionarySetValue(q, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    return q;
}

// Privater Schlüssel als Referenz (nur zum Signieren); nullptr, wenn keiner da ist
SecKeyRef find_private(const std::string& id) {
    CF q(key_query(id, true));
    CFDictionarySetValue((CFMutableDictionaryRef)q.ref, kSecReturnRef, kCFBooleanTrue);
    CFDictionarySetValue((CFMutableDictionaryRef)q.ref, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef out = nullptr;
    const OSStatus st = SecItemCopyMatching((CFDictionaryRef)q.ref, &out);
    if (st == errSecItemNotFound) return nullptr;
    if (st != errSecSuccess || !out) {
        if (out) CFRelease(out);
        key_error("find", st, "Geräteschlüssel im Schlüsselbund nicht lesbar");
    }
    return (SecKeyRef)out;
}

std::string point_of(SecKeyRef priv) {
    CF pub(SecKeyCopyPublicKey(priv));
    if (!pub.ref) key_error("public", 0, "Öffentlicher Schlüssel nicht lesbar");
    CFErrorRef e = nullptr;
    CF data(SecKeyCopyExternalRepresentation((SecKeyRef)pub.ref, &e));
    if (e) CFRelease(e);
    if (!data.ref) key_error("public", 0, "Öffentlicher Schlüssel nicht lesbar");
    const CFDataRef d = (CFDataRef)data.ref;
    std::string point(reinterpret_cast<const char*>(CFDataGetBytePtr(d)), static_cast<size_t>(CFDataGetLength(d)));
    if (point.size() != 65 || point[0] != 0x04) key_error("public", 0, "Öffentlicher Schlüssel hat ein unerwartetes Format");
    return point;
}

}  // namespace

bool device_keys_supported() { return true; }

std::string create_device_key(const std::string& keyId, const std::string& label) {
    check_id(keyId);
    if (device_key_exists(keyId)) key_error("create", errSecDuplicateItem, "Geräteschlüssel existiert schon");
    CF attrs(dict());
    CF tag(cfdata(tag_of(keyId)));
    CF name(cfstr(label.empty() ? "gFM Core Lizenzverwaltung" : label));
    int bits = 256;
    CF size(CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bits));
    auto set = [&](CFStringRef k, CFTypeRef v) { CFDictionarySetValue((CFMutableDictionaryRef)attrs.ref, k, v); };
    // Probe M3 (B): Eigenschaften auf oberster Ebene; so lehnt der Schlüsselbund Export und externe Darstellung ab
    set(kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
    set(kSecAttrKeySizeInBits, size.ref);
    set(kSecUseDataProtectionKeychain, kCFBooleanFalse);
    set(kSecAttrIsExtractable, kCFBooleanFalse);
    set(kSecAttrIsPermanent, kCFBooleanTrue);
    set(kSecAttrApplicationTag, tag.ref);
    set(kSecAttrLabel, name.ref);
    CFErrorRef e = nullptr;
    CF priv(SecKeyCreateRandomKey((CFDictionaryRef)attrs.ref, &e));
    if (!priv.ref) {
        const long code = e ? static_cast<long>(CFErrorGetCode(e)) : 0;
        if (e) CFRelease(e);
        key_error("create", code, "Geräteschlüssel im Schlüsselbund nicht anlegbar");
    }
    try {
        return point_of((SecKeyRef)priv.ref);
    } catch (...) {
        delete_device_key(keyId);
        throw;
    }
}

std::string device_sign(const std::string& keyId, const std::string& data) {
    check_id(keyId);
    CF priv(find_private(keyId));
    if (!priv.ref) key_error("sign", errSecItemNotFound, "Geräteschlüssel fehlt im Schlüsselbund: Verbindung neu koppeln");
    CF msg(cfdata(data));
    CFErrorRef e = nullptr;
    CF sig(SecKeyCreateSignature((SecKeyRef)priv.ref, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, (CFDataRef)msg.ref, &e));
    if (!sig.ref) {
        const long code = e ? static_cast<long>(CFErrorGetCode(e)) : 0;
        if (e) CFRelease(e);
        key_error("sign", code, "Signieren mit dem Geräteschlüssel fehlgeschlagen");
    }
    const CFDataRef d = (CFDataRef)sig.ref;
    return std::string(reinterpret_cast<const char*>(CFDataGetBytePtr(d)), static_cast<size_t>(CFDataGetLength(d)));
}

bool device_key_exists(const std::string& keyId) {
    if (!key_id_ok(keyId)) return false;
    CF priv(find_private(keyId));
    return priv.ref != nullptr;
}

void delete_device_key(const std::string& keyId) {
    check_id(keyId);
    for (int i = 0; i < 4; ++i) {  // privater und öffentlicher Teil
        CF q(key_query(keyId, false));
        const OSStatus st = SecItemDelete((CFDictionaryRef)q.ref);
        if (st == errSecItemNotFound) return;
        if (st != errSecSuccess) key_error("delete", st, "Geräteschlüssel nicht löschbar");
    }
}

bool device_key_exportable(const std::string& keyId) {
    check_id(keyId);
    CF priv(find_private(keyId));
    if (!priv.ref) key_error("export", errSecItemNotFound, "Geräteschlüssel fehlt");
    CFErrorRef e = nullptr;
    CF ext(SecKeyCopyExternalRepresentation((SecKeyRef)priv.ref, &e));
    if (e) CFRelease(e);
    if (ext.ref) return true;
    SecItemImportExportKeyParameters p = {};
    p.version = SEC_KEY_IMPORT_EXPORT_PARAMS_VERSION;
    // Passphrase zur Laufzeit statt CFSTR: keine CFString-Konstante im Plugin-Image (mac_lifetime.h,
    // tools/pruefe-cfstrings.py); freigegeben nach SecItemExport, wenn pass den Gültigkeitsbereich verlässt
    CF pass(CFStringCreateWithCString(kCFAllocatorDefault, "gfm-export-probe", kCFStringEncodingUTF8));
    if (!pass.ref) return false;
    p.passphrase = pass.ref;
    CFDataRef out = nullptr;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    const OSStatus st = SecItemExport(priv.ref, kSecFormatWrappedPKCS8, 0, &p, &out);
#pragma clang diagnostic pop
    if (out) CFRelease(out);
    return st == errSecSuccess;
}

std::string device_public_point(const std::string& keyId) {
    check_id(keyId);
    CF priv(find_private(keyId));
    if (!priv.ref) key_error("public", errSecItemNotFound, "Geräteschlüssel fehlt");
    return point_of((SecKeyRef)priv.ref);
}

bool device_verify(const std::string& point, const std::string& data, const std::string& signature) {
    if (point.size() != 65 || signature.empty()) return false;
    CF attrs(dict());
    CFDictionarySetValue((CFMutableDictionaryRef)attrs.ref, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
    CFDictionarySetValue((CFMutableDictionaryRef)attrs.ref, kSecAttrKeyClass, kSecAttrKeyClassPublic);
    CF raw(cfdata(point));
    CF pub(SecKeyCreateWithData((CFDataRef)raw.ref, (CFDictionaryRef)attrs.ref, nullptr));
    if (!pub.ref) return false;
    std::string der = signature;
    if (signature.size() == 64) {  // r‖s → DER
        auto integer = [](std::string v) {
            while (v.size() > 1 && v[0] == '\0' && !(static_cast<unsigned char>(v[1]) & 0x80)) v.erase(0, 1);
            if (static_cast<unsigned char>(v[0]) & 0x80) v.insert(v.begin(), '\0');
            return std::string(1, '\x02') + static_cast<char>(v.size()) + v;
        };
        const std::string body = integer(signature.substr(0, 32)) + integer(signature.substr(32));
        der = std::string(1, '\x30') + static_cast<char>(body.size()) + body;
    }
    CF msg(cfdata(data));
    CF sig(cfdata(der));
    return SecKeyVerifySignature((SecKeyRef)pub.ref, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, (CFDataRef)msg.ref,
                                 (CFDataRef)sig.ref, nullptr);
}

#elif defined(_WIN32)

namespace {

std::wstring name_of(const std::string& id) {
    std::wstring w = L"gFM Core LicenseAdmin ";
    for (char c : id) w += static_cast<wchar_t>(c);
    return w;
}

struct Provider {
    NCRYPT_PROV_HANDLE h = 0;
    Provider() {
        const SECURITY_STATUS st = NCryptOpenStorageProvider(&h, MS_KEY_STORAGE_PROVIDER, 0);
        if (st != ERROR_SUCCESS) key_error("provider", static_cast<long>(st), "Schlüsselspeicher (CNG) nicht verfügbar");
    }
    ~Provider() {
        if (h) NCryptFreeObject(h);
    }
};

struct Key {
    NCRYPT_KEY_HANDLE h = 0;
    ~Key() {
        if (h) NCryptFreeObject(h);
    }
};

// false, wenn kein Schlüssel dieses Namens existiert
bool open_key(Provider& p, const std::string& id, Key& k) {
    const SECURITY_STATUS st = NCryptOpenKey(p.h, &k.h, name_of(id).c_str(), 0, 0);
    if (st == NTE_BAD_KEYSET) return false;
    if (st != ERROR_SUCCESS) key_error("open", static_cast<long>(st), "Geräteschlüssel nicht lesbar");
    return true;
}

std::string point_of(Key& k) {
    DWORD len = 0;
    SECURITY_STATUS st = NCryptExportKey(k.h, 0, BCRYPT_ECCPUBLIC_BLOB, nullptr, nullptr, 0, &len, 0);
    if (st != ERROR_SUCCESS || len < sizeof(BCRYPT_ECCKEY_BLOB)) key_error("public", static_cast<long>(st), "Öffentlicher Schlüssel nicht lesbar");
    std::string blob(len, '\0');
    st = NCryptExportKey(k.h, 0, BCRYPT_ECCPUBLIC_BLOB, nullptr, reinterpret_cast<PBYTE>(&blob[0]), len, &len, 0);
    if (st != ERROR_SUCCESS) key_error("public", static_cast<long>(st), "Öffentlicher Schlüssel nicht lesbar");
    const auto* head = reinterpret_cast<const BCRYPT_ECCKEY_BLOB*>(blob.data());
    if (head->dwMagic != BCRYPT_ECDSA_PUBLIC_P256_MAGIC || head->cbKey != 32 || len < sizeof(BCRYPT_ECCKEY_BLOB) + 64)
        key_error("public", 0, "Öffentlicher Schlüssel hat ein unerwartetes Format");
    return std::string(1, '\x04') + blob.substr(sizeof(BCRYPT_ECCKEY_BLOB), 64);
}

}  // namespace

bool device_keys_supported() { return true; }

std::string create_device_key(const std::string& keyId, const std::string& label) {
    (void)label;
    check_id(keyId);
    Provider p;
    Key k;
    SECURITY_STATUS st = NCryptCreatePersistedKey(p.h, &k.h, BCRYPT_ECDSA_P256_ALGORITHM, name_of(keyId).c_str(), 0, 0);
    if (st != ERROR_SUCCESS) key_error("create", static_cast<long>(st), "Geräteschlüssel (CNG) nicht anlegbar");
    DWORD policy = 0;  // kein Export, auch nicht verschlüsselt
    st = NCryptSetProperty(k.h, NCRYPT_EXPORT_POLICY_PROPERTY, reinterpret_cast<PBYTE>(&policy), sizeof policy, NCRYPT_PERSIST_FLAG);
    if (st == ERROR_SUCCESS) st = NCryptFinalizeKey(k.h, 0);
    if (st != ERROR_SUCCESS) {
        NCryptDeleteKey(k.h, 0);
        k.h = 0;
        key_error("create", static_cast<long>(st), "Geräteschlüssel (CNG) nicht anlegbar");
    }
    return point_of(k);
}

std::string device_sign(const std::string& keyId, const std::string& data) {
    check_id(keyId);
    Provider p;
    Key k;
    if (!open_key(p, keyId, k)) key_error("sign", NTE_BAD_KEYSET, "Geräteschlüssel fehlt: Verbindung neu koppeln");
    const std::string hash = sha256(data);
    BYTE sig[64];
    DWORD len = 0;
    const SECURITY_STATUS st = NCryptSignHash(k.h, nullptr, reinterpret_cast<PBYTE>(const_cast<char*>(hash.data())),
                                              static_cast<DWORD>(hash.size()), sig, sizeof sig, &len, 0);
    if (st != ERROR_SUCCESS || len != 64) key_error("sign", static_cast<long>(st), "Signieren mit dem Geräteschlüssel fehlgeschlagen");
    return std::string(reinterpret_cast<const char*>(sig), len);
}

bool device_key_exists(const std::string& keyId) {
    if (!key_id_ok(keyId)) return false;
    Provider p;
    Key k;
    return open_key(p, keyId, k);
}

void delete_device_key(const std::string& keyId) {
    check_id(keyId);
    Provider p;
    Key k;
    if (!open_key(p, keyId, k)) return;
    const SECURITY_STATUS st = NCryptDeleteKey(k.h, 0);
    k.h = 0;  // NCryptDeleteKey gibt den Handle frei
    if (st != ERROR_SUCCESS) key_error("delete", static_cast<long>(st), "Geräteschlüssel nicht löschbar");
}

bool device_key_exportable(const std::string& keyId) {
    check_id(keyId);
    Provider p;
    Key k;
    if (!open_key(p, keyId, k)) key_error("export", NTE_BAD_KEYSET, "Geräteschlüssel fehlt");
    DWORD policy = 0, len = 0;
    if (NCryptGetProperty(k.h, NCRYPT_EXPORT_POLICY_PROPERTY, reinterpret_cast<PBYTE>(&policy), sizeof policy, &len, 0) == ERROR_SUCCESS &&
        (policy & (NCRYPT_ALLOW_EXPORT_FLAG | NCRYPT_ALLOW_PLAINTEXT_EXPORT_FLAG)) != 0)
        return true;
    DWORD size = 0;
    return NCryptExportKey(k.h, 0, BCRYPT_ECCPRIVATE_BLOB, nullptr, nullptr, 0, &size, 0) == ERROR_SUCCESS && size > 0;
}

std::string device_public_point(const std::string& keyId) {
    check_id(keyId);
    Provider p;
    Key k;
    if (!open_key(p, keyId, k)) key_error("public", NTE_BAD_KEYSET, "Geräteschlüssel fehlt");
    return point_of(k);
}

bool device_verify(const std::string& point, const std::string& data, const std::string& signature) {
    if (point.size() != 65 || point[0] != '\x04') return false;
    std::string raw = signature;
    if (raw.size() != 64) {  // DER → r‖s
        size_t i = 0;
        auto byte = [&](size_t at) { return at < raw.size() ? static_cast<unsigned char>(raw[at]) : 0u; };
        if (byte(i++) != 0x30) return false;
        ++i;
        std::string out;
        for (int n = 0; n < 2; ++n) {
            if (byte(i++) != 0x02) return false;
            size_t len = byte(i++);
            if (i + len > raw.size()) return false;
            std::string v = raw.substr(i, len);
            i += len;
            while (v.size() > 32 && v[0] == '\0') v.erase(0, 1);
            if (v.size() > 32) return false;
            out += std::string(32 - v.size(), '\0') + v;
        }
        raw = out;
    }
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) return false;
    std::string blob(sizeof(BCRYPT_ECCKEY_BLOB), '\0');
    auto* head = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(&blob[0]);
    head->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    head->cbKey = 32;
    blob += point.substr(1);
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    if (BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, reinterpret_cast<PUCHAR>(&blob[0]), static_cast<ULONG>(blob.size()), 0) == 0) {
        std::string hash = sha256(data);
        ok = BCryptVerifySignature(key, nullptr, reinterpret_cast<PUCHAR>(&hash[0]), static_cast<ULONG>(hash.size()),
                                   reinterpret_cast<PUCHAR>(&raw[0]), static_cast<ULONG>(raw.size()), 0) == 0;
        BCryptDestroyKey(key);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

#else

namespace {
[[noreturn]] void unsupported() {
    throw Error(err::LicenseAdminUnsupported, "Verwaltung des Lizenzservers nur am Arbeitsplatz (macOS, Windows)");
}
}  // namespace

bool device_keys_supported() { return false; }
std::string create_device_key(const std::string&, const std::string&) { unsupported(); }
std::string device_sign(const std::string&, const std::string&) { unsupported(); }
bool device_key_exists(const std::string&) { return false; }
void delete_device_key(const std::string&) {}
bool device_key_exportable(const std::string&) { unsupported(); }
std::string device_public_point(const std::string&) { unsupported(); }
bool device_verify(const std::string&, const std::string&, const std::string&) { return false; }

#endif

}  // namespace gfm::license
