//! Zielbindung der AI Engine: `ai-policy.json` im Einstellungsordner von gFM Core.
//!
//! Ohne Datei (oder mit ungültiger Datei) gilt der lokale Modus: nur Loopback (`localhost`, `127.0.0.0/8`, `::1`).
//! Damit erreicht die Engine Ollama und den Local Connector auf demselben Rechner, aber nichts im Netz.
//!
//! ```json
//! {"mode": "lan", "allowHosts": ["ki.example.com", "192.168.10.0/24"], "allowPlaintext": ["192.168.10.*"],
//!  "allowInsecureTls": false, "maxParallel": 4}
//! ```
//!
//! - `mode: "lan"`: zusätzlich private Adressen (10/8, 172.16/12, 192.168/16, 169.254/16, fc00::/7, fe80::/10). Ein
//!   Name zählt nur als privat, wenn **alle** aufgelösten Adressen privat sind; verbunden wird genau mit den geprüften
//!   Adressen (kein zweites Auflösen, keine DNS-Umleitung zwischen Prüfung und Verbindung).
//! - `allowHosts`: genau diese Hosts (Platzhalter `*`, `?`, IPv4-Netz `a.b.c.d/n`), auch öffentliche. Eine Cloud ist
//!   nie automatisch erreichbar, nur über einen ausdrücklichen Eintrag.
//! - Klartext-HTTP außerhalb von Loopback nur mit `allowPlaintext` (`true` oder Hostmuster).
//! - TLS ohne Zertifikatsprüfung nur mit `allowInsecureTls: true`; ein Fingerabdruck (`tlsPin`) gilt als Prüfung.
//! - Weiterleitungen (3xx) folgt die Engine nie.

use crate::proto::{code, AiError, Res};
use serde_json::{json, Value};
use std::net::{IpAddr, Ipv4Addr, SocketAddr, ToSocketAddrs};

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Mode {
    Local,
    Lan,
}

#[derive(Debug, Clone)]
pub enum Plain {
    No,
    All,
    Hosts(Vec<String>),
}

#[derive(Debug, Clone)]
pub struct Policy {
    pub mode: Mode,
    pub allow_hosts: Vec<String>,
    pub plaintext: Plain,
    pub insecure_tls: bool,
    pub max_parallel: usize,
    pub file: Option<String>,
    pub loaded: bool,
    pub problem: Option<String>,
}

impl Default for Policy {
    fn default() -> Self {
        Policy {
            mode: Mode::Local,
            allow_hosts: vec![],
            plaintext: Plain::No,
            insecure_tls: false,
            max_parallel: 4,
            file: None,
            loaded: false,
            problem: None,
        }
    }
}

fn string_list(v: Option<&Value>, key: &str) -> Result<Vec<String>, String> {
    match v {
        None | Some(Value::Null) => Ok(vec![]),
        Some(Value::Array(a)) => a
            .iter()
            .map(|x| {
                x.as_str()
                    .map(|s| s.trim().to_ascii_lowercase())
                    .filter(|s| !s.is_empty() && s.len() <= 253)
                    .ok_or_else(|| format!("{key}: nur nicht leere Texte"))
            })
            .collect(),
        Some(_) => Err(format!("{key} muss eine Liste sein")),
    }
}

impl Policy {
    /// Liest die Richtlinie. Fehlt die Datei, gilt der lokale Modus; ist sie ungültig, ebenfalls (mit `problem`).
    pub fn load(path: Option<&str>) -> Policy {
        let mut p = Policy { file: path.map(str::to_string), ..Default::default() };
        let Some(path) = path else { return p };
        let text = match std::fs::read_to_string(path) {
            Ok(t) => t,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => return p,
            Err(e) => {
                p.problem = Some(format!("nicht lesbar: {e}"));
                return p;
            }
        };
        match Policy::parse(&text) {
            Ok(mut q) => {
                q.file = p.file;
                q.loaded = true;
                q
            }
            Err(e) => {
                p.problem = Some(e);
                p
            }
        }
    }

