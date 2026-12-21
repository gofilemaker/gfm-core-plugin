// gFM Core – Modul AI: SDK-freie Hilfen (siehe ai_util.h)
#include "ai/ai_util.h"

#include <cmath>
#include <vector>

namespace gfm::ai {

using json::Value;

namespace {

Value str(const std::string& s) {
    Value v;
    v.type = Value::Type::String;
    v.s = s;
    return v;
}
Value obj() {
    Value v;
    v.type = Value::Type::Object;
    return v;
}
Value arr() {
    Value v;
    v.type = Value::Type::Array;
    return v;
}
void set(Value& o, const std::string& k, Value v) {
    for (auto& m : o.members)
        if (m.first == k) {
            m.second = std::move(v);
            return;
        }
    o.members.emplace_back(k, std::move(v));
}
void erase(Value& o, const std::string& k) {
    for (auto it = o.members.begin(); it != o.members.end();)
        it = it->first == k ? o.members.erase(it) : it + 1;
}
std::string text_of(const Value& o, const char* k) {
    const Value* v = o.get(k);
    return v ? v->text() : std::string();
}
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

const std::set<std::string>& option_keys() {
    static const std::set<std::string> k = {
        // an die Engine
        "system", "tools", "toolChoice", "format", "temperature", "topP", "topK", "seed", "maxTokens", "numCtx", "stop",
        "think", "keepAlive", "options", "timeoutMs", "queueTimeoutMs", "maxRounds", "includeMessages", "retries", "instruct",
        "dimensions", "normalize", "schema",
        // nur im Plugin
        "full", "onDone", "file", "label", "toolTimeoutMs", "maxSize", "quality", "imageFormat", "parallel"};
    return k;
}

std::vector<double> vector_of(const std::string& t, const char* name) {
    const Value v = json::parse(t);
    if (!v.is(Value::Type::Array) || v.items.empty())
        throw Error(err::InvalidParameter, std::string(name) + " muss ein Vektor als JSON-Array von Zahlen sein");
    std::vector<double> out;
    out.reserve(v.items.size());
    for (const Value& x : v.items) {
        if (!x.is(Value::Type::Number)) throw Error(err::InvalidParameter, std::string(name) + ": nur Zahlen");
        out.push_back(x.n);
    }
    return out;
}

}  // namespace

Value messages_value(const std::string& t) {
    const std::string s = trim(t);
    if (!s.empty() && (s.front() == '[' || s.front() == '{')) {
        try {
            Value v = json::parse(s);
            if (v.is(Value::Type::Array) || v.is(Value::Type::Object)) return v;
        } catch (const Error&) {
            // kein JSON: als Text senden
        }
    }
    return str(t);
}

void check_options(const Value& o) {
    if (!o.is(Value::Type::Object)) throw Error(err::InvalidParameter, "optionen muss ein JSON-Objekt sein");
    for (const auto& m : o.members)
        if (!option_keys().count(m.first))
            throw Error(err::InvalidParameter, "optionen: unbekannter Schlüssel " + m.first, json::object({{"key", json::quote(m.first)}}));
}

void strip_plugin_keys(Value& req) {
    for (const char* k : {"full", "onDone", "file", "label", "toolTimeoutMs", "maxSize", "quality", "imageFormat", "parallel"})
        erase(req, k);
}

std::map<std::string, ScriptRef> script_tools(Value& req, const std::string& currentFile,
                                              const std::function<bool(const std::string&, const std::string&)>& allowed) {
    std::map<std::string, ScriptRef> out;
    Value* tools = nullptr;
    for (auto& m : req.members)
        if (m.first == "tools") tools = &m.second;
    if (!tools || tools->is(Value::Type::Null)) return out;
    if (!tools->is(Value::Type::Array)) throw Error(err::InvalidParameter, "tools muss ein JSON-Array sein");
    for (Value& t : tools->items) {
        if (text_of(t, "type") != "script") continue;
        const std::string name = text_of(t, "name");
        if (name.empty()) throw Error(err::InvalidParameter, "Script-Werkzeug ohne name");
        ScriptRef ref{text_of(t, "file"), text_of(t, "script")};
        if (ref.file.empty()) ref.file = currentFile;
        if (ref.script.empty()) ref.script = name;
        if (!allowed(ref.file, ref.script))
            throw Error(err::AiScriptNotAllowed, "Script nicht freigegeben: " + ref.script + " (zuerst AI.AllowScripts in dieser Sitzung)",
                        json::object({{"tool", json::quote(name)}, {"script", json::quote(ref.script)}, {"file", json::quote(ref.file)}}));
        if (out.count(name)) throw Error(err::InvalidParameter, "Werkzeugname doppelt: " + name);
        erase(t, "script");
        erase(t, "file");
        out[name] = ref;
    }
    return out;
}

std::set<std::string> parse_script_list(const std::string& text) {
    std::set<std::string> names;
    const std::string t = trim(text);
    if (!t.empty() && t.front() == '[') {
        const Value a = json::parse(t);
        for (const Value& v : a.items) {
            const std::string n = trim(v.text());
            if (!n.empty()) names.insert(n);
        }
        return names;
    }
    size_t p = 0;
    while (p <= text.size()) {
        size_t e = text.find_first_of("\r\n", p);
        if (e == std::string::npos) e = text.size();
        const std::string n = trim(text.substr(p, e - p));
        if (!n.empty()) names.insert(n);
        p = e + 1;
    }
    return names;
}

std::string image_mime(const std::string& b) {
    auto starts = [&](const char* p, size_t n) { return b.size() >= n && b.compare(0, n, p, n) == 0; };
    if (starts("\x89PNG", 4)) return "image/png";
    if (starts("\xFF\xD8", 2)) return "image/jpeg";
    if (starts("GIF8", 4)) return "image/gif";
    if (b.size() > 12 && b.compare(0, 4, "RIFF") == 0 && b.compare(8, 4, "WEBP") == 0) return "image/webp";
    return "";
}

bool parse_data_url(const std::string& t, std::string& mime, std::string& b64) {
    if (t.rfind("data:", 0) != 0) return false;
    const size_t comma = t.find(',');
    const size_t semi = t.find(";base64");
    if (comma == std::string::npos || semi == std::string::npos || semi > comma) return false;
    mime = t.substr(5, semi - 5);
    b64 = t.substr(comma + 1);
    return !mime.empty() && !b64.empty();
}

Value image_part(const std::string& mime, const std::string& b64, int w, int h) {
    Value p = obj();
    set(p, "type", str("image"));
    set(p, "mime", str(mime));
    set(p, "data", str(b64));
    if (w > 0) set(p, "width", json::parse(std::to_string(w)));
    if (h > 0) set(p, "height", json::parse(std::to_string(h)));
    return p;
}

Value add_message(const std::string& hist, const std::string& roleIn, const std::string& content, const Value& opts) {
    Value msgs = arr();
    if (!trim(hist).empty()) {
        msgs = json::parse(hist);
        if (!msgs.is(Value::Type::Array)) throw Error(err::InvalidParameter, "verlauf muss ein JSON-Array von Nachrichten sein");
    }
    const std::string role = utf::to_lower_ascii(trim(roleIn));
    if (role != "user" && role != "assistant" && role != "system" && role != "tool")
        throw Error(err::InvalidParameter, "rolle: user, assistant, system oder tool");
    if (!opts.is(Value::Type::Object)) throw Error(err::InvalidParameter, "optionen muss ein JSON-Objekt sein");
    for (const auto& m : opts.members)
        if (m.first != "images" && m.first != "toolCallId" && m.first != "name")
            throw Error(err::InvalidParameter, "optionen: images, toolCallId oder name, nicht " + m.first);
    // Ergebnis von AI.Chat bzw. fertige Nachricht übernehmen
    const std::string c = trim(content);
    if (!c.empty() && c.front() == '{') {
        Value v;
        bool parsed = false;
        try {
            v = json::parse(c);
            parsed = true;
        } catch (const Error&) {
            // kein JSON: als Text übernehmen
        }
        const Value* m = parsed ? v.get("message") : nullptr;
        if (m && m->is(Value::Type::Object) && role == "assistant") {
            msgs.items.push_back(*m);
            return msgs;
        }
        if (parsed && v.get("role")) {
            if (text_of(v, "role") != role)
                throw Error(err::InvalidParameter, "inhalt hat die Rolle " + text_of(v, "role") + ", nicht " + role);
            msgs.items.push_back(v);
            return msgs;
        }
    }
    Value msg = obj();
    set(msg, "role", str(role));
    const Value* imgs = opts.get("images");
    if (imgs && !imgs->is(Value::Type::Array) && !imgs->is(Value::Type::Null))
        throw Error(err::InvalidParameter, "optionen.images muss ein JSON-Array sein");
    if (imgs && imgs->is(Value::Type::Array) && !imgs->items.empty()) {
        Value parts = arr();
        if (!content.empty()) {
            Value t = obj();
            set(t, "type", str("text"));
            set(t, "text", str(content));
            parts.items.push_back(t);
        }
        for (const Value& im : imgs->items) {
            std::string url, mime, data;
            if (im.is(Value::Type::Object)) {
                mime = text_of(im, "mime");
                data = text_of(im, "data");
                if (mime.empty() || data.empty()) throw Error(err::InvalidParameter, "images: Bildteil ohne mime oder data (AI.Image)");
                url = "data:" + mime + ";base64," + data;
            } else if (parse_data_url(im.text(), mime, data)) {
                url = im.text();
            } else {
                const std::string bytes = base64_decode(im.text());
                mime = image_mime(bytes);
                if (mime.empty()) throw Error(err::ImageNotAnImage, "images: Base64 enthält kein JPEG, PNG, GIF oder WebP");
                url = "data:" + mime + ";base64," + im.text();
            }
            Value iu = obj();
            set(iu, "url", str(url));
            Value p = obj();
            set(p, "type", str("image_url"));
            set(p, "image_url", iu);
            parts.items.push_back(p);
        }
        set(msg, "content", parts);
    } else {
        set(msg, "content", str(content));
    }
    if (role == "tool") {
        const std::string id = text_of(opts, "toolCallId");
        if (id.empty()) throw Error(err::MissingParameter, "rolle tool verlangt optionen.toolCallId");
        set(msg, "tool_call_id", str(id));
        if (!text_of(opts, "name").empty()) set(msg, "name", str(text_of(opts, "name")));
    }
    msgs.items.push_back(msg);
    return msgs;
}

double cosine_similarity(const std::string& as, const std::string& bs) {
    const std::vector<double> a = vector_of(as, "a");
    const std::vector<double> b = vector_of(bs, "b");
    if (a.size() != b.size())
        throw Error(err::InvalidParameter, "Vektoren unterschiedlicher Länge",
                    json::object({{"a", json::number(static_cast<long long>(a.size()))}, {"b", json::number(static_cast<long long>(b.size()))}}));
    double dot = 0, na = 0, nb = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        dot += a[i] * b[i];
        na += a[i] * a[i];
        nb += b[i] * b[i];
    }
    if (na == 0 || nb == 0) throw Error(err::InvalidParameter, "Nullvektor");
    return dot / (std::sqrt(na) * std::sqrt(nb));
}

}  // namespace gfm::ai
