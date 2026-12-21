//! gFM Core AI Engine – lokale KI für FileMaker über Ollama, den Schall AI Local Connector und OpenAI-kompatible
//! Endpunkte (Modul AI, Block 13; Netz nur in Engines mit Zielbindung, ADR-0015).
//!
//! Protokoll wie Mail, SQL und Lizenz-Engine (ADR-0005): je Zeile ein JSON-Objekt auf stdin, je Zeile eine Antwort auf
//! stdout, Antworten in beliebiger Reihenfolge (über `id` zugeordnet).
//!   Anfrage:  {"id":"g7","op":"chat","connection":"","model":"gemma4","messages":"Hallo"}
//!   Antwort:  {"id":"g7","ok":true,"result":{"text":"Hallo! …","usage":{…}}}
//!             {"id":"g7","ok":false,"error":{"code":"AI_CONNECT","message":"…","detail":{"reason":"refused"}}}
//!
//! Zielbindung: `--policy <Einstellungsordner>/ai-policy.json` (siehe policy.rs). Ohne Datei nur dieser Rechner.
//! Auf stderr stehen nur Operation, Verbindung, Host, Modell, Status, Token und Dauer – nie Prompts, Antworten,
//! Bilder, Werkzeugergebnisse oder API-Schlüssel.

mod backend;
mod http;
mod jobs;
mod policy;
mod proto;
mod schema;

use backend::{chat_req, normalize_tools, vector_json, Client, Conn};
use http::Cancel;
use jobs::{Job, Jobs, Slots, State};
use proto::{clip, code, get_bool, get_text, get_u64, invalid, AiError, Res};
use serde_json::{json, Value};
use std::collections::HashMap;
use std::io::{BufRead, Read, Write};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

/// Vorgabeadresse der lokalen API des Local Connectors (siehe Connector, local_api).
pub const CONNECTOR_DEFAULT: &str = "http://127.0.0.1:57210";
const MAX_LINE: usize = 96 * 1024 * 1024;
const OPS: &[&str] = &[
    "hello", "ping", "shutdown", "policy", "connect", "disconnect", "connections", "status", "hosts", "models", "model", "chat", "json", "embed",
    "job.start", "job.status", "job.wait", "job.result", "job.cancel", "job.release", "job.list", "job.tool_result", "jobs.poll",
];

pub struct Engine {
    pub client: Client,
    conns: Mutex<HashMap<String, Conn>>,
    pub jobs: Jobs,
    pub slots: Slots,
}

/// Rückmeldungen während einer Operation (synchron: nichts; Auftrag: Text, Fortschritt, Werkzeuge).
pub trait Ctx {
    fn cancel(&self) -> Arc<Cancel>;
    fn text(&mut self, _t: &str, _th: &str) {}
    fn progress(&mut self, _done: usize, _total: usize) {}
    fn queued(&mut self, _q: bool) {}
    /// Werkzeugaufrufe ausführen lassen; None = keine automatischen Werkzeuge (Aufrufe gehen an den Aufrufer)
    fn tools(&mut self, _calls: &[backend::Call]) -> Option<Res<Vec<String>>> {
        None
    }
}

struct SyncCtx(Arc<Cancel>);
impl Ctx for SyncCtx {
    fn cancel(&self) -> Arc<Cancel> {
        self.0.clone()
    }
}

struct JobCtx(Arc<Job>);
impl Ctx for JobCtx {
    fn cancel(&self) -> Arc<Cancel> {
        self.0.cancel.clone()
    }
    fn text(&mut self, t: &str, th: &str) {
        self.0.append(t, th);
    }
    fn progress(&mut self, done: usize, total: usize) {
        self.0.update(|d| {
            d.done = done;
            d.total = total;
        });
    }
    fn queued(&mut self, q: bool) {
        self.0.set_state(if q { State::Queued } else { State::Running });
    }
    fn tools(&mut self, calls: &[backend::Call]) -> Option<Res<Vec<String>>> {
        if !self.0.auto_tools {
            return None;
        }
        Some(self.0.wait_tools(calls))
    }
}

