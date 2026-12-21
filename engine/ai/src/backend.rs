//! Verbindungen und Übersetzung zu den KI-Servern.
//!
//! Drei Arten, eine einheitliche Schnittstelle zum Plugin:
//! - `ollama`: Ollama direkt über die eigene API (`/api/chat`, `/api/embed`, `/api/tags`, `/api/show`, `/api/ps`).
//! - `openai`: beliebiger OpenAI-kompatibler Endpunkt (`chat/completions`, `embeddings`, `models`), z. B. Ollama
//!   unter `/v1/`, LM Studio, llama.cpp, vLLM.
//! - `connector`: Schall AI Local Connector (lokale API, OpenAI-kompatibel) mit seinen Erweiterungen
//!   `schall/status` und `schall/hosts`; API-Schlüssel des Connectors als Bearer.
//!
//! Nachrichten nimmt die Engine im OpenAI- wie im Ollama-Format an und übersetzt sie für das Ziel. Bilder gehen nur
//! als Daten (Base64 bzw. `data:`-URL); Adressen lädt die Engine nie nach.

use crate::http::{self, Cancel, Opts, Url};
use crate::policy::Policy;
use crate::proto::{clip, code, get_bool, get_f64, get_text, get_u64, invalid, AiError, Res};
use base64::Engine as _;
use serde_json::{json, Map, Value};
use std::collections::HashMap;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

pub const OLLAMA_DEFAULT: &str = "http://127.0.0.1:11434";
const MAX_LINE: usize = 8 * 1024 * 1024;
const MAX_JSON: usize = 32 * 1024 * 1024;
const EMBED_BATCH: usize = 64;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Ollama,
    OpenAI,
    Connector,
}

impl Kind {
    pub fn name(self) -> &'static str {
        match self {
            Kind::Ollama => "ollama",
            Kind::OpenAI => "openai",
            Kind::Connector => "connector",
        }
    }
}

#[derive(Clone)]
pub struct Conn {
    pub name: String,
    pub kind: Kind,
    pub url: Url,
    api_key: Option<String>,
    pub model: Option<String>,
    pub embed_model: Option<String>,
    pub vision_model: Option<String>,
    pub timeout_ms: u64,
    pub idle_ms: u64,
    pub connect_ms: u64,
    pub pin: Option<[u8; 32]>,
    pub verify: bool,
    /// Connector: bevorzugter KI-Rechner (Kopfzeile `X-Schall-Host`)
    pub host: Option<String>,
    pub allow_cloud_models: bool,
    pub implicit: bool,
}

impl Conn {
    pub fn implicit_ollama() -> Conn {
        Conn {
            name: String::new(),
            kind: Kind::Ollama,
            url: Url::parse(OLLAMA_DEFAULT).expect("fest"),
            api_key: None,
            model: None,
            embed_model: None,
            vision_model: None,
            timeout_ms: 600_000,
            idle_ms: 300_000,
            connect_ms: 3_000,
            pin: None,
            verify: true,
            host: None,
            allow_cloud_models: false,
            implicit: true,
        }
    }

    pub fn from_json(name: &str, v: &Value) -> Res<Conn> {
        let o = v.as_object().ok_or_else(|| invalid("Verbindung: JSON-Objekt erwartet"))?;
        const KEYS: &[&str] = &[
            "type", "url", "apiKey", "model", "embeddingModel", "visionModel", "timeoutMs", "idleTimeoutMs", "connectTimeoutMs",
            "tlsPin", "verifyTls", "host", "allowCloudModels",
        ];
        for k in o.keys() {
            if !KEYS.contains(&k.as_str()) {
                return Err(invalid(format!("Verbindung: unbekannter Schlüssel {k}")));
            }
        }
        let kind = match get_text(v, "type").unwrap_or_else(|| "ollama".into()).to_ascii_lowercase().as_str() {
            "ollama" => Kind::Ollama,
            "openai" | "openai-compatible" | "custom" => Kind::OpenAI,
            "connector" | "schall" | "local-connector" => Kind::Connector,
            other => return Err(invalid(format!("type: ollama, openai oder connector, nicht {other}"))),
        };
        let url_text = match (get_text(v, "url"), kind) {
            (Some(u), _) => u,
            (None, Kind::Ollama) => OLLAMA_DEFAULT.to_string(),
            (None, Kind::Connector) => crate::CONNECTOR_DEFAULT.to_string(),
            (None, Kind::OpenAI) => return Err(invalid("url fehlt (OpenAI-kompatibler Endpunkt, z. B. http://127.0.0.1:1234/v1/)")),
        };
        let mut url = Url::parse(&url_text).ok_or_else(|| invalid(format!("url ist keine gültige http(s)-Adresse: {url_text}")))?;
        if kind == Kind::Connector && url.path == "/" {
            url.path = "/v1/".into();
        }
        let api_key = get_text(v, "apiKey");
        if let Some(k) = &api_key {
            if k.len() > 4096 || k.chars().any(|c| c.is_control() || c == ' ') {
                return Err(invalid("apiKey enthält ungültige Zeichen"));
            }
        }
        if kind == Kind::Connector && api_key.is_none() {
            return Err(AiError::new(code::AUTH, "Der Local Connector verlangt einen API-Schlüssel (apiKey)").with(json!({"reason": "missing_key"})));
        }
        let pin = match get_text(v, "tlsPin") {
            Some(p) => Some(http::parse_pin(&p).ok_or_else(|| invalid("tlsPin: SHA-256-Fingerabdruck mit 64 Hexzeichen"))?),
            None => None,
        };
        let host = get_text(v, "host");
        if let Some(h) = &host {
            if !http::header_ok("X-Schall-Host", h) || h.len() > 128 {
                return Err(invalid("host ungültig"));
            }
        }
        let ms = |k: &str, d: u64, lo: u64, hi: u64| get_u64(v, k).unwrap_or(d).clamp(lo, hi);
        Ok(Conn {
            name: name.to_string(),
            kind,
            url,
            api_key,
            model: get_text(v, "model"),
            embed_model: get_text(v, "embeddingModel"),
            vision_model: get_text(v, "visionModel"),
            timeout_ms: ms("timeoutMs", 600_000, 1_000, 3_600_000),
            idle_ms: ms("idleTimeoutMs", 300_000, 1_000, 1_800_000),
            connect_ms: ms("connectTimeoutMs", 5_000, 200, 60_000),
            pin,
            verify: get_bool(v, "verifyTls").unwrap_or(true),
            host,
            allow_cloud_models: get_bool(v, "allowCloudModels").unwrap_or(false),
            implicit: false,
        })
    }

    pub fn to_json(&self) -> Value {
        json!({
            "name": if self.implicit { "" } else { self.name.as_str() },
            "type": self.kind.name(),
            "url": self.url.base(),
            "apiKey": if self.api_key.is_some() { json!("gesetzt") } else { Value::Null },
            "model": self.model,
            "embeddingModel": self.embed_model,
            "visionModel": self.vision_model,
            "timeoutMs": self.timeout_ms,
            "idleTimeoutMs": self.idle_ms,
            "tlsPin": self.pin.map(|p| http::hex(&p)),
            "verifyTls": self.verify,
            "host": self.host,
            "allowCloudModels": self.allow_cloud_models,
            "implicit": self.implicit,
            "nativeEndpoint": self.native_endpoint(),
        })
    }

    /// Endpunkt für „KI-Konto konfigurieren“ (Modellanbieter Benutzerdefiniert), endet mit `/`.
    pub fn native_endpoint(&self) -> String {
        match self.kind {
            Kind::Ollama => format!("{}/v1/", self.url.base()),
            _ => format!("{}/", self.url.base()),
        }
    }

    pub fn opts(&self, timeout_ms: Option<u64>) -> Opts {
        let total = timeout_ms.unwrap_or(self.timeout_ms).clamp(1_000, 3_600_000);
        Opts {
            connect_timeout: Duration::from_millis(self.connect_ms),
            idle_timeout: Duration::from_millis(self.idle_ms.min(total)),
            total_timeout: Duration::from_millis(total),
            verify_tls: self.verify,
            pin: self.pin,
            max_body: MAX_JSON,
        }
    }

