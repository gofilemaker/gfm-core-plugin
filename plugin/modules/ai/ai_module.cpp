// gFM Core – Modul AI: lokale KI über die AI Engine (engine/ai, Rust, Block 13)
//
// Kostenloses Open-Source-Modul für beliebige FileMaker-Lösungen (unabhängig von gFM-Business und vom gFM AI
// Manager). Die Engine liegt im Plugin-Bundle (macOS: Contents/Helpers/gfm-ai-engine) und spricht
//   - Ollama direkt (eigene API, ohne Local Connector),
//   - den Schall AI Local Connector (lokale OpenAI-kompatible API mit API-Schlüssel, mehrere KI-Rechner),
//   - beliebige OpenAI-kompatible Endpunkte (Ollama /v1/, LM Studio, llama.cpp, vLLM).
// Ohne AI.Connect gilt Ollama auf diesem Rechner (127.0.0.1:11434).
//
// Schutz (ADR-0015): Netz nur in der Engine. Richtlinie ai-policy.json im Einstellungsordner; fehlt sie, sind nur
// Ziele auf diesem Rechner erlaubt. Keine Weiterleitungen, keine automatische Cloud-Weiterleitung (Cloud-Modelle in
// Ollama nur mit allowCloudModels), Bilder nur als Daten. API-Schlüssel, Prompts und Antworten werden nie
// protokolliert.
//
// Werkzeuge: Das Modell kann FileMaker-Scripts nur aufrufen, wenn die Werkzeugdefinition type "script" trägt UND
// das Script in dieser Sitzung mit AI.AllowScripts freigegeben ist. Ausgeführt werden sie nur in Aufträgen
// (AI.Start) in FileMaker Pro; das Script liefert sein Ergebnis mit AI.ToolResult. Synchrone Aufrufe und Aufträge
// ohne Script-Werkzeuge geben Werkzeugaufrufe an den Aufrufer zurück (toolCalls). Eine eigene Agentenschleife hat
// das Plugin nicht: Runden führt die Engine nur für freigegebene Scripts, alles Weitere bleibt beim Aufrufer.
#include "ai/ai_util.h"
#include "core/fmx.h"
#include "engine/engine_client.h"
#include "image/image.h"

#include <chrono>
#include <map>
#include <mutex>
#include <set>

