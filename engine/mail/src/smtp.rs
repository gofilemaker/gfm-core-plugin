//! Versand über SMTP (lettre). Vor jeder Verbindung prüft die Richtlinie Host und Empfänger.

use crate::address::{check, split_list};
use crate::mime;
use crate::net::{parse_account, sasl_oauthbearer, Account, Kind, Security};
use crate::policy::Policy;
use crate::proto::{b64_encode, code, get_bool, get_str, get_text_list, invalid, MailError, Res};
use lettre::address::Envelope;
use lettre::transport::smtp::authentication::{Credentials, Mechanism};
use lettre::transport::smtp::client::{SmtpConnection, Tls, TlsParameters};
use lettre::transport::smtp::extension::ClientId;
use lettre::transport::smtp::response::Response;
use lettre::{SmtpTransport, Transport};
use mail_parser::MessageParser;
use serde_json::{json, Map, Value};

fn addr(s: &str) -> Res<lettre::Address> {
    let c = check(s);
    if !c.valid {
        return Err(invalid(format!("Adresse ungültig: {s} ({})", c.reason)));
    }
    c.address.parse().map_err(|_| invalid(format!("Adresse ungültig: {s}")))
}

/// Umschlag einer Rohnachricht: explizit (envelope.from/to) oder aus From/To/Cc/Bcc.
fn raw_envelope(req: &Value, raw: &[u8]) -> Res<(String, Vec<String>)> {
    if let Some(env) = req.get("envelope") {
        let from = get_str(env, "from").map(|s| s.to_string()).unwrap_or_default();
        let to: Vec<String> = get_text_list(env, "to").iter().flat_map(|s| split_list(s)).collect();
        if !to.is_empty() {
            return Ok((from, to));
        }
    }
    let m = MessageParser::new().parse_headers(raw).ok_or_else(|| MailError::new(code::PARSE, "Rohnachricht nicht lesbar"))?;
    let from = m.from().and_then(|l| l.first()).and_then(|x| x.address().map(|s| s.to_string())).unwrap_or_default();
    let mut to = vec![];
    for list in [m.to(), m.cc(), m.bcc()].into_iter().flatten() {
        for mb in list.mailboxes() {
            if let Some(a) = mb.address() {
                to.push(a.to_string());
            }
        }
    }
    Ok((from, to))
}

pub fn send(req: &Value, policy: &Policy) -> Res<Value> {
    let acc = parse_account(req, Kind::Smtp)?;
    // Nachricht zuerst bauen: Fehler darin sollen nicht erst nach dem Verbindungsaufbau auffallen.
    let (raw, message_id, from, recipients) = if get_str(req, "raw").is_some() {
        let raw = crate::proto::b64_decode(get_str(req, "raw").unwrap_or(""), "raw")?;
        let (from, to) = raw_envelope(req, &raw)?;
        let mid = MessageParser::new()
            .parse_headers(&raw)
            .and_then(|m| m.message_id().map(|s| format!("<{s}>")))
            .unwrap_or_default();
        (raw, mid, from, to)
    } else {
        let msg = req.get("message").ok_or_else(|| invalid("message oder raw fehlt"))?;
        let b = mime::build(msg)?;
        (b.raw, b.message_id, b.from, b.recipients)
    };
    if recipients.is_empty() {
        return Err(invalid("Kein Empfänger"));
    }
    let to_addrs: Vec<lettre::Address> = recipients.iter().map(|r| addr(r)).collect::<Res<_>>()?;
    let to_text: Vec<String> = to_addrs.iter().map(|a| a.to_string()).collect();
    policy.check_host(&acc.host)?;
    policy.check_recipients(&to_text)?;
    let from_addr = if from.is_empty() { None } else { Some(addr(&from)?) };
    let envelope = Envelope::new(from_addr, to_addrs).map_err(|e| invalid(format!("Umschlag ungültig: {e}")))?;

    let tls_params = || -> Res<TlsParameters> {
        TlsParameters::builder(acc.host.clone())
            .dangerous_accept_invalid_certs(acc.insecure_tls)
            .dangerous_accept_invalid_hostnames(acc.insecure_tls)
            .build_native()
            .map_err(|e| MailError::new(code::TLS, format!("TLS nicht verfügbar: {e}")))
    };
    let tls = match acc.security {
        Security::Tls => Tls::Wrapper(tls_params()?),
        Security::StartTls => Tls::Required(tls_params()?),
        Security::None => Tls::None,
    };
    let resp = if acc.auth == "oauthbearer" && !acc.user.is_empty() {
        // lettre kennt OAUTHBEARER (RFC 7628) nicht; deshalb über die Verbindung direkt.
        send_oauthbearer(&acc, tls, &envelope, &raw)?
    } else {
        let mut b = SmtpTransport::builder_dangerous(acc.host.clone()).port(acc.port).tls(tls).timeout(Some(acc.timeout));
        if !acc.user.is_empty() && acc.auth != "none" {
            let mechs = match acc.auth.as_str() {
                "plain" => vec![Mechanism::Plain],
                "login" => vec![Mechanism::Login],
                "xoauth2" => vec![Mechanism::Xoauth2],
                _ if !acc.access_token.is_empty() => vec![Mechanism::Xoauth2],
                _ => vec![Mechanism::Plain, Mechanism::Login],
            };
            b = b.credentials(Credentials::new(acc.user.clone(), acc.secret().to_string())).authentication(mechs);
        }
        b.build().send_raw(&envelope, &raw).map_err(map_error)?
    };
    let mut out = Map::new();
    out.insert("messageId".into(), json!(message_id));
    out.insert("recipients".into(), json!(to_text));
    out.insert("size".into(), json!(raw.len()));
    out.insert(
        "response".into(),
        json!(format!("{} {}", resp.code(), resp.message().collect::<Vec<_>>().join(" "))),
    );
    if get_bool(req, "returnRaw", false) {
        out.insert("raw".into(), json!(b64_encode(&raw)));
    }
    Ok(Value::Object(out))
}