    fn headers(&self) -> Vec<(String, String)> {
        let mut h = vec![];
        if let Some(k) = &self.api_key {
            h.push(("Authorization".into(), format!("Bearer {k}")));
        }
        if let (Kind::Connector, Some(host)) = (self.kind, &self.host) {
            h.push(("X-Schall-Host".into(), host.clone()));
        }
        h
    }

    pub fn model_or(&self, given: Option<String>, which: &str) -> Res<String> {
        let fallback = match which {
            "embed" => self.embed_model.clone().or_else(|| self.model.clone()),
            "vision" => self.vision_model.clone().or_else(|| self.model.clone()),
            _ => self.model.clone(),
        };
        given.or(fallback).ok_or_else(|| {
            AiError::new(code::NOT_CONFIGURED, "Kein Modell angegeben (Parameter modell oder model in AI.Connect)").with(json!({"connection": self.name}))
        })
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Nachrichten
// ---------------------------------------------------------------------------------------------------------------------

#[derive(Debug, Clone)]
pub struct Image {
    pub mime: String,
    pub b64: String,
}

#[derive(Debug, Clone)]
pub struct Call {
    pub id: String,
    pub name: String,
    pub args: Value,
}

impl Call {
    pub fn to_openai(&self) -> Value {
        json!({"id": self.id, "type": "function", "function": {"name": self.name, "arguments": args_text(&self.args)}})
    }
    pub fn to_simple(&self) -> Value {
        json!({"id": self.id, "name": self.name, "arguments": self.args})
    }
}

fn args_text(v: &Value) -> String {
    match v {
        Value::String(s) => s.clone(),
        other => serde_json::to_string(other).unwrap_or_else(|_| "{}".into()),
    }
}

#[derive(Debug, Clone, Default)]
pub struct Msg {
    pub role: String,
    pub text: String,
    pub images: Vec<Image>,
    pub calls: Vec<Call>,
    pub tool_call_id: Option<String>,
    pub name: Option<String>,
}

fn mime_of(bytes: &[u8]) -> &'static str {
    if bytes.starts_with(&[0x89, b'P', b'N', b'G']) {
        "image/png"
    } else if bytes.starts_with(&[0xFF, 0xD8]) {
        "image/jpeg"
    } else if bytes.starts_with(b"GIF8") {
        "image/gif"
    } else if bytes.len() > 12 && &bytes[0..4] == b"RIFF" && &bytes[8..12] == b"WEBP" {
        "image/webp"
    } else {
        "application/octet-stream"
    }
}

/// Bild aus Base64 oder `data:`-URL. Adressen (http/https) werden abgelehnt.
pub fn image_from(text: &str, mime_hint: Option<&str>) -> Res<Image> {
    let t = text.trim();
    if t.starts_with("http://") || t.starts_with("https://") || t.starts_with("file:") {
        return Err(invalid("Bilder nur als Daten (Base64 oder data:-URL); Adressen lädt die AI Engine nicht"));
    }
    let (mime, data) = if let Some(rest) = t.strip_prefix("data:") {
        let (head, data) = rest.split_once(',').ok_or_else(|| invalid("data:-URL ohne Daten"))?;
        if !head.ends_with(";base64") {
            return Err(invalid("data:-URL muss Base64 sein"));
        }
        (Some(head.trim_end_matches(";base64").to_string()), data)
    } else {
        (mime_hint.map(str::to_string), t)
    };
    let clean: String = data.chars().filter(|c| !c.is_whitespace()).collect();
    let bytes = base64::engine::general_purpose::STANDARD
        .decode(clean.as_bytes())
        .map_err(|_| invalid("Bilddaten sind kein gültiges Base64"))?;
    if bytes.is_empty() {
        return Err(invalid("Bild ist leer"));
    }
    let detected = mime_of(&bytes);
    let mime = mime.filter(|m| m.starts_with("image/")).unwrap_or_else(|| detected.to_string());
    if !mime.starts_with("image/") {
        return Err(invalid("Bildformat nicht erkannt (PNG, JPEG, GIF oder WebP)"));
    }
    Ok(Image { mime, b64: clean })
}

fn parse_call(v: &Value, i: usize) -> Res<Call> {
    let f = v.get("function").unwrap_or(v);
    let name = get_text(f, "name").ok_or_else(|| invalid("tool_calls: name fehlt"))?;
    let args = match f.get("arguments") {
        Some(Value::String(s)) => serde_json::from_str(s).unwrap_or(Value::String(s.clone())),
        Some(v) => v.clone(),
        None => json!({}),
    };
    let id = get_text(v, "id").unwrap_or_else(|| format!("call_{}", i + 1));
    Ok(Call { id, name, args })
}

/// Nachrichten aus Text (eine Benutzernachricht), einer Nachricht oder einer Liste.
pub fn parse_messages(input: &Value) -> Res<Vec<Msg>> {
    let list: Vec<Value> = match input {
        Value::String(s) => {
            if s.trim().is_empty() {
                return Err(invalid("Eingabe ist leer"));
            }
            return Ok(vec![Msg { role: "user".into(), text: s.clone(), ..Default::default() }]);
        }
        Value::Array(a) => a.clone(),
        Value::Object(_) => vec![input.clone()],
        _ => return Err(invalid("nachrichten: Text, JSON-Objekt oder JSON-Array")),
    };
    if list.is_empty() {
        return Err(invalid("nachrichten ist leer"));
    }
    if list.len() > 512 {
        return Err(AiError::new(code::LIMIT, "Höchstens 512 Nachrichten"));
    }
    let mut out = vec![];
    for (i, m) in list.iter().enumerate() {
        if let Value::String(s) = m {
            out.push(Msg { role: "user".into(), text: s.clone(), ..Default::default() });
            continue;
        }
        let o = m.as_object().ok_or_else(|| invalid(format!("Nachricht {}: JSON-Objekt erwartet", i + 1)))?;
        let role = get_text(m, "role").unwrap_or_else(|| "user".into()).to_ascii_lowercase();
        let role = match role.as_str() {
            "system" | "developer" => "system",
            "user" => "user",
            "assistant" | "model" => "assistant",
            "tool" | "function" => "tool",
            other => return Err(invalid(format!("Nachricht {}: unbekannte Rolle {other}", i + 1))),
        }
        .to_string();
        let mut msg = Msg { role, ..Default::default() };
        match o.get("content") {
            None | Some(Value::Null) => {}
            Some(Value::String(s)) => msg.text = s.clone(),
            Some(Value::Array(parts)) => {
                let mut texts = vec![];
                for p in parts {
                    match p {
                        Value::String(s) => texts.push(s.clone()),
                        Value::Object(_) => {
                            let ty = get_text(p, "type").unwrap_or_default();
                            match ty.as_str() {
                                "text" | "input_text" | "output_text" => texts.push(get_text(p, "text").unwrap_or_default()),
                                "image_url" | "input_image" => {
                                    let url = match p.get("image_url") {
                                        Some(Value::String(s)) => s.clone(),
                                        Some(o) => get_text(o, "url").unwrap_or_default(),
                                        None => get_text(p, "url").unwrap_or_default(),
                                    };
                                    msg.images.push(image_from(&url, None)?);
                                }
                                "image" => {
                                    if let Some(src) = p.get("source") {
                                        msg.images.push(image_from(&get_text(src, "data").unwrap_or_default(), get_text(src, "media_type").as_deref())?);
                                    } else {
                                        msg.images.push(image_from(&get_text(p, "data").unwrap_or_default(), get_text(p, "mime").as_deref())?);
                                    }
                                }
                                other => return Err(invalid(format!("Nachricht {}: unbekannter Inhaltstyp {other}", i + 1))),
                            }
                        }
                        _ => return Err(invalid(format!("Nachricht {}: Inhaltsteil ungültig", i + 1))),
                    }
                }
                msg.text = texts.join("\n");
            }
            Some(other) => msg.text = serde_json::to_string(other).unwrap_or_default(),
        }
        if let Some(Value::Array(imgs)) = o.get("images") {
            for im in imgs {
                match im {
                    Value::String(s) => msg.images.push(image_from(s, None)?),
                    Value::Object(_) => msg.images.push(image_from(&get_text(im, "data").unwrap_or_default(), get_text(im, "mime").as_deref())?),
                    _ => return Err(invalid("images: Liste von Base64-Texten")),
                }
            }
        }
        if msg.images.len() > 16 {
            return Err(AiError::new(code::LIMIT, "Höchstens 16 Bilder je Nachricht"));
        }
        if let Some(Value::Array(calls)) = o.get("tool_calls") {
            for (j, c) in calls.iter().enumerate() {
                msg.calls.push(parse_call(c, j)?);
            }
        }
        msg.tool_call_id = get_text(m, "tool_call_id");
        msg.name = get_text(m, "name").or_else(|| get_text(m, "tool_name"));
        out.push(msg);
    }
    // Ollama kennt keine tool_call_id: Werkzeugname aus dem vorangehenden Aufruf ergänzen
    let mut names: HashMap<String, String> = HashMap::new();
    for m in out.iter_mut() {
        for c in &m.calls {
            names.insert(c.id.clone(), c.name.clone());
        }
        if m.role == "tool" && m.name.is_none() {
            if let Some(id) = &m.tool_call_id {
                m.name = names.get(id).cloned();
            }
        }
    }
    Ok(out)
}

pub fn assistant_message(text: &str, calls: &[Call]) -> Value {
    let mut m = json!({"role": "assistant", "content": text});
    if !calls.is_empty() {
        m["tool_calls"] = Value::Array(calls.iter().map(Call::to_openai).collect());
    }
    m
}

// ---------------------------------------------------------------------------------------------------------------------
// Anfrage und Ergebnis
// ---------------------------------------------------------------------------------------------------------------------

#[derive(Debug, Clone, Default)]
pub struct ChatReq {
    pub model: String,
    pub messages: Vec<Msg>,
    pub system: Option<String>,
    pub tools: Vec<Value>,
    pub tool_choice: Option<Value>,
    pub format: Option<Value>,
    pub temperature: Option<f64>,
    pub top_p: Option<f64>,
    pub top_k: Option<u64>,
    pub seed: Option<u64>,
    pub max_tokens: Option<u64>,
    pub stop: Vec<String>,
    pub think: Option<Value>,
    pub keep_alive: Option<Value>,
    pub num_ctx: Option<u64>,
    pub options: Map<String, Value>,
    pub timeout_ms: Option<u64>,
}

/// Werkzeugdefinitionen: OpenAI-Format, vereinfachtes Format `{name, description, parameters}` oder
/// FileMaker-Script-Werkzeuge `{type: "script", name, description, parameters, script}` (die Script-Angaben hat das
/// Plugin schon geprüft; für das Modell zählt nur die Funktion).
pub fn normalize_tools(v: &Value) -> Res<(Vec<Value>, Vec<String>)> {
    let list = match v {
        Value::Null => return Ok((vec![], vec![])),
        Value::Array(a) => a,
        _ => return Err(invalid("tools muss ein JSON-Array sein")),
    };
    if list.len() > 64 {
        return Err(AiError::new(code::LIMIT, "Höchstens 64 Werkzeuge"));
    }
    let mut tools = vec![];
    let mut scripts = vec![];
    for t in list {
        let ty = get_text(t, "type").unwrap_or_else(|| "function".into());
        let f = if ty == "function" && t.get("function").is_some() { t.get("function").unwrap() } else { t };
        let name = get_text(f, "name").ok_or_else(|| invalid("Werkzeug ohne name"))?;
        if name.len() > 64 || !name.chars().all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-') {
            return Err(invalid(format!("Werkzeugname ungültig: {name} (nur A–Z, a–z, 0–9, _ und -, höchstens 64 Zeichen)")));
        }
        if ty == "script" {
            scripts.push(name.clone());
        } else if ty != "function" {
            return Err(invalid(format!("Werkzeugtyp {ty} unbekannt (function oder script)")));
        }
        let params = f.get("parameters").cloned().unwrap_or_else(|| json!({"type": "object", "properties": {}}));
        let mut func = json!({"name": name, "parameters": params});
        if let Some(d) = get_text(f, "description") {
            func["description"] = json!(d);
        }
        tools.push(json!({"type": "function", "function": func}));
    }
    Ok((tools, scripts))
}

