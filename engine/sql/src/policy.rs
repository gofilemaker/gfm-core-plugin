//! Schutz vor unbeabsichtigten Übertragungen an echte Datenbanken.
//!
//! Modus "test" (Vorgabe, auch ohne Richtliniendatei): Verbindungen nur zu Hosts aus
//! allowHosts (Vorgabe: localhost). Modus "production": keine Host-Sperre, außer allowHosts ist
//! gesetzt. In beiden Modi gilt für Hosts außerhalb von localhost: ohne TLS nur mit
//! allowPlaintext, TLS ohne Zertifikatsprüfung nur mit allowInsecureTls.

use crate::proto::{code, Res, SqlError};
use serde_json::{json, Value};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Tls {
    Off,
    /// verschlüsselt, Zertifikat ungeprüft
    Require,
    /// Zertifikatskette geprüft, Hostname nicht
    VerifyCa,
    /// Kette und Hostname geprüft (Vorgabe außerhalb von localhost)
    Verify,
}

impl Tls {
    pub fn parse(s: &str) -> Option<Tls> {
        match s.trim().to_ascii_lowercase().replace('-', "_").as_str() {
            "off" | "none" | "disabled" | "0" | "false" | "nein" => Some(Tls::Off),
            "require" | "required" | "on" | "1" | "true" | "ja" => Some(Tls::Require),
            "verify_ca" => Some(Tls::VerifyCa),
            "verify" | "verify_identity" | "verify_full" => Some(Tls::Verify),
            _ => None,
        }
    }
    pub fn name(self) -> &'static str {
        match self {
            Tls::Off => "off",
            Tls::Require => "require",
            Tls::VerifyCa => "verify_ca",
            Tls::Verify => "verify",
        }
    }
}

#[derive(Debug, Clone)]
pub struct Policy {
    pub production: bool,
    pub allow_hosts: Vec<String>,
    pub allow_plaintext: bool,
    pub allow_insecure_tls: bool,
    pub source: String,
}

fn default_hosts() -> Vec<String> {
    vec!["localhost".into(), "127.0.0.1".into(), "::1".into()]
}

fn list(v: &Value, key: &str) -> Option<Vec<String>> {
    v.get(key).and_then(|x| x.as_array()).map(|a| {
        a.iter().filter_map(|s| s.as_str()).map(|s| s.trim().to_ascii_lowercase()).filter(|s| !s.is_empty()).collect()
    })
}

/// localhost, 127.0.0.0/8, ::1 oder ein Unix-Socket-Pfad.
pub fn is_loopback(host: &str) -> bool {
    let h = host.trim().trim_start_matches('[').trim_end_matches(']').to_ascii_lowercase();
    if h == "localhost" || h == "::1" || h.starts_with('/') {
        return true;
    }
    match h.parse::<std::net::Ipv4Addr>() {
        Ok(ip) => ip.is_loopback(),
        Err(_) => false,
    }
}

impl Policy {
    pub fn test_default() -> Policy {
        Policy {
            production: false,
            allow_hosts: default_hosts(),
            allow_plaintext: false,
            allow_insecure_tls: false,
            source: "default".into(),
        }
    }

    /// Liest die Richtlinie. Fehlt die Datei oder ist sie ungültig, gilt der Testmodus (sicherste Wahl).
    pub fn load(path: Option<&str>) -> (Policy, Option<String>) {
        let Some(path) = path else { return (Policy::test_default(), None) };
        let text = match std::fs::read_to_string(path) {
            Ok(t) => t,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => return (Policy::test_default(), None),
            Err(e) => return (Policy::test_default(), Some(format!("Richtlinie nicht lesbar ({e}) – Testmodus"))),
        };
        let v: Value = match serde_json::from_str(&text) {
            Ok(v) => v,
            Err(e) => return (Policy::test_default(), Some(format!("Richtlinie ungültig ({e}) – Testmodus"))),
        };
        let production = v.get("mode").and_then(|m| m.as_str()).map(|m| m.eq_ignore_ascii_case("production")).unwrap_or(false);
        let flag = |k: &str| v.get(k).and_then(|x| x.as_bool()).unwrap_or(false);
        let allow_hosts = if production {
            list(&v, "allowHosts").unwrap_or_default()
        } else {
            list(&v, "allowHosts").unwrap_or_else(default_hosts)
        };
        let p = Policy {
            production,
            allow_hosts,
            allow_plaintext: flag("allowPlaintext"),
            allow_insecure_tls: flag("allowInsecureTls"),
            source: path.to_string(),
        };
        (p, None)
    }

    pub fn check_host(&self, host: &str) -> Res<()> {
        if self.allow_hosts.is_empty() && self.production {
            return Ok(());
        }
        let h = host.trim().trim_start_matches('[').trim_end_matches(']').to_ascii_lowercase();
        // Ein Unix-Socket ist lokal; er zählt wie localhost, wenn localhost erlaubt ist.
        let h = if h.starts_with('/') { "localhost".to_string() } else { h };
        if self.allow_hosts.iter().any(|p| glob(p, &h)) {
            return Ok(());
        }
        Err(SqlError::new(code::POLICY, format!("Verbindung zu {host} ist durch die SQL-Richtlinie gesperrt"))
            .with(json!({"host": host, "mode": self.mode(), "hint": "sql-policy.json: mode \"production\" oder allowHosts"})))
    }