/// Fortschritt eines Stapels: zählt fertige Einträge im Auftrag.
struct ItemCtx(Arc<Job>);
impl Ctx for ItemCtx {
    fn cancel(&self) -> Arc<Cancel> {
        self.0.cancel.clone()
    }
}

impl Engine {
    fn new(policy: policy::Policy) -> Engine {
        let max = policy.max_parallel;
        Engine { client: Client::new(policy), conns: Mutex::new(HashMap::new()), jobs: Jobs::default(), slots: Slots::new(max) }
    }

    pub fn conn(&self, name: Option<String>) -> Res<Conn> {
        let m = self.conns.lock().unwrap_or_else(|e| e.into_inner());
        match name.filter(|n| !n.is_empty()) {
            None => Ok(m.get("default").cloned().unwrap_or_else(Conn::implicit_ollama)),
            Some(n) => m.get(&n).cloned().ok_or_else(|| {
                AiError::new(code::NOT_CONFIGURED, format!("Verbindung unbekannt: {n} (zuerst AI.Connect)")).with(json!({"connection": n}))
            }),
        }
    }

    fn connect(&self, req: &Value) -> Res<Value> {
        let name = get_text(req, "name").unwrap_or_else(|| "default".into());
        if name.len() > 64 || name.chars().any(|c| c.is_control()) {
            return Err(invalid("Name der Verbindung ungültig"));
        }
        let conf = req.get("connection").cloned().unwrap_or_else(|| json!({}));
        let c = Conn::from_json(&name, &conf)?;
        // Ziel gleich gegen die Richtlinie prüfen (ohne Verbindung): Fehler früh und deutlich
        let addrs = policy::resolve(&c.url.host, c.url.port)?;
        self.client.policy.check(c.url.bare_host(), &addrs, c.url.https, c.verify, c.pin.is_some())?;
        let out = c.to_json();
        log(&format!("op=connect conn={name} type={} host={}", c.kind.name(), c.url.bare_host()));
        self.conns.lock().unwrap_or_else(|e| e.into_inner()).insert(name, c);
        Ok(out)
    }

    fn connections(&self) -> Value {
        let m = self.conns.lock().unwrap_or_else(|e| e.into_inner());
        let mut v: Vec<Value> = m.values().map(Conn::to_json).collect();
        v.sort_by(|a, b| a["name"].as_str().cmp(&b["name"].as_str()));
        if !m.contains_key("default") {
            v.insert(0, Conn::implicit_ollama().to_json());
        }
        Value::Array(v)
    }

    fn slot_wait(req: &Value) -> Duration {
        Duration::from_millis(get_u64(req, "queueTimeoutMs").unwrap_or(600_000).clamp(0, 3_600_000))
    }

    // ---- Chat ---------------------------------------------------------------------------------------------------------