pub fn chat_req(v: &Value, conn: &Conn) -> Res<ChatReq> {
    let mut r = ChatReq { model: conn.model_or(get_text(v, "model"), if has_images(v) { "vision" } else { "chat" })?, ..Default::default() };
    r.messages = parse_messages(v.get("messages").unwrap_or(&Value::Null))?;
    r.system = get_text(v, "system");
    if let Some(t) = v.get("tools") {
        r.tools = normalize_tools(t)?.0;
    }
    r.tool_choice = v.get("toolChoice").cloned().filter(|x| !x.is_null());
    r.format = match v.get("format") {
        None | Some(Value::Null) => None,
        Some(Value::String(s)) if s.is_empty() || s == "text" => None,
        Some(Value::String(s)) if s == "json" => Some(json!("json")),
        Some(Value::Object(o)) => Some(Value::Object(o.clone())),
        Some(_) => return Err(invalid("format: \"json\" oder ein JSON-Schema-Objekt")),
    };
    r.temperature = get_f64(v, "temperature");
    r.top_p = get_f64(v, "topP");
    r.top_k = get_u64(v, "topK");
    r.seed = get_u64(v, "seed");
    r.max_tokens = get_u64(v, "maxTokens");
    r.num_ctx = get_u64(v, "numCtx");
    r.stop = match v.get("stop") {
        Some(Value::String(s)) if !s.is_empty() => vec![s.clone()],
        Some(Value::Array(a)) => a.iter().filter_map(|x| x.as_str().map(str::to_string)).take(8).collect(),
        _ => vec![],
    };
    r.think = v.get("think").cloned().filter(|x| !x.is_null());
    r.keep_alive = v.get("keepAlive").cloned().filter(|x| !x.is_null());
    if let Some(Value::Object(o)) = v.get("options") {
        r.options = o.clone();
    }
    r.timeout_ms = get_u64(v, "timeoutMs");
    Ok(r)
}

fn has_images(v: &Value) -> bool {
    let s = v.get("messages").map(|m| m.to_string()).unwrap_or_default();
    s.contains("\"images\"") || s.contains("image_url") || s.contains("\"type\":\"image\"") || s.contains("input_image")
}

#[derive(Debug, Clone, Default)]
pub struct ChatResult {
    pub text: String,
    pub thinking: String,
    pub calls: Vec<Call>,
    pub finish: String,
    pub prompt_tokens: u64,
    pub completion_tokens: u64,
    pub model: String,
    pub host: Option<String>,
    pub ms: u64,
}

impl ChatResult {
    pub fn to_json(&self, conn: &Conn) -> Value {
        let tps = if self.ms > 0 && self.completion_tokens > 0 {
            json!((self.completion_tokens as f64 * 10_000.0 / self.ms as f64).round() / 10.0)
        } else {
            Value::Null
        };
        let mut o = json!({
            "text": self.text,
            "message": assistant_message(&self.text, &self.calls),
            "toolCalls": self.calls.iter().map(Call::to_simple).collect::<Vec<_>>(),
            "finishReason": self.finish,
            "usage": {"promptTokens": self.prompt_tokens, "completionTokens": self.completion_tokens, "totalTokens": self.prompt_tokens + self.completion_tokens},
            "model": self.model,
            "connection": if conn.implicit { "" } else { conn.name.as_str() },
            "host": self.host,
            "durationMs": self.ms,
            "tokensPerSecond": tps,
        });
        if !self.thinking.is_empty() {
            o["thinking"] = json!(self.thinking);
        }
        o
    }
}

/// Fortschritt während des Streamens: Text- und Denk-Deltas.
pub type Sink<'a> = &'a mut dyn FnMut(&str, &str);

// ---------------------------------------------------------------------------------------------------------------------
// Fehler der Server
// ---------------------------------------------------------------------------------------------------------------------

fn server_message(body: &[u8]) -> (String, Option<String>) {
    let text = String::from_utf8_lossy(body).to_string();
    if let Ok(v) = serde_json::from_str::<Value>(&text) {
        match v.get("error") {
            Some(Value::String(s)) => return (s.clone(), v.get("code").and_then(|c| c.as_str()).map(str::to_string)),
            Some(e @ Value::Object(_)) => {
                let msg = get_text(e, "message").unwrap_or_default();
                let code = get_text(e, "code").or_else(|| get_text(e, "type"));
                return (msg, code);
            }
            _ => {}
        }
        if let Some(m) = get_text(&v, "message") {
            return (m, None);
        }
    }
    (text.trim().to_string(), None)
}

