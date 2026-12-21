// gFM Core – Lizenzmodul: Maschinenkennung und Host-Hash (siehe hostid.h)
#include "license/hostid.h"

#include <algorithm>
#include <cctype>
#include <fstream>

#include "license/jws.h"
#include "util/util.h"

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

namespace gfm::license {

namespace {
std::string trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}
}  // namespace

std::string machine_id() {
    std::string id;
#if defined(__APPLE__)
    io_service_t svc = IOServiceGetMatchingService(MACH_PORT_NULL, IOServiceMatching("IOPlatformExpertDevice"));
    if (svc) {
        CFTypeRef v = IORegistryEntryCreateCFProperty(svc, CFSTR(kIOPlatformUUIDKey), kCFAllocatorDefault, 0);
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            char buf[128];
            if (CFStringGetCString(static_cast<CFStringRef>(v), buf, sizeof buf, kCFStringEncodingUTF8)) id = buf;
        }
        if (v) CFRelease(v);
        IOObjectRelease(svc);
    }
#elif defined(_WIN32)
    wchar_t buf[128];
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
                     nullptr, buf, &size) == ERROR_SUCCESS) {
        std::u16string w;
        for (const wchar_t* p = buf; *p; ++p) w.push_back(static_cast<char16_t>(*p));
        id = utf::utf16_to_utf8(w);
    }
#else
    for (const char* path : {"/etc/machine-id", "/var/lib/dbus/machine-id"}) {
        std::ifstream in(path);
        std::string line;
        if (in && std::getline(in, line) && !trim(line).empty()) {
            id = line;
            break;
        }
    }
#endif
    id = utf::to_lower_ascii(trim(id));
    if (id.size() < 16 || id.size() > 64 || !std::all_of(id.begin(), id.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) || c == '-'; }))
        throw Error(err::LicenseHostId, "Maschinenkennung nicht lesbar");
    return id;
}

std::string host_hash(const std::string& issuer, const std::string& product, const std::string& machineId) {
    const std::string raw = sha256("gfm-license-host:v1\n" + issuer + "\n" + product + "\n" + machineId);
    static const char* d = "0123456789abcdef";
    std::string hex;
    for (unsigned char c : raw) {
        hex += d[c >> 4];
        hex += d[c & 15];
    }
    return hex;
}

}  // namespace gfm::license