    pub fn op_chat(&self, req: &Value, ctx: &mut dyn Ctx) -> Res<Value> {
        let conn = self.conn(get_text(req, "connection"))?;
        let mut cr = chat_req(req, &conn)?;
        let (_, script_tools) = normalize_tools(req.get("tools").unwrap_or(&Value::Null))?;
        let max_rounds = get_u64(req, "maxRounds").unwrap_or(8).clamp(1, 32) as u32;
        let include = get_bool(req, "includeMessages").unwrap_or(false);
        let started = Instant::now();
        let (mut pt, mut ct, mut rounds) = (0u64, 0u64, 0u32);
        let cancel = ctx.cancel();
        loop {
            ctx.queued(true);
            let res = {
                let _slot = self.slots.acquire(&cancel, Engine::slot_wait(req))?;
                ctx.queued(false);
                self.client.chat(&conn, &cr, &cancel, &mut |t, th| ctx.text(t, th))
            };
            let res = match res {
                Ok(r) => r,
                Err(e) => {
                    log(&format!("op=chat conn={} model={} status={} ms={}", conn.name, cr.model, e.code, started.elapsed().as_millis()));
                    return Err(e);
                }
            };
            pt += res.prompt_tokens;
            ct += res.completion_tokens;
            let auto = !script_tools.is_empty() && !res.calls.is_empty() && res.calls.iter().all(|c| script_tools.contains(&c.name));
            let results = if auto {
                if rounds >= max_rounds {
                    return Err(AiError::new(code::TOOL, format!("Mehr als {max_rounds} Werkzeugrunden (maxRounds)")).with(json!({"rounds": rounds})));
                }
                ctx.tools(&res.calls)
            } else {
                None
            };
            let Some(results) = results else {
                log(&format!(
                    "op=chat conn={} model={} status=ok rounds={rounds} tokens={}/{} ms={}",
                    conn.name,
                    cr.model,
                    pt,
                    ct,
                    started.elapsed().as_millis()
                ));
                let mut out = res.to_json(&conn);
                out["usage"] = json!({"promptTokens": pt, "completionTokens": ct, "totalTokens": pt + ct});
                out["durationMs"] = json!(started.elapsed().as_millis() as u64);
                out["rounds"] = json!(rounds);
                if include || rounds > 0 {
                    let mut msgs: Vec<Value> = cr.messages.iter().map(msg_json).collect();
                    msgs.push(backend::assistant_message(&res.text, &res.calls));
                    out["messages"] = Value::Array(msgs);
                }
                return Ok(out);
            };
            let results = results?;
            rounds += 1;
            cr.messages.push(backend::Msg { role: "assistant".into(), text: res.text.clone(), calls: res.calls.clone(), ..Default::default() });
            for (c, r) in res.calls.iter().zip(results) {
                cr.messages.push(backend::Msg {
                    role: "tool".into(),
                    text: r,
                    tool_call_id: Some(c.id.clone()),
                    name: Some(c.name.clone()),
                    ..Default::default()
                });
            }
        }
    }

    // ---- Strukturierte Ausgabe ----------------------------------------------------------------------------------------

    pub fn op_json(&self, req: &Value, ctx: &mut dyn Ctx) -> Res<Value> {
        let schema = match req.get("schema") {
            None | Some(Value::Null) => None,
            Some(Value::Object(o)) => Some(Value::Object(o.clone())),
            Some(Value::String(s)) if s.trim().is_empty() => None,
            Some(Value::String(s)) => Some(serde_json::from_str::<Value>(s).ok().filter(|v| v.is_object()).ok_or_else(|| invalid("schema ist kein JSON-Objekt"))?),
            Some(_) => return Err(invalid("schema muss ein JSON-Objekt sein")),
        };
        let retries = get_u64(req, "retries").unwrap_or(1).min(3);
        let mut r = req.clone();
        r["format"] = schema.clone().unwrap_or_else(|| json!("json"));
        if r.get("tools").is_some() {
            return Err(invalid("AI.JSON: keine Werkzeuge (dafür AI.Chat)"));
        }
        let hint = match &schema {
            Some(s) => format!("Antworte ausschließlich mit JSON, das genau diesem JSON-Schema entspricht, ohne weiteren Text:\n{s}"),
            None => "Antworte ausschließlich mit gültigem JSON, ohne weiteren Text.".to_string(),
        };
        if get_bool(req, "instruct").unwrap_or(true) {
            r["system"] = json!(match get_text(req, "system") {
                Some(s) => format!("{s}\n\n{hint}"),
                None => hint,
            });
        }
        let mut attempts = 0;
        loop {
            attempts += 1;
            let out = self.op_chat(&r, ctx)?;
            let text = out["text"].as_str().unwrap_or("").to_string();
            let parsed = schema::extract_json(&text);
            let problems = match (&parsed, &schema) {
                (None, _) => vec!["keine gültige JSON-Antwort".to_string()],
                (Some(v), Some(s)) => schema::validate(v, s),
                (Some(_), None) => vec![],
            };
            if problems.is_empty() {
                let mut o = out;
                o["json"] = parsed.unwrap_or(Value::Null);
                o["attempts"] = json!(attempts);
                o.as_object_mut().map(|m| m.remove("messages"));
                return Ok(o);
            }
            if attempts > retries {
                return Err(AiError::new(code::RESPONSE, "Die Antwort entspricht nicht dem verlangten JSON")
                    .with(json!({"problems": problems, "attempts": attempts, "text": clip(&text, 500)})));
            }
            // Korrekturrunde mit dem Fehlerbild
            let mut msgs = match r.get("messages") {
                Some(Value::Array(a)) => a.clone(),
                Some(Value::String(s)) => vec![json!({"role": "user", "content": s})],
                Some(o @ Value::Object(_)) => vec![o.clone()],
                _ => vec![],
            };
            msgs.push(json!({"role": "assistant", "content": text}));
            msgs.push(json!({"role": "user", "content": format!("Die Antwort war ungültig: {}. Antworte erneut, nur mit gültigem JSON.", problems.join("; "))}));
            r["messages"] = Value::Array(msgs);
        }
    }