/// Gleicher Modellname bis auf Ollamas Vorgabe-Tag `:latest` (der Connector listet die Namen mit Tag).
pub(crate) fn same_model(listed: &str, wanted: &str) -> bool {
    let base = |n: &str| n.strip_suffix(":latest").map(str::to_string).unwrap_or_else(|| n.to_string());
    listed == wanted || base(listed) == base(wanted)
}

pub fn http_error(status: u16, body: &[u8], retry_after: Option<&str>, schall_code: Option<&str>, model: Option<&str>) -> AiError {
    let (msg, srv_code) = server_message(body);
    let sc = schall_code.map(str::to_string).or(srv_code.clone()).unwrap_or_default();
    let lower = msg.to_ascii_lowercase();
    let msg_c = clip(&msg, 400);
    // Codes des Schall AI Local Connectors (`schall-error-code`, local_api_v1) gehen vor dem HTTP-Status.
    let (c, text) = if (300..400).contains(&status) {
        (code::SERVER, "Der Server leitet weiter; die AI Engine folgt keinen Weiterleitungen".to_string())
    } else if matches!(sc.as_str(), "cloud_model_denied" | "model_disabled" | "host_denied") {
        (code::POLICY, format!("Vom Connector nicht freigegeben: {msg_c}"))
    } else if sc == "host_not_found" {
        (code::NOT_CONFIGURED, format!("KI-Rechner im Connector nicht verfügbar: {msg_c}"))
    } else if sc == "connector_paused" || sc == "auth_locked" {
        (code::BUSY, format!("Connector nimmt gerade keine Anfragen an: {msg_c}"))
    } else if matches!(sc.as_str(), "image_url_denied" | "unsupported_content" | "unsupported_tool" | "unsupported_input" | "unsupported_parameter")
        || sc.starts_with("invalid_") && sc != "invalid_api_key"
    {
        (code::INVALID_REQUEST, format!("Anfrage vom Server abgelehnt: {msg_c}"))
    } else if status == 401 || status == 403 || sc == "unauthorized" || sc == "invalid_api_key" {
        (code::AUTH, format!("Zugriff abgelehnt ({status}): API-Schlüssel fehlt oder ist ungültig"))
    } else if sc == "model_not_available" || sc == "model_not_found" || (status == 404 && (lower.contains("model") || lower.contains("not found") && model.is_some())) {
        (code::MODEL_NOT_FOUND, format!("Modell nicht verfügbar: {}", model.unwrap_or("?")))
    } else if sc == "model_capability" || lower.contains("does not support") {
        (code::MODEL_CAPABILITY, format!("Das Modell kann das nicht: {msg_c}"))
    } else if status == 429 || status == 503 || sc == "capacity_busy" || sc == "rate_limited" {
        (code::BUSY, format!("Server ausgelastet ({status}){}", if msg_c.is_empty() { String::new() } else { format!(": {msg_c}") }))
    } else if status == 408 || status == 504 {
        (code::TIMEOUT, format!("Zeitüberschreitung beim Server ({status})"))
    } else if status == 413 {
        (code::LIMIT, "Anfrage zu groß für den Server".to_string())
    } else {
        (code::SERVER, format!("Server lehnt ab ({status}){}", if msg_c.is_empty() { String::new() } else { format!(": {msg_c}") }))
    };
    let mut d = json!({"status": status});
    if !msg_c.is_empty() {
        d["serverMessage"] = json!(msg_c);
    }
    if !sc.is_empty() {
        d["serverCode"] = json!(sc);
    }
    if let Some(r) = retry_after.and_then(|r| r.trim().parse::<u64>().ok()) {
        d["retryAfter"] = json!(r);
    }
    if let Some(m) = model {
        d["model"] = json!(m);
    }
    AiError::new(c, text).with(d)
}

// ---------------------------------------------------------------------------------------------------------------------
// Client
// ---------------------------------------------------------------------------------------------------------------------

#[derive(Debug, Clone)]
pub struct ModelMeta {
    pub capabilities: Option<Vec<String>>,
    pub remote: bool,
}

pub struct Client {
    pub policy: Policy,
    caps: Mutex<HashMap<String, (Instant, ModelMeta)>>,
}

fn is_cloud_name(model: &str) -> bool {
    model.to_ascii_lowercase().contains("cloud")
}

impl Client {
    pub fn new(policy: Policy) -> Client {
        Client { policy, caps: Mutex::new(HashMap::new()) }
    }

    fn send_json(&self, conn: &Conn, method: &str, rel: &str, body: Option<&Value>, timeout_ms: Option<u64>, cancel: &Arc<Cancel>) -> Res<http::Response> {
        let path = conn.url.join(rel);
        let bytes = match body {
            Some(b) => serde_json::to_vec(b).map_err(|e| AiError::new(code::INTERNAL, e.to_string()))?,
            None => vec![],
        };
        http::send(&self.policy, &conn.url, method, &path, &conn.headers(), &bytes, &conn.opts(timeout_ms), cancel)
            .map_err(|e| e.detail_set("connection", json!(conn.name)))
    }

    fn get_json(&self, conn: &Conn, rel: &str, body: Option<&Value>, timeout_ms: u64, model: Option<&str>) -> Res<Value> {
        let cancel = Arc::new(Cancel::default());
        let method = if body.is_some() { "POST" } else { "GET" };
        let mut r = self.send_json(conn, method, rel, body, Some(timeout_ms), &cancel)?;
        let data = r.body.read_all(MAX_JSON)?;
        if !(200..300).contains(&r.status) {
            return Err(http_error(r.status, &data, r.header("retry-after"), r.header("schall-error-code"), model));
        }
        serde_json::from_slice(&data).map_err(|_| AiError::new(code::RESPONSE, "Antwort ist kein gültiges JSON").with(json!({"path": rel})))
    }

    // ---- Status, Rechner, Modelle -------------------------------------------------------------------------------------

    pub fn status(&self, conn: &Conn) -> Value {
        let started = Instant::now();
        let mut out = json!({"connection": if conn.implicit { "" } else { conn.name.as_str() }, "type": conn.kind.name(), "url": conn.url.base(),
                             "nativeEndpoint": conn.native_endpoint()});
        let r = match conn.kind {
            Kind::Ollama => self.get_json(conn, "api/version", None, 5_000, None).map(|v| {
                out["version"] = v.get("version").cloned().unwrap_or(Value::Null);
                if let Ok(ps) = self.get_json(conn, "api/ps", None, 3_000, None) {
                    out["loadedModels"] = json!(ps.get("models").and_then(|m| m.as_array()).map(|a| a.len()).unwrap_or(0));
                }
            }),
            Kind::OpenAI => self.get_json(conn, "models", None, 5_000, None).map(|v| {
                out["models"] = json!(v.get("data").and_then(|d| d.as_array()).map(|a| a.len()).unwrap_or(0));
            }),
            Kind::Connector => self.get_json(conn, "schall/status", None, 5_000, None).map(|v| {
                for k in ["version", "protocol", "hosts", "capacity", "localApi", "ollama", "models", "paused"] {
                    if let Some(x) = v.get(k) {
                        out[k] = x.clone();
                    }
                }
            }),
        };
        out["latencyMs"] = json!(started.elapsed().as_millis() as u64);
        match r {
            Ok(()) => out["reachable"] = json!(true),
            Err(e) => {
                out["reachable"] = json!(false);
                out["error"] = e.to_json();
            }
        }
        out
    }

    pub fn hosts(&self, conn: &Conn) -> Res<Value> {
        match conn.kind {
            Kind::Connector => {
                let v = self.get_json(conn, "schall/hosts", None, 10_000, None)?;
                Ok(v.get("hosts").cloned().unwrap_or(v))
            }
            _ => {
                let s = self.status(conn);
                Ok(json!([{
                    "id": "local", "name": conn.url.bare_host(), "url": conn.url.base(), "type": conn.kind.name(),
                    "reachable": s["reachable"], "version": s.get("version").cloned().unwrap_or(Value::Null),
                    "latencyMs": s["latencyMs"], "error": s.get("error").cloned().unwrap_or(Value::Null),
                }]))
            }
        }
    }

