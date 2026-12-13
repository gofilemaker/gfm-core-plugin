//! Prüfung von E-Mail-Adressen (RFC 5321/5322, praxisnah; internationale Domains über IDNA).
//! Keine DNS-Abfrage: geprüft wird nur die Schreibweise.

use serde_json::{json, Value};

const ATEXT: &str = "!#$%&'*+/=?^_`{|}~-";

pub struct Checked {
    pub valid: bool,
    pub address: String,       // Lokalteil@ASCII-Domain
    pub display: String,       // Lokalteil@Unicode-Domain
    pub name: String,          // Anzeigename aus "Name <adresse>"
    pub smtputf8: bool,        // Lokalteil enthält Nicht-ASCII
    pub reason: &'static str,  // leer, wenn gültig
}

/// Trennt "Name <adresse>" auf; sonst ist alles die Adresse.
pub fn split_display(input: &str) -> (String, String) {
    let s = input.trim();
    if let (Some(lt), true) = (s.rfind('<'), s.ends_with('>')) {
        let name = s[..lt].trim().trim_matches('"').trim().to_string();
        return (name, s[lt + 1..s.len() - 1].trim().to_string());
    }
    (String::new(), s.to_string())
}

fn fail(reason: &'static str, name: String) -> Checked {
    Checked { valid: false, address: String::new(), display: String::new(), name, smtputf8: false, reason }
}

pub fn check(input: &str) -> Checked {
    let (name, addr) = split_display(input);
    if addr.is_empty() {
        return fail("leer", name);
    }
    if addr.len() > 254 {
        return fail("länger als 254 Zeichen", name);
    }
    if addr.chars().any(|c| c.is_control()) {
        return fail("enthält Steuerzeichen", name);
    }
    let Some(at) = addr.rfind('@') else { return fail("@ fehlt", name) };
    let (local, domain) = (&addr[..at], &addr[at + 1..]);
    // Lokalteil
    if local.is_empty() {
        return fail("Teil vor dem @ fehlt", name);
    }
    if local.len() > 64 {
        return fail("Teil vor dem @ länger als 64 Zeichen", name);
    }
    let smtputf8 = !local.is_ascii();
    if local.starts_with('"') {
        if local.len() < 2 || !local.ends_with('"') {
            return fail("Anführungszeichen im Lokalteil nicht geschlossen", name);
        }
        let inner = &local[1..local.len() - 1];
        let mut esc = false;
        for c in inner.chars() {
            if esc {
                esc = false;
                continue;
            }
            match c {
                '\\' => esc = true,
                '"' => return fail("Anführungszeichen im Lokalteil", name),
                _ => {}
            }
        }
        if esc {
            return fail("Lokalteil endet mit \\", name);
        }
    } else {
        if local.starts_with('.') || local.ends_with('.') || local.contains("..") {
            return fail("Punkt am Anfang/Ende oder doppelt im Lokalteil", name);
        }
        if let Some(c) = local.chars().find(|c| !(c.is_alphanumeric() || *c == '.' || ATEXT.contains(*c) || (!c.is_ascii() && !c.is_whitespace()))) {
            let _ = c;
            return fail("unzulässiges Zeichen im Lokalteil", name);
        }
    }
    // Domain
    if domain.is_empty() {
        return fail("Domain fehlt", name);
    }
    if domain.starts_with('[') {
        if !domain.ends_with(']') {
            return fail("Adressliteral nicht geschlossen", name);
        }
        let lit = &domain[1..domain.len() - 1];
        let ok = if let Some(v6) = lit.strip_prefix("IPv6:") {
            v6.parse::<std::net::Ipv6Addr>().is_ok()
        } else {
            lit.parse::<std::net::Ipv4Addr>().is_ok()
        };
        if !ok {
            return fail("IP-Adressliteral ungültig", name);
        }
        return Checked { valid: true, address: format!("{local}@{domain}"), display: format!("{local}@{domain}"), name, smtputf8, reason: "" };
    }
    let ascii = match idna::domain_to_ascii(domain) {
        Ok(a) => a,
        Err(_) => return fail("Domain ungültig (IDNA)", name),
    };
    if ascii.is_empty() || ascii.len() > 253 {
        return fail("Domain zu lang oder leer", name);
    }
    let labels: Vec<&str> = ascii.split('.').collect();
    if labels.len() < 2 {
        return fail("Domain ohne Punkt", name);
    }
    for l in &labels {
        if l.is_empty() || l.len() > 63 {
            return fail("Domain-Teil leer oder länger als 63 Zeichen", name);
        }
        if l.starts_with('-') || l.ends_with('-') {
            return fail("Domain-Teil beginnt oder endet mit -", name);
        }
        if !l.chars().all(|c| c.is_ascii_alphanumeric() || c == '-') {
            return fail("unzulässiges Zeichen in der Domain", name);
        }
    }
    let tld = labels[labels.len() - 1];
    if tld.chars().all(|c| c.is_ascii_digit()) {
        return fail("Top-Level-Domain nur aus Ziffern", name);
    }
    let unicode = idna::domain_to_unicode(&ascii).0;
    Checked {
        valid: true,
        address: format!("{local}@{}", ascii),
        display: format!("{local}@{}", unicode),
        name,
        smtputf8,
        reason: "",
    }
}

