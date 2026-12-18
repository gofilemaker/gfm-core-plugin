// gFM Core – Signatur des eigenen Bundles prüfen (für Core.Info und den Installer in gFM)
//
// macOS: Security.framework (SecStaticCode) ohne Netzzugriff. Geprüft wird die Signatur des
// ganzen Bundles einschließlich der Engines in Contents/Helpers. „developerId“ heißt: gültig und
// mit einem Developer-ID-Application-Zertifikat von Apple signiert; „notarized“ nur mit
// angeheftetem Ticket (ohne Netz lässt sich die Notarisierung sonst nicht feststellen).
//
// Windows: Authenticode über WinVerifyTrust, ohne Sperrlistenabruf und ohne Netz. Geprüft werden
// die Plugin-Datei und die Engines in „gFM Core Engines“; der schlechteste Einzelstatus gilt.
// „signed“ heißt gültig und vertrauenswürdig, „untrusted“ gültig, aber die Zertifikatskette endet
// nicht bei einer vertrauten Stammzertifizierungsstelle (z. B. ein Testzertifikat).
// Linux kennt keine Codesignatur für Plugins: „unsupported“.
#include "core/fmx.h"

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#elif defined(_WIN32)
#include <filesystem>

#include <windows.h>
#include <softpub.h>
#include <wincrypt.h>
#include <wintrust.h>
#endif

namespace gfm {

#if defined(__APPLE__)
namespace {

std::string cf_text(CFTypeRef v) {
    if (!v || CFGetTypeID(v) != CFStringGetTypeID()) return {};
    CFStringRef s = static_cast<CFStringRef>(v);
    if (const char* p = CFStringGetCStringPtr(s, kCFStringEncodingUTF8)) return p;
    const CFIndex n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8) + 1;
    std::string out(static_cast<size_t>(n), '\0');
    if (!CFStringGetCString(s, out.data(), n, kCFStringEncodingUTF8)) return {};
    out.resize(std::char_traits<char>::length(out.c_str()));
    return out;
}

bool meets(SecStaticCodeRef code, CFStringRef requirement, SecCSFlags flags) {
    SecRequirementRef req = nullptr;
    if (SecRequirementCreateWithString(requirement, kSecCSDefaultFlags, &req) != errSecSuccess) return false;
    const bool ok = SecStaticCodeCheckValidity(code, flags, req) == errSecSuccess;
    CFRelease(req);
    return ok;
}

}  // namespace

std::string signature_info_json(const std::string& bundlePath) {
    std::vector<std::pair<std::string, std::string>> m;
    if (bundlePath.empty()) return json::object({{"status", json::quote("unknown")}});
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        nullptr, reinterpret_cast<const UInt8*>(bundlePath.data()), static_cast<CFIndex>(bundlePath.size()), true);
    SecStaticCodeRef code = nullptr;
    const OSStatus created = url ? SecStaticCodeCreateWithPath(url, kSecCSDefaultFlags, &code) : errSecParam;
    if (url) CFRelease(url);
    if (created != errSecSuccess || !code)
        return json::object({{"status", json::quote("unknown")}, {"osStatus", json::number(created)}});

    const SecCSFlags noNet = kSecCSNoNetworkAccess;
    const OSStatus valid = SecStaticCodeCheckValidity(
        code, kSecCSCheckAllArchitectures | kSecCSCheckNestedCode | kSecCSStrictValidate | noNet, nullptr);

    CFDictionaryRef info = nullptr;
    std::string identifier, team;
    bool adhoc = false;
    if (SecCodeCopySigningInformation(code, kSecCSSigningInformation, &info) == errSecSuccess && info) {
        identifier = cf_text(CFDictionaryGetValue(info, kSecCodeInfoIdentifier));
        team = cf_text(CFDictionaryGetValue(info, kSecCodeInfoTeamIdentifier));
        if (CFTypeRef f = CFDictionaryGetValue(info, kSecCodeInfoFlags); f && CFGetTypeID(f) == CFNumberGetTypeID()) {
            uint32_t flags = 0;
            CFNumberGetValue(static_cast<CFNumberRef>(f), kCFNumberSInt32Type, &flags);
            adhoc = (flags & kSecCodeSignatureAdhoc) != 0;
        }
        CFRelease(info);
    }

    std::string status;
    if (valid == errSecCSUnsigned) status = "unsigned";
    else if (valid != errSecSuccess) status = "invalid";
    else if (adhoc) status = "adhoc";
    else if (meets(code,
                   CFSTR("anchor apple generic and certificate 1[field.1.2.840.113635.100.6.2.6] exists "
                         "and certificate leaf[field.1.2.840.113635.100.6.1.13] exists"),
                   noNet))
        status = "developerId";
    else status = "signed";
    const bool notarized = status == "developerId" && meets(code, CFSTR("notarized"), noNet);
    CFRelease(code);

    m.emplace_back("status", json::quote(status));
    m.emplace_back("valid", json::boolean(valid == errSecSuccess));
    if (valid != errSecSuccess) m.emplace_back("osStatus", json::number(valid));
    if (!identifier.empty()) m.emplace_back("identifier", json::quote(identifier));
    if (!team.empty()) m.emplace_back("teamId", json::quote(team));
    m.emplace_back("notarized", json::boolean(notarized));
    return json::object(m);
}

