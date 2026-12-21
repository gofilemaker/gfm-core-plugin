//! Fehler und Parameterzugriff für das NDJSON-Protokoll der AI Engine (wie engine/license/src/proto.rs).

use serde_json::{json, Map, Value};

/// Fehlercodes der Engine; das Plugin ordnet sie den Nummern 14xxx zu (plugin/include/gfm/errors.h).
pub mod code {
    pub const INVALID_REQUEST: &str = "AI_INVALID_REQUEST"; // Anfrage/Parameter fehlerhaft
    pub const NOT_CONFIGURED: &str = "AI_NOT_CONFIGURED"; // Verbindung unbekannt, kein Modell angegeben
    pub const POLICY: &str = "AI_POLICY"; // Ziel durch ai-policy.json gesperrt (Host, Klartext, TLS ohne Prüfung)
    pub const CONNECT: &str = "AI_CONNECT"; // Name nicht auflösbar, Verbindung abgelehnt
    pub const TLS: &str = "AI_TLS"; // TLS-Aushandlung, Zertifikat, Fingerabdruck
    pub const AUTH: &str = "AI_AUTH"; // 401/403: API-Schlüssel fehlt oder ist falsch
    pub const TIMEOUT: &str = "AI_TIMEOUT";
    pub const MODEL_NOT_FOUND: &str = "AI_MODEL_NOT_FOUND";
    pub const MODEL_CAPABILITY: &str = "AI_MODEL_CAPABILITY"; // Modell kann kein Bild, keine Tools, keine Embeddings
    pub const BUSY: &str = "AI_BUSY"; // 429/503, Warteschlange voll
    pub const SERVER: &str = "AI_SERVER"; // andere Ablehnung des Servers (detail.status)
    pub const RESPONSE: &str = "AI_RESPONSE"; // Antwort unlesbar, JSON passt nicht zum Schema
    pub const CANCELLED: &str = "AI_CANCELLED";
    pub const JOB_UNKNOWN: &str = "AI_JOB_UNKNOWN";
    pub const JOB_RUNNING: &str = "AI_JOB_RUNNING";
    pub const TOOL: &str = "AI_TOOL"; // Tool-Aufruf unbekannt, Ergebnis ungültig, zu viele Runden
    pub const LIMIT: &str = "AI_LIMIT"; // Anfrage/Antwort zu groß, zu viele Aufträge
    pub const INTERNAL: &str = "AI_INTERNAL";
}

#[derive(Debug, Clone)]
pub struct AiError {
    pub code: &'static str,
    pub message: String,
    pub detail: Option<Value>,
}

impl AiError {
    pub fn new(code: &'static str, message: impl Into<String>) -> Self {
        AiError { code, message: message.into(), detail: None }
    }
    pub fn with(mut self, detail: Value) -> Self {
        self.detail = Some(detail);
        self
    }
    /// Ein Feld im Detail ergänzen (legt das Detailobjekt bei Bedarf an).
    pub fn detail_set(mut self, key: &str, value: Value) -> Self {
        let mut m = match self.detail.take() {
            Some(Value::Object(m)) => m,
            _ => Map::new(),
        };
        m.insert(key.into(), value);
        self.detail = Some(Value::Object(m));
        self
    }
    pub fn to_json(&self) -> Value {
        let mut m = Map::new();
        m.insert("code".into(), json!(self.code));
        m.insert("message".into(), json!(self.message));
        if let Some(d) = &self.detail {
            m.insert("detail".into(), d.clone());
        }
        Value::Object(m)
    }
}

pub type Res<T> = Result<T, AiError>;

pub fn invalid(msg: impl Into<String>) -> AiError {
    AiError::new(code::INVALID_REQUEST, msg)
}

pub fn text_of(v: &Value) -> Option<String> {
    match v {
        Value::String(s) => Some(s.clone()),
        Value::Number(n) => Some(n.to_string()),
        Value::Bool(b) => Some(b.to_string()),
        _ => None,
    }
}

pub fn get_text(req: &Value, key: &str) -> Option<String> {
    req.get(key).and_then(text_of).filter(|s| !s.is_empty())
}

pub fn get_bool(req: &Value, key: &str) -> Option<bool> {
    match req.get(key) {
        Some(Value::Bool(b)) => Some(*b),
        Some(Value::Number(n)) => Some(n.as_f64().unwrap_or(0.0) != 0.0),
        Some(Value::String(s)) => match s.trim().to_ascii_lowercase().as_str() {
            "1" | "true" | "yes" | "ja" => Some(true),
            "0" | "false" | "no" | "nein" | "" => Some(false),
            _ => None,
        },
        _ => None,
    }
}

pub fn get_u64(req: &Value, key: &str) -> Option<u64> {
    match req.get(key) {
        Some(Value::Number(n)) => n.as_u64().or_else(|| n.as_f64().filter(|f| *f >= 0.0).map(|f| f as u64)),
        Some(Value::String(s)) => s.trim().parse().ok(),
        _ => None,
    }
}

pub fn get_f64(req: &Value, key: &str) -> Option<f64> {
    match req.get(key) {
        Some(Value::Number(n)) => n.as_f64(),
        Some(Value::String(s)) => s.trim().replace(',', ".").parse().ok(),
        _ => None,
    }
}

/// Text auf höchstens `max` Zeichen kürzen (für Fehlermeldungen des Servers; nie Inhalte protokollieren).
pub fn clip(s: &str, max: usize) -> String {
    if s.chars().count() <= max {
        return s.to_string();
    }
    let mut out: String = s.chars().take(max).collect();
    out.push('…');
    out
}
