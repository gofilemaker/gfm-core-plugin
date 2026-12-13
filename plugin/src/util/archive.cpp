// gFM Core – Archive entpacken (siehe archive.h)
#include "util/archive.h"

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <memory>
#include <system_error>

#include "util/util.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace gfm::archive {
namespace {

namespace fs = std::filesystem;

constexpr size_t kChunk = 1 << 16;

[[noreturn]] void corrupt(const std::string& what, const std::string& entry = {}) {
    throw Error(err::ArchiveCorrupt, "Archiv beschädigt: " + what,
                entry.empty() ? std::string() : json::object({{"entry", json::quote(entry)}}));
}

[[noreturn]] void unsupported(const std::string& what, const std::string& entry = {}) {
    throw Error(err::ArchiveUnsupported, "Archiv nicht unterstützt: " + what,
                entry.empty() ? std::string() : json::object({{"entry", json::quote(entry)}}));
}

fs::path utf8_path(const std::string& utf8) {
#if defined(_WIN32)
    const std::u16string u = utf::utf8_to_utf16(utf8);
    return fs::path(std::wstring(u.begin(), u.end()));
#else
    return fs::path(utf8);
#endif
}

std::string path_text(const fs::path& p) {
#if defined(_WIN32)
    const std::wstring w = p.wstring();
    return utf::utf16_to_utf8(std::u16string(w.begin(), w.end()));
#else
    return p.string();
#endif
}

[[noreturn]] void io_error(const std::error_code& ec, const fs::path& p) {
    const std::string detail = json::object({{"path", json::quote(path_text(p))}, {"system", json::quote(ec.message())}});
    if (ec == std::errc::permission_denied || ec == std::errc::operation_not_permitted)
        throw Error(err::AccessDenied, "Zugriff verweigert", detail);
    throw Error(err::IoError, "Schreibfehler beim Entpacken: " + ec.message(), detail);
}

uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t le64(const uint8_t* p) { return static_cast<uint64_t>(le32(p)) | (static_cast<uint64_t>(le32(p + 4)) << 32); }

// CP437 (Zeichen 0x80–0xFF) für ZIP-Namen ohne UTF-8-Kennzeichen
const char16_t kCp437[128] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
    0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
    0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0};

std::string cp437_to_utf8(const std::string& s) {
    std::u16string u;
    for (unsigned char c : s) u.push_back(c < 0x80 ? static_cast<char16_t>(c) : kCp437[c - 0x80]);
    return utf::utf16_to_utf8(u);
}

// ---- Ziel schreiben -----------------------------------------------------------------------
class Writer {
public:
    Writer(const fs::path& dest, const Options& o) : dest_(dest), o_(o) {
        std::error_code ec;
        fs::create_directories(dest_, ec);
        if (ec) io_error(ec, dest_);
    }

    bool wanted(const std::string& rel) const {
        if (o_.only.empty()) return true;
        for (const std::string& w : o_.only) {
            std::string x = w;
            std::replace(x.begin(), x.end(), '\\', '/');
            while (!x.empty() && x.back() == '/') x.pop_back();
            if (x == rel) return true;
        }
        return false;
    }