    // ---- Embeddings ---------------------------------------------------------------------------------------------------

    pub fn op_embed(&self, req: &Value, ctx: &mut dyn Ctx) -> Res<Value> {
        let conn = self.conn(get_text(req, "connection"))?;
        let model = conn.model_or(get_text(req, "model"), "embed")?;
        let (inputs, single) = match req.get("input") {
            Some(Value::String(s)) if !s.is_empty() => (vec![s.clone()], true),
            Some(Value::Array(a)) if !a.is_empty() => (
                a.iter().map(|x| x.as_str().map(str::to_string).ok_or_else(|| invalid("input: Liste von Texten"))).collect::<Res<Vec<_>>>()?,
                false,
            ),
            _ => return Err(invalid("input fehlt (Text oder Liste von Texten)")),
        };
        if inputs.len() > 10_000 {
            return Err(AiError::new(code::LIMIT, "Höchstens 10 000 Texte je Aufruf"));
        }
        let normalize = get_bool(req, "normalize").unwrap_or(true);
        let started = Instant::now();
        let cancel = ctx.cancel();
        ctx.queued(true);
        let _slot = self.slots.acquire(&cancel, Engine::slot_wait(req))?;
        ctx.queued(false);
        let r = self.client.embed(&conn, &model, &inputs, get_u64(req, "dimensions"), normalize, get_u64(req, "timeoutMs"), &cancel, &mut |d, t| {
            ctx.progress(d, t)
        });
        let (vecs, tokens) = match r {
            Ok(x) => x,
            Err(e) => {
                log(&format!("op=embed conn={} model={model} status={} n={}", conn.name, e.code, inputs.len()));
                return Err(e);
            }
        };
        log(&format!("op=embed conn={} model={model} status=ok n={} ms={}", conn.name, inputs.len(), started.elapsed().as_millis()));
        let dims = vecs.first().map(|v| v.len()).unwrap_or(0);
        let mut out = json!({"model": model, "dimensions": dims, "count": vecs.len(), "normalized": normalize,
                             "usage": {"promptTokens": tokens}, "durationMs": started.elapsed().as_millis() as u64,
                             "connection": if conn.implicit { "" } else { conn.name.as_str() }});
        if single {
            out["embedding"] = vector_json(&vecs[0]);
        } else {
            out["embeddings"] = Value::Array(vecs.iter().map(|v| vector_json(v)).collect());
        }
        Ok(out)
    }

    // ---- Aufträge -----------------------------------------------------------------------------------------------------

    fn run_item(&self, kind: &str, req: &Value, ctx: &mut dyn Ctx) -> Res<Value> {
        match kind {
            "chat" => self.op_chat(req, ctx),
            "json" => self.op_json(req, ctx),
            "embed" => self.op_embed(req, ctx),
            other => Err(invalid(format!("Auftragsart unbekannt: {other} (chat, json, embed, batch)"))),
        }
    }

