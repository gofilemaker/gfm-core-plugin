//! Fehler und Parameterzugriff für das NDJSON-Protokoll der SQL Engine.
//!
//! Die NDJSON-Schleife und die Parameterhilfen entsprechen bewusst denen der Mail Engine
//! (engine/mail/src/proto.rs). Ein gemeinsames Crate lohnt sich erst mit einer dritten Engine.

use serde_json::{json, Map, Value};
use std::fmt;

pub mod code {
    pub const INVALID_REQUEST: &str = "MYSQL_INVALID_REQUEST"; // Anfrage/Parameter fehlerhaft
    pub const CONNECT: &str = "MYSQL_CONNECT"; // Server nicht erreichbar oder lehnt den Host ab
    pub const TLS: &str = "MYSQL_TLS"; // TLS-Aushandlung/Zertifikat, Server verlangt TLS
    pub const AUTH: &str = "MYSQL_AUTH"; // Anmeldung abgelehnt
    pub const SERVER: &str = "MYSQL_SERVER"; // SQL-Fehler des Servers (Syntax, Schlüssel …)
    pub const POLICY: &str = "MYSQL_POLICY"; // durch sql-policy.json gesperrt
    pub const UNKNOWN_HANDLE: &str = "MYSQL_UNKNOWN_HANDLE"; // Verbindungsnummer unbekannt/geschlossen
    pub const TIMEOUT: &str = "MYSQL_TIMEOUT";
    pub const CONNECTION_LOST: &str = "MYSQL_CONNECTION_LOST"; // Verbindung abgerissen; Nummer ist ungültig
    pub const IO: &str = "MYSQL_IO";
    pub const INTERNAL: &str = "MYSQL_INTERNAL";
}

#[derive(Debug)]
pub struct SqlError {
    pub code: &'static str,
    pub message: String,
    pub detail: Option<Value>,
}

impl SqlError {
    pub fn new(code: &'static str, message: impl Into<String>) -> Self {
        SqlError { code, message: message.into(), detail: None }
    }
    pub fn with(mut self, detail: Value) -> Self {
        self.detail = Some(detail);
        self
    }
    /// Ergänzt einen Schlüssel im Detail-Objekt.
    pub fn add(mut self, key: &str, v: Value) -> Self {
        let mut d = match self.detail.take() {
            Some(Value::Object(m)) => m,
            _ => Map::new(),
        };
        d.insert(key.into(), v);
        self.detail = Some(Value::Object(d));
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

impl fmt::Display for SqlError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{}: {}", self.code, self.message)
    }
}

pub type Res<T> = Result<T, SqlError>;

pub fn invalid(msg: impl Into<String>) -> SqlError {
    SqlError::new(code::INVALID_REQUEST, msg)
}

// ---- Parameter (FileMaker liefert Zahlen und Wahrheitswerte oft als Text) ----

pub fn text_of(v: &Value) -> Option<String> {
    match v {
        Value::String(s) => Some(s.clone()),
        Value::Number(n) => Some(n.to_string()),
        Value::Bool(b) => Some(b.to_string()),
        _ => None,
    }
}

/// Text eines Schlüssels; leerer Text zählt als fehlend.
pub fn get_text(v: &Value, key: &str) -> Option<String> {
    v.get(key).and_then(text_of).filter(|s| !s.is_empty())
}

pub fn get_bool(v: &Value, key: &str, default: bool) -> bool {
    match v.get(key) {
        Some(Value::Bool(b)) => *b,
        Some(Value::Number(n)) => n.as_f64().map(|x| x != 0.0).unwrap_or(default),
        Some(Value::String(s)) => match s.trim().to_ascii_lowercase().as_str() {
            "1" | "true" | "ja" | "yes" | "wahr" => true,
            "0" | "false" | "nein" | "no" | "falsch" => false,
            _ => default,
        },
        _ => default,
    }
}

pub fn get_u64(v: &Value, key: &str) -> Option<u64> {
    match v.get(key) {
        Some(Value::Number(n)) => n.as_u64().or_else(|| n.as_f64().filter(|x| *x >= 0.0).map(|x| x as u64)),
        Some(Value::String(s)) => s.trim().parse::<u64>().ok(),
        _ => None,
    }
}

pub fn b64_encode(b: &[u8]) -> String {
    use base64::Engine;
    base64::engine::general_purpose::STANDARD.encode(b)
}

pub fn b64_decode(s: &str, what: &str) -> Res<Vec<u8>> {
    use base64::Engine;
    let cleaned: String = s.chars().filter(|c| !c.is_whitespace()).collect();
    let cleaned = cleaned.replace('-', "+").replace('_', "/");
    base64::engine::general_purpose::STANDARD_NO_PAD
        .decode(cleaned.trim_end_matches('='))
        .map_err(|_| invalid(format!("{what}: Base64 ungültig")))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn params() {
        let v = json!({"a":"5","b":7,"c":"ja","d":"","e":0});
        assert_eq!(get_u64(&v, "a"), Some(5));
        assert_eq!(get_u64(&v, "b"), Some(7));
        assert!(get_bool(&v, "c", false));
        assert!(!get_bool(&v, "e", true));
        assert_eq!(get_text(&v, "d"), None);
        assert_eq!(get_text(&v, "b").as_deref(), Some("7"));
    }

    #[test]
    fn fehler_detail() {
        let e = invalid("x").add("a", json!(1)).add("b", json!("z"));
        assert_eq!(e.to_json()["detail"]["b"], "z");
        assert_eq!(e.to_json()["code"], code::INVALID_REQUEST);
    }

    #[test]
    fn base64() {
        assert_eq!(b64_decode(&b64_encode(b"\x00\xffabc"), "x").unwrap(), b"\x00\xffabc");
        assert!(b64_decode("!!", "x").is_err());
    }
}