    pub fn parse(text: &str) -> Result<Policy, String> {
        let v: Value = serde_json::from_str(text).map_err(|e| format!("kein gültiges JSON: {e}"))?;
        let o = v.as_object().ok_or("muss ein JSON-Objekt sein")?;
        for k in o.keys() {
            if !["mode", "allowHosts", "allowPlaintext", "allowInsecureTls", "maxParallel", "comment", "_comment"].contains(&k.as_str())
            {
                return Err(format!("unbekannter Schlüssel: {k}"));
            }
        }
        let mode = match o.get("mode").and_then(Value::as_str).unwrap_or("local") {
            "local" => Mode::Local,
            "lan" => Mode::Lan,
            other => return Err(format!("mode: \"local\" oder \"lan\", nicht \"{other}\"")),
        };
        let allow_hosts = string_list(o.get("allowHosts"), "allowHosts")?;
        let plaintext = match o.get("allowPlaintext") {
            None | Some(Value::Null) | Some(Value::Bool(false)) => Plain::No,
            Some(Value::Bool(true)) => Plain::All,
            Some(v @ Value::Array(_)) => Plain::Hosts(string_list(Some(v), "allowPlaintext")?),
            Some(_) => return Err("allowPlaintext: true, false oder Liste von Hostmustern".into()),
        };
        let insecure_tls = match o.get("allowInsecureTls") {
            None | Some(Value::Null) => false,
            Some(Value::Bool(b)) => *b,
            Some(_) => return Err("allowInsecureTls: true oder false".into()),
        };
        let max_parallel = match o.get("maxParallel") {
            None | Some(Value::Null) => 4,
            Some(v) => v.as_u64().filter(|n| (1..=16).contains(n)).ok_or("maxParallel: Zahl von 1 bis 16")? as usize,
        };
        Ok(Policy { mode, allow_hosts, plaintext, insecure_tls, max_parallel, file: None, loaded: true, problem: None })
    }

    pub fn to_json(&self) -> Value {
        json!({
            "mode": if self.mode == Mode::Lan { "lan" } else { "local" },
            "file": self.file,
            "loaded": self.loaded,
            "problem": self.problem,
            "allowHosts": self.allow_hosts,
            "allowPlaintext": match &self.plaintext { Plain::No => json!(false), Plain::All => json!(true), Plain::Hosts(h) => json!(h) },
            "allowInsecureTls": self.insecure_tls,
            "maxParallel": self.max_parallel,
        })
    }

    fn listed(list: &[String], host: &str, addrs: &[SocketAddr]) -> bool {
        let h = host.trim_start_matches('[').trim_end_matches(']').to_ascii_lowercase();
        list.iter().any(|pat| {
            if let Some((net, bits)) = pat.split_once('/') {
                let (Ok(net), Ok(bits)) = (net.parse::<Ipv4Addr>(), bits.parse::<u32>()) else { return false };
                if bits > 32 {
                    return false;
                }
                let mask = if bits == 0 { 0 } else { u32::MAX << (32 - bits) };
                let inside = |ip: Ipv4Addr| (u32::from(ip) & mask) == (u32::from(net) & mask);
                // Ein Netz gilt nur, wenn alle Adressen darin liegen
                !addrs.is_empty()
                    && addrs.iter().all(|a| match a.ip() {
                        IpAddr::V4(v4) => inside(v4),
                        IpAddr::V6(v6) => v6.to_ipv4_mapped().map(inside).unwrap_or(false),
                    })
            } else {
                glob(pat, &h)
            }
        })
    }

