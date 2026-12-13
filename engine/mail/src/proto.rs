//! Fehler und Parameterzugriff für das NDJSON-Protokoll.

use serde_json::{json, Map, Value};
use std::fmt;

pub mod code {
    pub const INVALID_REQUEST: &str = "MAIL_INVALID_REQUEST"; // Anfrage/Parameter fehlerhaft
    pub const CONNECT: &str = "MAIL_CONNECT"; // Server nicht erreichbar
    pub const TLS: &str = "MAIL_TLS"; // TLS-Aushandlung/Zertifikat
    pub const AUTH: &str = "MAIL_AUTH"; // Anmeldung abgelehnt
    pub const PROTOCOL: &str = "MAIL_PROTOCOL"; // Server meldet Fehler
    pub const POLICY: &str = "MAIL_POLICY"; // durch die Versand-/Verbindungsrichtlinie gesperrt
    pub const NOT_FOUND: &str = "MAIL_NOT_FOUND"; // Ordner/Nachricht fehlt
    pub const TIMEOUT: &str = "MAIL_TIMEOUT";
    pub const PARSE: &str = "MAIL_PARSE"; // Nachricht nicht lesbar
    pub const REJECTED: &str = "MAIL_REJECTED"; // SMTP: Empfänger/Nachricht abgelehnt
    pub const IO: &str = "MAIL_IO"; // Datei-/Netzfehler
    pub const INTERNAL: &str = "MAIL_INTERNAL";
}

#[derive(Debug)]
pub struct MailError {
    pub code: &'static str,
    pub message: String,
    pub detail: Option<Value>,
}

impl MailError {
    pub fn new(code: &'static str, message: impl Into<String>) -> Self {
        MailError { code, message: message.into(), detail: None }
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

impl fmt::Display for MailError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{}: {}", self.code, self.message)
    }
}

pub type Res<T> = Result<T, MailError>;

pub fn invalid(msg: impl Into<String>) -> MailError {
    MailError::new(code::INVALID_REQUEST, msg)
}

pub fn io_error(e: std::io::Error, what: &str) -> MailError {
    use std::io::ErrorKind::*;
    match e.kind() {
        TimedOut | WouldBlock => MailError::new(code::TIMEOUT, format!("{what}: Zeitüberschreitung")),
        ConnectionRefused => MailError::new(code::CONNECT, format!("{what}: Verbindung abgelehnt")),
        _ => MailError::new(code::IO, format!("{what}: {e}")),
    }
}

// ---- Parameter (FileMaker liefert Zahlen und Wahrheitswerte oft als Text) ----

pub fn get_str<'a>(v: &'a Value, key: &str) -> Option<&'a str> {
    match v.get(key) {
        Some(Value::String(s)) => Some(s.as_str()),
        _ => None,
    }
}

pub fn text_of(v: &Value) -> Option<String> {
    match v {
        Value::String(s) => Some(s.clone()),
        Value::Number(n) => Some(n.to_string()),
        Value::Bool(b) => Some(b.to_string()),
        _ => None,
    }
}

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
            "" => default,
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

/// Liste von Zahlen aus Array, Zahl oder Text ("1,2,5" bzw. FileMaker-Liste mit ¶).
pub fn get_u32_list(v: &Value, key: &str) -> Res<Vec<u32>> {
    let parse = |s: &str| -> Res<u32> {
        s.trim().parse::<u32>().map_err(|_| invalid(format!("'{key}' enthält keine gültige Nummer: {s}")))
    };
    match v.get(key) {
        None | Some(Value::Null) => Ok(vec![]),
        Some(Value::Number(n)) => Ok(vec![n.as_u64().ok_or_else(|| invalid(format!("'{key}' ungültig")))? as u32]),
        Some(Value::String(s)) => s
            .split(|c| c == ',' || c == '\r' || c == '\n' || c == ' ')
            .filter(|x| !x.trim().is_empty())
            .map(parse)
            .collect(),
        Some(Value::Array(a)) => a
            .iter()
            .map(|x| match x {
                Value::Number(n) => n.as_u64().map(|u| u as u32).ok_or_else(|| invalid(format!("'{key}' ungültig"))),
                Value::String(s) => parse(s),
                _ => Err(invalid(format!("'{key}' ungültig"))),
            })
            .collect(),
        _ => Err(invalid(format!("'{key}' muss eine Liste von Nummern sein"))),
    }
}

/// Liste von Texten aus Array oder Text (durch Komma/Zeilenende getrennt).
pub fn get_text_list(v: &Value, key: &str) -> Vec<String> {
    match v.get(key) {
        Some(Value::Array(a)) => a.iter().filter_map(text_of).filter(|s| !s.trim().is_empty()).collect(),
        Some(Value::String(s)) => s
            .split(|c| c == '\r' || c == '\n')
            .map(|x| x.trim().to_string())
            .filter(|x| !x.is_empty())
            .collect(),
        _ => vec![],
    }
}

pub fn b64_decode(s: &str, what: &str) -> Res<Vec<u8>> {
    use base64::Engine;
    let cleaned: String = s.chars().filter(|c| !c.is_whitespace()).collect();
    let cleaned = cleaned.replace('-', "+").replace('_', "/");
    let cleaned = cleaned.trim_end_matches('=');
    base64::engine::general_purpose::STANDARD_NO_PAD
        .decode(cleaned)
        .map_err(|_| invalid(format!("{what}: Base64 ungültig")))
}

pub fn b64_encode(b: &[u8]) -> String {
    use base64::Engine;
    base64::engine::general_purpose::STANDARD.encode(b)
}

/// Zeilenenden auf CRLF bringen (FileMaker liefert CR, andere LF).
pub fn crlf(text: &str) -> String {
    let mut out = String::with_capacity(text.len() + text.len() / 32);
    let mut chars = text.chars().peekable();
    while let Some(c) = chars.next() {
        match c {
            '\r' => {
                if chars.peek() == Some(&'\n') {
                    chars.next();
                }
                out.push_str("\r\n");
            }
            '\n' => out.push_str("\r\n"),
            _ => out.push(c),
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn params() {
        let v = json!({"a":"5","b":7,"c":"true","d":"","l":"1, 2\r3","t":["x",""," y "]});
        assert_eq!(get_u64(&v, "a"), Some(5));
        assert_eq!(get_u64(&v, "b"), Some(7));
        assert!(get_bool(&v, "c", false));
        assert!(get_bool(&v, "d", true));
        assert_eq!(get_text(&v, "d"), None);
        assert_eq!(get_u32_list(&v, "l").unwrap(), vec![1, 2, 3]);
        assert_eq!(get_text_list(&v, "t"), vec!["x".to_string(), " y ".to_string()]);
        assert!(get_u32_list(&json!({"l":"1,x"}), "l").is_err());
    }

    #[test]
    fn crlf_normalisiert() {
        assert_eq!(crlf("a\rb\nc\r\nd"), "a\r\nb\r\nc\r\nd");
    }

    #[test]
    fn base64_varianten() {
        assert_eq!(b64_decode("Zm9v\r\nYmE=", "x").unwrap(), b"fooba");
        assert_eq!(b64_decode("-_8", "x").unwrap(), b64_decode("+/8=", "x").unwrap());
        assert!(b64_decode("Zm9v!", "x").is_err());
    }
}