#elif defined(_WIN32)
namespace {

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

struct Check {
    std::string status;  // signed, untrusted, unsigned, invalid, missing
    long hr = 0;
    std::string signer;
};

int rank(const std::string& s) {  // je größer, desto schlechter
    if (s == "signed") return 0;
    if (s == "untrusted") return 1;
    if (s == "unsigned") return 2;
    return 3;  // invalid, missing
}

Check verify_file(const std::filesystem::path& path) {
    Check c;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        c.status = "missing";
        return c;
    }
    const std::wstring file = path.wstring();
    WINTRUST_FILE_INFO fi{};
    fi.cbStruct = sizeof(fi);
    fi.pcwszFilePath = file.c_str();
    WINTRUST_DATA wd{};
    wd.cbStruct = sizeof(wd);
    wd.dwUIChoice = WTD_UI_NONE;
    wd.fdwRevocationChecks = WTD_REVOKE_NONE;
    wd.dwUnionChoice = WTD_CHOICE_FILE;
    wd.pFile = &fi;
    wd.dwStateAction = WTD_STATEACTION_VERIFY;
    wd.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL | WTD_REVOCATION_CHECK_NONE;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG hr = ::WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &wd);
    c.hr = hr;
    switch (static_cast<unsigned long>(hr)) {
        case ERROR_SUCCESS: c.status = "signed"; break;
        case static_cast<unsigned long>(TRUST_E_NOSIGNATURE):
        case static_cast<unsigned long>(TRUST_E_SUBJECT_FORM_UNKNOWN):
        case static_cast<unsigned long>(TRUST_E_PROVIDER_UNKNOWN): c.status = "unsigned"; break;
        case static_cast<unsigned long>(CERT_E_UNTRUSTEDROOT):
        case static_cast<unsigned long>(CERT_E_CHAINING):
        case static_cast<unsigned long>(CERT_E_UNTRUSTEDTESTROOT): c.status = "untrusted"; break;
        default: c.status = "invalid"; break;
    }
    if (wd.hWVTStateData && c.status != "unsigned") {
        if (CRYPT_PROVIDER_DATA* pd = ::WTHelperProvDataFromStateData(wd.hWVTStateData))
            if (CRYPT_PROVIDER_SGNR* sg = ::WTHelperGetProvSignerFromChain(pd, 0, FALSE, 0))
                if (CRYPT_PROVIDER_CERT* pc = ::WTHelperGetProvCertFromChain(sg, 0); pc && pc->pCert) {
                    wchar_t name[512];
                    const DWORD n = ::CertGetNameStringW(pc->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name, 512);
                    if (n > 1) c.signer = narrow(std::wstring(name, n - 1));
                }
    }
    wd.dwStateAction = WTD_STATEACTION_CLOSE;
    ::WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &wd);
    return c;
}

std::filesystem::path own_module_file() {
    HMODULE m = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&own_module_file), &m))
        return {};
    std::wstring buf(32768, L'\0');
    const DWORD n = ::GetModuleFileNameW(m, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size()) return {};
    buf.resize(n);
    return std::filesystem::path(buf);
}

}  // namespace

std::string signature_info_json(const std::string&) {
    namespace fs = std::filesystem;
    const fs::path plugin = own_module_file();
    if (plugin.empty()) return json::object({{"status", json::quote("unknown")}});
    std::vector<std::pair<fs::path, std::string>> files = {{plugin, plugin.filename().u8string()}};
    const std::string engines = plugin_engine_dir();
#if defined(GFM_NO_LICENSE)
    for (const char* e : {"gfm-mail-engine.exe", "gfm-sql-engine.exe"})
#else
    for (const char* e : {"gfm-mail-engine.exe", "gfm-sql-engine.exe", "gfm-license-engine.exe"})
#endif
        files.emplace_back(fs::u8path(engines) / e, std::string("gFM Core Engines/") + e);

    std::string worst = "signed", signer;
    long worstHr = 0;
    std::vector<std::string> items;
    for (const auto& [path, label] : files) {
        const Check c = verify_file(path);
        if (c.status == "missing") {
            items.push_back(json::object({{"file", json::quote(label)}, {"status", json::quote(c.status)}}));
            continue;  // fehlende Engines meldet Core.Info unter "engines"; sie machen die Signatur nicht ungültig
        }
        if (rank(c.status) > rank(worst)) {
            worst = c.status;
            worstHr = c.hr;
        }
        if (signer.empty()) signer = c.signer;
        std::vector<std::pair<std::string, std::string>> m = {{"file", json::quote(label)}, {"status", json::quote(c.status)}};
        if (c.hr != 0) m.emplace_back("hresult", json::number(static_cast<long long>(static_cast<unsigned long>(c.hr))));
        items.push_back(json::object(m));
    }
    std::vector<std::pair<std::string, std::string>> m;
    m.emplace_back("status", json::quote(worst));
    m.emplace_back("valid", json::boolean(worst == "signed" || worst == "untrusted"));
    if (worstHr != 0) m.emplace_back("hresult", json::number(static_cast<long long>(static_cast<unsigned long>(worstHr))));
    if (!signer.empty()) m.emplace_back("signer", json::quote(signer));
    m.emplace_back("notarized", json::boolean(false));
    m.emplace_back("files", json::array(items));
    return json::object(m);
}

#else

std::string signature_info_json(const std::string&) {
    return json::object({{"status", json::quote("unsupported")}, {"valid", json::boolean(false)},
                         {"notarized", json::boolean(false)}});
}

#endif

}  // namespace gfm
