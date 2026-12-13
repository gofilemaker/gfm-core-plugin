//! POP3 (RFC 1939, STLS nach RFC 2595, SASL PLAIN/XOAUTH2/OAUTHBEARER nach RFC 5034 und RFC 7628).
//! Jede Operation öffnet eine eigene Sitzung; DELE wirkt erst mit QUIT.

use crate::mime;
use crate::net::{parse_account, sasl_oauthbearer, sasl_plain, sasl_xoauth2, tcp_connect, tls_wrap, Account, Kind, Security, Stream};
use crate::policy::Policy;
use crate::proto::{b64_encode, code, get_bool, get_text_list, get_u32_list, invalid, io_error, MailError, Res};
use serde_json::{json, Map, Value};
use std::collections::HashMap;
use std::io::{Read, Write};

const MAX_MESSAGE: usize = 200 * 1024 * 1024;

struct Pop3 {
    stream: Stream,
    buf: Vec<u8>,
}

impl Pop3 {
    fn read_line(&mut self) -> Res<Vec<u8>> {
        loop {
            if let Some(p) = self.buf.windows(2).position(|w| w == b"\r\n") {
                let line = self.buf[..p].to_vec();
                self.buf.drain(..p + 2);
                return Ok(line);
            }
            if self.buf.len() > MAX_MESSAGE {
                return Err(MailError::new(code::PROTOCOL, "POP3-Zeile zu lang"));
            }
            let mut tmp = [0u8; 65536];
            let n = self.stream.read(&mut tmp).map_err(|e| io_error(e, "POP3 lesen"))?;
            if n == 0 {
                return Err(MailError::new(code::CONNECT, "POP3-Verbindung vom Server geschlossen"));
            }
            self.buf.extend_from_slice(&tmp[..n]);
        }
    }

    fn status(&mut self, what: &str) -> Res<String> {
        let line = self.read_line()?;
        let text = String::from_utf8_lossy(&line).into_owned();
        if let Some(rest) = text.strip_prefix("+OK") {
            return Ok(rest.trim().to_string());
        }
        if text.starts_with('+') {
            return Ok(text[1..].trim().to_string()); // SASL-Fortsetzung "+ "
        }
        Err(MailError::new(code::PROTOCOL, format!("POP3 {what}: {}", text.trim_start_matches("-ERR").trim())))
    }

    fn send(&mut self, line: &str) -> Res<()> {
        self.stream.write_all(line.as_bytes()).and_then(|_| self.stream.write_all(b"\r\n")).and_then(|_| self.stream.flush())
            .map_err(|e| io_error(e, "POP3 schreiben"))
    }

    fn cmd(&mut self, line: &str, what: &str) -> Res<String> {
        self.send(line)?;
        self.status(what)
    }

    /// AUTH mit Anfangsantwort (RFC 5034). Nur „+OK“ ist Erfolg. Eine Fortsetzung „+ …“ trägt hier
    /// die Fehlerangabe des Servers; sie wird mit `cancel` quittiert, danach folgt „-ERR“.
    fn auth(&mut self, mech: &str, initial: &str, cancel: &str) -> Res<()> {
        self.send(&format!("AUTH {mech} {}", b64_encode(initial.as_bytes())))?;
        let text = String::from_utf8_lossy(&self.read_line()?).into_owned();
        if text.starts_with("+OK") {
            return Ok(());
        }
        if let Some(rest) = text.strip_prefix('+') {
            let detail = rest.trim().to_string();
            self.send(cancel)?;
            let _ = self.read_line();
            return Err(MailError::new(code::PROTOCOL, format!("POP3 AUTH {mech}: {detail}")));
        }
        Err(MailError::new(code::PROTOCOL, format!("POP3 AUTH {mech}: {}", text.trim_start_matches("-ERR").trim())))
    }

    /// Mehrzeilige Antwort nach +OK bis ".", mit Rückgängigmachen des Punkt-Stopfens.
    fn multi(&mut self) -> Res<Vec<u8>> {
        let mut out = vec![];
        loop {
            let line = self.read_line()?;
            if line == b"." {
                return Ok(out);
            }
            let l = if line.starts_with(b"..") { &line[1..] } else { &line[..] };
            out.extend_from_slice(l);
            out.extend_from_slice(b"\r\n");
            if out.len() > MAX_MESSAGE {
                return Err(MailError::new(code::PROTOCOL, "Nachricht größer als 200 MB"));
            }
        }
    }

    fn quit(mut self) -> Res<()> {
        self.cmd("QUIT", "QUIT").map(|_| ())
    }
}