    fn job_start(self: &Arc<Self>, req: &Value) -> Res<Value> {
        let kind = get_text(req, "kind").unwrap_or_else(|| "chat".into());
        let request = req.get("request").cloned().unwrap_or_else(|| json!({}));
        let owner = get_text(req, "owner").unwrap_or_default();
        let label = get_text(req, "label").unwrap_or_default();
        let tool_timeout = Duration::from_millis(get_u64(req, "toolTimeoutMs").unwrap_or(120_000).clamp(1_000, 3_600_000));
        if !matches!(kind.as_str(), "chat" | "json" | "embed" | "batch") {
            return Err(invalid(format!("Auftragsart unbekannt: {kind} (chat, json, embed, batch)")));
        }
        if kind == "batch" {
            let item_kind = get_text(req, "itemKind").unwrap_or_else(|| "chat".into());
            if !matches!(item_kind.as_str(), "chat" | "json" | "embed") {
                return Err(invalid(format!("itemKind unbekannt: {item_kind} (chat, json, embed)")));
            }
            let items = req.get("items").and_then(|i| i.as_array()).cloned().ok_or_else(|| invalid("items fehlt (Liste von Anfragen)"))?;
            if items.is_empty() || items.len() > 10_000 {
                return Err(invalid("items: 1 bis 10 000 Anfragen"));
            }
            let parallel = get_u64(req, "parallel").unwrap_or(2).clamp(1, 16) as usize;
            let job = self.jobs.create("batch", &owner, &label, false, tool_timeout, items.len())?;
            let eng = self.clone();
            let j = job.clone();
            std::thread::spawn(move || {
                j.set_state(State::Running);
                let next = Arc::new(Mutex::new(0usize));
                let results = Arc::new(Mutex::new(vec![Value::Null; items.len()]));
                let failed = Arc::new(Mutex::new(0usize));
                let items = Arc::new(items);
                let mut workers = vec![];
                for _ in 0..parallel.min(items.len()) {
                    let (eng, j, next, results, failed, items, item_kind) =
                        (eng.clone(), j.clone(), next.clone(), results.clone(), failed.clone(), items.clone(), item_kind.clone());
                    workers.push(std::thread::spawn(move || loop {
                        let i = {
                            let mut n = next.lock().unwrap_or_else(|e| e.into_inner());
                            if *n >= items.len() || j.cancel.is_cancelled() {
                                return;
                            }
                            *n += 1;
                            *n - 1
                        };
                        let mut ctx = ItemCtx(j.clone());
                        let r = eng.run_item(&item_kind, &items[i], &mut ctx);
                        let v = match r {
                            Ok(v) => v,
                            Err(e) => {
                                *failed.lock().unwrap_or_else(|e| e.into_inner()) += 1;
                                json!({"error": e.to_json()})
                            }
                        };
                        results.lock().unwrap_or_else(|e| e.into_inner())[i] = v;
                        j.update(|d| d.done += 1);
                    }));
                }
                for w in workers {
                    let _ = w.join();
                }
                if j.cancel.is_cancelled() {
                    j.finish(Err(AiError::new(code::CANCELLED, "Abgebrochen")));
                    return;
                }
                let res = results.lock().unwrap_or_else(|e| e.into_inner()).clone();
                let f = *failed.lock().unwrap_or_else(|e| e.into_inner());
                log(&format!("op=batch job={} n={} failed={f}", j.id, res.len()));
                j.finish(Ok(json!({"results": res, "count": res.len(), "failed": f})));
            });
            return Ok(json!({"job": job.id, "kind": "batch", "total": job.data.lock().map(|d| d.total).unwrap_or(0)}));
        }
        let (_, scripts) = normalize_tools(request.get("tools").unwrap_or(&Value::Null))?;
        let job = self.jobs.create(&kind, &owner, &label, !scripts.is_empty(), tool_timeout, 1)?;
        let eng = self.clone();
        let j = job.clone();
        std::thread::spawn(move || {
            let mut ctx = JobCtx(j.clone());
            j.set_state(State::Running);
            let r = eng.run_item(&kind, &request, &mut ctx);
            if r.is_ok() {
                j.update(|d| d.done = 1);
            }
            j.finish(r);
        });
        Ok(json!({"job": job.id, "kind": job.kind}))
    }

