//! Konten, TCP/TLS-Verbindungen und SASL-Anmeldedaten.

use crate::proto::{code, get_bool, get_text, get_u64, invalid, io_error, MailError, Res};
use serde_json::Value;
use std::io::{Read, Write};
use std::net::{TcpStream, ToSocketAddrs};
use std::time::Duration;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Security {
    Tls,
    StartTls,
    None,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Smtp,
    Imap,
    Pop3,
}

#[derive(Clone)]
pub struct Account {
    pub host: String,
    pub port: u16,
    pub security: Security,
    pub user: String,
    pub password: String,
    pub access_token: String,
    pub auth: String, // auto, plain, login, xoauth2, oauthbearer, none
    pub timeout: Duration,
    pub insecure_tls: bool,
}

impl std::fmt::Debug for Account {
    // Kennwort und Token erscheinen nie in Protokollen.
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "Account({}:{} {:?} user={})", self.host, self.port, self.security, self.user)
    }
}

impl Account {
    /// Schlüssel für den Verbindungspool (enthält einen Hash der Anmeldedaten, nicht diese selbst).
    pub fn pool_key(&self) -> String {
        use std::collections::hash_map::DefaultHasher;
        use std::hash::{Hash, Hasher};
        let mut h = DefaultHasher::new();
        self.password.hash(&mut h);
        self.access_token.hash(&mut h);
        self.auth.hash(&mut h);
        self.insecure_tls.hash(&mut h);
        format!("{}|{}|{:?}|{}|{:x}", self.host.to_ascii_lowercase(), self.port, self.security, self.user, h.finish())
    }

    pub fn secret(&self) -> &str {
        if self.access_token.is_empty() {
            &self.password
        } else {
            &self.access_token
        }
    }

    pub fn uses_oauth(&self) -> bool {
        !self.access_token.is_empty() || self.auth == "xoauth2" || self.auth == "oauthbearer"
    }
}

pub fn is_loopback(host: &str) -> bool {
    let h = host.trim().trim_start_matches('[').trim_end_matches(']').to_ascii_lowercase();
    h == "localhost" || h == "::1" || h.starts_with("127.")
}

pub fn parse_account(req: &Value, kind: Kind) -> Res<Account> {
    let a = req.get("account").ok_or_else(|| invalid("Parameter 'account' fehlt"))?;
    if !a.is_object() {
        return Err(invalid("'account' muss ein JSON-Objekt sein"));
    }
    let host = get_text(a, "host").ok_or_else(|| invalid("account.host fehlt"))?;
    if host.contains(|c: char| c.is_whitespace() || c == '/' || c.is_control()) {
        return Err(invalid("account.host ungültig"));
    }
    let explicit_port = get_u64(a, "port");
    let security = match get_text(a, "security").map(|s| s.to_ascii_lowercase()) {
        Some(s) => match s.as_str() {
            "tls" | "ssl" | "ssl/tls" | "implicit" => Security::Tls,
            "starttls" | "start_tls" | "tls-starttls" => Security::StartTls,
            "none" | "plain" | "keine" | "off" => Security::None,
            _ => return Err(invalid(format!("account.security unbekannt: {s} (tls, starttls, none)"))),
        },
        None => match (kind, explicit_port) {
            (_, Some(465)) | (_, Some(993)) | (_, Some(995)) => Security::Tls,
            (Kind::Smtp, Some(25)) => Security::StartTls,
            (_, _) => match kind {
                Kind::Smtp => Security::StartTls,
                _ => Security::Tls,
            },
        },
    };
    let port = match explicit_port {
        Some(p) if p > 0 && p < 65536 => p as u16,
        Some(_) => return Err(invalid("account.port ungültig")),
        None => match (kind, security) {
            (Kind::Smtp, Security::Tls) => 465,
            (Kind::Smtp, Security::StartTls) => 587,
            (Kind::Smtp, Security::None) => 25,
            (Kind::Imap, Security::Tls) => 993,
            (Kind::Imap, _) => 143,
            (Kind::Pop3, Security::Tls) => 995,
            (Kind::Pop3, _) => 110,
        },
    };
    let insecure_tls = get_bool(a, "insecureTls", false);
    if insecure_tls && !is_loopback(&host) {
        return Err(MailError::new(code::POLICY, "insecureTls ist nur für lokale Testserver (localhost) erlaubt"));
    }
    let timeout_ms = get_u64(a, "timeoutMs").unwrap_or(30000).clamp(1000, 600000);
    let auth = get_text(a, "auth").map(|s| s.to_ascii_lowercase()).unwrap_or_else(|| "auto".into());
    if !["auto", "plain", "login", "xoauth2", "oauthbearer", "none"].contains(&auth.as_str()) {
        return Err(invalid(format!("account.auth unbekannt: {auth}")));
    }
    let acc = Account {
        host,
        port,
        security,
        user: get_text(a, "user").unwrap_or_default(),
        password: get_text(a, "password").unwrap_or_default(),
        access_token: get_text(a, "accessToken").unwrap_or_default(),
        auth,
        timeout: Duration::from_millis(timeout_ms),
        insecure_tls,
    };
    if (acc.auth == "xoauth2" || acc.auth == "oauthbearer") && acc.access_token.is_empty() {
        return Err(invalid("account.accessToken fehlt für OAuth2"));
    }
    Ok(acc)
}

