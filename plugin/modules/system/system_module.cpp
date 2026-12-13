// gFM Core – Modul System: Umgebung, Ordner, Architektur
//
// Ersetzt MBS Folders.*, EnvironmentVariables.Value und SystemInfo.* (z. B.
// Temp-/Home-Ordner, LOCALAPPDATA, Architektur für die Wahl des Helfers).
// Windows- und Linux-Zweige sind geschrieben, aber erst nach echten Tests "bestätigt".
#include "core/fmx.h"

#include <climits>
#include <cstdlib>

#if defined(_WIN32)
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
#else
#include <pwd.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <sys/sysctl.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <mach/mach.h>
#elif defined(__linux__)
#include <fstream>
#endif
#include <thread>

namespace gfm {
namespace {

#if defined(_WIN32)
std::string from_wide(const wchar_t* w) {
    if (!w) return "";
    std::u16string s;
    for (; *w; ++w) s.push_back(static_cast<char16_t>(*w));
    return utf::utf16_to_utf8(s);
}
std::wstring to_wide(const std::string& utf8) {
    std::u16string s = utf::utf8_to_utf16(utf8);
    return std::wstring(s.begin(), s.end());
}
std::string known_folder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = from_wide(p);
    CoTaskMemFree(p);
    return out;
}
#endif

std::string env_value(const std::string& name) {
#if defined(_WIN32)
    const std::wstring w = to_wide(name);
    DWORD n = GetEnvironmentVariableW(w.c_str(), nullptr, 0);
    if (n == 0) return "";
    std::wstring buf(n, L'\0');
    n = GetEnvironmentVariableW(w.c_str(), buf.data(), n);
    buf.resize(n);
    return from_wide(buf.c_str());
#else
    const char* v = std::getenv(name.c_str());
    return v ? v : "";
#endif
}

std::string strip_trailing_separator(std::string p) {
    while (p.size() > 1 && (p.back() == '/' || p.back() == '\\')) p.pop_back();
    return p;
}

std::string home_folder() {
#if defined(_WIN32)
    std::string h = known_folder(FOLDERID_Profile);
    return h.empty() ? env_value("USERPROFILE") : h;
#else
    std::string h = env_value("HOME");
    if (h.empty()) {
        if (const passwd* pw = getpwuid(getuid())) h = pw->pw_dir ? pw->pw_dir : "";
    }
    return h;
#endif
}

std::string temp_folder() {
#if defined(_WIN32)
    wchar_t buf[MAX_PATH + 1];
    const DWORD n = GetTempPathW(MAX_PATH + 1, buf);
    return n ? from_wide(buf) : "";
#elif defined(__APPLE__)
    char buf[PATH_MAX];
    const size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, buf, sizeof buf);
    if (n > 0 && n <= sizeof buf) return buf;
    const std::string t = env_value("TMPDIR");
    return t.empty() ? "/tmp" : t;
#else
    const std::string t = env_value("TMPDIR");
    return t.empty() ? "/tmp" : t;
#endif
}

std::string folder(const std::string& kind) {
    std::string p;
    if (kind == "temp") p = temp_folder();
    else if (kind == "home") p = home_folder();
#if defined(_WIN32)
    else if (kind == "appdata") p = known_folder(FOLDERID_RoamingAppData);
    else if (kind == "localappdata") p = known_folder(FOLDERID_LocalAppData);
    else if (kind == "desktop") p = known_folder(FOLDERID_Desktop);
    else if (kind == "documents") p = known_folder(FOLDERID_Documents);
    else if (kind == "downloads") p = known_folder(FOLDERID_Downloads);
    else if (kind == "logs") p = known_folder(FOLDERID_LocalAppData);
#elif defined(__APPLE__)
    else if (kind == "appdata" || kind == "localappdata") p = home_folder() + "/Library/Application Support";
    else if (kind == "desktop") p = home_folder() + "/Desktop";
    else if (kind == "documents") p = home_folder() + "/Documents";
    else if (kind == "downloads") p = home_folder() + "/Downloads";
    else if (kind == "logs") p = home_folder() + "/Library/Logs";
#else
    else if (kind == "appdata" || kind == "localappdata") {
        p = env_value("XDG_DATA_HOME");
        if (p.empty()) p = home_folder() + "/.local/share";
    }
    else if (kind == "desktop") p = home_folder() + "/Desktop";
    else if (kind == "documents") p = home_folder() + "/Documents";
    else if (kind == "downloads") p = home_folder() + "/Downloads";
    else if (kind == "logs") p = home_folder() + "/.local/state";
#endif
    else
        throw Error(err::InvalidParameter, "Unbekannte Ordnerart: " + kind,
                    json::object({{"erlaubt", json::quote("temp, home, appdata, localappdata, desktop, documents, downloads, logs")}}));
    if (p.empty()) throw Error(err::FileNotFound, "Ordner nicht bestimmbar: " + kind);
    return strip_trailing_separator(p);
}

