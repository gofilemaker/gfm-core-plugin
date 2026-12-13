// gFM Core – Client für externe Engines (siehe engine_client.h)
#include "engine/engine_client.h"

#include <chrono>
#include <filesystem>

namespace gfm::engine {

using json::Value;
using Clock = std::chrono::steady_clock;

constexpr long long kHelloTimeoutMs = 15000;

// ---- JSON-Hilfen --------------------------------------------------------------------------------
Value object() {
    Value v;
    v.type = Value::Type::Object;
    return v;
}

Value string_value(const std::string& s) {
    Value v;
    v.type = Value::Type::String;
    v.s = s;
    return v;
}

Value number_value(long long n) {
    Value v;
    v.type = Value::Type::Number;
    v.n = static_cast<double>(n);
    v.s = std::to_string(n);
    return v;
}

void put(Value& o, const std::string& k, Value v) {
    for (auto& m : o.members)
        if (m.first == k) {
            m.second = std::move(v);
            return;
        }
    o.members.emplace_back(k, std::move(v));
}

Value parse_object(const std::string& text, const char* name, bool required) {
    if (text.empty()) {
        if (required) throw Error(err::MissingParameter, std::string(name) + " fehlt");
        return object();
    }
    Value v = json::parse(text);
    if (!v.is(Value::Type::Object))
        throw Error(err::InvalidParameter, std::string(name) + " muss ein JSON-Objekt sein");
    return v;
}

void merge(Value& req, const Value& opts) {
    for (const auto& [k, v] : opts.members)
        if (k != "id" && k != "op") put(req, k, v);
}

// ---- Client -------------------------------------------------------------------------------------
Client::Client(Spec spec) : spec_(std::move(spec)) {}

const err::Code& Client::map_code(const std::string& c) const {
    for (const err::Code* x : spec_.codes)
        if (c == x->code) return *x;
    return *spec_.internalError;
}

std::string Client::engine_path() const {
    const std::string d = plugin_engine_dir();
    if (d.empty()) return {};
#if defined(_WIN32)
    return d + "\\" + spec_.binary + ".exe";
#else
    return d + "/" + spec_.binary;
#endif
}

void Client::drain_stderr_locked() {
    if (!p_) return;
    const std::string e = p_->read_error(0, true);
    const std::string tag = spec_.binary + " ";
    size_t start = 0;
    while (start < e.size()) {
        size_t nl = e.find('\n', start);
        if (nl == std::string::npos) nl = e.size();
        std::string line = e.substr(start, nl - start);
        // Zeitstempel der Engine weglassen (das Protokoll hat einen eigenen)
        const size_t pos = line.find(tag);
        if (pos != std::string::npos) line = line.substr(pos);
        if (!line.empty()) write_log(line.find("error") != std::string::npos ? "warn" : "info", line);
        start = nl + 1;
    }
}

std::string Client::error_line(const std::string& id, const std::string& message) const {
    return json::object({{"id", json::quote(id)},
                         {"ok", "false"},
                         {"error", json::object({{"code", json::quote(spec_.engineError->code)}, {"message", json::quote(message)}})}});
}

// Liest alle vollständigen Antwortzeilen und verteilt sie. want: gesuchte id (oder leer).
bool Client::pump_locked(const std::string& want, Value* found) {
    std::string line;
    while (p_ && p_->read_line(line)) {
        if (line.empty() || line == "\r") continue;
        Value v;
        std::string id;
        try {
            v = json::parse(line);
            if (const Value* x = v.get("id")) id = x->text();
        } catch (const Error&) {
            write_log("warn", spec_.label + ": Antwort ist kein JSON");
            continue;
        }
        if (!want.empty() && id == want && found) {
            *found = std::move(v);
            return true;
        }
        auto a = async_.find(id);
        if (a != async_.end()) {
            schedule_script(a->second.file, a->second.script, line, 0, a->second.session);
            async_.erase(a);
            --asyncCount_;
            continue;
        }
        if (waiting_.count(id)) {
            stash_[id] = std::move(v);
            continue;
        }
        // unbekannte id (z. B. nach Zeitüberschreitung des Aufrufers): verwerfen
    }
    return false;
}

void Client::lost_locked(const std::string& why) {
    if (p_) {
        drain_stderr_locked();
        write_log("warn", spec_.label + " beendet (" + why + "), Exit-Code " + std::to_string(p_->exit_code()));
    }
    for (auto& [id, a] : async_)
        schedule_script(a.file, a.script, error_line(id, spec_.label + " unerwartet beendet"), 0, a.session);
    async_.clear();
    asyncCount_ = 0;
    p_.reset();
    hello_.clear();
}

void Client::ensure_started_locked(std::unique_lock<std::mutex>& l) {
    if (p_ && p_->running()) return;
    if (p_) lost_locked("Neustart");
    path_ = engine_path();
    std::error_code ec;
    if (path_.empty() || !std::filesystem::is_regular_file(std::filesystem::u8path(path_), ec))
        throw Error(*spec_.engineError, spec_.label + " fehlt im Plugin", json::object({{"path", json::quote(path_)}}));
    proc::StartOptions o;
    o.program = path_;
    const std::string cfg = config_dir_path();
    if (!cfg.empty()) o.args = {"--policy", cfg + "/" + spec_.policyFile};
    p_ = proc::Process::start(o);
    ++starts_;
    const std::string id = "h" + std::to_string(nextId_++);
    p_->write(json::object({{"id", json::quote(id)}, {"op", json::quote("hello")}}) + "\n");
    waiting_.insert(id);
    Value r;
    try {
        r = wait_for_locked(l, id, kHelloTimeoutMs);
    } catch (const Error& e) {
        lost_locked("kein hello");
        throw Error(*spec_.engineError, spec_.label + " startet nicht: " + e.what());
    }
    const Value* ok = r.get("ok");
    const Value* res = r.get("result");
    if (!ok || !ok->b || !res) {
        lost_locked("hello fehlgeschlagen");
        throw Error(*spec_.engineError, spec_.label + " antwortet nicht korrekt");
    }
    hello_ = json::serialize(*res);
    const Value* pol = res->get("policy");
    write_log("info", spec_.label + " gestartet: pid=" + std::to_string(p_->pid()) + " version=" +
                          (res->get("version") ? res->get("version")->text() : "?") + " policy=" +
                          (pol && pol->get("mode") ? pol->get("mode")->text() : "?"));
}

// Wartet (Sperre wird zwischendurch freigegeben) auf die Antwort mit dieser id.
Value Client::wait_for_locked(std::unique_lock<std::mutex>& l, const std::string& id, long long timeoutMs) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        auto s = stash_.find(id);
        if (s != stash_.end()) {
            Value v = std::move(s->second);
            stash_.erase(s);
            waiting_.erase(id);
            return v;
        }
        Value found;
        if (pump_locked(id, &found)) {
            waiting_.erase(id);
            drain_stderr_locked();
            return found;
        }
        drain_stderr_locked();
        if (!p_ || (!p_->running() && p_->available() == 0)) {
            waiting_.erase(id);
            lost_locked("während einer Anfrage");
            throw Error(*spec_.engineError, spec_.label + " unerwartet beendet");
        }
        if (Clock::now() >= deadline) {
            waiting_.erase(id);
            throw Error(*spec_.timeoutError, "Keine Antwort der " + spec_.label + " innerhalb der Wartezeit",
                        json::object({{"timeoutMs", json::number(timeoutMs)}}));
        }
        std::shared_ptr<proc::Process> p = p_;
        const uint64_t gen = p->generation();
        l.unlock();
        p->wait_change(gen, 100);
        l.lock();
    }
}