    fs::path target(const std::string& rel) const {
        fs::path p = dest_;
        size_t start = 0;
        while (start <= rel.size()) {
            const size_t slash = rel.find('/', start);
            const std::string part = rel.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
            if (!part.empty()) p /= utf8_path(part);
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        return p;
    }

    void folder(const std::string& rel, unsigned mode) {
        const fs::path p = target(rel);
        std::error_code ec;
        if (fs::is_symlink(fs::symlink_status(p, ec))) {
            fs::remove(p, ec);
        }
        fs::create_directories(p, ec);
        if (ec) io_error(ec, p);
        set_mode(p, mode ? mode : 0755, true);
        ++result.folders;
    }

    // Öffnet die Zieldatei (legt Elternordner an, ersetzt eine vorhandene Datei bzw. einen Link)
    std::ofstream open(const std::string& rel, fs::path& p) {
        p = target(rel);
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
        if (ec) io_error(ec, p.parent_path());
        const fs::file_status st = fs::symlink_status(p, ec);
        if (fs::exists(st) || fs::is_symlink(st)) {
            if (fs::is_directory(st)) corrupt("Datei überschreibt Ordner", rel);
            if (!o_.overwrite)
                throw Error(err::FileExists, "Existiert bereits", json::object({{"path", json::quote(path_text(p))}}));
            fs::remove(p, ec);
            if (ec) io_error(ec, p);
        }
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        if (!out) io_error(std::make_error_code(std::errc::permission_denied), p);
        return out;
    }

    void count_bytes(uint64_t n, const std::string& rel) {
        result.bytes += n;
        if (result.bytes > o_.maxTotalBytes)
            throw Error(err::ArchiveCorrupt, "Entpackte Daten über der Grenze",
                        json::object({{"entry", json::quote(rel)}, {"limit", json::number(static_cast<long long>(o_.maxTotalBytes))}}));
    }

    void finish_file(const fs::path& p, unsigned mode) {
        set_mode(p, mode ? mode : 0644, false);
        ++result.files;
    }

    void link(const std::string& rel, const std::string& linkTarget) {
#if defined(_WIN32)
        (void)linkTarget;
        unsupported("symbolische Links unter Windows", rel);
#else
        if (linkTarget.empty() || linkTarget[0] == '/') throw Error(err::ArchiveUnsafePath, "Link mit absolutem Ziel",
                                                                   json::object({{"entry", json::quote(rel)}}));
        // Lexikalisch auflösen: Ordner des Links + Ziel darf den Zielordner nicht verlassen
        std::vector<std::string> parts;
        auto push = [&](const std::string& path) {
            size_t start = 0;
            while (start <= path.size()) {
                const size_t slash = path.find('/', start);
                const std::string part = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
                if (part == "..") {
                    if (parts.empty())
                        throw Error(err::ArchiveUnsafePath, "Link zeigt aus dem Zielordner",
                                    json::object({{"entry", json::quote(rel)}, {"target", json::quote(linkTarget)}}));
                    parts.pop_back();
                } else if (!part.empty() && part != ".") {
                    parts.push_back(part);
                }
                if (slash == std::string::npos) break;
                start = slash + 1;
            }
        };
        const size_t lastSlash = rel.rfind('/');
        if (lastSlash != std::string::npos) push(rel.substr(0, lastSlash));
        push(linkTarget);
        const fs::path p = target(rel);
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
        if (ec) io_error(ec, p.parent_path());
        const fs::file_status st = fs::symlink_status(p, ec);
        if (fs::exists(st) || fs::is_symlink(st)) {
            if (fs::is_directory(st) && !fs::is_symlink(st)) corrupt("Link überschreibt Ordner", rel);
            fs::remove(p, ec);
        }
        fs::create_symlink(fs::path(linkTarget), p, ec);
        if (ec) io_error(ec, p);
        ++result.links;
#endif
    }

    Result result;

private:
    void set_mode(const fs::path& p, unsigned mode, bool dir) {
#if defined(_WIN32)
        (void)p, (void)mode, (void)dir;
#else
        mode &= 0777;
        if (dir) mode |= 0700;  // Ordner muss für das Entpacken selbst beschreibbar bleiben
        else mode |= 0600;
        ::chmod(p.c_str(), static_cast<mode_t>(mode));
#endif
    }

    fs::path dest_;
    const Options& o_;
};

// ---- ZIP ----------------------------------------------------------------------------------
struct ZipEntry {
    std::string name;
    uint16_t madeBy = 0, flags = 0, method = 0;
    uint32_t crc = 0, externalAttr = 0;
    uint64_t csize = 0, usize = 0, offset = 0;
};

void inflate_to(const uint8_t* src, uint64_t csize, uint64_t usize, std::ofstream& out, uint32_t& crc, Writer& w,
                const std::string& rel) {
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) throw Error(err::OutOfMemory, "zlib nicht initialisierbar");
    std::unique_ptr<z_stream, void (*)(z_stream*)> guard(&zs, [](z_stream* z) { inflateEnd(z); });
    std::vector<uint8_t> buf(kChunk);
    uint64_t left = csize, produced = 0;
    const uint8_t* in = src;
    int rc = Z_OK;
    while (rc != Z_STREAM_END) {
        if (zs.avail_in == 0 && left > 0) {
            const uInt n = static_cast<uInt>(std::min<uint64_t>(left, 1u << 30));
            zs.next_in = const_cast<Bytef*>(in);
            zs.avail_in = n;
            in += n;
            left -= n;
        }
        zs.next_out = buf.data();
        zs.avail_out = static_cast<uInt>(buf.size());
        rc = inflate(&zs, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END) corrupt("Deflate-Daten fehlerhaft", rel);
        const size_t n = buf.size() - zs.avail_out;
        if (n) {
            produced += n;
            if (produced > usize) corrupt("mehr Daten als angegeben", rel);
            w.count_bytes(n, rel);
            crc = static_cast<uint32_t>(crc32(crc, buf.data(), static_cast<uInt>(n)));
            out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(n));
        }
        if (rc != Z_STREAM_END && n == 0 && zs.avail_in == 0 && left == 0) corrupt("Deflate-Daten abgeschnitten", rel);
    }
    if (produced != usize) corrupt("Größe stimmt nicht", rel);
}