    /// Auftrag zur Anfrage; mit `owner` nur Aufträge dieses Besitzers (FileMaker-Sitzung), sonst wie unbekannt.
    fn owned(&self, req: &Value) -> Res<Arc<Job>> {
        let id = get_text(req, "job").ok_or_else(|| invalid("job fehlt"))?;
        let job = self.jobs.get(&id)?;
        if let Some(o) = get_text(req, "owner") {
            if !job.owner.is_empty() && job.owner != o {
                return Err(AiError::new(code::JOB_UNKNOWN, format!("Auftrag unbekannt oder freigegeben: {id}")).with(json!({"job": id})));
            }
        }
        Ok(job)
    }

    fn job_result(&self, req: &Value) -> Res<Value> {
        let job = self.owned(req)?;
        let id = job.id.clone();
        let d = job.data.lock().unwrap_or_else(|e| e.into_inner());
        match d.state {
            State::Done => Ok(d.result.clone().unwrap_or(Value::Null)),
            State::Error | State::Cancelled => Err(d.error.clone().unwrap_or_else(|| AiError::new(code::INTERNAL, "Auftrag ohne Ergebnis"))),
            s => Err(AiError::new(code::JOB_RUNNING, "Der Auftrag läuft noch").with(json!({"job": id, "state": s.name()}))),
        }
    }
}

fn msg_json(m: &backend::Msg) -> Value {
    let mut o = json!({"role": m.role});
    if m.images.is_empty() {
        o["content"] = json!(m.text);
    } else {
        let mut parts = vec![];
        if !m.text.is_empty() {
            parts.push(json!({"type": "text", "text": m.text}));
        }
        for i in &m.images {
            parts.push(json!({"type": "image_url", "image_url": {"url": format!("data:{};base64,{}", i.mime, i.b64)}}));
        }
        o["content"] = Value::Array(parts);
    }
    if !m.calls.is_empty() {
        o["tool_calls"] = Value::Array(m.calls.iter().map(backend::Call::to_openai).collect());
    }
    if let Some(id) = &m.tool_call_id {
        o["tool_call_id"] = json!(id);
    }
    if m.role == "tool" {
        if let Some(n) = &m.name {
            o["name"] = json!(n);
        }
    }
    o
}