    fn ollama_show(&self, conn: &Conn, model: &str) -> Res<Value> {
        self.get_json(conn, "api/show", Some(&json!({"model": model})), 15_000, Some(model))
    }

    fn model_entry_from_show(name: &str, tag: Option<&Value>, show: Option<&Value>) -> Value {
        let mut e = json!({"name": name});
        if let Some(t) = tag {
            let d = t.get("details").cloned().unwrap_or(json!({}));
            e["family"] = d.get("family").cloned().unwrap_or(Value::Null);
            e["parameterSize"] = d.get("parameter_size").cloned().unwrap_or(Value::Null);
            e["quantization"] = d.get("quantization_level").cloned().unwrap_or(Value::Null);
            e["format"] = d.get("format").cloned().unwrap_or(Value::Null);
            e["sizeBytes"] = t.get("size").cloned().unwrap_or(Value::Null);
            e["modifiedAt"] = t.get("modified_at").cloned().unwrap_or(Value::Null);
            e["digest"] = t.get("digest").cloned().unwrap_or(Value::Null);
            if t.get("remote_host").is_some() || t.get("remote_model").is_some() {
                e["cloud"] = json!(true);
            }
        }
        if let Some(s) = show {
            e["capabilities"] = s.get("capabilities").cloned().unwrap_or(json!([]));
            if let Some(mi) = s.get("model_info").and_then(|m| m.as_object()) {
                for (k, v) in mi {
                    if k.ends_with(".context_length") && e.get("contextLength").is_none() {
                        e["contextLength"] = v.clone();
                    }
                    if k.ends_with(".embedding_length") && e.get("embeddingLength").is_none() {
                        e["embeddingLength"] = v.clone();
                    }
                }
            }
            if s.get("remote_host").is_some() || s.get("remote_model").is_some() {
                e["cloud"] = json!(true);
            }
        }
        if is_cloud_name(name) {
            e["cloud"] = json!(true);
        }
        e
    }

    pub fn models(&self, conn: &Conn, details: bool, capability: Option<&str>) -> Res<Value> {
        let mut list: Vec<Value> = match conn.kind {
            Kind::Ollama => {
                let tags = self.get_json(conn, "api/tags", None, 15_000, None)?;
                let loaded: Vec<String> = self
                    .get_json(conn, "api/ps", None, 3_000, None)
                    .ok()
                    .and_then(|p| p.get("models").and_then(|m| m.as_array()).cloned())
                    .unwrap_or_default()
                    .iter()
                    .filter_map(|m| get_text(m, "name"))
                    .collect();
                let mut out = vec![];
                for t in tags.get("models").and_then(|m| m.as_array()).cloned().unwrap_or_default().iter().take(500) {
                    let name = get_text(t, "name").or_else(|| get_text(t, "model")).unwrap_or_default();
                    let show = if details || capability.is_some() { self.ollama_show(conn, &name).ok() } else { None };
                    if let Some(s) = &show {
                        self.remember(conn, &name, s);
                    }
                    let mut e = Client::model_entry_from_show(&name, Some(t), show.as_ref());
                    e["loaded"] = json!(loaded.contains(&name));
                    out.push(e);
                }
                out
            }
            Kind::OpenAI | Kind::Connector => {
                let v = self.get_json(conn, "models", None, 15_000, None)?;
                v.get("data")
                    .and_then(|d| d.as_array())
                    .cloned()
                    .unwrap_or_default()
                    .iter()
                    .map(|m| {
                        let mut e = json!({"name": get_text(m, "id").unwrap_or_default()});
                        // Erweiterungen des Connectors (siehe Connector: local_api) unverändert übernehmen
                        for (k, src) in [("capabilities", "capabilities"), ("contextLength", "context_length"), ("host", "host"), ("hostName", "host_name"),
                                         ("loaded", "loaded"), ("family", "family"), ("parameterSize", "parameter_size"), ("quantization", "quantization"),
                                         ("sizeBytes", "size_bytes"), ("remote", "remote")] {
                            if let Some(x) = m.get(src) {
                                e[k] = x.clone();
                            }
                        }
                        if let Some(o) = m.get("owned_by") {
                            e["ownedBy"] = o.clone();
                        }
                        e
                    })
                    .collect()
            }
        };
        if let Some(cap) = capability {
            list.retain(|m| m.get("capabilities").and_then(|c| c.as_array()).map(|a| a.iter().any(|x| x.as_str() == Some(cap))).unwrap_or(false));
        }
        Ok(Value::Array(list))
    }

    pub fn model_info(&self, conn: &Conn, model: &str) -> Res<Value> {
        match conn.kind {
            Kind::Ollama => {
                let show = self.ollama_show(conn, model)?;
                self.remember(conn, model, &show);
                let mut e = Client::model_entry_from_show(model, None, Some(&show));
                if let Some(d) = show.get("details") {
                    e["family"] = d.get("family").cloned().unwrap_or(Value::Null);
                    e["parameterSize"] = d.get("parameter_size").cloned().unwrap_or(Value::Null);
                    e["quantization"] = d.get("quantization_level").cloned().unwrap_or(Value::Null);
                    e["format"] = d.get("format").cloned().unwrap_or(Value::Null);
                }
                e["parameters"] = show.get("parameters").cloned().unwrap_or(Value::Null);
                Ok(e)
            }
            _ => {
                let all = self.models(conn, true, None)?;
                let a = all.as_array();
                // erst genau, dann mit Ollamas Vorgabe-Tag (`embeddinggemma` = `embeddinggemma:latest`)
                a.and_then(|a| a.iter().find(|m| m["name"].as_str() == Some(model)))
                    .or_else(|| a.and_then(|a| a.iter().find(|m| m["name"].as_str().is_some_and(|n| same_model(n, model)))))
                    .cloned()
                    .ok_or_else(|| AiError::new(code::MODEL_NOT_FOUND, format!("Modell nicht verfügbar: {model}")).with(json!({"model": model})))
            }
        }
    }

    fn cache_key(conn: &Conn, model: &str) -> String {
        format!("{}|{}|{}", conn.url.base(), conn.host.clone().unwrap_or_default(), model)
    }

    fn remember(&self, conn: &Conn, model: &str, show: &Value) {
        let caps = show.get("capabilities").and_then(|c| c.as_array()).map(|a| a.iter().filter_map(|x| x.as_str().map(str::to_string)).collect());
        let remote = show.get("remote_host").is_some() || show.get("remote_model").is_some();
        self.caps
            .lock()
            .unwrap_or_else(|e| e.into_inner())
            .insert(Client::cache_key(conn, model), (Instant::now(), ModelMeta { capabilities: caps, remote }));
    }

    /// Fähigkeiten eines Modells (zwischengespeichert, 5 Minuten); None, wenn der Server sie nicht nennt.
    pub fn meta(&self, conn: &Conn, model: &str) -> Res<ModelMeta> {
        let key = Client::cache_key(conn, model);
        if let Some((t, m)) = self.caps.lock().unwrap_or_else(|e| e.into_inner()).get(&key) {
            if t.elapsed() < Duration::from_secs(300) {
                return Ok(m.clone());
            }
        }
        let meta = match conn.kind {
            Kind::Ollama => {
                let show = self.ollama_show(conn, model)?;
                self.remember(conn, model, &show);
                return Ok(self.caps.lock().unwrap_or_else(|e| e.into_inner()).get(&key).map(|x| x.1.clone()).unwrap());
            }
            Kind::Connector => match self.model_info(conn, model) {
                Ok(m) => ModelMeta {
                    capabilities: m.get("capabilities").and_then(|c| c.as_array()).map(|a| a.iter().filter_map(|x| x.as_str().map(str::to_string)).collect()),
                    remote: false,
                },
                Err(e) if e.code == code::MODEL_NOT_FOUND => return Err(e),
                Err(_) => ModelMeta { capabilities: None, remote: false },
            },
            Kind::OpenAI => ModelMeta { capabilities: None, remote: false },
        };
        self.caps.lock().unwrap_or_else(|e| e.into_inner()).insert(key, (Instant::now(), meta.clone()));
        Ok(meta)
    }