/// Versand mit SASL OAUTHBEARER (RFC 7628): Verbindung, STARTTLS und AUTH von Hand, dann MAIL/RCPT/DATA über lettre.
fn send_oauthbearer(acc: &Account, tls: Tls, envelope: &Envelope, raw: &[u8]) -> Res<Response> {
    let hello = ClientId::default();
    let wrapper = match &tls {
        Tls::Wrapper(p) => Some(p),
        _ => None,
    };
    let mut conn =
        SmtpConnection::connect((acc.host.as_str(), acc.port), Some(acc.timeout), &hello, wrapper, None).map_err(map_error)?;
    if let Tls::Required(p) = &tls {
        if !conn.can_starttls() {
            conn.abort();
            return Err(MailError::new(code::TLS, "Server bietet kein STARTTLS"));
        }
        conn.starttls(p, &hello).map_err(map_error)?;
    }
    let token = b64_encode(sasl_oauthbearer(&acc.user, &acc.host, acc.port, &acc.access_token).as_bytes());
    let r = conn.command(format!("AUTH OAUTHBEARER {token}\r\n")).map_err(|e| {
        let err = map_error(e);
        if err.code == code::REJECTED { MailError::new(code::AUTH, format!("SMTP-Anmeldung abgelehnt: {}", err.message)) } else { err }
    })?;
    if r.has_code(334) {
        // Fehler als Fortsetzung (Base64-JSON): mit einem einzelnen ^A quittieren, der Server schließt mit 535 ab.
        let detail = r.message().collect::<Vec<_>>().join(" ");
        let _ = conn.command("AQ==\r\n");
        conn.abort();
        return Err(MailError::new(code::AUTH, "SMTP-Anmeldung (OAUTHBEARER) abgelehnt").with(json!({"smtpStatus": "334", "sasl": detail})));
    }
    let resp = conn.send(envelope, raw).map_err(map_error)?;
    let _ = conn.quit();
    Ok(resp)
}