pub fn validate(req: &Value) -> Value {
    let input = req.get("address").and_then(|v| v.as_str()).unwrap_or("");
    let c = check(input);
    json!({
        "valid": c.valid,
        "address": c.address,
        "display": c.display,
        "name": c.name,
        "smtputf8": c.smtputf8,
        "reason": c.reason,
    })
}

/// Zerlegt eine Liste ("a@x, B <b@y>; c@z" oder Zeilen) in einzelne Einträge.
/// Kommas in Anführungszeichen ("Müller, Anna" <a@x>) trennen nicht.
pub fn split_list(s: &str) -> Vec<String> {
    let mut out = vec![];
    let mut cur = String::new();
    let (mut quoted, mut angle) = (false, false);
    for c in s.chars() {
        match c {
            '"' => {
                quoted = !quoted;
                cur.push(c);
            }
            '<' if !quoted => {
                angle = true;
                cur.push(c);
            }
            '>' if !quoted => {
                angle = false;
                cur.push(c);
            }
            ',' | ';' | '\r' | '\n' if !quoted && !angle => {
                if !cur.trim().is_empty() {
                    out.push(cur.trim().to_string());
                }
                cur.clear();
            }
            _ => cur.push(c),
        }
    }
    if !cur.trim().is_empty() {
        out.push(cur.trim().to_string());
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn gueltig() {
        for a in ["anna@test.local", "a.b+c@example.com", "Anna Müller <anna@example.com>", "\"a b\"@example.com",
                  "x@[127.0.0.1]", "x@[IPv6:::1]", "jörg@müller.de", "o'brien@example.org"] {
            assert!(check(a).valid, "{a}: {}", check(a).reason);
        }
        let c = check("info@müller.de");
        assert_eq!(c.address, "info@xn--mller-kva.de");
        assert_eq!(c.display, "info@müller.de");
        assert!(check("jörg@example.com").smtputf8);
        assert_eq!(check("Anna <anna@test.local>").name, "Anna");
    }

    #[test]
    fn ungueltig() {
        for a in ["", "anna", "@x.de", "a@", "a..b@x.de", ".a@x.de", "a@x", "a@-x.de", "a@x-.de", "a b@x.de",
                  "a@x..de", "a@1.2", "a@[999.1.1.1]", "\"a@x.de", "a@x_y.de"] {
            assert!(!check(a).valid, "{a} sollte ungültig sein");
        }
    }

    #[test]
    fn listen() {
        assert_eq!(split_list("a@x.de, \"Müller, Anna\" <b@y.de>; c@z.de\r\nd@w.de"),
                   vec!["a@x.de", "\"Müller, Anna\" <b@y.de>", "c@z.de", "d@w.de"]);
    }
}