    /// Vorabprüfung: keine Cloud-Modelle ohne Freigabe; benötigte Fähigkeiten vorhanden.
    pub fn check_model(&self, conn: &Conn, model: &str, need: &[&str]) -> Res<()> {
        // Der Connector lehnt Cloud-Modelle selbst ab; die Engine prüft den Namen trotzdem vorab.
        if matches!(conn.kind, Kind::Ollama | Kind::Connector) && !conn.allow_cloud_models && is_cloud_name(model) {
            return Err(cloud_error(model));
        }
        if conn.kind == Kind::OpenAI && need.is_empty() {
            return Ok(());
        }
        let meta = self.meta(conn, model)?;
        if conn.kind == Kind::Ollama && meta.remote && !conn.allow_cloud_models {
            return Err(cloud_error(model));
        }
        if let Some(caps) = &meta.capabilities {
            for n in need {
                if !caps.iter().any(|c| c == n) {
                    let what = match *n {
                        "vision" => "Bilder",
                        "tools" => "Werkzeuge (Tool Calling)",
                        "embedding" => "Embeddings",
                        "completion" => "Textantworten",
                        _ => n,
                    };
                    return Err(AiError::new(code::MODEL_CAPABILITY, format!("Das Modell {model} unterstützt keine {what}"))
                        .with(json!({"model": model, "missing": n, "capabilities": caps})));
                }
            }
        }
        Ok(())
    }

    // ---- Chat ---------------------------------------------------------------------------------------------------------

    pub fn chat(&self, conn: &Conn, req: &ChatReq, cancel: &Arc<Cancel>, sink: Sink) -> Res<ChatResult> {
        let mut need = vec![];
        if req.messages.iter().any(|m| !m.images.is_empty()) {
            need.push("vision");
        }
        if !req.tools.is_empty() {
            need.push("tools");
        }
        self.check_model(conn, &req.model, &need)?;
        let started = Instant::now();
        let mut res = match conn.kind {
            Kind::Ollama => self.chat_ollama(conn, req, cancel, sink)?,
            Kind::OpenAI | Kind::Connector => self.chat_openai(conn, req, cancel, sink)?,
        };
        res.ms = started.elapsed().as_millis() as u64;
        if res.model.is_empty() {
            res.model = req.model.clone();
        }
        Ok(res)
    }

    fn ollama_body(req: &ChatReq) -> Value {
        let mut msgs = vec![];
        if let Some(s) = &req.system {
            msgs.push(json!({"role": "system", "content": s}));
        }
        for m in &req.messages {
            let mut o = json!({"role": m.role, "content": m.text});
            if !m.images.is_empty() {
                o["images"] = Value::Array(m.images.iter().map(|i| json!(i.b64)).collect());
            }
            if !m.calls.is_empty() {
                o["tool_calls"] = Value::Array(m.calls.iter().map(|c| json!({"function": {"name": c.name, "arguments": c.args}})).collect());
            }
            if m.role == "tool" {
                if let Some(n) = &m.name {
                    o["tool_name"] = json!(n);
                }
            }
            msgs.push(o);
        }
        let mut body = json!({"model": req.model, "messages": msgs, "stream": true});
        if !req.tools.is_empty() {
            body["tools"] = Value::Array(req.tools.clone());
        }
        if let Some(f) = &req.format {
            body["format"] = f.clone();
        }
        if let Some(t) = &req.think {
            body["think"] = t.clone();
        }
        if let Some(k) = &req.keep_alive {
            body["keep_alive"] = k.clone();
        }
        let mut opt = req.options.clone();
        let mut set = |k: &str, v: Value| {
            opt.entry(k.to_string()).or_insert(v);
        };
        if let Some(x) = req.temperature {
            set("temperature", json!(x));
        }
        if let Some(x) = req.top_p {
            set("top_p", json!(x));
        }
        if let Some(x) = req.top_k {
            set("top_k", json!(x));
        }
        if let Some(x) = req.seed {
            set("seed", json!(x));
        }
        if let Some(x) = req.max_tokens {
            set("num_predict", json!(x));
        }
        if let Some(x) = req.num_ctx {
            set("num_ctx", json!(x));
        }
        if !req.stop.is_empty() {
            set("stop", json!(req.stop));
        }
        if !opt.is_empty() {
            body["options"] = Value::Object(opt);
        }
        body
    }

    fn chat_ollama(&self, conn: &Conn, req: &ChatReq, cancel: &Arc<Cancel>, sink: Sink) -> Res<ChatResult> {
        let body = Client::ollama_body(req);
        let mut r = self.send_json(conn, "POST", "api/chat", Some(&body), req.timeout_ms, cancel)?;
        if !(200..300).contains(&r.status) {
            let data = r.body.read_all(1024 * 1024).unwrap_or_default();
            return Err(http_error(r.status, &data, r.header("retry-after"), r.header("schall-error-code"), Some(&req.model)));
        }
        let mut res = ChatResult::default();
        let mut done = false;
        while let Some(line) = r.body.read_line(MAX_LINE)? {
            if line.iter().all(|b| b.is_ascii_whitespace()) {
                continue;
            }
            let v: Value = serde_json::from_slice(&line).map_err(|_| AiError::new(code::RESPONSE, "Antwortzeile ist kein JSON"))?;
            if let Some(e) = v.get("error") {
                let msg = e.as_str().map(str::to_string).unwrap_or_else(|| get_text(e, "message").unwrap_or_default());
                let c = get_text(&v, "code").unwrap_or_default();
                let lower = msg.to_ascii_lowercase();
                let code_ = if c == "whitespace_loop" { code::RESPONSE } else if lower.contains("not found") { code::MODEL_NOT_FOUND } else { code::SERVER };
                return Err(AiError::new(code_, format!("Fehler während der Antwort: {}", clip(&msg, 300))).with(json!({"serverCode": c, "model": req.model})));
            }
            if let Some(m) = v.get("message") {
                let t = get_text(m, "content").unwrap_or_default();
                let th = get_text(m, "thinking").unwrap_or_default();
                if !t.is_empty() || !th.is_empty() {
                    res.text.push_str(&t);
                    res.thinking.push_str(&th);
                    sink(&t, &th);
                }
                if let Some(Value::Array(calls)) = m.get("tool_calls") {
                    for c in calls {
                        let n = res.calls.len();
                        res.calls.push(parse_call(c, n)?);
                    }
                }
            }
            if get_bool(&v, "done") == Some(true) {
                done = true;
                res.finish = get_text(&v, "done_reason").unwrap_or_else(|| "stop".into());
                res.prompt_tokens = get_u64(&v, "prompt_eval_count").unwrap_or(0);
                res.completion_tokens = get_u64(&v, "eval_count").unwrap_or(0);
                res.model = get_text(&v, "model").unwrap_or_default();
                break;
            }
        }
        if !done {
            return Err(AiError::new(code::RESPONSE, "Antwort unvollständig (Verbindung vor dem Ende geschlossen)").with(json!({"reason": "incomplete"})));
        }
        if !res.calls.is_empty() {
            res.finish = "tool_calls".into();
        }
        Ok(res)
    }

    fn openai_body(req: &ChatReq) -> Value {
        let mut msgs = vec![];
        if let Some(s) = &req.system {
            msgs.push(json!({"role": "system", "content": s}));
        }
        for m in &req.messages {
            let mut o = json!({"role": m.role});
            if m.images.is_empty() {
                o["content"] = if m.text.is_empty() && !m.calls.is_empty() { Value::Null } else { json!(m.text) };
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
                o["tool_calls"] = Value::Array(m.calls.iter().map(Call::to_openai).collect());
            }
            if m.role == "tool" {
                o["tool_call_id"] = json!(m.tool_call_id.clone().unwrap_or_default());
                if let Some(n) = &m.name {
                    o["name"] = json!(n);
                }
            }
            msgs.push(o);
        }
        let mut body = json!({"model": req.model, "messages": msgs, "stream": true, "stream_options": {"include_usage": true}});
        if !req.tools.is_empty() {
            body["tools"] = Value::Array(req.tools.clone());
            if let Some(tc) = &req.tool_choice {
                body["tool_choice"] = tc.clone();
            }
        }
        match &req.format {
            Some(Value::String(_)) => body["response_format"] = json!({"type": "json_object"}),
            Some(schema @ Value::Object(_)) => {
                body["response_format"] = json!({"type": "json_schema", "json_schema": {"name": "result", "schema": schema, "strict": true}})
            }
            _ => {}
        }
        if let Some(x) = req.temperature {
            body["temperature"] = json!(x);
        }
        if let Some(x) = req.top_p {
            body["top_p"] = json!(x);
        }
        if let Some(x) = req.seed {
            body["seed"] = json!(x);
        }
        if let Some(x) = req.max_tokens {
            body["max_tokens"] = json!(x);
        }
        if !req.stop.is_empty() {
            body["stop"] = json!(req.stop);
        }
        match &req.think {
            Some(Value::String(s)) => body["reasoning_effort"] = json!(s),
            Some(Value::Bool(false)) => body["reasoning_effort"] = json!("none"),
            _ => {}
        }
        // Weitere Felder ausdrücklich durchreichen (z. B. presence_penalty); Ollama-Optionen als options
        for (k, v) in &req.options {
            if body.get(k).is_none() {
                body[k] = v.clone();
            }
        }
        body
    }

