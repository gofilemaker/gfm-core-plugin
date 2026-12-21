//! Fehler und Parameterzugriff für das NDJSON-Protokoll der Lizenz-Engine (wie engine/sql/src/proto.rs).

use serde_json::{json, Map, Value};

pub mod code {
    pub const NETWORK: &str = "LICENSE_NETWORK"; // keine Verbindung, TLS, Zeitüberschreitung, Antwort unlesbar
    pub const ENGINE: &str = "LICENSE_ENGINE"; // Anfrage ungültig, Ziel nicht erlaubt, intern
}

#[derive(Debug)]
pub struct LicError {
    pub code: &'static str,
    pub message: String,
    pub detail: Option<Value>,
}

impl LicError {
    pub fn new(code: &'static str, message: impl Into<String>) -> Self {
        LicError { code, message: message.into(), detail: None }
    }
    pub fn with(mut self, detail: Value) -> Self {
        self.detail = Some(detail);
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

pub type Res<T> = Result<T, LicError>;

pub fn invalid(msg: impl Into<String>) -> LicError {
    LicError::new(code::ENGINE, msg).with(json!({"reason": "invalid_request"}))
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
    req.get(key).and_then(text_of)
}

pub fn get_bool(req: &Value, key: &str) -> bool {
    match req.get(key) {
        Some(Value::Bool(b)) => *b,
        Some(Value::Number(n)) => n.as_i64().unwrap_or(0) != 0,
        Some(Value::String(s)) => matches!(s.trim(), "1" | "true" | "yes"),
        _ => false,
    }
}

pub fn get_u64(req: &Value, key: &str) -> Option<u64> {
    match req.get(key) {
        Some(Value::Number(n)) => n.as_u64(),
        Some(Value::String(s)) => s.trim().parse().ok(),
        _ => None,
    }
}
