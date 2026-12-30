// gFM Core – Workflow Engine: Ablage, Versionen, Freigabe, Import und Export (siehe workflow.h)
//
// Entwurf und Freigabe liegen getrennt im selben Datensatz: Eine Änderung stört die laufende Fassung nicht, und nichts läuft,
// was niemand freigegeben hat. Die Freigabe hält Prüfsumme und erlaubte Wirkungen fest.
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <thread>

#if defined(_WIN32)
#include "util/win.h"
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include "workflow/workflow.h"

namespace gfm::wf {

namespace fs = std::filesystem;
using T = Value::Type;

// ---- Datensatz ------------------------------------------------------------------------------------------------------
const Value& Record::current() const {
    static const Value kNull;
    if (has_draft()) return draft;
    const Value* d = released.get("definition");
    return d ? *d : kNull;
}

std::string record_text(const Record& r) {
    Value v = object();
    put(v, "format", str("gfm-workflow-record"));
    put(v, "id", str(r.id));
    put(v, "name", str(r.name));
    put(v, "origin", str(r.origin));
    put(v, "revision", num(r.revision));
    put(v, "created", str(r.created));
    put(v, "modified", str(r.modified));
    put(v, "draft", r.draft);
    put(v, "released", r.released);
    return json::serialize(v);
}

Record record_from(const std::string& text) {
    Value v;
    try {
        v = json::parse(text);
    } catch (const Error& e) {
        throw Error(err::WorkflowStorage, std::string("Gespeicherter Workflow ist kein gültiges JSON: ") + e.what());
    }
    if (text_of(&v, "format") != "gfm-workflow-record" || text_of(&v, "id").empty() || text_of(&v, "name").empty())
        throw Error(err::WorkflowStorage, "Gespeicherter Workflow hat kein bekanntes Format");
    Record r;
    r.id = text_of(&v, "id");
    r.name = text_of(&v, "name");
    r.origin = text_of(&v, "origin");
    if (r.origin != "own" && r.origin != "ai") r.origin = "imported";  // Unbekanntes wie Fremdes behandeln
    r.revision = v.get("revision") ? v.get("revision")->integer(0) : 0;
    r.created = text_of(&v, "created");
    r.modified = text_of(&v, "modified");
    if (const Value* d = v.get("draft")) r.draft = *d;
    if (const Value* d = v.get("released")) r.released = *d;
    return r;
}

// ---- Ablagen --------------------------------------------------------------------------------------------------------
namespace {
[[noreturn]] void conflict(const Record* now) {
    throw Error(err::WorkflowConflict, "Der Workflow wurde inzwischen geändert: neu laden und die Änderung wiederholen",
                json::object({{"revision", std::to_string(now ? now->revision : 0)}}));
}
void check_revision(const Record* now, long long expected) {
    if ((now ? now->revision : 0) != expected) conflict(now);
}

fs::path path_of(const std::string& utf8) { return fs::u8path(utf8); }

class FolderLock {  // Sperre je Ordner, gilt zwischen Prozessen (FileMaker Pro, Server, zweite Kopie)
public:
    explicit FolderLock(const fs::path& folder) {
        std::error_code ec;
        fs::create_directories(folder, ec);
        const fs::path file = folder / ".lock";
#if defined(_WIN32)
        for (int i = 0; i < 100; ++i) {
            handle_ = CreateFileW(file.wstring().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
            if (handle_ != INVALID_HANDLE_VALUE) return;
            if (GetLastError() != ERROR_SHARING_VIOLATION) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
#else
        fd_ = ::open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        for (int i = 0; fd_ >= 0 && i < 100; ++i) {
            if (::flock(fd_, LOCK_EX | LOCK_NB) == 0) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        if (fd_ >= 0) ::close(fd_);
#endif
        throw Error(err::WorkflowStorage, "Die Ablage ist nicht beschreibbar oder gesperrt: " + folder.u8string());
    }
    ~FolderLock() {
#if defined(_WIN32)
        CloseHandle(handle_);
#else
        ::close(fd_);
#endif
    }
    FolderLock(const FolderLock&) = delete;
    FolderLock& operator=(const FolderLock&) = delete;

private:
#if defined(_WIN32)
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
};

bool read_text(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return !in.bad();
}

void write_text(const fs::path& target, const std::string& text) {
    fs::path tmp = target;
    tmp += "." + new_id().substr(0, 8) + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.flush();
        if (!out) {
            std::error_code ec;
            out.close();
            fs::remove(tmp, ec);
            throw Error(err::WorkflowStorage, "Die Ablage ist nicht beschreibbar: " + target.u8string());
        }
    }
    std::error_code ec;
    fs::rename(tmp, target, ec);
    if (ec) {  // Windows ersetzt mit rename nicht in jedem Fall eine vorhandene Datei
        fs::remove(target, ec);
        fs::rename(tmp, target, ec);
    }
    if (ec) {
        std::error_code ignore;
        fs::remove(tmp, ignore);
        throw Error(err::WorkflowStorage, "Der Workflow ließ sich nicht speichern: " + target.u8string());
    }
}
}  // namespace

std::vector<Record> MemoryStore::list() {
    const std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Record> out;
    for (const auto& i : items_) out.push_back(i.second);
    return out;
}
void MemoryStore::save(const Record& r, long long expected) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = items_.find(r.id);
    check_revision(it == items_.end() ? nullptr : &it->second, expected);
    items_[r.id] = r;
}
void MemoryStore::remove(const std::string& id, long long expected) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = items_.find(id);
    check_revision(it == items_.end() ? nullptr : &it->second, expected);
    items_.erase(it);
}

// Gelesene Datensätze bleiben im Speicher, solange Zeit und Größe der Datei gleich sind: Eine Formel, die einen Workflow für
// tausend Datensätze aufruft, soll nicht tausendmal die ganze Ablage lesen.
namespace {
struct Cached {
    fs::file_time_type time;
    std::uintmax_t size = 0;
    std::shared_ptr<const Record> record;  // leer: unlesbar
};
std::mutex gCacheMutex;
std::map<std::string, Cached> gCache;

std::shared_ptr<const Record> read_cached(const fs::directory_entry& e) {
    std::error_code ec;
    const auto time = e.last_write_time(ec);
    const auto size = ec ? 0 : e.file_size(ec);
    const std::string key = e.path().u8string();
    if (!ec) {
        const std::lock_guard<std::mutex> lock(gCacheMutex);
        const auto it = gCache.find(key);
        if (it != gCache.end() && it->second.time == time && it->second.size == size) return it->second.record;
    }
    std::string text;
    std::shared_ptr<const Record> r;
    if (!read_text(e.path(), text)) return r;
    try {
        r = std::make_shared<const Record>(record_from(text));
    } catch (const Error&) {  // eine beschädigte Datei sperrt nicht die ganze Ablage
    }
    if (!ec && text.size() == size) {
        const std::lock_guard<std::mutex> lock(gCacheMutex);
        if (gCache.size() > 5000) gCache.clear();
        gCache[key] = {time, size, r};
    }
    return r;
}
void forget(const fs::path& p) {
    const std::lock_guard<std::mutex> lock(gCacheMutex);
    gCache.erase(p.u8string());
}
}  // namespace

std::vector<Record> FolderStore::list() {
    std::vector<Record> out;
    std::error_code ec;
    for (fs::directory_iterator it(path_of(folder_), ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".json") continue;
        const auto r = read_cached(*it);
        if (r && it->path().stem().u8string() == r->id) out.push_back(*r);  // kopierte Dateien mit fremdem Namen zählen nicht
    }
    std::sort(out.begin(), out.end(), [](const Record& a, const Record& b) { return a.name == b.name ? a.id < b.id : a.name < b.name; });
    return out;
}
void FolderStore::save(const Record& r, long long expected) {
    const fs::path folder = path_of(folder_), file = folder / path_of(r.id + ".json");
    const FolderLock lock(folder);
    std::string text;
    Record now;
    const bool exists = read_text(file, text);
    if (exists) now = record_from(text);
    check_revision(exists ? &now : nullptr, expected);
    write_text(file, record_text(r));
    forget(file);
}
void FolderStore::remove(const std::string& id, long long expected) {
    const fs::path folder = path_of(folder_), file = folder / path_of(id + ".json");
    const FolderLock lock(folder);
    std::string text;
    if (!read_text(file, text)) conflict(nullptr);
    const Record now = record_from(text);
    check_revision(&now, expected);
    std::error_code ec;
    forget(file);
    if (!fs::remove(file, ec) || ec) throw Error(err::WorkflowStorage, "Der Workflow ließ sich nicht löschen: " + file.u8string());
}

// ---- Registry -------------------------------------------------------------------------------------------------------
namespace {
bool is_tool_name(const std::string& key, const std::string& name) {  // "Custom-PDF-Archive"; ein Workflow-Name hat keinen Bindestrich
    return key.find('-') != std::string::npos && utf::to_lower_ascii(tool_name(name)) == utf::to_lower_ascii(key);
}
bool matches(const Record& r, const std::string& key) {
    return r.id == key || utf::to_lower_ascii(r.name) == utf::to_lower_ascii(key) || is_tool_name(key, r.name);
}

Value summary(const Record& r, const std::string& scope) {
    const Value& d = r.current();
    Value v = object();
    put(v, "name", str(r.name));
    put(v, "id", str(r.id));
    put(v, "scope", str(scope));
    put(v, "origin", str(r.origin));
    put(v, "title", str(text_of(&d, "title")));
    put(v, "description", str(text_of(&d, "description")));
    put(v, "version", str(text_of(&d, "version")));
    put(v, "status", str(r.has_release() ? (r.has_draft() ? "changed" : "released") : "draft"));
    if (r.has_release()) {
        const Value* def = r.released.get("definition");
        put(v, "releasedVersion", str(text_of(def, "version")));
        if (const Value* g = r.released.get("grants")) put(v, "grants", *g);
    }
    for (const char* k : {"categories", "tags"})
        if (const Value* x = d.get(k)) put(v, k, *x);
    put(v, "revision", num(r.revision));
    put(v, "created", str(r.created));
    put(v, "modified", str(r.modified));
    return v;
}

void collect_workflows(const Value& list, std::vector<std::string>& out) {
    if (!list.is(T::Array)) return;
    for (const auto& st : list.items) {
        for (const char* k : {"call", "release"})
            if (const Value* c = st.get(k); c && text_of(c, "provider") == "workflow") out.push_back(text_of(c, "function"));
        for (const char* k : {"then", "else", "steps"})
            if (const Value* b = st.get(k)) collect_workflows(*b, out);
    }
}
}  // namespace

std::vector<std::string> nested_names(const Value& def) {
    std::vector<std::string> out;
    for (const char* k : {"steps", "cleanup"})
        if (const Value* l = def.get(k)) collect_workflows(*l, out);
    return out;
}

std::vector<Reached> reach(const Value& def, const Resolver& resolver) {
    std::vector<Reached> out(1);
    out[0].name = text_of(&def, "name");
    out[0].workflow.definition = def;
    std::set<std::string> seen;
    for (size_t i = 0; i < out.size() && out.size() < 200; ++i)
        for (const auto& n : nested_names(Value(out[i].workflow.definition))) {
            if (!seen.insert(utf::to_lower_ascii(n)).second) continue;
            Reached r;
            r.name = n;
            r.released = resolver && resolver(n, r.workflow);
            out.push_back(std::move(r));
        }
    return out;
}

Store& Registry::store(const std::string& scope) {
    for (Store* s : stores_)
        if (s->scope() == scope) return *s;
    std::string known;
    for (Store* s : stores_) known += (known.empty() ? "" : ", ") + s->scope();
    throw Error(err::InvalidParameter, "Die Ablage „" + scope + "“ steht hier nicht zur Verfügung (vorhanden: " + known + ")");
}

void Registry::check_name(const std::string& name) const {
    if (!is_function_name(name)) throw Error(err::WorkflowInvalid, "Der Name „" + name + "“ ist ungültig: Namensraum, Punkt, Funktion, z. B. Custom.PDF.Archive");
    const std::string ns = utf::to_lower_ascii(namespace_of(name));
    if (std::none_of(policy_.namespaces.begin(), policy_.namespaces.end(), [&](const std::string& n) { return utf::to_lower_ascii(n) == ns; }))
        throw Error(err::WorkflowInvalid, "Der Namensraum „" + namespace_of(name) + "“ ist nicht freigegeben; zulässig ist z. B. " +
                                              (policy_.namespaces.empty() ? std::string("keiner") : policy_.namespaces.front()));
}

bool Registry::find(const std::string& key, const std::string& scope, Found& out) {
    if (key.empty()) return false;
    if (!scope.empty()) (void)store(scope);  // unbekannte Ablage melden statt „nicht gefunden“
    for (Store* s : stores_) {
        if (!scope.empty() && s->scope() != scope) continue;
        for (auto& r : s->list())
            if (matches(r, key)) {
                out = {s, std::move(r)};
                return true;
            }
    }
    return false;
}

Found Registry::require(const std::string& key, const std::string& scope) {
    Found f;
    if (!find(key, scope, f)) throw Error(err::WorkflowNotFound, "Der Workflow „" + key + "“ ist nicht gespeichert" + (scope.empty() ? "" : " (Ablage " + scope + ")"));
    return f;
}

bool Registry::resolve(const std::string& key, Resolved& out) {
    // Ein Entwurf in einer vorrangigen Ablage verdeckt die freigegebene Fassung einer anderen nicht
    for (Store* s : stores_)
        for (auto& r : s->list()) {
            if (!matches(r, key) || !r.has_release()) continue;
            const Value* def = r.released.get("definition");
            const Value* grants = r.released.get("grants");
            const std::string sha = text_of(&r.released, "sha256");
            if (!def || sha.empty() || definition_hash(*def) != sha)
                throw Error(err::WorkflowNotReleased, "Die freigegebene Fassung von „" + r.name + "“ wurde nach der Freigabe verändert: neu prüfen und freigeben");
            if (utf::to_lower_ascii(text_of(def, "name")) != utf::to_lower_ascii(r.name))
                throw Error(err::WorkflowNotReleased, "Name und freigegebene Fassung von „" + r.name + "“ passen nicht zusammen");
            out.definition = *def;
            out.id = r.id;
            out.name = r.name;
            out.scope = s->scope();
            out.sha256 = sha;
            out.grants = grants ? effects_from(*grants, "grants") : 0;
            return true;
        }
    return false;
}

// Von einer KI erzeugt laut Definition. Die Kennzeichnung gilt auf jedem Weg in die Ablage, nicht nur beim Import.
static bool is_generated(const Value& definition) {
    const Value* agent = definition.get("agent");
    return agent && !text_of(agent, "generatedBy").empty();
}

Record Registry::add(Value definition, const std::string& scope, const std::string& origin) {
    definition = normalize(std::move(definition));
    const std::string name = text_of(&definition, "name"), id = text_of(&definition, "id");
    check_name(name);
    Store& s = store(scope);
    // Eine ID, die wie der Werkzeugname eines anderen Workflows lautet, würde dessen Aufrufe auf sich ziehen
    for (Store* other : stores_)
        for (const auto& r : other->list())
            if (r.id != id && (is_tool_name(id, r.name) || is_tool_name(r.id, name)))
                throw Error(err::WorkflowExists, "Die ID „" + id + "“ ist mit dem Werkzeugnamen von „" + r.name + "“ verwechselbar", json::object({{"id", json::quote(r.id)}}));
    for (const auto& r : s.list()) {
        if (utf::to_lower_ascii(r.name) == utf::to_lower_ascii(name))
            throw Error(err::WorkflowExists, "„" + name + "“ ist in der Ablage " + scope + " schon vorhanden: Workflow.Update verwenden", json::object({{"id", json::quote(r.id)}}));
        if (r.id == id) throw Error(err::WorkflowExists, "Die Workflow-ID ist schon vergeben an „" + r.name + "“", json::object({{"id", json::quote(r.id)}}));
    }
    Record r;
    r.id = id;
    r.name = name;
    r.origin = origin == "own" && is_generated(definition) ? "ai" : origin;
    r.revision = 1;
    r.created = r.modified = now_;
    r.draft = std::move(definition);
    s.save(r, 0);
    return r;
}

Record Registry::update(const Found& f, Value definition, long long expected, bool force, const std::string& origin) {
    if (expected > 0 && expected != f.record.revision) conflict(&f.record);
    if (text_of(&definition, "id").empty()) put(definition, "id", str(f.record.id));
    definition = normalize(std::move(definition));
    if (text_of(&definition, "id") != f.record.id)
        throw Error(err::WorkflowConflict, "Die Definition gehört zu einem anderen Workflow (ID " + text_of(&definition, "id") + ")");
    const std::string name = text_of(&definition, "name");
    check_name(name);
    if (utf::to_lower_ascii(name) != utf::to_lower_ascii(f.record.name))
        for (const auto& r : f.store->list())
            if (r.id != f.record.id && utf::to_lower_ascii(r.name) == utf::to_lower_ascii(name)) throw Error(err::WorkflowExists, "„" + name + "“ ist schon vergeben");
    // Nur gegen die Freigabe: Entwürfe darf man beliebig oft unter derselben Version speichern
    if (const Value* live = f.record.released.get("definition"); live && !force && definition_hash(*live) != definition_hash(definition)) {
        const std::string have = text_of(live, "version"), want = text_of(&definition, "version");
        if (compare_versions(want, have) <= 0)
            throw Error(err::WorkflowConflict, "Version " + (want.empty() ? "(leer)" : want) + " ist nicht höher als die freigegebene " + have + " (Version erhöhen oder force angeben)",
                        json::object({{"released", json::quote(have)}, {"version", json::quote(want)}}));
    }
    Record r = f.record;
    const long long before = r.revision;
    r.revision = before + 1;
    r.modified = now_;
    if (!origin.empty()) r.origin = origin;
    if (r.origin == "own" && is_generated(definition)) r.origin = "ai";
    r.draft = std::move(definition);
    // Ein neuer Name gilt erst mit der Freigabe; bis dahin läuft die freigegebene Fassung unter dem alten Namen
    if (!r.has_release()) r.name = name;
    f.store->save(r, before);
    return r;
}

Record Registry::release(const Found& f, unsigned grants, const std::string& confirm, const CoreInfo& core) {
    Record r = f.record;
    const Value def = r.current();
    if (!def.is(T::Object)) throw Error(err::WorkflowNotFound, "Es gibt keinen Entwurf zum Freigeben");
    const std::string name = text_of(&def, "name"), sha = definition_hash(def);
    const Validation v = validate(def, policy_, core);
    require_valid(v, name);
    if (r.origin == "own" && is_generated(def)) r.origin = "ai";  // gespeichert mit 0.20.0
    if (r.origin != "own" && confirm != sha)
        throw Error(err::WorkflowNotReleased,
                    "Dieser Workflow stammt nicht von hier (" + r.origin + "). Zuerst mit Workflow.Preview ansehen und dessen sha256 als Bestätigung angeben",
                    json::object({{"origin", json::quote(r.origin)}, {"sha256", json::quote(sha)}, {"effects", json::serialize(effects_value(v.effects))}}));
    if (!confirm.empty() && confirm != sha) throw Error(err::WorkflowConflict, "Der Entwurf wurde seit der Vorschau geändert", json::object({{"sha256", json::quote(sha)}}));
    if (const unsigned over = grants & ~policy_.effects)
        throw Error(err::WorkflowPermission, "workflow-policy.json erlaubt diese Wirkung nicht", json::object({{"blocked", json::serialize(effects_value(over))}}));
    // Lesen ist immer erlaubt, solange die Richtlinie es nicht sperrt; alles andere nennt die Freigabe ausdrücklich
    if (const unsigned missing = v.effects & ~(grants | (policy_.effects & kRead))) {
        std::string list;
        for (const auto& n : effect_names(missing)) list += (list.empty() ? "" : ", ") + n;
        throw Error(err::WorkflowPermission, "Die Freigabe von „" + name + "“ muss diese Wirkung ausdrücklich erlauben: " + list,
                    json::object({{"missing", json::serialize(effects_value(missing))}, {"effects", json::serialize(effects_value(v.effects))}}));
    }
    for (const auto& x : f.store->list())
        if (x.id != r.id && utf::to_lower_ascii(x.name) == utf::to_lower_ascii(name)) throw Error(err::WorkflowExists, "„" + name + "“ ist schon vergeben");
    Value rel = object();
    put(rel, "definition", def);
    put(rel, "sha256", str(sha));
    put(rel, "grants", effects_value(v.effects));  // nicht mehr als nötig
    put(rel, "at", str(now_));
    put(rel, "by", str(user_));
    const long long before = r.revision;
    r.name = name;
    r.released = std::move(rel);
    r.draft = Value{};
    r.revision = before + 1;
    r.modified = now_;
    f.store->save(r, before);
    return r;
}

Record Registry::revoke(const Found& f) {
    Record r = f.record;
    if (!r.has_release()) throw Error(err::WorkflowNotReleased, "„" + r.name + "“ ist nicht freigegeben");
    if (!r.has_draft()) r.draft = *r.released.get("definition");
    r.released = Value{};
    const long long before = r.revision++;
    r.modified = now_;
    f.store->save(r, before);
    return r;
}

void Registry::remove(const Found& f, long long expected) {
    if (expected > 0 && expected != f.record.revision) conflict(&f.record);
    f.store->remove(f.record.id, f.record.revision);
}

Value Registry::import(const Value& document, const std::string& scope, const std::string& onConflict, const CoreInfo& core) {
    if (onConflict != "fail" && onConflict != "skip" && onConflict != "replace" && onConflict != "rename")
        throw Error(err::InvalidParameter, "onConflict ist fail, skip, replace oder rename");
    std::vector<Value> list;
    const std::string format = text_of(&document, "format");
    if (format == kLibraryFormat) {
        const std::string sv = text_of(&document, "schemaVersion");
        if (!sv.empty() && sv.substr(0, sv.find('.')) != "1") throw Error(err::WorkflowSchema, "Bibliothek mit Schemaversion " + sv + " ist neuer als dieses Plugin");
        const Value* w = document.get("workflows");
        if (!w || !w->is(T::Array)) throw Error(err::WorkflowSchema, "Die Bibliothek enthält keine Liste workflows");
        list = w->items;
    } else if (format == kFormat || (format.empty() && document.get("steps"))) {
        list.push_back(document);
    } else {
        throw Error(err::WorkflowSchema, "Kein Workflow und keine Workflow-Bibliothek (format fehlt oder ist unbekannt)");
    }
    Store& s = store(scope);
    // Erst alles prüfen, dann schreiben: Eine Bibliothek mit einem Fehler verändert die Ablage nicht
    struct Job {
        Value def;
        Record existing;
        bool found = false;
        std::string action, from;
        Validation check;
    };
    std::vector<Job> jobs;
    const auto stored = s.list();
    std::set<std::string> names, ids;
    for (const auto& r : stored) names.insert(utf::to_lower_ascii(r.name)), ids.insert(r.id);
    std::set<std::string> seen;
    for (auto& d : list) {
        Job j;
        j.def = normalize(std::move(d));
        const std::string name = text_of(&j.def, "name"), id = text_of(&j.def, "id");
        check_name(name);
        if (!seen.insert(utf::to_lower_ascii(name)).second || !seen.insert("#" + id).second) throw Error(err::WorkflowExists, "Die Bibliothek enthält „" + name + "“ doppelt");
        for (const auto& r : stored)
            if (r.id == id || (!j.found && utf::to_lower_ascii(r.name) == utf::to_lower_ascii(name))) j.existing = r, j.found = true;
        if (!j.found) j.action = "added";
        else if (definition_hash(j.existing.current()) == definition_hash(j.def)) j.action = "unchanged";
        else if (onConflict == "skip") j.action = "skipped";
        else if (onConflict == "replace") {
            j.action = "replaced";
            put(j.def, "id", str(j.existing.id));  // gleicher Name, andere ID: die vorhandene bleibt
        } else if (onConflict == "rename") {
            j.action = "renamed";
            j.from = name;
            std::string free;
            for (int n = 2; free.empty() || names.count(utf::to_lower_ascii(free)); ++n) free = name + std::to_string(n);
            put(j.def, "name", str(free));
            put(j.def, "id", str(new_id()));
        } else {
            throw Error(err::WorkflowExists, "„" + name + "“ ist in der Ablage " + scope + " schon mit anderem Inhalt vorhanden (onConflict: skip, replace oder rename)",
                        json::object({{"id", json::quote(j.existing.id)}, {"version", json::quote(text_of(&j.existing.current(), "version"))}, {"importedVersion", json::quote(text_of(&j.def, "version"))}}));
        }
        names.insert(utf::to_lower_ascii(text_of(&j.def, "name")));
        j.check = validate(j.def, policy_, core);
        jobs.push_back(std::move(j));
    }
    Value out = array();
    for (auto& j : jobs) {
        const std::string origin = is_generated(j.def) ? "ai" : "imported";
        Value v = object();
        put(v, "name", str(text_of(&j.def, "name")));
        put(v, "action", str(j.action));
        if (!j.from.empty()) put(v, "originalName", str(j.from));
        put(v, "version", str(text_of(&j.def, "version")));
        Record r = j.existing;
        if (j.action == "added" || j.action == "renamed") r = add(j.def, scope, origin);
        else if (j.action == "replaced") r = update({&s, j.existing}, j.def, 0, true, origin);
        put(v, "id", str(r.id));
        put(v, "status", str(r.has_release() ? (r.has_draft() ? "changed" : "released") : "draft"));
        const Value check = j.check.value();
        for (const auto& [k, x] : check.members) put(v, k, x);
        out.items.push_back(std::move(v));
    }
    return out;
}

Value Registry::library(const std::vector<Record>& records, const std::string& name) {
    Value v = object();
    put(v, "format", str(kLibraryFormat));
    put(v, "schemaVersion", str(kSchemaVersion));
    put(v, "name", str(name));
    put(v, "exported", str(now_));
    Value list = array();
    for (const auto& r : records) list.items.push_back(r.has_release() ? *r.released.get("definition") : r.draft);
    put(v, "workflows", std::move(list));
    return v;
}

Value Registry::list(const std::string& scope) {
    if (!scope.empty()) (void)store(scope);
    Value out = array();
    std::set<std::string> live;
    for (Store* s : stores_) {
        std::vector<std::string> here;
        for (const auto& r : s->list()) {
            const std::string n = utf::to_lower_ascii(r.name);
            const bool shadowed = r.has_release() && live.count(n);
            if (r.has_release()) here.push_back(n);
            if (!scope.empty() && s->scope() != scope) continue;
            Value v = summary(r, s->scope());
            if (shadowed) put(v, "shadowed", boolean(true));  // eine Ablage mit Vorrang hat denselben Namen
            out.items.push_back(std::move(v));
        }
        live.insert(here.begin(), here.end());
    }
    return out;
}

Value Registry::info(const Found& f, const CoreInfo& core) {
    const Record& r = f.record;
    Value v = summary(r, f.store->scope());
    const Value& d = r.current();
    if (r.has_release()) {
        Value rel = object();
        for (const char* k : {"at", "by", "sha256", "grants"})
            if (const Value* x = r.released.get(k)) put(rel, k, *x);
        const Value* def = r.released.get("definition");
        put(rel, "intact", boolean(def && definition_hash(*def) == text_of(&r.released, "sha256")));
        put(v, "release", std::move(rel));
    }
    for (const char* k : {"author", "parameters", "requires", "documentation", "agent"})
        if (const Value* x = d.get(k)) put(v, k, *x);
    if (const Value* x = d.get("return")) put(v, "returnType", str(text_of(x, "type").empty() ? "any" : text_of(x, "type")));
    put(v, "sha256", str(definition_hash(d)));
    const Value check = validate(d, policy_, core).value();
    for (const auto& [k, x] : check.members) put(v, k, x);
    return v;
}

Value Registry::used_by(const std::string& name) {
    const std::string n = utf::to_lower_ascii(name);
    Value out = array();
    for (Store* s : stores_)
        for (const auto& r : s->list()) {
            std::set<std::string> all;
            for (const Value* d : {&r.draft, r.released.get("definition")})
                if (d && d->is(T::Object))
                    for (const auto& x : nested_names(*d)) all.insert(utf::to_lower_ascii(x));
            if (!all.count(n)) continue;
            Value v = object();
            put(v, "name", str(r.name));
            put(v, "id", str(r.id));
            put(v, "scope", str(s->scope()));
            put(v, "released", boolean(r.has_release()));
            out.items.push_back(std::move(v));
        }
    return out;
}

}  // namespace gfm::wf