    fn chat_openai(&self, conn: &Conn, req: &ChatReq, cancel: &Arc<Cancel>, sink: Sink) -> Res<ChatResult> {
        let body = Client::openai_body(req);
        let mut r = self.send_json(conn, "POST", "chat/completions", Some(&body), req.timeout_ms, cancel)?;
        if !(200..300).contains(&r.status) {
            let data = r.body.read_all(1024 * 1024).unwrap_or_default();
            return Err(http_error(r.status, &data, r.header("retry-after"), r.header("schall-error-code"), Some(&req.model)));
        }
        let host = r.header("x-schall-host").map(str::to_string);
        let sse = r.header("content-type").map(|c| c.contains("text/event-stream")).unwrap_or(false);
        let mut res = ChatResult { host, ..Default::default() };
        if !sse {
            // Server ohne Streaming: ganze Antwort
            let data = r.body.read_all(MAX_JSON)?;
            let v: Value = serde_json::from_slice(&data).map_err(|_| AiError::new(code::RESPONSE, "Antwort ist kein gültiges JSON"))?;
            let ch = v.get("choices").and_then(|c| c.get(0)).cloned().unwrap_or(Value::Null);
            let m = ch.get("message").cloned().unwrap_or(Value::Null);
            res.text = get_text(&m, "content").unwrap_or_default();
            res.thinking = get_text(&m, "reasoning").or_else(|| get_text(&m, "reasoning_content")).unwrap_or_default();
            if let Some(Value::Array(calls)) = m.get("tool_calls") {
                for (i, c) in calls.iter().enumerate() {
                    res.calls.push(parse_call(c, i)?);
                }
            }
            res.finish = get_text(&ch, "finish_reason").unwrap_or_else(|| "stop".into());
            if let Some(u) = v.get("usage") {
                res.prompt_tokens = get_u64(u, "prompt_tokens").unwrap_or(0);
                res.completion_tokens = get_u64(u, "completion_tokens").unwrap_or(0);
            }
            res.model = get_text(&v, "model").unwrap_or_default();
            sink(&res.text, &res.thinking);
            return Ok(res);
        }
        // Teilaufrufe je Index sammeln
        let mut parts: Vec<(String, String, String)> = vec![];
        let mut done = false;
        while let Some(line) = r.body.read_line(MAX_LINE)? {
            let Some(data) = line.strip_prefix(b"data:") else { continue };
            let data = data.trim_ascii();
            if data == b"[DONE]" {
                done = true;
                break;
            }
            if data.is_empty() {
                continue;
            }
            let v: Value = serde_json::from_slice(data).map_err(|_| AiError::new(code::RESPONSE, "Ereignis ist kein JSON"))?;
            if let Some(e) = v.get("error") {
                let (msg, c) = server_message(serde_json::to_string(&json!({"error": e})).unwrap_or_default().as_bytes());
                let c = c.unwrap_or_default();
                let code_ = match c.as_str() {
                    "whitespace_loop" | "incomplete_response" => code::RESPONSE,
                    "capacity_busy" => code::BUSY,
                    "upstream_timeout" => code::TIMEOUT,
                    _ => code::SERVER,
                };
                return Err(AiError::new(code_, format!("Fehler während der Antwort: {}", clip(&msg, 300))).with(json!({"serverCode": c, "model": req.model})));
            }
            if res.model.is_empty() {
                res.model = get_text(&v, "model").unwrap_or_default();
            }
            if let Some(u) = v.get("usage").filter(|u| !u.is_null()) {
                res.prompt_tokens = get_u64(u, "prompt_tokens").unwrap_or(res.prompt_tokens);
                res.completion_tokens = get_u64(u, "completion_tokens").unwrap_or(res.completion_tokens);
            }
            let Some(ch) = v.get("choices").and_then(|c| c.get(0)) else { continue };
            if let Some(d) = ch.get("delta") {
                let t = get_text(d, "content").unwrap_or_default();
                let th = get_text(d, "reasoning").or_else(|| get_text(d, "reasoning_content")).unwrap_or_default();
                if !t.is_empty() || !th.is_empty() {
                    res.text.push_str(&t);
                    res.thinking.push_str(&th);
                    sink(&t, &th);
                }
                if let Some(Value::Array(tcs)) = d.get("tool_calls") {
                    for tc in tcs {
                        let idx = get_u64(tc, "index").unwrap_or(parts.len() as u64) as usize;
                        while parts.len() <= idx {
                            parts.push(Default::default());
                        }
                        if let Some(id) = get_text(tc, "id") {
                            parts[idx].0 = id;
                        }
                        if let Some(f) = tc.get("function") {
                            if let Some(n) = get_text(f, "name") {
                                parts[idx].1.push_str(&n);
                            }
                            match f.get("arguments") {
                                Some(Value::String(a)) => parts[idx].2.push_str(a),
                                Some(o @ Value::Object(_)) => parts[idx].2.push_str(&o.to_string()),
                                _ => {}
                            }
                        }
                    }
                }
            }
            if let Some(f) = get_text(ch, "finish_reason") {
                res.finish = f;
            }
        }
        if !done && res.finish.is_empty() {
            return Err(AiError::new(code::RESPONSE, "Antwort unvollständig (Verbindung vor dem Ende geschlossen)").with(json!({"reason": "incomplete"})));
        }
        for (i, (id, name, args)) in parts.into_iter().enumerate() {
            if name.is_empty() {
                continue;
            }
            let a = if args.trim().is_empty() { json!({}) } else { serde_json::from_str(&args).unwrap_or(Value::String(args)) };
            res.calls.push(Call { id: if id.is_empty() { format!("call_{}", i + 1) } else { id }, name, args: a });
        }
        if res.finish.is_empty() {
            res.finish = "stop".into();
        }
        if !res.calls.is_empty() {
            res.finish = "tool_calls".into();
        }
        Ok(res)
    }

    // ---- Embeddings ---------------------------------------------------------------------------------------------------

