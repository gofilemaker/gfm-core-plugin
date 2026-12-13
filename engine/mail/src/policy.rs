//! Schutz vor unbeabsichtigtem Versand und Zugriff auf echte Postfächer.
//!
//! Modus "test" (Vorgabe, auch ohne Richtliniendatei): Verbindungen nur zu Hosts aus
//! allowHosts (Vorgabe: localhost), Versand nur an Empfänger aus allowRecipients
//! (Vorgabe: Test- und Beispieldomänen). Modus "production": keine Host-Sperre; ist
//! allowRecipients gesetzt, gilt die Empfängerliste trotzdem.

use crate::proto::{code, MailError, Res};
use serde_json::{json, Value};

#[derive(Debug, Clone)]
pub struct Policy {
    pub production: bool,
    pub allow_hosts: Vec<String>,
    pub allow_recipients: Vec<String>,
    pub source: String,
}

fn default_hosts() -> Vec<String> {
    vec!["localhost".into(), "127.0.0.1".into(), "::1".into()]
}

fn default_recipients() -> Vec<String> {
    ["*@test.local", "*@localhost", "*@example.com", "*@example.org", "*@example.net", "*@*.test", "*@*.invalid"]
        .iter()
        .map(|s| s.to_string())
        .collect()
}

fn list(v: &Value, key: &str) -> Option<Vec<String>> {
    v.get(key).and_then(|x| x.as_array()).map(|a| {
        a.iter().filter_map(|s| s.as_str()).map(|s| s.trim().to_ascii_lowercase()).filter(|s| !s.is_empty()).collect()
    })
}

impl Policy {
    pub fn test_default() -> Policy {
        Policy { production: false, allow_hosts: default_hosts(), allow_recipients: default_recipients(), source: "default".into() }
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
        let p = if production {
            Policy {
                production: true,
                allow_hosts: list(&v, "allowHosts").unwrap_or_default(),
                allow_recipients: list(&v, "allowRecipients").unwrap_or_default(),
                source: path.to_string(),
            }
        } else {
            Policy {
                production: false,
                allow_hosts: list(&v, "allowHosts").unwrap_or_else(default_hosts),
                allow_recipients: list(&v, "allowRecipients").unwrap_or_else(default_recipients),
                source: path.to_string(),
            }
        };
        (p, None)
    }

    pub fn check_host(&self, host: &str) -> Res<()> {
        if self.allow_hosts.is_empty() && self.production {
            return Ok(());
        }
        let h = host.trim().trim_start_matches('[').trim_end_matches(']').to_ascii_lowercase();
        if self.allow_hosts.iter().any(|p| glob(p, &h)) {
            return Ok(());
        }
        Err(MailError::new(code::POLICY, format!("Verbindung zu {host} ist durch die Mail-Richtlinie gesperrt"))
            .with(json!({"host": host, "mode": self.mode(), "hint": "mail-policy.json: mode \"production\" oder allowHosts"})))
    }

    pub fn blocked_recipients(&self, recipients: &[String]) -> Vec<String> {
        if self.allow_recipients.is_empty() && self.production {
            return vec![];
        }
        recipients
            .iter()
            .filter(|r| {
                let a = r.trim().to_ascii_lowercase();
                !self.allow_recipients.iter().any(|p| glob(p, &a))
            })
            .cloned()
            .collect()
    }

    pub fn check_recipients(&self, recipients: &[String]) -> Res<()> {
        let blocked = self.blocked_recipients(recipients);
        if blocked.is_empty() {
            return Ok(());
        }
        Err(MailError::new(code::POLICY, "Versand an diese Empfänger ist durch die Mail-Richtlinie gesperrt")
            .with(json!({"blocked": blocked, "mode": self.mode(), "hint": "mail-policy.json: allowRecipients bzw. mode \"production\""})))
    }

    pub fn mode(&self) -> &'static str {
        if self.production {
            "production"
        } else {
            "test"
        }
    }

    pub fn to_json(&self) -> Value {
        json!({"mode": self.mode(), "allowHosts": self.allow_hosts, "allowRecipients": self.allow_recipients, "source": self.source})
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
    fn platzhalter() {
        assert!(glob("*@test.local", "anna@test.local"));
        assert!(!glob("*@test.local", "anna@test.local.evil.com"));
        assert!(glob("*@*.test", "a@b.test"));
        assert!(glob("127.0.0.1", "127.0.0.1"));
        assert!(!glob("localhost", "localhost.example.com"));
        assert!(glob("a?c", "abc"));
    }

    #[test]
    fn testmodus_sperrt() {
        let p = Policy::test_default();
        assert!(p.check_host("127.0.0.1").is_ok());
        assert!(p.check_host("[::1]").is_ok());
        assert!(p.check_host("smtp.gmail.com").is_err());
        assert!(p.check_recipients(&["Anna@Test.local".into()]).is_ok());
        let e = p.check_recipients(&["a@test.local".into(), "kunde@firma.de".into()]).unwrap_err();
        assert_eq!(e.code, code::POLICY);
        assert_eq!(e.detail.unwrap()["blocked"][0], "kunde@firma.de");
    }

    #[test]
    fn dateien() {
        let dir = std::env::temp_dir().join(format!("gfm-mail-policy-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let f = dir.join("p.json");
        std::fs::write(&f, r#"{"mode":"production"}"#).unwrap();
        let (p, w) = Policy::load(Some(f.to_str().unwrap()));
        assert!(w.is_none() && p.production);
        assert!(p.check_host("smtp.example.de").is_ok());
        assert!(p.check_recipients(&["kunde@firma.de".into()]).is_ok());
        std::fs::write(&f, r#"{"mode":"production","allowRecipients":["*@firma.de"]}"#).unwrap();
        let (p, _) = Policy::load(Some(f.to_str().unwrap()));
        assert!(p.check_recipients(&["kunde@firma.de".into()]).is_ok());
        assert!(p.check_recipients(&["x@andere.de".into()]).is_err());
        std::fs::write(&f, "kaputt").unwrap();
        let (p, w) = Policy::load(Some(f.to_str().unwrap()));
        assert!(w.is_some() && !p.production);
        let (p, w) = Policy::load(Some(dir.join("fehlt.json").to_str().unwrap()));
        assert!(w.is_none() && !p.production);
        std::fs::remove_dir_all(&dir).ok();
    }
}