void extract_zip(const uint8_t* d, size_t size, Writer& w) {
    if (size < 22) corrupt("zu kurz");
    // Ende des Inhaltsverzeichnisses suchen (Kommentar bis 64 KB)
    size_t eocd = std::string::npos;
    const size_t lowest = size > 22 + 65535 ? size - 22 - 65535 : 0;
    for (size_t i = size - 22 + 1; i-- > lowest;) {
        if (le32(d + i) == 0x06054b50) {
            eocd = i;
            break;
        }
    }
    if (eocd == std::string::npos) corrupt("Inhaltsverzeichnis fehlt");
    uint64_t count = le16(d + eocd + 10);
    uint64_t cdSize = le32(d + eocd + 12);
    uint64_t cdOffset = le32(d + eocd + 16);
    if (count == 0xFFFF || cdSize == 0xFFFFFFFF || cdOffset == 0xFFFFFFFF) {
        if (eocd < 20 || le32(d + eocd - 20) != 0x07064b50) corrupt("ZIP64-Verweis fehlt");
        const uint64_t z64 = le64(d + eocd - 20 + 8);
        if (z64 + 56 > size || le32(d + z64) != 0x06064b50) corrupt("ZIP64-Verzeichnisende fehlt");
        count = le64(d + z64 + 32);
        cdSize = le64(d + z64 + 40);
        cdOffset = le64(d + z64 + 48);
    }
    if (cdOffset > size || cdSize > size - cdOffset) corrupt("Inhaltsverzeichnis außerhalb der Datei");
    std::vector<ZipEntry> entries;
    size_t p = static_cast<size_t>(cdOffset);
    const size_t end = static_cast<size_t>(cdOffset + cdSize);
    for (uint64_t i = 0; i < count; ++i) {
        if (p + 46 > end || le32(d + p) != 0x02014b50) corrupt("Verzeichniseintrag fehlerhaft");
        ZipEntry e;
        e.madeBy = le16(d + p + 4);
        e.flags = le16(d + p + 8);
        e.method = le16(d + p + 10);
        e.crc = le32(d + p + 16);
        e.csize = le32(d + p + 20);
        e.usize = le32(d + p + 24);
        const uint16_t nlen = le16(d + p + 28), xlen = le16(d + p + 30), clen = le16(d + p + 32);
        e.externalAttr = le32(d + p + 38);
        e.offset = le32(d + p + 42);
        if (p + 46 + nlen + xlen + clen > end) corrupt("Verzeichniseintrag abgeschnitten");
        const std::string raw(reinterpret_cast<const char*>(d + p + 46), nlen);
        e.name = (e.flags & 0x0800) || utf::is_valid_utf8(raw) ? raw : cp437_to_utf8(raw);
        // ZIP64-Zusatzfeld: nur die Werte, die im Eintrag auf 0xFFFFFFFF stehen, in dieser Reihenfolge
        const uint8_t* x = d + p + 46 + nlen;
        for (size_t k = 0; k + 4 <= xlen;) {
            const uint16_t id = le16(x + k), len = le16(x + k + 2);
            if (k + 4 + len > xlen) break;
            if (id == 0x0001) {
                size_t q = k + 4;
                auto take = [&](uint64_t& v) {
                    if (v != 0xFFFFFFFF) return;
                    if (q + 8 > k + 4 + len) corrupt("ZIP64-Zusatzfeld zu kurz", e.name);
                    v = le64(x + q);
                    q += 8;
                };
                take(e.usize);
                take(e.csize);
                take(e.offset);
            }
            k += 4 + len;
        }
        entries.push_back(std::move(e));
        p += 46 + nlen + xlen + clen;
    }
    for (const ZipEntry& e : entries) {
        std::string rel = safe_relative(e.name);
        if (rel.empty() || rel.rfind("__MACOSX", 0) == 0) continue;
        const bool isDir = !e.name.empty() && (e.name.back() == '/' || e.name.back() == '\\');
        if (!w.wanted(rel)) continue;
        const bool unixMade = (e.madeBy >> 8) == 3 || (e.madeBy >> 8) == 19;  // Unix, macOS
        const unsigned mode = unixMade ? (e.externalAttr >> 16) & 0xFFFF : 0;
        const unsigned type = mode & 0170000;
        if (isDir || type == 0040000) {
            w.folder(rel, mode & 0777);
            continue;
        }
        if (e.flags & 0x0001) unsupported("verschlüsselter Eintrag", e.name);
        if (e.method != 0 && e.method != 8)
            unsupported("Kompressionsmethode " + std::to_string(e.method), e.name);
        if (e.offset + 30 > size || le32(d + e.offset) != 0x04034b50) corrupt("lokaler Kopf fehlt", e.name);
        const uint64_t dataStart = e.offset + 30 + le16(d + e.offset + 26) + le16(d + e.offset + 28);
        if (dataStart > size || e.csize > size - dataStart) corrupt("Daten außerhalb der Datei", e.name);
        const uint8_t* src = d + dataStart;
        if (type == 0120000) {  // symbolischer Link: Daten = Ziel
            if (e.method != 0 || e.usize > 4096) unsupported("komprimierter oder zu langer Link", e.name);
            w.link(rel, std::string(reinterpret_cast<const char*>(src), static_cast<size_t>(e.csize)));
            continue;
        }
        if (type != 0 && type != 0100000) unsupported("Gerätedatei oder Pipe", e.name);
        fs::path target;
        std::ofstream out = w.open(rel, target);
        uint32_t crc = 0;
        if (e.method == 0) {
            if (e.csize != e.usize) corrupt("Größe stimmt nicht", e.name);
            w.count_bytes(e.usize, rel);
            for (uint64_t off = 0; off < e.usize;) {
                const size_t n = static_cast<size_t>(std::min<uint64_t>(e.usize - off, 1u << 24));
                crc = static_cast<uint32_t>(crc32(crc, src + off, static_cast<uInt>(n)));
                out.write(reinterpret_cast<const char*>(src + off), static_cast<std::streamsize>(n));
                off += n;
            }
        } else {
            inflate_to(src, e.csize, e.usize, out, crc, w, rel);
        }
        out.close();
        if (!out) io_error(std::make_error_code(std::errc::io_error), target);
        if (crc != e.crc) corrupt("Prüfsumme (CRC-32) stimmt nicht", e.name);
        w.finish_file(target, mode & 0777);
    }
}