namespace gfm {
namespace {

using json::Value;
using engine::merge;
using engine::object;
using engine::parse_object;
using engine::put;
using engine::string_value;
using ai::ScriptRef;

constexpr long long kQuickMs = 30000;          // Verbindung, Liste, Auftragsabfragen
constexpr long long kStatusMs = 60000;         // Status, Modelle (Ollama: show je Modell)
constexpr long long kRequestMs = 600000;       // Vorgabe der Engine für eine Anfrage (timeoutMs)
constexpr long long kMarginMs = 120000;        // Warteschlange und Reserve
constexpr int kImageMaxSide = 1536;            // AI.Image/AI.Vision: längste Seite (Vorgabe)

engine::Client& client() {
    static engine::Client c(engine::Spec{
        "AI Engine", "gfm-ai-engine", "ai-policy.json", &err::AiEngine, &err::AiTimeout, &err::AiInternal,
        {&err::AiInvalidRequest, &err::AiNotConfigured, &err::AiPolicy, &err::AiConnect, &err::AiTls, &err::AiAuth,
         &err::AiTimeout, &err::AiModelNotFound, &err::AiModelCapability, &err::AiBusy, &err::AiServer, &err::AiResponse,
         &err::AiCancelled, &err::AiJobUnknown, &err::AiJobRunning, &err::AiTool, &err::AiLimit, &err::AiEngine,
         &err::AiInternal}});
    return c;
}

// ---- Sitzungen, freigegebene Scripts, verfolgte Aufträge ---------------------------------------------------------
struct Tracked {
    fmx::ptrtype session = 0;
    std::string file, onDone;
    std::map<std::string, ScriptRef> tools;  // Werkzeugname → Script
};

std::mutex g_m;
std::map<std::pair<fmx::ptrtype, std::string>, std::set<std::string>> g_allowed;  // (Sitzung, Datei) → Scripts
std::map<std::string, Tracked> g_tracked;                                         // Auftrag → Rückrufe

std::string owner_of(fmx::ptrtype session) { return "s" + std::to_string(static_cast<unsigned long long>(session)); }

// ---- JSON-Hilfen -------------------------------------------------------------------------------------------------
Value bool_value(bool b) {
    Value v;
    v.type = Value::Type::Bool;
    v.b = b;
    return v;
}
Value array_value() {
    Value v;
    v.type = Value::Type::Array;
    return v;
}
bool flag(const Value& o, const char* k) {
    const Value* v = o.get(k);
    if (!v) return false;
    if (v->is(Value::Type::Bool)) return v->b;
    const std::string t = v->text();
    return t == "1" || t == "true";
}
std::string text_of(const Value& o, const char* k) {
    const Value* v = o.get(k);
    return v ? v->text() : std::string();
}

Value options(Context& ctx, fmx::uint32 i) {
    Value o = ctx.args.has(i) ? parse_object(ctx.args.text(i), "optionen", false) : object();
    ai::check_options(o);
    return o;
}

long long wait_ms(const Value& req, int attempts = 1) {
    const Value* t = req.get("timeoutMs");
    const long long per = t ? t->integer(kRequestMs) : kRequestMs;
    const Value* q = req.get("queueTimeoutMs");
    const long long queue = q ? q->integer(0) : 0;
    return (per > 0 ? per : kRequestMs) * attempts + queue + kMarginMs;
}

void put_conn_model(Value& req, Context& ctx, fmx::uint32 off) {
    const std::string conn = ctx.args.text(off);
    if (!conn.empty()) put(req, "connection", string_value(conn));
    const std::string model = ctx.args.text(off + 1);
    if (!model.empty()) put(req, "model", string_value(model));
}

// ---- Werkzeuge ---------------------------------------------------------------------------------------------------
std::map<std::string, ScriptRef> prepare_tools(Context& ctx, Value& req) {
    const fmx::ptrtype session = ctx.env.SessionID();
    return ai::script_tools(req, current_file_name(ctx.env), [session](const std::string& file, const std::string& script) {
        std::lock_guard<std::mutex> l(g_m);
        auto a = g_allowed.find({session, file});
        return a != g_allowed.end() && a->second.count(script) > 0;
    });
}

// ---- Bilder ------------------------------------------------------------------------------------------------------
// Container (verkleinert auf maxSize, JPEG bzw. PNG bei Transparenz), Base64, data:-URL oder Ergebnis von AI.Image.
Value prepare_image(Context& ctx, fmx::uint32 i, const Value& opts) {
    const Value* ms = opts.get("maxSize");
    const long long maxSide = ms ? ms->integer(kImageMaxSide) : kImageMaxSide;
    const Value* q = opts.get("quality");
    const int quality = static_cast<int>(q ? q->integer(85) : 85);
    const std::string fmt = text_of(opts, "imageFormat");
    if (ctx.args.has(i) && ctx.args.data(i).GetNativeType() == fmx::Data::kDTBinary) {
        const ContainerData raw = read_container(ctx.args.data(i), "bild");
        const Stream* s = raw.best_image();
        if (!s) throw Error(err::ImageNotAnImage, "Der Container enthält kein Bild");
        const std::string bytes(s->bytes.begin(), s->bytes.end());
        if (!image::codecs_available()) {
            // ohne Bildbibliothek (Linux): JPEG, PNG, GIF und WebP unverändert
            const std::string mime = ai::image_mime(bytes);
            if (mime.empty())
                throw Error(err::NotSupportedOnPlatform, "Bildumwandlung auf dieser Plattform nicht verfügbar; JPEG oder PNG verwenden");
            return ai::image_part(mime, base64_encode(bytes), raw.width, raw.height);
        }
        const image::Decoded d = image::decode(s->bytes.data(), s->bytes.size());
        image::Bitmap bmp = d.bitmap;
        if (maxSide > 0 && (bmp.width > maxSide || bmp.height > maxSide)) {
            const auto wh = image::geometry_size(bmp.width, bmp.height, std::to_string(maxSide) + "x" + std::to_string(maxSide) + ">");
            bmp = image::scale(bmp, wh.first, wh.second);
        }
        const std::string f = !fmt.empty() ? fmt : (bmp.opaque() ? "jpeg" : "png");
        if (f != "jpeg" && f != "png") throw Error(err::InvalidParameter, "imageFormat: jpeg oder png");
        const std::vector<uint8_t> enc = image::encode(bmp, f, quality, d.dpiX);
        return ai::image_part(f == "png" ? "image/png" : "image/jpeg", base64_encode(std::string(enc.begin(), enc.end())), bmp.width,
                          bmp.height);
    }
    const std::string t = ctx.args.required(i, "bild");
    if (t.front() == '{') {  // Ergebnis von AI.Image
        Value v = parse_object(t, "bild", true);
        if (text_of(v, "type") != "image" || text_of(v, "data").empty())
            throw Error(err::InvalidParameter, "bild: Container, Base64, data:-URL oder Ergebnis von AI.Image");
        return v;
    }
    if (t.rfind("data:", 0) == 0) {
        std::string mime, b64;
        if (!ai::parse_data_url(t, mime, b64)) throw Error(err::InvalidParameter, "bild: data:-URL mit ;base64 erwartet");
        return ai::image_part(mime, b64, 0, 0);
    }
    if (looks_like_path(t) || t.rfind("http://", 0) == 0 || t.rfind("https://", 0) == 0)
        throw Error(err::InvalidParameter, "bild: Adressen und Pfade werden nicht geladen; Container oder Base64 übergeben");
    const std::string bytes = base64_decode(t);
    const std::string mime = ai::image_mime(bytes);
    if (mime.empty()) throw Error(err::ImageNotAnImage, "bild: Base64 enthält kein JPEG, PNG, GIF oder WebP");
    return ai::image_part(mime, base64_encode(bytes), 0, 0);
}

// ---- Anfragen bauen (gemeinsam für synchrone Funktionen und AI.Start) --------------------------------------------
struct Built {
    std::string kind;  // chat, json, embed
    Value req;
    Value opts;
    std::map<std::string, ScriptRef> tools;
    int attempts = 1;
};

// AI.Chat / AI.Generate ( verbindung ; modell ; nachrichten { ; optionen } )
Built build_chat(Context& ctx, fmx::uint32 off) {
    Built b{"chat", object(), options(ctx, off + 3), {}, 1};
    put_conn_model(b.req, ctx, off);
    put(b.req, "messages", ai::messages_value(ctx.args.required(off + 2, "nachrichten")));
    merge(b.req, b.opts);
    b.tools = prepare_tools(ctx, b.req);
    return b;
}

// AI.JSON ( verbindung ; modell ; prompt { ; schema ; optionen } )
Built build_json(Context& ctx, fmx::uint32 off) {
    Built b{"json", object(), options(ctx, off + 4), {}, 1};
    put_conn_model(b.req, ctx, off);
    put(b.req, "messages", ai::messages_value(ctx.args.required(off + 2, "prompt")));
    const std::string schema = ctx.args.text(off + 3);
    if (!schema.empty()) put(b.req, "schema", parse_object(schema, "schema", true));
    merge(b.req, b.opts);
    if (b.req.get("tools")) throw Error(err::InvalidParameter, "AI.JSON: keine Werkzeuge (dafür AI.Chat)");
    const Value* r = b.req.get("retries");
    b.attempts = 1 + static_cast<int>(r ? std::min<long long>(std::max<long long>(r->integer(1), 0), 3) : 1);
    return b;
}

// AI.Embed ( verbindung ; modell ; text { ; optionen } ) – text: ein Text oder JSON-Array von Texten
Built build_embed(Context& ctx, fmx::uint32 off) {
    Built b{"embed", object(), options(ctx, off + 3), {}, 1};
    put_conn_model(b.req, ctx, off);
    const std::string t = ctx.args.required(off + 2, "text");
    Value input = string_value(t);
    if (t.front() == '[') {
        try {
            Value a = json::parse(t);
            if (a.is(Value::Type::Array)) input = a;
        } catch (const Error&) {
        }
    }
    put(b.req, "input", input);
    merge(b.req, b.opts);
    return b;
}

// AI.Vision ( verbindung ; modell ; bild ; prompt { ; optionen } )
Built build_vision(Context& ctx, fmx::uint32 off) {
    Built b{"chat", object(), options(ctx, off + 4), {}, 1};
    put_conn_model(b.req, ctx, off);
    Value img = prepare_image(ctx, off + 2, b.opts);
    Value text = object();
    put(text, "type", string_value("text"));
    put(text, "text", string_value(ctx.args.required(off + 3, "prompt")));
    Value content = array_value();
    content.items.push_back(text);
    content.items.push_back(img);
    Value msg = object();
    put(msg, "role", string_value("user"));
    put(msg, "content", content);
    Value msgs = array_value();
    msgs.items.push_back(msg);
    put(b.req, "messages", msgs);
    merge(b.req, b.opts);
    b.tools = prepare_tools(ctx, b.req);
    return b;
}

Built build(const std::string& fn, Context& ctx, fmx::uint32 off) {
    const std::string f = utf::to_lower_ascii(fn);
    if (f == "ai.chat" || f == "ai.generate") return build_chat(ctx, off);
    if (f == "ai.json") return build_json(ctx, off);
    if (f == "ai.embed") return build_embed(ctx, off);
    if (f == "ai.vision") return build_vision(ctx, off);
    throw Error(err::InvalidParameter, "funktion: AI.Chat, AI.Generate, AI.JSON, AI.Embed oder AI.Vision",
                json::object({{"funktion", json::quote(fn)}}));
}

Value run_value(const std::string& op, Value req, long long timeoutMs) {
    return json::parse(client().run(op, std::move(req), timeoutMs));
}

// ---- Verbindungen, Status, Modelle -------------------------------------------------------------------------------
void ai_connect(Context& ctx) {
    Value req = object();
    const std::string name = ctx.args.text(0);
    put(req, "name", string_value(name.empty() ? "default" : name));
    put(req, "connection", ctx.args.has(1) ? parse_object(ctx.args.text(1), "verbindung", false) : object());
    set_text(ctx.result, client().run("connect", std::move(req), kQuickMs));
}

void ai_disconnect(Context& ctx) {
    if (!client().running()) {
        set_text(ctx.result, "{\"removed\":false}");
        return;
    }
    Value req = object();
    const std::string name = ctx.args.text(0);
    put(req, "name", string_value(name.empty() ? "default" : name));
    set_text(ctx.result, client().run("disconnect", std::move(req), kQuickMs));
}

void ai_connections(Context& ctx) { set_text(ctx.result, client().run("connections", object(), kQuickMs)); }

void conn_op(Context& ctx, const char* op, long long timeoutMs) {
    Value req = object();
    if (!ctx.args.text(0).empty()) put(req, "connection", string_value(ctx.args.text(0)));
    set_text(ctx.result, client().run(op, std::move(req), timeoutMs));
}
void ai_status(Context& ctx) { conn_op(ctx, "status", kStatusMs); }
void ai_hosts(Context& ctx) { conn_op(ctx, "hosts", kStatusMs); }

void ai_models(Context& ctx) {
    Value req = object();
    if (!ctx.args.text(0).empty()) put(req, "connection", string_value(ctx.args.text(0)));
    if (ctx.args.has(1)) {
        Value o = parse_object(ctx.args.text(1), "optionen", false);
        for (const auto& m : o.members)
            if (m.first != "details" && m.first != "capability")
                throw Error(err::InvalidParameter, "optionen: details oder capability, nicht " + m.first);
        merge(req, o);
    }
    set_text(ctx.result, client().run("models", std::move(req), kStatusMs * 5));
}

void ai_model_info(Context& ctx) {
    Value req = object();
    put_conn_model(req, ctx, 0);
    set_text(ctx.result, client().run("model", std::move(req), kStatusMs));
}

// ---- Synchrone Anfragen ------------------------------------------------------------------------------------------
Value run_built(Built& b) {
    ai::strip_plugin_keys(b.req);
    return run_value(b.kind, std::move(b.req), wait_ms(b.opts, b.attempts));
}

void ai_chat(Context& ctx) {
    Built b = build_chat(ctx, 0);
    ai::strip_plugin_keys(b.req);
    set_text(ctx.result, client().run("chat", std::move(b.req), wait_ms(b.opts)));
}

void ai_generate(Context& ctx) {
    Built b = build_chat(ctx, 0);
    const bool full = flag(b.opts, "full");
    const Value r = run_built(b);
    set_text(ctx.result, full ? json::serialize(r) : text_of(r, "text"));
}

void ai_json(Context& ctx) {
    Built b = build_json(ctx, 0);
    const bool full = flag(b.opts, "full");
    const Value r = run_built(b);
    const Value* j = r.get("json");
    set_text(ctx.result, full ? json::serialize(r) : (j ? json::serialize(*j) : std::string("null")));
}

void ai_embed(Context& ctx) {
    Built b = build_embed(ctx, 0);
    const bool full = flag(b.opts, "full");
    const Value r = run_built(b);
    if (full) {
        set_text(ctx.result, json::serialize(r));
        return;
    }
    const Value* v = r.get("embedding");
    if (!v) v = r.get("embeddings");
    set_text(ctx.result, v ? json::serialize(*v) : std::string("[]"));
}

void ai_vision(Context& ctx) {
    Built b = build_vision(ctx, 0);
    const bool full = flag(b.opts, "full");
    const Value r = run_built(b);
    set_text(ctx.result, full ? json::serialize(r) : text_of(r, "text"));
}

void ai_image(Context& ctx) {
    const Value o = options(ctx, 1);
    set_text(ctx.result, json::serialize(prepare_image(ctx, 0, o)));
}

// AI.AddMessage ( verlauf ; rolle ; inhalt { ; optionen } ) – Verlauf im OpenAI-Format (wie „Nachrichtenverlauf
// speichern unter“ von „Antwort von Modell generieren“)
void ai_add_message(Context& ctx) {
    const Value opts = ctx.args.has(3) ? parse_object(ctx.args.text(3), "optionen", false) : object();
    set_text(ctx.result, json::serialize(ai::add_message(ctx.args.text(0), ctx.args.required(1, "rolle"), ctx.args.text(2), opts)));
}

// ---- Script-Freigabe und Werkzeugergebnisse ----------------------------------------------------------------------
// AI.AllowScripts ( scripts { ; datei } ) – Scripts (Zeilen oder JSON-Array), die das Modell in dieser Sitzung als
// Werkzeug aufrufen darf; leer = Freigabe zurücknehmen.
void ai_allow_scripts(Context& ctx) {
    const std::string list = ctx.args.text(0);
    std::string file = ctx.args.text(1);
    if (file.empty()) file = current_file_name(ctx.env);
    const std::set<std::string> names = ai::parse_script_list(list);
    const auto key = std::make_pair(ctx.env.SessionID(), file);
    std::vector<std::string> out;
    {
        std::lock_guard<std::mutex> l(g_m);
        if (names.empty())
            g_allowed.erase(key);
        else
            g_allowed[key] = names;
    }
    for (const auto& n : names) out.push_back(json::quote(n));
    write_log("info", "AI.AllowScripts: " + std::to_string(names.size()) + " Script(s) in " + file);
    set_text(ctx.result, json::object({{"file", json::quote(file)}, {"scripts", json::array(out)}}));
}

Value job_req(Context& ctx, fmx::uint32 i) {
    Value req = object();
    put(req, "job", string_value(ctx.args.required(i, "auftrag")));
    put(req, "owner", string_value(owner_of(ctx.env.SessionID())));
    return req;
}

void ai_tool_result(Context& ctx) {
    Value req = job_req(ctx, 0);
    put(req, "callId", string_value(ctx.args.required(1, "callId")));
    put(req, "result", string_value(ctx.args.text(2)));
    set_text(ctx.result, client().run("job.tool_result", std::move(req), kQuickMs));
}

// ---- Aufträge ----------------------------------------------------------------------------------------------------
std::string start_job(Context& ctx, Value jreq, const Value& opts, std::map<std::string, ScriptRef> tools) {
    const std::string onDone = text_of(opts, "onDone");
    if ((!onDone.empty() || !tools.empty()) && !has_user_interface())
        throw Error(err::NotSupportedOnServer,
                    "onDone und Script-Werkzeuge nur in FileMaker Pro; auf dem Server mit AI.Wait abfragen und Funktionswerkzeuge "
                    "über toolCalls und AI.AddMessage beantworten");
    const fmx::ptrtype session = ctx.env.SessionID();
    put(jreq, "owner", string_value(owner_of(session)));
    if (!text_of(opts, "label").empty()) put(jreq, "label", string_value(text_of(opts, "label")));
    if (const Value* t = opts.get("toolTimeoutMs")) put(jreq, "toolTimeoutMs", *t);
    const Value r = run_value("job.start", std::move(jreq), kQuickMs);
    const std::string id = text_of(r, "job");
    if (!onDone.empty() || !tools.empty()) {
        Tracked t;
        t.session = session;
        t.file = text_of(opts, "file");
        if (t.file.empty()) t.file = current_file_name(ctx.env);
        t.onDone = onDone;
        t.tools = std::move(tools);
        std::lock_guard<std::mutex> l(g_m);
        g_tracked[id] = std::move(t);
    }
    return id;
}

// AI.Start ( funktion ; parameter … ) – wie die synchrone Funktion, im Hintergrund; Rückgabe: Auftragsnummer
void ai_start(Context& ctx) {
    Built b = build(ctx.args.required(0, "funktion"), ctx, 1);
    ai::strip_plugin_keys(b.req);
    Value jreq = object();
    put(jreq, "kind", string_value(b.kind));
    put(jreq, "request", b.req);
    set_text(ctx.result, start_job(ctx, std::move(jreq), b.opts, std::move(b.tools)));
}

// AI.StartBatch ( funktion ; verbindung ; modell ; eingaben { ; optionen } ) – eingaben: JSON-Array von Prompts
// (Text oder Nachrichten); AI.Embed: ein Auftrag für alle Texte.
void ai_start_batch(Context& ctx) {
    const std::string fn = utf::to_lower_ascii(ctx.args.required(0, "funktion"));
    const Value items = json::parse(ctx.args.required(3, "eingaben"));
    if (!items.is(Value::Type::Array) || items.items.empty())
        throw Error(err::InvalidParameter, "eingaben muss ein nicht leeres JSON-Array sein");
    Value opts = options(ctx, 4);
    Value base = object();
    put_conn_model(base, ctx, 1);
    merge(base, opts);
    Value jreq = object();
    if (fn == "ai.embed") {
        put(base, "input", items);
        ai::strip_plugin_keys(base);
        put(jreq, "kind", string_value("embed"));
        put(jreq, "request", base);
        set_text(ctx.result, start_job(ctx, std::move(jreq), opts, {}));
        return;
    }
    std::string kind;
    if (fn == "ai.chat" || fn == "ai.generate")
        kind = "chat";
    else if (fn == "ai.json")
        kind = "json";
    else
        throw Error(err::InvalidParameter, "funktion: AI.Chat, AI.Generate, AI.JSON oder AI.Embed");
    if (base.get("tools")) {
        // Werkzeuge im Stapel: nur Funktionsdefinitionen (Aufrufe kommen in den Ergebnissen zurück)
        for (const Value& t : base.get("tools")->items)
            if (text_of(t, "type") == "script")
                throw Error(err::InvalidParameter, "AI.StartBatch: keine Script-Werkzeuge (dafür AI.Start)");
    }
    const Value* par = opts.get("parallel");
    ai::strip_plugin_keys(base);
    Value list = array_value();
    for (const Value& it : items.items) {
        Value r = base;
        put(r, "messages", it.is(Value::Type::String) ? ai::messages_value(it.s) : it);
        list.items.push_back(r);
    }
    put(jreq, "kind", string_value("batch"));
    put(jreq, "itemKind", string_value(kind));
    put(jreq, "items", list);
    if (par) put(jreq, "parallel", *par);
    set_text(ctx.result, start_job(ctx, std::move(jreq), opts, {}));
}

void ai_job(Context& ctx) { set_text(ctx.result, client().run("job.status", job_req(ctx, 0), kQuickMs)); }

void ai_wait(Context& ctx) {
    Value req = job_req(ctx, 0);
    long long t = ctx.args.integer(1, 1000);
    if (t < 0) t = 0;
    if (t > 60000) t = 60000;
    put(req, "timeoutMs", engine::number_value(t));
    set_text(ctx.result, client().run("job.wait", std::move(req), t + kQuickMs));
}

void ai_result(Context& ctx) { set_text(ctx.result, client().run("job.result", job_req(ctx, 0), kQuickMs)); }

void ai_cancel(Context& ctx) { set_text(ctx.result, client().run("job.cancel", job_req(ctx, 0), kQuickMs)); }

void ai_release(Context& ctx) {
    const std::string id = ctx.args.required(0, "auftrag");
    {
        std::lock_guard<std::mutex> l(g_m);
        g_tracked.erase(id);
    }
    set_text(ctx.result, client().run("job.release", job_req(ctx, 0), kQuickMs));
}

void ai_jobs(Context& ctx) {
    if (!client().running()) {
        set_text(ctx.result, "[]");
        return;
    }
    Value req = object();
    put(req, "owner", string_value(owner_of(ctx.env.SessionID())));
    set_text(ctx.result, client().run("job.list", std::move(req), kQuickMs));
}

// ---- Sonstiges ---------------------------------------------------------------------------------------------------
void ai_similarity(Context& ctx) {
    set_real(ctx.result, ai::cosine_similarity(ctx.args.required(0, "a"), ctx.args.required(1, "b")));
}

void ai_engine(Context& ctx) { set_text(ctx.result, client().status_json()); }

void ai_engine_stop(Context& ctx) {
    client().shutdown();
    std::lock_guard<std::mutex> l(g_m);
    g_tracked.clear();
    set_text(ctx.result, "");
}

}  // namespace

// Leerlauf (Hauptthread): Werkzeugaufrufe an freigegebene Scripts und onDone-Rückrufe ausliefern.
void ai_on_idle() {
    static auto last = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::milliseconds(150)) return;
    last = now;
    std::map<std::string, Tracked> tracked;
    {
        std::lock_guard<std::mutex> l(g_m);
        if (g_tracked.empty()) return;
        tracked = g_tracked;
    }
    auto finish = [&](const std::string& id, const std::string& param) {
        const Tracked& t = tracked[id];
        if (!t.onDone.empty()) schedule_script(t.file, t.onDone, param, 0, t.session);
        std::lock_guard<std::mutex> l(g_m);
        g_tracked.erase(id);
    };
    if (!client().running()) {  // Engine beendet oder abgestürzt: Aufträge sind verloren
        for (const auto& t : tracked)
            finish(t.first, json::object({{"job", json::quote(t.first)}, {"state", json::quote("error")}, {"done", "true"},
                                          {"error", json::object({{"code", json::quote(err::AiEngine.code)},
                                                                  {"message", json::quote("AI Engine beendet")}})}}));
        return;
    }
    Value req = object();
    Value ids = array_value();
    for (const auto& t : tracked) ids.items.push_back(string_value(t.first));
    put(req, "jobs", ids);
    Value r;
    try {
        r = run_value("jobs.poll", std::move(req), 5000);
    } catch (...) {
        return;
    }
    const Value* events = r.get("events");
    if (!events) return;
    for (const Value& e : events->items) {
        const std::string id = text_of(e, "job");
        const std::string type = text_of(e, "type");
        auto it = tracked.find(id);
        if (it == tracked.end()) continue;
        if (type == "tool") {
            const std::string name = text_of(e, "name");
            auto tool = it->second.tools.find(name);
            if (tool == it->second.tools.end()) {
                Value tr = object();
                put(tr, "job", string_value(id));
                put(tr, "callId", string_value(text_of(e, "callId")));
                put(tr, "result", string_value("Fehler: Werkzeug " + name + " ist nicht freigegeben"));
                try {
                    client().run("job.tool_result", std::move(tr), 5000);
                } catch (...) {
                }
                continue;
            }
            const Value* args = e.get("arguments");
            const std::string param = json::object({{"job", json::quote(id)}, {"callId", json::quote(text_of(e, "callId"))},
                                                    {"name", json::quote(name)}, {"arguments", args ? json::serialize(*args) : "{}"}});
            schedule_script(tool->second.file, tool->second.script, param, 0, it->second.session);
        } else if (type == "done") {
            std::string param = json::object({{"job", json::quote(id)}, {"state", json::quote(text_of(e, "state"))}});
            if (!it->second.onDone.empty()) {
                Value s = object();
                put(s, "job", string_value(id));
                put(s, "peek", bool_value(true));
                try {
                    param = client().run("job.status", std::move(s), 5000);
                } catch (...) {
                }
            }
            finish(id, param);
        } else if (type == "gone") {
            std::lock_guard<std::mutex> l(g_m);
            g_tracked.erase(id);
        }
    }
}