fn handle(engine: &Arc<Engine>, op: &str, req: &Value) -> Res<Value> {
    match op {
        "hello" => Ok(json!({
            "engine": "gfm-ai-engine",
            "version": env!("CARGO_PKG_VERSION"),
            "protocol": 1,
            "pid": std::process::id(),
            "ops": OPS,
            "policy": engine.client.policy.to_json(),
            "connectorDefault": CONNECTOR_DEFAULT,
            "ollamaDefault": backend::OLLAMA_DEFAULT,
        })),
        "ping" => Ok(json!({"pong": true})),
        "policy" => Ok(engine.client.policy.to_json()),
        "connect" => engine.connect(req),
        "disconnect" => {
            let name = get_text(req, "name").unwrap_or_else(|| "default".into());
            let removed = engine.conns.lock().unwrap_or_else(|e| e.into_inner()).remove(&name).is_some();
            Ok(json!({"name": name, "removed": removed}))
        }
        "connections" => Ok(engine.connections()),
        "status" => {
            let c = engine.conn(get_text(req, "connection"))?;
            let mut s = engine.client.status(&c);
            s["engine"] = json!({"slotsInUse": engine.slots.in_use(), "maxParallel": engine.client.policy.max_parallel, "jobs": engine.jobs.all().len()});
            Ok(s)
        }
        "hosts" => engine.client.hosts(&engine.conn(get_text(req, "connection"))?),
        "models" => engine.client.models(
            &engine.conn(get_text(req, "connection"))?,
            get_bool(req, "details").unwrap_or(true),
            get_text(req, "capability").as_deref(),
        ),
        "model" => {
            let c = engine.conn(get_text(req, "connection"))?;
            let m = c.model_or(get_text(req, "model"), "chat")?;
            engine.client.model_info(&c, &m)
        }
        "chat" => engine.op_chat(req, &mut SyncCtx(Arc::new(Cancel::default()))),
        "json" => engine.op_json(req, &mut SyncCtx(Arc::new(Cancel::default()))),
        "embed" => engine.op_embed(req, &mut SyncCtx(Arc::new(Cancel::default()))),
        "job.start" => engine.job_start(req),
        "job.status" => {
            let advance = !get_bool(req, "peek").unwrap_or(false);
            Ok(engine.owned(req)?.status(advance, get_u64(req, "since").map(|s| s as usize), get_bool(req, "text").unwrap_or(true), true))
        }
        "job.wait" => {
            let id = engine.owned(req)?.id.clone();
            let t = Duration::from_millis(get_u64(req, "timeoutMs").unwrap_or(1_000).min(60_000));
            engine.jobs.wait(&id, t, get_u64(req, "since").map(|s| s as usize))
        }
        "job.result" => engine.job_result(req),
        "job.cancel" => {
            let id = get_text(req, "job").ok_or_else(|| invalid("job fehlt"))?;
            if id == "*" {
                let owner = get_text(req, "owner");
                let mut n = 0;
                for j in engine.jobs.all() {
                    if owner.as_ref().map(|o| *o == j.owner).unwrap_or(true) && !j.data.lock().map(|d| d.state.terminal()).unwrap_or(true) {
                        j.cancel.cancel();
                        j.cond.notify_all();
                        n += 1;
                    }
                }
                return Ok(json!({"cancelled": n}));
            }
            let j = engine.owned(req)?;
            let running = !j.data.lock().map(|d| d.state.terminal()).unwrap_or(true);
            j.cancel.cancel();
            j.cond.notify_all();
            log(&format!("op=job.cancel job={id}"));
            Ok(json!({"job": id, "cancelled": running}))
        }
        "job.release" => {
            let id = get_text(req, "job").ok_or_else(|| invalid("job fehlt"))?;
            if id == "*" {
                // alle Aufträge eines Besitzers (Ende der FileMaker-Sitzung)
                let owner = get_text(req, "owner").ok_or_else(|| invalid("owner fehlt"))?;
                let mut n = 0;
                for j in engine.jobs.all().iter().filter(|j| j.owner == owner) {
                    if engine.jobs.release(&j.id).is_ok() {
                        n += 1;
                    }
                }
                return Ok(json!({"released": n}));
            }
            let id = engine.owned(req)?.id.clone();
            engine.jobs.release(&id)
        }
        "job.list" => {
            let owner = get_text(req, "owner");
            Ok(Value::Array(
                engine
                    .jobs
                    .all()
                    .iter()
                    .filter(|j| owner.as_ref().map(|o| *o == j.owner).unwrap_or(true))
                    .map(|j| {
                        let mut s = j.status(false, None, false, false);
                        s.as_object_mut().map(|m| m.remove("delta"));
                        s
                    })
                    .collect(),
            ))
        }
        "job.tool_result" => {
            let id = engine.owned(req)?.id.clone();
            let call = get_text(req, "callId").ok_or_else(|| invalid("callId fehlt"))?;
            let result = match req.get("result") {
                Some(Value::String(s)) => s.clone(),
                Some(Value::Null) | None => String::new(),
                Some(v) => v.to_string(),
            };
            engine.jobs.tool_result(&id, &call, result)
        }
        "jobs.poll" => {
            let ids: Vec<String> = req.get("jobs").and_then(|j| j.as_array()).map(|a| a.iter().filter_map(|x| x.as_str().map(str::to_string)).collect()).unwrap_or_default();
            Ok(engine.jobs.poll(&ids))
        }
        _ => Err(invalid(format!("Unbekannte Operation: {op}"))),
    }
}