// ---- TAR (optional gzip) --------------------------------------------------------------------
class Source {
public:
    virtual ~Source() = default;
    // Liest genau n Bytes; false, wenn die Daten vorher enden.
    virtual bool read(uint8_t* out, size_t n) = 0;
};

class MemorySource : public Source {
public:
    MemorySource(const uint8_t* d, size_t n) : d_(d), n_(n) {}
    bool read(uint8_t* out, size_t n) override {
        if (n > n_ - pos_) return false;
        std::memcpy(out, d_ + pos_, n);
        pos_ += n;
        return true;
    }
private:
    const uint8_t* d_;
    size_t n_, pos_ = 0;
};

class GzipSource : public Source {
public:
    GzipSource(const uint8_t* d, size_t n) {
        if (inflateInit2(&zs_, 16 + MAX_WBITS) != Z_OK) throw Error(err::OutOfMemory, "zlib nicht initialisierbar");
        zs_.next_in = const_cast<Bytef*>(d);
        zs_.avail_in = static_cast<uInt>(std::min<size_t>(n, 0xFFFFFFFFu));
        rest_ = n - zs_.avail_in;
        next_ = d + zs_.avail_in;
    }
    ~GzipSource() override { inflateEnd(&zs_); }
    bool read(uint8_t* out, size_t n) override {
        zs_.next_out = out;
        zs_.avail_out = static_cast<uInt>(n);
        while (zs_.avail_out > 0) {
            if (done_) return false;
            if (zs_.avail_in == 0 && rest_ > 0) {
                zs_.next_in = const_cast<Bytef*>(next_);
                zs_.avail_in = static_cast<uInt>(std::min<size_t>(rest_, 0xFFFFFFFFu));
                next_ += zs_.avail_in;
                rest_ -= zs_.avail_in;
            }
            const int rc = inflate(&zs_, Z_NO_FLUSH);
            if (rc == Z_STREAM_END) {
                // weiteres gzip-Glied (zusammengehängte Dateien)?
                if (zs_.avail_in > 0 || rest_ > 0) {
                    if (inflateReset(&zs_) != Z_OK) corrupt("gzip-Glied");
                    continue;
                }
                done_ = true;
                continue;
            }
            if (rc == Z_BUF_ERROR && zs_.avail_in == 0 && rest_ == 0) return false;
            if (rc != Z_OK) corrupt("gzip-Daten fehlerhaft");
        }
        return true;
    }
private:
    z_stream zs_{};
    const uint8_t* next_ = nullptr;
    size_t rest_ = 0;
    bool done_ = false;
};