fn connect(acc: &Account) -> Res<Pop3> {
    let tcp = tcp_connect(acc)?;
    let mut p = match acc.security {
        Security::Tls => Pop3 { stream: tls_wrap(acc, tcp)?, buf: vec![] },
        _ => Pop3 { stream: Stream::Plain(tcp), buf: vec![] },
    };
    p.status("Begrüßung")?;
    if acc.security == Security::StartTls {
        p.cmd("STLS", "STLS").map_err(|_| MailError::new(code::TLS, "Server bietet kein STLS"))?;
        let Stream::Plain(tcp) = p.stream else { return Err(MailError::new(code::INTERNAL, "STLS auf TLS-Verbindung")) };
        p = Pop3 { stream: tls_wrap(acc, tcp)?, buf: vec![] };
    }
    let auth_err = |e: MailError| MailError::new(code::AUTH, format!("POP3-Anmeldung abgelehnt: {}", e.message));
    if acc.uses_oauth() {
        if acc.auth == "oauthbearer" {
            // RFC 7628: Fehler-Fortsetzung mit einem einzelnen ^A (Base64 „AQ==“) quittieren
            p.auth("OAUTHBEARER", &sasl_oauthbearer(&acc.user, &acc.host, acc.port, &acc.access_token), "AQ==").map_err(auth_err)?;
        } else {
            // XOAUTH2: Fehler-Fortsetzung mit einer leeren Zeile quittieren
            p.auth("XOAUTH2", &sasl_xoauth2(&acc.user, &acc.access_token), "").map_err(auth_err)?;
        }
    } else if acc.auth == "plain" {
        p.auth("PLAIN", &sasl_plain(&acc.user, &acc.password), "*").map_err(auth_err)?;
    } else {
        if acc.user.contains(['\r', '\n']) || acc.password.contains(['\r', '\n']) {
            return Err(invalid("Benutzer/Kennwort enthält Zeilenumbruch"));
        }
        p.cmd(&format!("USER {}", acc.user), "USER").map_err(auth_err)?;
        p.cmd(&format!("PASS {}", acc.password), "PASS").map_err(auth_err)?;
    }
    Ok(p)
}

fn open(policy: &Policy, req: &Value) -> Res<Pop3> {
    let acc = parse_account(req, Kind::Pop3)?;
    policy.check_host(&acc.host)?;
    connect(&acc)
}

/// Nummer → (Größe, UIDL)
fn listing(p: &mut Pop3) -> Res<Vec<(u32, u64, String)>> {
    p.cmd("LIST", "LIST")?;
    let sizes = p.multi()?;
    let mut items: Vec<(u32, u64, String)> = String::from_utf8_lossy(&sizes)
        .lines()
        .filter_map(|l| {
            let mut it = l.split_whitespace();
            Some((it.next()?.parse().ok()?, it.next()?.parse().ok()?, String::new()))
        })
        .collect();
    if p.cmd("UIDL", "UIDL").is_ok() {
        let uidl = p.multi()?;
        let map: HashMap<u32, String> = String::from_utf8_lossy(&uidl)
            .lines()
            .filter_map(|l| {
                let mut it = l.split_whitespace();
                Some((it.next()?.parse().ok()?, it.next()?.to_string()))
            })
            .collect();
        for i in items.iter_mut() {
            if let Some(u) = map.get(&i.0) {
                i.2 = u.clone();
            }
        }
    }
    Ok(items)
}

/// Gewählte Nachrichten aus nums oder uids (UIDL); unbekannte landen in missing.
fn select(req: &Value, items: &[(u32, u64, String)]) -> Res<(Vec<(u32, String)>, Vec<Value>)> {
    let nums = get_u32_list(req, "nums")?;
    let uids = get_text_list(req, "uids");
    if nums.is_empty() && uids.is_empty() {
        return Err(invalid("nums oder uids fehlt"));
    }
    let mut chosen = vec![];
    let mut missing = vec![];
    for n in nums {
        match items.iter().find(|i| i.0 == n) {
            Some(i) => chosen.push((i.0, i.2.clone())),
            None => missing.push(json!(n)),
        }
    }
    for u in uids {
        match items.iter().find(|i| i.2 == u) {
            Some(i) => chosen.push((i.0, i.2.clone())),
            None => missing.push(json!(u)),
        }
    }
    Ok((chosen, missing))
}

pub fn list(policy: &Policy, req: &Value) -> Res<Value> {
    let mut p = open(policy, req)?;
    let items = listing(&mut p)?;
    p.quit()?;
    let messages: Vec<Value> = items.iter().map(|(n, s, u)| json!({"num": n, "size": s, "uid": u})).collect();
    Ok(json!({"count": messages.len(), "messages": messages}))
}