    pub fn check_tls(&self, host: &str, tls: Tls) -> Res<()> {
        if is_loopback(host) {
            return Ok(());
        }
        match tls {
            Tls::Off if !self.allow_plaintext => Err(SqlError::new(
                code::POLICY,
                format!("Verbindung zu {host} ohne TLS ist gesperrt: Kennwort und Daten gingen unverschlüsselt über das Netz"),
            )
            .with(json!({"host": host, "tls": tls.name(), "hint": "tls \"verify\" verwenden oder sql-policy.json: allowPlaintext"}))),
            Tls::Require if !self.allow_insecure_tls => Err(SqlError::new(
                code::POLICY,
                format!("TLS ohne Zertifikatsprüfung zu {host} ist gesperrt"),
            )
            .with(json!({"host": host, "tls": tls.name(), "hint": "tls \"verify\" mit caFile verwenden oder sql-policy.json: allowInsecureTls"}))),
            _ => Ok(()),
        }
    }

    pub fn mode(&self) -> &'static str {
        if self.production {
            "production"
        } else {
            "test"
        }
    }

    pub fn to_json(&self) -> Value {
        json!({"mode": self.mode(), "allowHosts": self.allow_hosts, "allowPlaintext": self.allow_plaintext,
               "allowInsecureTls": self.allow_insecure_tls, "source": self.source})
    }
}

/// Einfacher Platzhaltervergleich (* und ?), beide Seiten bereits klein geschrieben.
pub fn glob(pattern: &str, text: &str) -> bool {
    let p: Vec<char> = pattern.chars().collect();
    let t: Vec<char> = text.chars().collect();
    let (mut pi, mut ti) = (0usize, 0usize);
    let (mut star, mut mark) = (None::<usize>, 0usize);
    while ti < t.len() {
        if pi < p.len() && (p[pi] == '?' || p[pi] == t[ti]) {
            pi += 1;
            ti += 1;
        } else if pi < p.len() && p[pi] == '*' {
            star = Some(pi);
            mark = ti;
            pi += 1;
        } else if let Some(s) = star {
            pi = s + 1;
            mark += 1;
            ti = mark;
        } else {
            return false;
        }
    }
    while pi < p.len() && p[pi] == '*' {
        pi += 1;
    }
    pi == p.len()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn loopback() {
        assert!(is_loopback("localhost"));
        assert!(is_loopback("127.0.0.1"));
        assert!(is_loopback("127.1.2.3"));
        assert!(is_loopback("[::1]"));
        assert!(is_loopback("/tmp/mysql.sock"));
        assert!(!is_loopback("db.example.com"));
        assert!(!is_loopback("10.0.0.1"));
        assert!(!is_loopback("localhost.example.com"));
    }

    #[test]
    fn testmodus_sperrt() {
        let p = Policy::test_default();
        assert!(p.check_host("127.0.0.1").is_ok());
        assert!(p.check_host("/tmp/mysql.sock").is_ok());
        let e = p.check_host("db.example.com").unwrap_err();
        assert_eq!(e.code, code::POLICY);
        assert!(p.check_tls("127.0.0.1", Tls::Off).is_ok());
        assert!(p.check_tls("db.example.com", Tls::Off).is_err());
        assert!(p.check_tls("db.example.com", Tls::Require).is_err());
        assert!(p.check_tls("db.example.com", Tls::Verify).is_ok());
    }

    #[test]
    fn tls_namen() {
        assert_eq!(Tls::parse("OFF"), Some(Tls::Off));
        assert_eq!(Tls::parse("verify-ca"), Some(Tls::VerifyCa));
        assert_eq!(Tls::parse("VERIFY_IDENTITY"), Some(Tls::Verify));
        assert_eq!(Tls::parse("ja"), Some(Tls::Require));
        assert_eq!(Tls::parse("vielleicht"), None);
    }

    #[test]
    fn dateien() {
        let dir = std::env::temp_dir().join(format!("gfm-sql-policy-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let f = dir.join("p.json");
        std::fs::write(&f, r#"{"mode":"production"}"#).unwrap();
        let (p, w) = Policy::load(Some(f.to_str().unwrap()));
        assert!(w.is_none() && p.production);
        assert!(p.check_host("db.example.de").is_ok());
        assert!(p.check_tls("db.example.de", Tls::Off).is_err());
        std::fs::write(&f, r#"{"mode":"production","allowHosts":["*.intern"],"allowPlaintext":true}"#).unwrap();
        let (p, _) = Policy::load(Some(f.to_str().unwrap()));
        assert!(p.check_host("db.intern").is_ok());
        assert!(p.check_host("db.example.de").is_err());
        assert!(p.check_tls("db.intern", Tls::Off).is_ok());
        assert!(p.check_tls("db.intern", Tls::Require).is_err());
        std::fs::write(&f, "kaputt").unwrap();
        let (p, w) = Policy::load(Some(f.to_str().unwrap()));
        assert!(w.is_some() && !p.production);
        let (p, w) = Policy::load(Some(dir.join("fehlt.json").to_str().unwrap()));
        assert!(w.is_none() && !p.production);
        std::fs::remove_dir_all(&dir).ok();
    }
}