uint64_t tar_number(const uint8_t* f, size_t len, const std::string& what) {
    if (f[0] & 0x80) {  // GNU base-256
        uint64_t v = f[0] & 0x3F;
        for (size_t i = 1; i < len; ++i) {
            if (v >> 55) corrupt("Zahl zu groß: " + what);
            v = (v << 8) | f[i];
        }
        return v;
    }
    uint64_t v = 0;
    size_t i = 0;
    while (i < len && (f[i] == ' ' || f[i] == 0)) ++i;
    for (; i < len && f[i] >= '0' && f[i] <= '7'; ++i) {
        if (v >> 60) corrupt("Zahl zu groß: " + what);
        v = v * 8 + (f[i] - '0');
    }
    return v;
}

std::string tar_text(const uint8_t* f, size_t len) {
    size_t n = 0;
    while (n < len && f[n]) ++n;
    return std::string(reinterpret_cast<const char*>(f), n);
}

bool tar_checksum_ok(const uint8_t* h) {
    uint64_t sum = 0;
    for (size_t i = 0; i < 512; ++i) sum += (i >= 148 && i < 156) ? ' ' : h[i];
    return sum == tar_number(h + 148, 8, "Prüfsumme");
}

void read_data(Source& src, uint64_t size, std::string& out, const std::string& what) {
    if (size > (1u << 20)) unsupported("Kopfdaten zu groß: " + what);
    out.assign(static_cast<size_t>(size), '\0');
    if (size && !src.read(reinterpret_cast<uint8_t*>(&out[0]), static_cast<size_t>(size))) corrupt("abgeschnitten: " + what);
    const uint64_t pad = (512 - size % 512) % 512;
    uint8_t skip[512];
    if (pad && !src.read(skip, static_cast<size_t>(pad))) corrupt("abgeschnitten: " + what);
    while (!out.empty() && out.back() == '\0') out.pop_back();
}