std::string process_arch() {
#if defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#else
    return "unknown";
#endif
}

// Architektur des Rechners; unter Rosetta 2 bzw. Windows-Emulation weicht sie vom Prozess ab.
std::string machine_arch() {
#if defined(__APPLE__)
    int translated = 0;
    size_t len = sizeof translated;
    if (sysctlbyname("sysctl.proc_translated", &translated, &len, nullptr, 0) == 0 && translated == 1) return "arm64";
    return process_arch();
#elif defined(_WIN32)
    using Fn = BOOL(WINAPI*)(HANDLE, USHORT*, USHORT*);
    auto fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2"));
    USHORT proc = 0, native = 0;
    if (fn && fn(GetCurrentProcess(), &proc, &native)) {
        if (native == IMAGE_FILE_MACHINE_ARM64) return "arm64";
        if (native == IMAGE_FILE_MACHINE_AMD64) return "x86_64";
    }
    return process_arch();
#else
    utsname u{};
    if (uname(&u) == 0) {
        const std::string m = u.machine;
        if (m == "aarch64" || m == "arm64") return "arm64";
        if (m == "x86_64" || m == "amd64") return "x86_64";
        return m;
    }
    return process_arch();
#endif
}

std::string os_name() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
}

std::string os_version() {
#if defined(__APPLE__)
    char buf[64] = {0};
    size_t len = sizeof buf;
    if (sysctlbyname("kern.osproductversion", buf, &len, nullptr, 0) == 0) return buf;
    return "";
#elif defined(_WIN32)
    using Fn = LONG(WINAPI*)(OSVERSIONINFOW*);
    auto fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof v;
    if (fn && fn(&v) == 0)
        return std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." + std::to_string(v.dwBuildNumber);
    return "";
#else
    utsname u{};
    return uname(&u) == 0 ? std::string(u.release) : std::string();
#endif
}

std::string application_name(int app) {
    switch (app) {
        case kFMXT_Developer: return "Pro Advanced";
        case kFMXT_Pro: return "Pro";
        case kFMXT_Runtime: return "Runtime";
        case kFMXT_Server: return "Server";
        case kFMXT_Web: return "Web";
        case kFMXT_SASE: return "Server-Skripte";
        case kFMXT_FMDAPI: return "Data API";
        case kFMXT_Tool: return "Kommandozeile";
        default: return "unbekannt (" + std::to_string(app) + ")";
    }
}

// GFM ( "System.Info" )
void system_info(Context& ctx) {
    const Runtime& rt = runtime();
    set_text(ctx.result, json::object({
        {"os", json::quote(os_name())},
        {"osVersion", json::quote(os_version())},
        {"processArch", json::quote(process_arch())},
        {"machineArch", json::quote(machine_arch())},
        {"fileMaker", json::object({{"application", json::quote(application_name(rt.application))},
                                    {"version", json::quote(rt.appVersion)},
                                    {"extnVersion", json::number(rt.extnVersion)},
                                    {"userInterface", json::boolean(has_user_interface())}})},
        {"plugin", json::object({{"name", json::quote("gFM Core")}, {"version", json::quote(kVersion)}})}}));
}

// ---- Hardware und Anmeldung (System.Hardware) ------------------------------------------------
#if defined(__APPLE__)
std::string cf_text(CFStringRef s) {
    if (!s) return "";
    char buf[1024];
    return CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8) ? std::string(buf) : std::string();
}
std::string sysctl_text(const char* name) {
    char buf[256] = {0};
    size_t len = sizeof buf;
    return sysctlbyname(name, buf, &len, nullptr, 0) == 0 ? std::string(buf) : std::string();
}
#endif

std::string computer_name() {
#if defined(__APPLE__)
    CFStringRef n = SCDynamicStoreCopyComputerName(nullptr, nullptr);  // Name aus „Allgemein › Info“
    std::string out = cf_text(n);
    if (n) CFRelease(n);
    return out.empty() ? sysctl_text("kern.hostname") : out;
#elif defined(_WIN32)
    wchar_t buf[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
    return GetComputerNameW(buf, &n) ? from_wide(buf) : "";
#else
    char buf[256] = {0};
    return gethostname(buf, sizeof buf - 1) == 0 ? std::string(buf) : std::string();
#endif
}

std::string user_name() {
#if defined(_WIN32)
    wchar_t buf[257];
    DWORD n = 257;
    return GetUserNameW(buf, &n) ? from_wide(buf) : env_value("USERNAME");
#else
    if (const passwd* pw = getpwuid(getuid())) return pw->pw_name ? pw->pw_name : "";
    return env_value("USER");
#endif
}

std::string model_name() {
#if defined(__APPLE__)
    return sysctl_text("hw.model");  // z. B. "Mac14,2" (wie MBS SystemInfo.MacModel)
#elif defined(_WIN32)
    wchar_t buf[256];
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemProductName", RRF_RT_REG_SZ,
                     nullptr, buf, &size) == ERROR_SUCCESS)
        return from_wide(buf);
    return "";