// ---- Verbindungen ----

pub enum Stream {
    Plain(TcpStream),
    Tls(Box<native_tls::TlsStream<TcpStream>>),
}

impl Read for Stream {
    fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
        match self {
            Stream::Plain(s) => s.read(buf),
            Stream::Tls(s) => s.read(buf),
        }
    }
}

impl Write for Stream {
    fn write(&mut self, buf: &[u8]) -> std::io::Result<usize> {
        match self {
            Stream::Plain(s) => s.write(buf),
            Stream::Tls(s) => s.write(buf),
        }
    }
    fn flush(&mut self) -> std::io::Result<()> {
        match self {
            Stream::Plain(s) => s.flush(),
            Stream::Tls(s) => s.flush(),
        }
    }
}

pub fn tcp_connect(acc: &Account) -> Res<TcpStream> {
    let addrs: Vec<_> = (acc.host.as_str(), acc.port)
        .to_socket_addrs()
        .map_err(|e| MailError::new(code::CONNECT, format!("Host {} nicht auflösbar: {e}", acc.host)))?
        .collect();
    let mut last: Option<std::io::Error> = None;
    for a in addrs {
        match TcpStream::connect_timeout(&a, acc.timeout) {
            Ok(s) => {
                s.set_read_timeout(Some(acc.timeout)).ok();
                s.set_write_timeout(Some(acc.timeout)).ok();
                s.set_nodelay(true).ok();
                return Ok(s);
            }
            Err(e) => last = Some(e),
        }
    }
    let e = last.map(|e| io_error(e, "Verbindung")).unwrap_or_else(|| MailError::new(code::CONNECT, "keine Adresse"));
    Err(MailError::new(if e.code == code::TIMEOUT { code::TIMEOUT } else { code::CONNECT },
        format!("{}:{} nicht erreichbar ({})", acc.host, acc.port, e.message)))
}

pub fn tls_wrap(acc: &Account, tcp: TcpStream) -> Res<Stream> {
    let connector = native_tls::TlsConnector::builder()
        .min_protocol_version(Some(native_tls::Protocol::Tlsv12))
        .danger_accept_invalid_certs(acc.insecure_tls)
        .danger_accept_invalid_hostnames(acc.insecure_tls)
        .build()
        .map_err(|e| MailError::new(code::TLS, format!("TLS nicht verfügbar: {e}")))?;
    match connector.connect(&acc.host, tcp) {
        Ok(s) => Ok(Stream::Tls(Box::new(s))),
        Err(native_tls::HandshakeError::Failure(e)) => {
            Err(MailError::new(code::TLS, format!("TLS-Aushandlung mit {} fehlgeschlagen: {e}", acc.host)))
        }
        Err(native_tls::HandshakeError::WouldBlock(_)) => {
            Err(MailError::new(code::TIMEOUT, format!("TLS-Aushandlung mit {}: Zeitüberschreitung", acc.host)))
        }
    }
}

// ---- SASL ----

pub fn sasl_plain(user: &str, password: &str) -> String {
    format!("\0{user}\0{password}")
}

pub fn sasl_xoauth2(user: &str, token: &str) -> String {
    format!("user={user}\x01auth=Bearer {token}\x01\x01")
}

pub fn sasl_oauthbearer(user: &str, host: &str, port: u16, token: &str) -> String {
    format!("n,a={user},\x01host={host}\x01port={port}\x01auth=Bearer {token}\x01\x01")
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn konto_vorgaben() {
        let a = parse_account(&json!({"account":{"host":"127.0.0.1","user":"anna","password":"x"}}), Kind::Imap).unwrap();
        assert_eq!((a.port, a.security), (993, Security::Tls));
        let a = parse_account(&json!({"account":{"host":"localhost","port":"3025","security":"none"}}), Kind::Smtp).unwrap();
        assert_eq!((a.port, a.security), (3025, Security::None));
        let a = parse_account(&json!({"account":{"host":"localhost"}}), Kind::Smtp).unwrap();
        assert_eq!((a.port, a.security), (587, Security::StartTls));
        let a = parse_account(&json!({"account":{"host":"localhost","port":465}}), Kind::Smtp).unwrap();
        assert_eq!(a.security, Security::Tls);
        assert!(!format!("{a:?}").contains("password"));
    }

    #[test]
    fn konto_fehler() {
        assert!(parse_account(&json!({}), Kind::Smtp).is_err());
        assert!(parse_account(&json!({"account":{"host":"a b"}}), Kind::Smtp).is_err());
        assert!(parse_account(&json!({"account":{"host":"x","security":"quatsch"}}), Kind::Smtp).is_err());
        let e = parse_account(&json!({"account":{"host":"mail.example.com","insecureTls":true}}), Kind::Imap).unwrap_err();
        assert_eq!(e.code, code::POLICY);
        assert!(parse_account(&json!({"account":{"host":"localhost","insecureTls":true}}), Kind::Imap).is_ok());
        assert!(parse_account(&json!({"account":{"host":"x","auth":"xoauth2"}}), Kind::Imap).is_err());
    }

    #[test]
    fn sasl() {
        assert_eq!(sasl_plain("a", "b"), "\0a\0b");
        assert_eq!(sasl_xoauth2("a@b", "T"), "user=a@b\x01auth=Bearer T\x01\x01");
    }
}