void ai_release_session(fmx::ptrtype session) {
    {
        std::lock_guard<std::mutex> l(g_m);
        for (auto it = g_allowed.begin(); it != g_allowed.end();)
            it = it->first.first == session ? g_allowed.erase(it) : std::next(it);
        for (auto it = g_tracked.begin(); it != g_tracked.end();)
            it = it->second.session == session ? g_tracked.erase(it) : std::next(it);
    }
    if (session == 0 || !client().running()) return;
    Value req = object();
    put(req, "job", string_value("*"));
    put(req, "owner", string_value(owner_of(session)));
    try {
        client().run("job.release", std::move(req), 5000);
    } catch (...) {
    }
}

void ai_shutdown() { client().shutdown(); }

void register_ai_module() {
    const std::string pl = "mac,win,linux";
    auto reg = [&](const char* name, const char* sig, const char* desc, int mn, int mx, bool server, Handler h) {
        register_function({name, sig, desc, mn, mx, pl, server, h});
    };
    reg("AI.Connect", "AI.Connect ( name ; verbindung )",
        "Legt eine KI-Verbindung an: verbindung als JSON (type ollama, connector oder openai; url, apiKey, model, "
        "embeddingModel, visionModel, host, timeoutMs, tlsPin …); Rückgabe JSON ohne Schlüssel",
        1, 2, true, ai_connect);
    reg("AI.Disconnect", "AI.Disconnect { ( name ) }", "Entfernt eine KI-Verbindung", 0, 1, true, ai_disconnect);
    reg("AI.Connections", "AI.Connections", "KI-Verbindungen (ohne API-Schlüssel) mit nativeEndpoint für „KI-Konto konfigurieren“",
        0, 0, true, ai_connections);
    reg("AI.Status", "AI.Status { ( verbindung ) }",
        "Prüft die Verbindung (reachable, Version, Latenz, Rechner, Kapazität); meldet Unerreichbarkeit im Ergebnis", 0, 1,
        true, ai_status);
    reg("AI.Hosts", "AI.Hosts { ( verbindung ) }", "Verfügbare KI-Rechner (Local Connector: lokale und gekoppelte Rechner)", 0, 1,
        true, ai_hosts);
    reg("AI.Models", "AI.Models { ( verbindung ; optionen ) }",
        "Installierte Modelle mit Fähigkeiten (completion, vision, tools, embedding, thinking), Kontextlänge und Ladezustand; "
        "optionen: details, capability",
        0, 2, true, ai_models);
    reg("AI.ModelInfo", "AI.ModelInfo ( verbindung ; modell )", "Fähigkeiten und Eckdaten eines Modells", 2, 2, true,
        ai_model_info);
    reg("AI.Chat", "AI.Chat ( verbindung ; modell ; nachrichten { ; optionen } )",
        "Chat: nachrichten als Text oder Verlauf (OpenAI-Format); optionen: system, tools, format, temperature, maxTokens …; "
        "Rückgabe JSON (text, toolCalls, usage …)",
        3, 4, true, ai_chat);
    reg("AI.Generate", "AI.Generate ( verbindung ; modell ; prompt { ; optionen } )", "Antwort als reiner Text", 3, 4, true,
        ai_generate);
    reg("AI.JSON", "AI.JSON ( verbindung ; modell ; prompt { ; schema ; optionen } )",
        "Strukturierte Ausgabe: JSON passend zum JSON-Schema, geprüft, mit Korrekturrunde (retries)", 3, 5, true, ai_json);
    reg("AI.Embed", "AI.Embed ( verbindung ; modell ; text { ; optionen } )",
        "Embedding als JSON-Array (normalisiert, für CosineSimilarity); text als JSON-Array liefert eine Liste von Vektoren", 3,
        4, true, ai_embed);
    reg("AI.Vision", "AI.Vision ( verbindung ; modell ; bild ; prompt { ; optionen } )",
        "Bildanalyse: bild als Container (verkleinert), Base64 oder data:-URL; Rückgabe Text", 4, 5, true, ai_vision);
    reg("AI.Image", "AI.Image ( bild { ; optionen } )",
        "Bild als Nachrichtenteil (type image, mime, data) für AI.Chat und AI.AddMessage; optionen: maxSize, quality, imageFormat",
        1, 2, true, ai_image);
    reg("AI.AddMessage", "AI.AddMessage ( verlauf ; rolle ; inhalt { ; optionen } )",
        "Hängt eine Nachricht an einen Verlauf (OpenAI-Format, wie FileMaker); inhalt auch als Ergebnis von AI.Chat", 3, 4, true,
        ai_add_message);
    reg("AI.AllowScripts", "AI.AllowScripts ( scripts { ; datei } )",
        "Gibt Scripts dieser Datei für Script-Werkzeuge in dieser Sitzung frei (leer = zurücknehmen)", 1, 2, true,
        ai_allow_scripts);
    reg("AI.ToolResult", "AI.ToolResult ( auftrag ; callId ; ergebnis )",
        "Liefert das Ergebnis eines Werkzeugaufrufs an den wartenden Auftrag", 3, 3, true, ai_tool_result);
    reg("AI.Start", "AI.Start ( funktion ; parameter1 { ; parameter2 ; … } )",
        "Startet AI.Chat, AI.Generate, AI.JSON, AI.Embed oder AI.Vision im Hintergrund (Streaming, onDone, Script-Werkzeuge); "
        "Rückgabe: Auftragsnummer",
        2, 6, true, ai_start);
    reg("AI.StartBatch", "AI.StartBatch ( funktion ; verbindung ; modell ; eingaben { ; optionen } )",
        "Stapel: viele Prompts bzw. Texte parallel (optionen.parallel); Rückgabe: Auftragsnummer", 4, 5, true, ai_start_batch);
    reg("AI.Job", "AI.Job ( auftrag )", "Zustand eines Auftrags mit neuem Text seit der letzten Abfrage (delta), Fortschritt", 1, 1,
        true, ai_job);
    reg("AI.Wait", "AI.Wait ( auftrag { ; timeoutMs } )", "Wartet auf neuen Text, einen Werkzeugaufruf oder das Ende (höchstens 60 s)",
        1, 2, true, ai_wait);
    reg("AI.Result", "AI.Result ( auftrag )", "Ergebnis eines fertigen Auftrags (JSON) bzw. sein Fehler", 1, 1, true, ai_result);
    reg("AI.Cancel", "AI.Cancel ( auftrag )", "Bricht einen Auftrag ab (* = alle Aufträge dieser Sitzung)", 1, 1, true, ai_cancel);
    reg("AI.Release", "AI.Release ( auftrag )", "Gibt einen Auftrag frei (bricht ihn ab, falls er noch läuft)", 1, 1, true,
        ai_release);
    reg("AI.Jobs", "AI.Jobs", "Aufträge dieser Sitzung", 0, 0, true, ai_jobs);
    reg("AI.Similarity", "AI.Similarity ( a ; b )", "Kosinus-Ähnlichkeit zweier Vektoren (JSON-Arrays)", 2, 2, true, ai_similarity);
    reg("AI.Engine", "AI.Engine", "Zustand der AI Engine (läuft, Version, Richtlinie)", 0, 0, true, ai_engine);
    reg("AI.EngineStop", "AI.EngineStop", "Beendet die AI Engine und alle Aufträge", 0, 0, true, ai_engine_stop);
}

}  // namespace gfm