    /// Prüft ein Ziel. `addrs` sind die aufgelösten Adressen, mit denen danach verbunden wird.
    pub fn check(&self, host: &str, addrs: &[SocketAddr], https: bool, verify: bool, pinned: bool) -> Res<()> {
        let deny = |reason: &str, msg: String| {
            Err(AiError::new(code::POLICY, msg).with(json!({"reason": reason, "host": host, "policy": self.file})))
        };
        let loopback = !addrs.is_empty() && addrs.iter().all(|a| is_loopback(a.ip()));
        let listed = Policy::listed(&self.allow_hosts, host, addrs);
        let private = self.mode == Mode::Lan && !addrs.is_empty() && addrs.iter().all(|a| is_private(a.ip()));
        if !(loopback || listed || private) {
            return deny(
                "host_not_allowed",
                format!("Ziel {host} ist nicht freigegeben (ai-policy.json: ohne Datei nur dieser Rechner, sonst mode \"lan\" oder allowHosts)"),
            );
        }
        if !https && !loopback {
            let ok = match &self.plaintext {
                Plain::No => false,
                Plain::All => true,
                Plain::Hosts(h) => Policy::listed(h, host, addrs),
            };
            if !ok {
                return deny("plaintext", format!("Klartext-HTTP zu {host} ist nicht erlaubt (allowPlaintext in ai-policy.json oder HTTPS)"));
            }
        }
        if https && !verify && !pinned && !self.insecure_tls {
            return deny("insecure_tls", format!("TLS ohne Zertifikatsprüfung zu {host} ist nicht erlaubt (tlsPin oder allowInsecureTls)"));
        }
        Ok(())
    }
}

pub fn is_loopback(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(v4) => v4.is_loopback(),
        IpAddr::V6(v6) => v6.is_loopback() || v6.to_ipv4_mapped().map(|m| m.is_loopback()).unwrap_or(false),
    }
}

pub fn is_private(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(v4) => v4.is_loopback() || v4.is_private() || v4.is_link_local(),
        IpAddr::V6(v6) => {
            if let Some(m) = v6.to_ipv4_mapped() {
                return m.is_loopback() || m.is_private() || m.is_link_local();
            }
            let s = v6.segments()[0];
            v6.is_loopback() || (s & 0xfe00) == 0xfc00 || (s & 0xffc0) == 0xfe80
        }
    }
}