#else
    std::ifstream in("/sys/class/dmi/id/product_name");
    std::string line;
    std::getline(in, line);
    return line;
#endif
}

std::string serial_number() {
#if defined(__APPLE__)
    io_service_t dev = IOServiceGetMatchingService(0, IOServiceMatching("IOPlatformExpertDevice"));
    if (!dev) return "";
    CFTypeRef v = IORegistryEntryCreateCFProperty(dev, CFSTR("IOPlatformSerialNumber"), kCFAllocatorDefault, 0);
    IOObjectRelease(dev);
    std::string out;
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) out = cf_text(static_cast<CFStringRef>(v));
    if (v) CFRelease(v);
    return out;
#else
    return "";  // Windows/Linux: nur mit Verwaltungsrechten bzw. WMI zuverlässig – bewusst leer
#endif
}

void memory(long long& total, long long& available) {
    total = available = -1;
#if defined(__APPLE__)
    uint64_t mem = 0;
    size_t len = sizeof mem;
    if (sysctlbyname("hw.memsize", &mem, &len, nullptr, 0) == 0) total = static_cast<long long>(mem);
    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    vm_size_t page = 0;
    if (host_page_size(mach_host_self(), &page) == KERN_SUCCESS &&
        host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) == KERN_SUCCESS)
        available = static_cast<long long>((static_cast<uint64_t>(vm.free_count) + vm.inactive_count + vm.purgeable_count) * page);
#elif defined(_WIN32)
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m)) {
        total = static_cast<long long>(m.ullTotalPhys);
        available = static_cast<long long>(m.ullAvailPhys);
    }
#else
    const long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGESIZE);
    if (pages > 0 && size > 0) total = static_cast<long long>(pages) * size;
    std::ifstream in("/proc/meminfo");
    std::string key;
    long long kb = 0;
    std::string unit;
    while (in >> key >> kb >> unit) {
        if (key == "MemAvailable:") {
            available = kb * 1024;
            break;
        }
    }
#endif
}

// GFM ( "System.Hardware" )
//   {"computerName","userName","model","serialNumber","physicalMemory","availableMemory","logicalCpus"}
//   Ersetzt MBS SystemInfo.ComputerName/UserName/MacModel/MacSerialNumber/PhysicalRAM/AvailableRAM und
//   WindowsSystemInfo.NumberOfProcessors. Seriennummer nur macOS; Speicher in Bytes (-1 = unbekannt).
void system_hardware(Context& ctx) {
    long long total = -1, available = -1;
    memory(total, available);
    set_text(ctx.result, json::object({{"computerName", json::quote(computer_name())},
                                       {"userName", json::quote(user_name())},
                                       {"model", json::quote(model_name())},
                                       {"serialNumber", json::quote(serial_number())},
                                       {"physicalMemory", json::number(total)},
                                       {"availableMemory", json::number(available)},
                                       {"logicalCpus", json::number(static_cast<long long>(std::thread::hardware_concurrency()))}}));
}

// GFM ( "System.Env" ; name )   fehlt die Variable: ""
void system_env(Context& ctx) {
    set_text(ctx.result, env_value(ctx.args.required(0, "name")));
}

// GFM ( "System.Folder" ; art { ; format } )   format: "native" (Vorgabe) | "filemaker"
void system_folder(Context& ctx) {
    const std::string kind = utf::to_lower_ascii(ctx.args.required(0, "art"));
    const std::string fmt = utf::to_lower_ascii(ctx.args.text(1, "native"));
    if (fmt != "native" && fmt != "filemaker") throw Error(err::InvalidParameter, "format muss \"native\" oder \"filemaker\" sein");
    std::string p = folder(kind);
    if (fmt == "filemaker") {
#if defined(_WIN32)
        p = filemaker_path(ctx, p + "\\");
#else
        p = filemaker_path(ctx, p + "/");
#endif
    }
    set_text(ctx.result, p);
}

}  // namespace

void register_system_module() {
    const std::string all = "mac,win,linux";
    register_function({"System.Info", "System.Info", "Betriebssystem, Architektur (Prozess/Rechner), FileMaker-Host als JSON",
                       0, 0, all, true, system_info});
    register_function({"System.Hardware", "System.Hardware",
                       "Rechnername, Benutzer, Modell, Seriennummer (macOS), Arbeitsspeicher, logische CPUs als JSON",
                       0, 0, all, true, system_hardware});
    register_function({"System.Env", "System.Env ( name )", "Umgebungsvariable lesen (leer, wenn nicht gesetzt)",
                       1, 1, all, true, system_env});
    register_function({"System.Folder", "System.Folder ( art { ; format } )",
                       "Ordnerpfad: temp, home, appdata, localappdata, desktop, documents, downloads, logs; format native|filemaker",
                       1, 2, all, true, system_folder});
}

}  // namespace gfm