fn map_error(e: lettre::transport::smtp::Error) -> MailError {
    let text = e.to_string();
    let status = e.status().map(|c| c.to_string()).unwrap_or_default();
    let detail = json!({"smtpStatus": status});
    if e.is_timeout() {
        return MailError::new(code::TIMEOUT, format!("SMTP: Zeitüberschreitung ({text})")).with(detail);
    }
    if e.is_tls() {
        return MailError::new(code::TLS, format!("SMTP-TLS: {text}")).with(detail);
    }
    if status.starts_with("535") || status.starts_with("534") || status.starts_with("530") || text.contains("authentication") {
        return MailError::new(code::AUTH, format!("SMTP-Anmeldung abgelehnt: {text}")).with(detail);
    }
    if e.is_permanent() {
        return MailError::new(code::REJECTED, format!("SMTP lehnt ab: {text}")).with(detail);
    }
    if e.is_transient() {
        return MailError::new(code::PROTOCOL, format!("SMTP vorübergehend: {text}")).with(detail);
    }
    if e.is_response() {
        return MailError::new(code::PROTOCOL, format!("SMTP: {text}")).with(detail);
    }
    MailError::new(code::CONNECT, format!("SMTP-Verbindung: {text}")).with(detail)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::{BufRead, BufReader, Write};
    use std::net::TcpListener;

    /// Kleiner SMTP-Gegenpart. Liefert alle empfangenen Befehlszeilen (ohne den Nachrichtentext).
    fn server(auth_antworten: Vec<&'static str>) -> (u16, std::thread::JoinHandle<Vec<String>>) {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        let h = std::thread::spawn(move || {
            let (mut s, _) = l.accept().unwrap();
            let mut r = BufReader::new(s.try_clone().unwrap());
            let mut zeilen = vec![];
            let mut auth = auth_antworten.into_iter();
            s.write_all(b"220 test ESMTP\r\n").unwrap();
            loop {
                let mut line = String::new();
                if r.read_line(&mut line).unwrap_or(0) == 0 {
                    break;
                }
                let line = line.trim_end().to_string();
                zeilen.push(line.clone());
                let up = line.to_ascii_uppercase();
                let antwort = if up.starts_with("EHLO") {
                    "250-test\r\n250 AUTH OAUTHBEARER XOAUTH2\r\n".to_string()
                } else if up.starts_with("AUTH") || line == "AQ==" {
                    auth.next().unwrap_or("535 nein\r\n").to_string()
                } else if up.starts_with("DATA") {
                    s.write_all(b"354 los\r\n").unwrap();
                    let mut text = String::new();
                    while text != ".\r\n" {
                        text.clear();
                        r.read_line(&mut text).unwrap();
                    }
                    "250 angenommen\r\n".to_string()
                } else if up.starts_with("QUIT") {
                    s.write_all(b"221 tschuess\r\n").unwrap();
                    break;
                } else {
                    "250 ok\r\n".to_string()
                };
                s.write_all(antwort.as_bytes()).unwrap();
            }
            zeilen
        });
        (port, h)
    }

    fn anfrage(port: u16) -> Value {
        let raw = b64_encode(b"From: anna@test.local\r\nTo: bert@test.local\r\nSubject: Test\r\n\r\nHallo\r\n");
        json!({"account": {"host": "127.0.0.1", "port": port, "security": "none", "user": "anna@test.local",
                           "auth": "oauthbearer", "accessToken": "T0K"}, "raw": raw})
    }

    #[test]
    fn oauthbearer_wird_gesendet() {
        let (port, h) = server(vec!["235 angemeldet\r\n"]);
        let r = send(&anfrage(port), &Policy::test_default()).unwrap();
        assert_eq!(r["recipients"], json!(["bert@test.local"]));
        let zeilen = h.join().unwrap();
        let erwartet = b64_encode(format!("n,a=anna@test.local,\x01host=127.0.0.1\x01port={port}\x01auth=Bearer T0K\x01\x01").as_bytes());
        assert!(zeilen.contains(&format!("AUTH OAUTHBEARER {erwartet}")), "{zeilen:?}");
        assert!(!zeilen.iter().any(|z| z.contains("XOAUTH2")));
        assert!(zeilen.iter().any(|z| z.to_ascii_uppercase().starts_with("RCPT TO:<BERT@TEST.LOCAL>")));
    }

    #[test]
    fn abgelehnte_anmeldung() {
        // Fehler als Fortsetzung 334 (RFC 7628 3.2.3): quittieren mit AQ==, der Server schließt mit 535
        let (port, h) = server(vec!["334 eyJzdGF0dXMiOiI0MDEifQ==\r\n", "535 abgelehnt\r\n"]);
        let e = send(&anfrage(port), &Policy::test_default()).err().expect("muss scheitern");
        assert_eq!(e.code, code::AUTH);
        let zeilen = h.join().unwrap();
        assert!(zeilen.contains(&"AQ==".to_string()), "{zeilen:?}");
        assert!(!zeilen.iter().any(|z| z.to_ascii_uppercase().starts_with("MAIL FROM")));
        // direkt 535 ohne Fortsetzung
        let (port, _h) = server(vec!["535 abgelehnt\r\n"]);
        assert_eq!(send(&anfrage(port), &Policy::test_default()).err().expect("muss scheitern").code, code::AUTH);
    }
}