void extract_tar(Source& src, Writer& w) {
    uint8_t h[512];
    std::string longName, longLink, paxPath, paxLink;
    bool paxSize = false;
    uint64_t paxSizeValue = 0;
    int zeroBlocks = 0;
    for (;;) {
        if (!src.read(h, 512)) {
            if (zeroBlocks > 0) return;  // ein Nullblock genügt, wenn die Daten danach enden
            corrupt("TAR-Ende fehlt");
        }
        if (std::all_of(h, h + 512, [](uint8_t c) { return c == 0; })) {
            if (++zeroBlocks == 2) return;
            continue;
        }
        zeroBlocks = 0;
        if (!tar_checksum_ok(h)) corrupt("TAR-Kopf (Prüfsumme)");
        const char type = static_cast<char>(h[156]);
        uint64_t size = tar_number(h + 124, 12, "Größe");
        if (type == 'x' || type == 'g') {  // pax: "len key=value\n"
            std::string pax;
            read_data(src, size, pax, "pax");
            if (type == 'g') continue;
            size_t p = 0;
            while (p < pax.size()) {
                const size_t sp = pax.find(' ', p);
                if (sp == std::string::npos) break;
                const size_t len = static_cast<size_t>(std::strtoull(pax.c_str() + p, nullptr, 10));
                if (len == 0 || p + len > pax.size() + 1) corrupt("pax-Eintrag");
                const std::string rec = pax.substr(sp + 1, p + len - sp - 2);
                const size_t eq = rec.find('=');
                if (eq != std::string::npos) {
                    const std::string k = rec.substr(0, eq), v = rec.substr(eq + 1);
                    if (k == "path") paxPath = v;
                    else if (k == "linkpath") paxLink = v;
                    else if (k == "size") paxSize = true, paxSizeValue = std::strtoull(v.c_str(), nullptr, 10);
                }
                p += len;
            }
            continue;
        }
        if (type == 'L') { read_data(src, size, longName, "langer Name"); continue; }
        if (type == 'K') { read_data(src, size, longLink, "langes Linkziel"); continue; }
        if (paxSize) size = paxSizeValue;
        std::string name = tar_text(h, 100);
        if (std::memcmp(h + 257, "ustar", 5) == 0) {
            const std::string prefix = tar_text(h + 345, 155);
            if (!prefix.empty()) name = prefix + "/" + name;
        }
        if (!longName.empty()) name = longName;
        if (!paxPath.empty()) name = paxPath;
        std::string linkTarget = tar_text(h + 157, 100);
        if (!longLink.empty()) linkTarget = longLink;
        if (!paxLink.empty()) linkTarget = paxLink;
        longName.clear(), longLink.clear(), paxPath.clear(), paxLink.clear();
        paxSize = false;
        const unsigned mode = static_cast<unsigned>(tar_number(h + 100, 8, "Rechte") & 0777);
        const std::string rel = safe_relative(name);
        const bool skip = rel.empty() || rel.rfind("__MACOSX", 0) == 0 || !w.wanted(rel);
        if (type == '5') {
            if (!skip) w.folder(rel, mode);
            if (size) { std::string ignore; read_data(src, size, ignore, "Ordnerdaten"); }
            continue;
        }
        if (type == '2') {
            if (!skip) w.link(rel, linkTarget);
            continue;
        }
        if (type != '0' && type != '\0' && type != '7') {
            if (type == '1') unsupported("harter Link", name);
            unsupported(std::string("Eintragstyp '") + type + "'", name);
        }
        fs::path target;
        std::ofstream out;
        if (!skip) out = w.open(rel, target);
        std::vector<uint8_t> buf(kChunk);
        uint64_t left = size;
        while (left > 0) {
            const size_t n = static_cast<size_t>(std::min<uint64_t>(left, buf.size()));
            if (!src.read(buf.data(), n)) corrupt("Daten abgeschnitten", name);
            if (!skip) {
                w.count_bytes(n, rel);
                out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(n));
            }
            left -= n;
        }
        const uint64_t pad = (512 - size % 512) % 512;
        if (pad && !src.read(buf.data(), static_cast<size_t>(pad))) corrupt("Daten abgeschnitten", name);
        if (!skip) {
            out.close();
            if (!out) io_error(std::make_error_code(std::errc::io_error), target);
            w.finish_file(target, mode);
        }
    }
}

bool looks_like_tar(const uint8_t* d, size_t n) { return n >= 512 && tar_checksum_ok(d); }

}  // namespace

std::string safe_relative(const std::string& name) {
    std::string n = name;
    std::replace(n.begin(), n.end(), '\\', '/');
    auto unsafe = [&](const char* why) -> std::string {
        throw Error(err::ArchiveUnsafePath, std::string("Unsicherer Pfad im Archiv: ") + why,
                    json::object({{"entry", json::quote(name)}}));
    };
    if (!n.empty() && n[0] == '/') unsafe("absolut");
    if (n.size() >= 2 && n[1] == ':') unsafe("Laufwerksangabe");
    std::string out;
    size_t start = 0;
    while (start <= n.size()) {
        const size_t slash = n.find('/', start);
        const std::string part = n.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part == "..") unsafe("..");
        if (!part.empty() && part != ".") {
            for (unsigned char c : part) {
                if (c < 0x20 || c == 0x7F) unsafe("Steuerzeichen");
#if defined(_WIN32)
                if (std::strchr(":*?\"<>|", c)) unsafe("unter Windows ungültiges Zeichen");
#endif
            }
            if (!out.empty()) out += '/';
            out += part;
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return out;
}

Result extract(const uint8_t* data, size_t size, const fs::path& dest, const Options& options) {
    if (!data || size < 4) unsupported("leer oder zu kurz");
    Writer w(dest, options);
    if (data[0] == 'P' && data[1] == 'K' && (data[2] == 3 || data[2] == 5) && (data[3] == 4 || data[3] == 6)) {
        extract_zip(data, size, w);
        w.result.format = "zip";
    } else if (data[0] == 0x1F && data[1] == 0x8B) {
        GzipSource src(data, size);
        extract_tar(src, w);
        w.result.format = "tar.gz";
    } else if (looks_like_tar(data, size)) {
        MemorySource src(data, size);
        extract_tar(src, w);
        w.result.format = "tar";
    } else {
        unsupported("Format nicht erkannt (ZIP, TAR oder TAR.GZ erwartet)");
    }
    return w.result;
}

}  // namespace gfm::archive