Value Client::call(Value req, long long timeoutMs) {
    std::unique_lock<std::mutex> l(m_);
    ensure_started_locked(l);
    const std::string id = "g" + std::to_string(nextId_++);
    put(req, "id", string_value(id));
    waiting_.insert(id);
    try {
        p_->write(json::serialize(req) + "\n");
    } catch (...) {
        waiting_.erase(id);
        throw;
    }
    return wait_for_locked(l, id, timeoutMs);
}

std::string Client::result_of(const Value& r) const {
    const Value* ok = r.get("ok");
    if (ok && ok->is(Value::Type::Bool) && ok->b) {
        const Value* res = r.get("result");
        return res ? json::serialize(*res) : "{}";
    }
    const Value* e = r.get("error");
    const std::string code = e && e->get("code") ? e->get("code")->text() : std::string(spec_.internalError->code);
    const std::string msg = e && e->get("message") ? e->get("message")->text() : "Fehler der " + spec_.label;
    const Value* d = e ? e->get("detail") : nullptr;
    throw Error(map_code(code), msg, d && d->is(Value::Type::Object) ? json::serialize(*d) : std::string());
}

std::string Client::run(const std::string& op, Value req, long long timeoutMs) {
    put(req, "op", string_value(op));
    return result_of(call(std::move(req), timeoutMs));
}

std::string Client::start_async(Value req, const std::string& file, const std::string& script, fmx::ptrtype session) {
    std::unique_lock<std::mutex> l(m_);
    ensure_started_locked(l);
    const std::string id = "a" + std::to_string(nextId_++);
    put(req, "id", string_value(id));
    async_[id] = Async{file, script, session};
    ++asyncCount_;
    try {
        p_->write(json::serialize(req) + "\n");
    } catch (...) {
        async_.erase(id);
        --asyncCount_;
        throw;
    }
    return id;
}

bool Client::running() {
    std::lock_guard<std::mutex> l(m_);
    return p_ && p_->running();
}

std::string Client::status_json() {
    std::lock_guard<std::mutex> l(m_);
    const bool run = p_ && p_->running();
    return json::object({{"running", json::boolean(run)},
                         {"pid", run ? json::number(p_->pid()) : "null"},
                         {"path", json::quote(path_.empty() ? engine_path() : path_)},
                         {"starts", json::number(starts_)},
                         {"pendingAsync", json::number(static_cast<long long>(async_.size()))},
                         {"hello", run && !hello_.empty() ? hello_ : "null"}});
}

void Client::on_idle() {
    if (asyncCount_.load() == 0) return;
    std::unique_lock<std::mutex> l(m_, std::try_to_lock);
    if (!l.owns_lock() || !p_) return;
    pump_locked("", nullptr);
    drain_stderr_locked();
    if (!p_->running() && p_->available() == 0 && !async_.empty()) lost_locked("im Leerlauf");
}

void Client::shutdown() {
    std::shared_ptr<proc::Process> p;
    {
        std::lock_guard<std::mutex> l(m_);
        if (!p_) return;
        try {
            if (p_->running()) p_->write("{\"id\":\"bye\",\"op\":\"shutdown\"}\n");
        } catch (...) {
        }
        p = p_;
    }
    p->close_input();
    p->wait(3000);
    std::lock_guard<std::mutex> l(m_);
    drain_stderr_locked();
    lost_locked("beendet");
}

}  // namespace gfm::engine