/// Platzhalter `*` (beliebig viele Zeichen) und `?` (ein Zeichen), ohne Groß-/Kleinschreibung.
pub fn glob(pattern: &str, text: &str) -> bool {
    let p: Vec<char> = pattern.to_ascii_lowercase().chars().collect();
    let t: Vec<char> = text.to_ascii_lowercase().chars().collect();
    let (mut pi, mut ti, mut star, mut mark) = (0usize, 0usize, usize::MAX, 0usize);
    while ti < t.len() {
        if pi < p.len() && (p[pi] == '?' || p[pi] == t[ti]) {
            pi += 1;
            ti += 1;
        } else if pi < p.len() && p[pi] == '*' {
            star = pi;
            mark = ti;
            pi += 1;
        } else if star != usize::MAX {
            pi = star + 1;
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

/// Löst einen Host auf (einmal); IP-Literale ohne DNS.
pub fn resolve(host: &str, port: u16) -> Res<Vec<SocketAddr>> {
    let bare = host.trim_start_matches('[').trim_end_matches(']');
    if let Ok(ip) = bare.parse::<IpAddr>() {
        return Ok(vec![SocketAddr::new(ip, port)]);
    }
    let addrs: Vec<SocketAddr> = (bare, port)
        .to_socket_addrs()
        .map_err(|e| AiError::new(code::CONNECT, format!("Name nicht auflösbar: {bare}")).with(json!({"reason": "dns", "host": bare, "error": e.to_string()})))?
        .collect();
    if addrs.is_empty() {
        return Err(AiError::new(code::CONNECT, format!("Name nicht auflösbar: {bare}")).with(json!({"reason": "dns", "host": bare})));
    }
    Ok(addrs)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn a(ip: &str) -> Vec<SocketAddr> {
        vec![SocketAddr::new(ip.parse().unwrap(), 80)]
    }

    #[test]
    fn local_mode_allows_only_loopback() {
        let p = Policy::default();
        assert!(p.check("127.0.0.1", &a("127.0.0.1"), false, true, false).is_ok());
        assert!(p.check("localhost", &a("::1"), false, true, false).is_ok());
        let e = p.check("192.168.1.5", &a("192.168.1.5"), false, true, false).unwrap_err();
        assert_eq!(e.code, code::POLICY);
        assert!(p.check("api.example.com", &a("93.184.216.34"), true, true, false).is_err());
    }

    #[test]
    fn lan_mode_requires_private_and_plaintext_rule() {
        let p = Policy::parse(r#"{"mode":"lan"}"#).unwrap();
        // privat, aber Klartext ohne allowPlaintext
        let e = p.check("192.168.1.5", &a("192.168.1.5"), false, true, false).unwrap_err();
        assert_eq!(e.detail.unwrap()["reason"], "plaintext");
        assert!(p.check("192.168.1.5", &a("192.168.1.5"), true, true, false).is_ok());
        // öffentliche Adresse bleibt gesperrt (keine Cloud)
        assert!(p.check("ki.example.com", &a("93.184.216.34"), true, true, false).is_err());
        // gemischte Auflösung (privat + öffentlich) gilt nicht als privat
        let mixed = vec![SocketAddr::new("10.0.0.2".parse().unwrap(), 443), SocketAddr::new("8.8.8.8".parse().unwrap(), 443)];
        assert!(p.check("mixed.example", &mixed, true, true, false).is_err());
        let p = Policy::parse(r#"{"mode":"lan","allowPlaintext":["192.168.1.*"]}"#).unwrap();
        assert!(p.check("192.168.1.5", &a("192.168.1.5"), false, true, false).is_ok());
        assert!(p.check("10.1.1.1", &a("10.1.1.1"), false, true, false).is_err());
    }

    #[test]
    fn allow_hosts_patterns_and_cidr() {
        let p = Policy::parse(r#"{"allowHosts":["*.example.com","10.20.0.0/16"],"allowPlaintext":true}"#).unwrap();
        assert!(p.check("ki.example.com", &a("93.184.216.34"), true, true, false).is_ok());
        assert!(p.check("example.org", &a("93.184.216.35"), true, true, false).is_err());
        assert!(p.check("10.20.3.4", &a("10.20.3.4"), false, true, false).is_ok());
        assert!(p.check("10.21.3.4", &a("10.21.3.4"), false, true, false).is_err());
    }

    #[test]
    fn insecure_tls_needs_pin_or_permission() {
        let p = Policy::parse(r#"{"allowHosts":["ki.example.com"]}"#).unwrap();
        assert_eq!(p.check("ki.example.com", &a("93.184.216.34"), true, false, false).unwrap_err().detail.unwrap()["reason"], "insecure_tls");
        assert!(p.check("ki.example.com", &a("93.184.216.34"), true, false, true).is_ok());
        let p = Policy::parse(r#"{"allowHosts":["ki.example.com"],"allowInsecureTls":true}"#).unwrap();
        assert!(p.check("ki.example.com", &a("93.184.216.34"), true, false, false).is_ok());
    }

    #[test]
    fn invalid_policy_falls_back_to_local() {
        assert!(Policy::parse(r#"{"mode":"cloud"}"#).is_err());
        assert!(Policy::parse(r#"{"allowAll":true}"#).is_err());
        assert!(Policy::parse(r#"[1]"#).is_err());
        let dir = std::env::temp_dir().join(format!("gfm-ai-policy-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let f = dir.join("ai-policy.json");
        std::fs::write(&f, "{kaputt").unwrap();
        let p = Policy::load(Some(f.to_str().unwrap()));
        assert_eq!(p.mode, Mode::Local);
        assert!(p.problem.is_some());
        let p = Policy::load(Some(dir.join("fehlt.json").to_str().unwrap()));
        assert!(p.problem.is_none() && !p.loaded);
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn glob_matches() {
        assert!(glob("*.example.com", "a.b.example.com"));
        assert!(glob("192.168.1.?", "192.168.1.7"));
        assert!(!glob("192.168.1.?", "192.168.1.17"));
        assert!(glob("*", "x"));
    }

    #[test]
    fn private_ranges() {
        assert!(is_private("fd00::1".parse().unwrap()));
        assert!(is_private("fe80::1".parse().unwrap()));
        assert!(is_private("169.254.1.1".parse().unwrap()));
        assert!(!is_private("2001:db8::1".parse().unwrap()));
        assert!(!is_private("100.64.0.1".parse().unwrap()));
    }
}