/// Operationen, die auf Server oder Aufträge warten, laufen in eigenen Threads; die übrigen sofort und damit in
/// Eingangsreihenfolge (`connect` gehört dazu, damit eine direkt folgende Anfrage die Verbindung schon kennt).
fn blocking(op: &str) -> bool {
    matches!(op, "status" | "hosts" | "models" | "model" | "chat" | "json" | "embed" | "job.wait")
}

fn respond(out: &Mutex<std::io::Stdout>, id: &Value, result: Res<Value>) {
    let v = match result {
        Ok(r) => json!({"id": id, "ok": true, "result": r}),
        Err(e) => json!({"id": id, "ok": false, "error": e.to_json()}),
    };
    let mut line = serde_json::to_vec(&v).unwrap_or_else(|_| b"{\"ok\":false}".to_vec());
    line.push(b'\n');
    let mut o = out.lock().unwrap_or_else(|e| e.into_inner());
    let _ = o.write_all(&line);
    let _ = o.flush();
}

fn log(msg: &str) {
    let mut e = std::io::stderr().lock();
    let _ = writeln!(e, "{} gfm-ai-engine {msg}", chrono::Utc::now().format("%Y-%m-%dT%H:%M:%SZ"));
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.iter().any(|a| a == "--version") {
        println!("gfm-ai-engine {}", env!("CARGO_PKG_VERSION"));
        return;
    }
    let policy_path = args.iter().position(|a| a == "--policy").and_then(|i| args.get(i + 1)).cloned();
    let policy = policy::Policy::load(policy_path.as_deref());
    log(&format!(
        "start version={} policy={} mode={}{}",
        env!("CARGO_PKG_VERSION"),
        if policy.loaded { "file" } else { "none" },
        if policy.mode == policy::Mode::Lan { "lan" } else { "local" },
        policy.problem.as_ref().map(|p| format!(" problem=\"{}\"", clip(p, 120))).unwrap_or_default()
    ));
    let engine = Arc::new(Engine::new(policy));
    let out = Arc::new(Mutex::new(std::io::stdout()));
    let stdin = std::io::stdin();
    let mut reader = stdin.lock();
    let mut buf: Vec<u8> = Vec::new();
    loop {
        buf.clear();
        let n = match (&mut reader).take(MAX_LINE as u64 + 1).read_until(b'\n', &mut buf) {
            Ok(n) => n,
            Err(_) => break,
        };
        if n == 0 {
            break;
        }
        if buf.len() > MAX_LINE {
            respond(&out, &Value::Null, Err(AiError::new(code::LIMIT, "Anfrage zu groß")));
            // Rest der Zeile verwerfen
            let mut skip = Vec::new();
            let _ = reader.read_until(b'\n', &mut skip);
            continue;
        }
        let line = String::from_utf8_lossy(&buf);
        let line = line.trim();
        if line.is_empty() {
            continue;
        }
        let req: Value = match serde_json::from_str(line) {
            Ok(v) => v,
            Err(_) => {
                respond(&out, &Value::Null, Err(invalid("Anfrage ist kein JSON")));
                continue;
            }
        };
        let id = req.get("id").cloned().unwrap_or(Value::Null);
        let op = get_text(&req, "op").unwrap_or_default();
        if op == "shutdown" {
            engine.jobs.cancel_all();
            respond(&out, &id, Ok(json!({"bye": true})));
            break;
        }
        if blocking(&op) {
            let (engine, out) = (engine.clone(), out.clone());
            std::thread::spawn(move || {
                let r = handle(&engine, &op, &req);
                respond(&out, &id, r);
            });
        } else {
            let r = handle(&engine, &op, &req);
            respond(&out, &id, r);
        }
    }
    engine.jobs.cancel_all();
    log("stop");
}

#[cfg(test)]
mod tests;