    /// Vektoren für alle Texte (in Teilen zu 64); `progress(fertig, gesamt)` nach jedem Teil.
    pub fn embed(
        &self,
        conn: &Conn,
        model: &str,
        inputs: &[String],
        dimensions: Option<u64>,
        normalize: bool,
        timeout_ms: Option<u64>,
        cancel: &Arc<Cancel>,
        progress: &mut dyn FnMut(usize, usize),
    ) -> Res<(Vec<Vec<f64>>, u64)> {
        if inputs.is_empty() {
            return Err(invalid("Kein Text für Embeddings"));
        }
        self.check_model(conn, model, if conn.kind == Kind::OpenAI { &[] } else { &["embedding"] })?;
        let mut out: Vec<Vec<f64>> = Vec::with_capacity(inputs.len());
        let mut tokens = 0u64;
        for chunk in inputs.chunks(EMBED_BATCH) {
            if cancel.is_cancelled() {
                return Err(AiError::new(code::CANCELLED, "Abgebrochen"));
            }
            let vecs = match conn.kind {
                Kind::Ollama => {
                    let mut body = json!({"model": model, "input": chunk, "truncate": true});
                    if let Some(d) = dimensions {
                        body["dimensions"] = json!(d);
                    }
                    let mut r = self.send_json(conn, "POST", "api/embed", Some(&body), timeout_ms, cancel)?;
                    let data = r.body.read_all(MAX_JSON)?;
                    if !(200..300).contains(&r.status) {
                        return Err(http_error(r.status, &data, r.header("retry-after"), r.header("schall-error-code"), Some(model)));
                    }
                    let v: Value = serde_json::from_slice(&data).map_err(|_| AiError::new(code::RESPONSE, "Antwort ist kein gültiges JSON"))?;
                    tokens += get_u64(&v, "prompt_eval_count").unwrap_or(0);
                    v.get("embeddings").and_then(|e| e.as_array()).cloned().unwrap_or_default()
                }
                _ => {
                    let mut body = json!({"model": model, "input": chunk, "encoding_format": "float"});
                    if let Some(d) = dimensions {
                        body["dimensions"] = json!(d);
                    }
                    let mut r = self.send_json(conn, "POST", "embeddings", Some(&body), timeout_ms, cancel)?;
                    let data = r.body.read_all(MAX_JSON)?;
                    if !(200..300).contains(&r.status) {
                        return Err(http_error(r.status, &data, r.header("retry-after"), r.header("schall-error-code"), Some(model)));
                    }
                    let v: Value = serde_json::from_slice(&data).map_err(|_| AiError::new(code::RESPONSE, "Antwort ist kein gültiges JSON"))?;
                    if let Some(u) = v.get("usage") {
                        tokens += get_u64(u, "prompt_tokens").or_else(|| get_u64(u, "total_tokens")).unwrap_or(0);
                    }
                    let mut items = v.get("data").and_then(|d| d.as_array()).cloned().unwrap_or_default();
                    items.sort_by_key(|i| get_u64(i, "index").unwrap_or(0));
                    items.into_iter().map(|i| i.get("embedding").cloned().unwrap_or(Value::Null)).collect()
                }
            };
            if vecs.len() != chunk.len() {
                return Err(AiError::new(code::RESPONSE, format!("Server liefert {} statt {} Vektoren", vecs.len(), chunk.len())));
            }
            for v in vecs {
                let mut f: Vec<f64> = v
                    .as_array()
                    .ok_or_else(|| AiError::new(code::RESPONSE, "Vektor ist keine Zahlenliste (encoding_format float)"))?
                    .iter()
                    .map(|x| x.as_f64().unwrap_or(0.0))
                    .collect();
                if f.is_empty() {
                    return Err(AiError::new(code::RESPONSE, "Leerer Vektor"));
                }
                if normalize {
                    let n = f.iter().map(|x| x * x).sum::<f64>().sqrt();
                    if n > 0.0 {
                        f.iter_mut().for_each(|x| *x /= n);
                    }
                }
                out.push(f);
            }
            progress(out.len(), inputs.len());
        }
        Ok((out, tokens))
    }
}

fn cloud_error(model: &str) -> AiError {
    AiError::new(code::POLICY, format!("{model} ist ein Cloud-Modell; die AI Engine leitet nicht automatisch in eine Cloud weiter"))
        .with(json!({"reason": "cloud_model", "model": model, "hint": "allowCloudModels in AI.Connect"}))
}

/// Vektor als JSON-Zahlen mit höchstens 8 signifikanten Nachkommastellen (wie FileMaker GetEmbeddingAsText).
pub fn vector_json(v: &[f64]) -> Value {
    Value::Array(
        v.iter()
            .map(|x| {
                let r = (x * 1e8).round() / 1e8;
                serde_json::Number::from_f64(r).map(Value::Number).unwrap_or(json!(0))
            })
            .collect(),
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn messages_from_text_and_openai_parts() {
        let m = parse_messages(&json!("Hallo")).unwrap();
        assert_eq!((m[0].role.as_str(), m[0].text.as_str()), ("user", "Hallo"));
        let png = base64::engine::general_purpose::STANDARD.encode([0x89, b'P', b'N', b'G', 0, 0]);
        let m = parse_messages(&json!([
            {"role": "system", "content": "kurz"},
            {"role": "user", "content": [{"type": "text", "text": "Was ist das?"}, {"type": "image_url", "image_url": {"url": format!("data:image/png;base64,{png}")}}]},
            {"role": "assistant", "content": null, "tool_calls": [{"id": "c1", "type": "function", "function": {"name": "wetter", "arguments": "{\"ort\":\"Berlin\"}"}}]},
            {"role": "tool", "tool_call_id": "c1", "content": "12 Grad"}
        ]))
        .unwrap();
        assert_eq!(m[1].images[0].mime, "image/png");
        assert_eq!(m[2].calls[0].args["ort"], "Berlin");
        assert_eq!(m[3].name.as_deref(), Some("wetter"));
    }

    #[test]
    fn images_never_from_urls() {
        assert!(image_from("https://example.com/a.png", None).is_err());
        assert!(image_from("data:image/png,abc", None).is_err());
        assert!(image_from("!!!", None).is_err());
    }

    #[test]
    fn tools_normalized() {
        let (t, s) = normalize_tools(&json!([
            {"name": "kunde_suchen", "description": "Sucht", "parameters": {"type": "object"}},
            {"type": "function", "function": {"name": "summe"}},
            {"type": "script", "name": "rechnung_anlegen", "script": "AI Tool: Rechnung"}
        ]))
        .unwrap();
        assert_eq!(t.len(), 3);
        assert_eq!(t[0]["function"]["name"], "kunde_suchen");
        assert_eq!(s, vec!["rechnung_anlegen"]);
        assert!(normalize_tools(&json!([{"name": "böse name"}])).is_err());
    }

    #[test]
    fn openai_body_maps_format_and_images() {
        let conn = Conn::implicit_ollama();
        let png = base64::engine::general_purpose::STANDARD.encode([0xFF, 0xD8, 0xFF]);
        let req = chat_req(
            &json!({"model": "m", "messages": [{"role": "user", "content": "x", "images": [png]}], "format": {"type": "object"}, "maxTokens": 10, "think": "low"}),
            &conn,
        )
        .unwrap();
        let b = Client::openai_body(&req);
        assert_eq!(b["response_format"]["type"], "json_schema");
        assert_eq!(b["messages"][0]["content"][0]["type"], "text");
        assert!(b["messages"][0]["content"][1]["image_url"]["url"].as_str().unwrap().starts_with("data:image/jpeg;base64,"));
        assert_eq!(b["max_tokens"], 10);
        assert_eq!(b["reasoning_effort"], "low");
        let o = Client::ollama_body(&req);
        assert_eq!(o["options"]["num_predict"], 10);
        assert_eq!(o["messages"][0]["images"][0], json!(png));
        assert_eq!(o["format"]["type"], "object");
    }

    #[test]
    fn errors_mapped() {
        assert_eq!(http_error(401, b"{}", None, None, None).code, code::AUTH);
        assert_eq!(http_error(404, br#"{"error":"model 'x' not found"}"#, None, None, Some("x")).code, code::MODEL_NOT_FOUND);
        assert_eq!(http_error(400, br#"{"error":"registry.ollama.ai/library/x does not support tools"}"#, None, None, Some("x")).code, code::MODEL_CAPABILITY);
        let e = http_error(429, br#"{"error":{"code":"capacity_busy","message":"busy"}}"#, Some("5"), Some("capacity_busy"), None);
        assert_eq!(e.code, code::BUSY);
        assert_eq!(e.detail.unwrap()["retryAfter"], 5);
        assert_eq!(http_error(302, b"", None, None, None).code, code::SERVER);
    }

    #[test]
    fn connection_config() {
        assert!(Conn::from_json("x", &json!({"type": "connector"})).is_err()); // ohne Schlüssel
        let c = Conn::from_json("c", &json!({"type": "connector", "apiKey": "sac_lk_test"})).unwrap();
        assert_eq!(c.url.base(), format!("{}/v1", crate::CONNECTOR_DEFAULT.trim_end_matches('/')));
        assert_eq!(c.to_json()["apiKey"], "gesetzt");
        assert!(!c.to_json().to_string().contains("sac_lk_test"));
        assert!(Conn::from_json("x", &json!({"type": "openai"})).is_err());
        assert!(Conn::from_json("x", &json!({"typo": 1})).is_err());
        let o = Conn::from_json("o", &json!({"url": "http://127.0.0.1:11434"})).unwrap();
        assert_eq!(o.native_endpoint(), "http://127.0.0.1:11434/v1/");
    }

    #[test]
    fn vectors_rounded() {
        assert_eq!(vector_json(&[0.123456789123, -1.0]).to_string(), "[0.12345679,-1.0]");
    }
}