pub fn fetch(policy: &Policy, req: &Value) -> Res<Value> {
    let parse = get_bool(req, "parse", true);
    let include_raw = get_bool(req, "includeRaw", false);
    let dir = mime::save_dir(req)?;
    let mut p = open(policy, req)?;
    let items = listing(&mut p)?;
    let (chosen, missing) = select(req, &items)?;
    let mut messages = vec![];
    for (num, uid) in chosen {
        p.cmd(&format!("RETR {num}"), "RETR")?;
        let raw = p.multi()?;
        let mut m = if parse {
            match mime::parse(&raw, req)? {
                Value::Object(o) => o,
                _ => Map::new(),
            }
        } else {
            Map::new()
        };
        m.insert("num".into(), json!(num));
        m.insert("uid".into(), json!(uid));
        m.insert("size".into(), json!(raw.len()));
        if include_raw {
            m.insert("raw".into(), json!(b64_encode(&raw)));
        }
        if let Some(d) = &dir {
            if get_bool(req, "saveEml", true) {
                let name = if uid.is_empty() { format!("pop3-{num}.eml") } else { format!("{uid}.eml") };
                let path = mime::unique_path(d, &mime::sanitize_filename(&name));
                std::fs::write(&path, &raw).map_err(|e| io_error(e, "EML speichern"))?;
                m.insert("emlPath".into(), json!(path.to_string_lossy()));
            }
        }
        messages.push(Value::Object(m));
    }
    p.quit()?;
    Ok(json!({"messages": messages, "missing": missing}))
}

pub fn delete(policy: &Policy, req: &Value) -> Res<Value> {
    let mut p = open(policy, req)?;
    let items = listing(&mut p)?;
    let (chosen, missing) = select(req, &items)?;
    let mut deleted = vec![];
    for (num, uid) in &chosen {
        p.cmd(&format!("DELE {num}"), "DELE")?;
        deleted.push(json!({"num": num, "uid": uid}));
    }
    p.quit()?; // erst QUIT löscht wirklich
    Ok(json!({"deleted": deleted, "missing": missing}))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::{BufRead, BufReader};
    use std::net::TcpListener;

    /// Kleiner POP3-Gegenpart: Begrüßung, dann je empfangene Zeile die nächste vorgegebene Antwort.
    fn server(antworten: Vec<&'static str>) -> (u16, std::thread::JoinHandle<Vec<String>>) {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        let h = std::thread::spawn(move || {
            let (mut s, _) = l.accept().unwrap();
            s.write_all(b"+OK bereit\r\n").unwrap();
            let mut r = BufReader::new(s.try_clone().unwrap());
            let mut gelesen = vec![];
            for a in antworten {
                let mut line = String::new();
                if r.read_line(&mut line).unwrap() == 0 {
                    break;
                }
                gelesen.push(line.trim_end().to_string());
                s.write_all(a.as_bytes()).unwrap();
            }
            gelesen
        });
        (port, h)
    }

    fn konto(port: u16, auth: &str) -> Account {
        parse_account(
            &json!({"account": {"host": "127.0.0.1", "port": port, "security": "none", "user": "anna@test.local", "auth": auth, "accessToken": "T0K"}}),
            Kind::Pop3,
        )
        .unwrap()
    }

    #[test]
    fn oauthbearer_wird_gesendet() {
        let (port, h) = server(vec!["+OK angemeldet\r\n"]);
        assert!(connect(&konto(port, "oauthbearer")).is_ok());
        let zeilen = h.join().unwrap();
        let erwartet = b64_encode(format!("n,a=anna@test.local,\x01host=127.0.0.1\x01port={port}\x01auth=Bearer T0K\x01\x01").as_bytes());
        assert_eq!(zeilen[0], format!("AUTH OAUTHBEARER {erwartet}"));
    }

    #[test]
    fn xoauth2_bleibt_xoauth2() {
        let (port, h) = server(vec!["+OK angemeldet\r\n"]);
        assert!(connect(&konto(port, "xoauth2")).is_ok());
        assert!(h.join().unwrap()[0].starts_with("AUTH XOAUTH2 "));
    }

    #[test]
    fn abgelehnte_anmeldung_ist_kein_erfolg() {
        // Fehler als Fortsetzung „+ …“ (RFC 7628 3.2.3): quittieren mit AQ==, dann -ERR
        let (port, h) = server(vec!["+ eyJzdGF0dXMiOiI0MDEifQ==\r\n", "-ERR Anmeldung fehlgeschlagen\r\n"]);
        let e = connect(&konto(port, "oauthbearer")).err().expect("muss scheitern");
        assert_eq!(e.code, code::AUTH);
        assert_eq!(h.join().unwrap()[1], "AQ==");
        // XOAUTH2 quittiert mit einer leeren Zeile
        let (port, h) = server(vec!["+ eyJzdGF0dXMiOiI0MDEifQ==\r\n", "-ERR Anmeldung fehlgeschlagen\r\n"]);
        assert_eq!(connect(&konto(port, "xoauth2")).err().expect("muss scheitern").code, code::AUTH);
        assert_eq!(h.join().unwrap()[1], "");
    }
}
