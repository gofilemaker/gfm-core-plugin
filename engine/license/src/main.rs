//! gFM Core Lizenz-Engine – Transport zum Schall-Lizenzserver (Block 12, M1; ADR-0015).
//!
//! Protokoll wie Mail und SQL Engine (ADR-0005): je Zeile ein JSON-Objekt auf stdin, je Zeile eine Antwort auf stdout.
//!   Anfrage:  {"id":"1","op":"http","url":"https://…/v1/filemaker/activations","method":"POST","headers":[…],"body":"…"}
//!   Antwort:  {"id":"1","ok":true,"result":{"status":201,"headers":[…],"body":"…","ms":120}}
//!             {"id":"1","ok":false,"error":{"code":"LICENSE_NETWORK","message":"…","detail":{"reason":"tls","retryable":true}}}
//!
//! Die Engine ist kein allgemeiner HTTP-Client: Ziele nur unter Ausstellern, die das Plugin mit `allow` einträgt, und
//! nur unter /v1/filemaker/, /v1/public/ bzw. /v1/manage/ (Verwaltung, M3). Auf stderr stehen nur Operation, Host,
//! Pfad, Status und Dauer – nie Abfrage, Header oder Inhalte (Token, Lizenzschlüssel, Suchbegriffe).

mod http;
mod proto;

use proto::{code, get_bool, get_text, get_u64, invalid, LicError, Res};
use serde_json::{json, Value};
use std::io::{BufRead, Write};
use std::sync::{Arc, Condvar, Mutex};
use std::time::{Duration, Instant};

const MAX_PARALLEL: usize = 4;
const MAX_LINE: usize = 1024 * 1024;
const PATHS: &[&str] = &["/v1/filemaker/", "/v1/public/", "/v1/manage/"];
const OPS: &[&str] = &["hello", "ping", "shutdown", "allow", "http"];

struct Engine {
    allowed: Mutex<Vec<String>>, // Basis-URLs der Aussteller (ohne abschließenden Schrägstrich)
}

impl Engine {
    fn allowed(&self) -> Vec<String> {
        self.allowed.lock().unwrap_or_else(|e| e.into_inner()).clone()
    }

    fn allow(&self, req: &Value) -> Res<Value> {
        let issuer = get_text(req, "issuer").ok_or_else(|| invalid("issuer fehlt"))?;
        let test = get_bool(req, "test");
        let url = http::Url::parse(&issuer).ok_or_else(|| invalid("issuer ist keine gültige Adresse"))?;
        if !url.https && !(test && url.host == "127.0.0.1") {
            return Err(LicError::new(code::ENGINE, "Klartext-HTTP nur zu 127.0.0.1 mit Testschlüsseln").with(json!({"reason": "not_allowed"})));
        }
        let base = url.base();
        let mut list = self.allowed.lock().unwrap_or_else(|e| e.into_inner());
        if !list.contains(&base) {
            list.push(base);
        }
        Ok(json!({"allowed": *list}))
    }

    fn http(&self, req: &Value) -> Res<Value> {
        let target = get_text(req, "url").ok_or_else(|| invalid("url fehlt"))?;
        let url = http::Url::parse(&target).ok_or_else(|| invalid("url ist keine gültige Adresse"))?;
        let full = format!("{}{}", url.base(), if url.path.ends_with('/') { "/" } else { "" });
        let ok = self.allowed().iter().any(|base| PATHS.iter().any(|p| full.starts_with(&format!("{base}{p}"))));
        if !ok {
            return Err(LicError::new(code::ENGINE, "Ziel nicht freigegeben (nur eingetragene Aussteller und Lizenzpfade)")
                .with(json!({"reason": "not_allowed", "host": url.host})));
        }
        let method = get_text(req, "method").unwrap_or_else(|| "POST".into());
        if method != "POST" && method != "GET" {
            return Err(invalid("method: nur POST oder GET"));
        }
        let mut headers = vec![];
        if let Some(h) = req.get("headers") {
            let list = h.as_array().ok_or_else(|| invalid("headers muss eine Liste von [name, wert] sein"))?;
            for item in list {
                let pair = item.as_array().filter(|p| p.len() == 2).ok_or_else(|| invalid("headers: Eintrag ist kein [name, wert]"))?;
                let (k, v) = (pair[0].as_str().unwrap_or(""), pair[1].as_str().unwrap_or("\n"));
                if !http::header_ok(k, v) {
                    return Err(invalid(format!("Header nicht erlaubt: {k}")));
                }
                headers.push((k.to_string(), v.to_string()));
            }
        }
        let body = get_text(req, "body").unwrap_or_default();
        let timeout = get_u64(req, "timeoutMs").unwrap_or(30000).clamp(1000, 120000);
        let started = Instant::now();
        let r = http::request(&url, &method, &headers, body.as_bytes(), Duration::from_millis(timeout)).map_err(|e| {
            LicError::new(code::NETWORK, e.message).with(json!({"reason": e.reason, "retryable": e.reason != "too_large", "host": url.host}))
        })?;
        let text = String::from_utf8(r.body)
            .map_err(|_| LicError::new(code::NETWORK, "Antwort ist kein UTF-8").with(json!({"reason": "protocol", "retryable": false})))?;
        let headers: Vec<Value> = r.headers.iter().map(|(k, v)| json!([k, v])).collect();
        Ok(json!({"status": r.status, "headers": headers, "body": text, "ms": started.elapsed().as_millis() as u64}))
    }
}

fn handle(engine: &Engine, op: &str, req: &Value) -> Res<Value> {
    match op {
        "hello" => Ok(json!({
            "engine": "gfm-license-engine",
            "version": env!("CARGO_PKG_VERSION"),
            "protocol": 1,
            "pid": std::process::id(),
            "ops": OPS,
            "allowed": engine.allowed(),
        })),
        "ping" => Ok(json!({"pong": true})),
        "allow" => engine.allow(req),
        "http" => engine.http(req),
        _ => Err(invalid(format!("Unbekannte Operation: {op}"))),
    }
}

fn respond(out: &Mutex<std::io::Stdout>, id: &Value, result: Res<Value>) {
    let v = match result {
        Ok(r) => json!({"id": id, "ok": true, "result": r}),
        Err(e) => json!({"id": id, "ok": false, "error": e.to_json()}),
    };
    let mut line = serde_json::to_vec(&v).unwrap_or_else(|_| b"{\"ok\":false}".to_vec());
    line.push(b'\n');
    let mut o = out.lock().unwrap_or_else(|e| e.into_inner());
    let _ = o.write_all(&line);
    let _ = o.flush();
}

fn log(msg: &str) {
    let mut e = std::io::stderr().lock();
    let _ = writeln!(e, "{} gfm-license-engine {msg}", chrono::Utc::now().format("%Y-%m-%dT%H:%M:%SZ"));
}

fn usage() -> ! {
    eprintln!(
        "gfm-license-engine {} – NDJSON auf stdin/stdout (Transport zum Lizenzserver)\n  --policy <datei>   ohne Wirkung (gemeinsamer Start der Engines)\n  --version",
        env!("CARGO_PKG_VERSION")
    );
    std::process::exit(2)
}

fn main() {
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            // Der Engine-Client des Plugins übergibt jeder Engine eine Richtlinie; die Lizenz-Engine braucht keine.
            "--policy" => {
                args.next().unwrap_or_else(|| usage());
            }
            "--version" => {
                println!("gfm-license-engine {}", env!("CARGO_PKG_VERSION"));
                return;
            }
            _ => usage(),
        }
    }
    log(&format!("start version={}", env!("CARGO_PKG_VERSION")));
    let engine = Arc::new(Engine { allowed: Mutex::new(vec![]) });
    let out = Arc::new(Mutex::new(std::io::stdout()));
    let slots = Arc::new((Mutex::new(0usize), Condvar::new()));
    let stdin = std::io::stdin();
    let mut input = stdin.lock();
    let mut buf = Vec::new();
    let mut handles = vec![];
    loop {
        buf.clear();
        match input.read_until(b'\n', &mut buf) {
            Ok(0) => break,
            Ok(_) => {}
            Err(e) => {
                log(&format!("error stdin: {e}"));
                break;
            }
        }
        while buf.last() == Some(&b'\n') || buf.last() == Some(&b'\r') {
            buf.pop();
        }
        if buf.iter().all(|b| b.is_ascii_whitespace()) {
            continue;
        }
        if buf.len() > MAX_LINE {
            respond(&out, &Value::Null, Err(invalid("Anfrage größer als 1 MB")));
            continue;
        }
        let req: Value = match serde_json::from_slice(&buf) {
            Ok(v) => v,
            Err(e) => {
                respond(&out, &Value::Null, Err(invalid(format!("Kein gültiges JSON: {e}"))));
                continue;
            }
        };
        let id = req.get("id").cloned().unwrap_or(Value::Null);
        let op = req.get("op").and_then(|o| o.as_str()).unwrap_or("").to_string();
        if op == "shutdown" {
            respond(&out, &id, Ok(json!({"bye": true})));
            break;
        }
        {
            let (m, cv) = &*slots;
            let mut n = m.lock().unwrap_or_else(|e| e.into_inner());
            while *n >= MAX_PARALLEL {
                n = cv.wait(n).unwrap_or_else(|e| e.into_inner());
            }
            *n += 1;
        }
        let (engine, out, slots) = (Arc::clone(&engine), Arc::clone(&out), Arc::clone(&slots));
        handles.retain(|h: &std::thread::JoinHandle<()>| !h.is_finished());
        handles.push(std::thread::spawn(move || {
            let started = Instant::now();
            let result = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| handle(&engine, &op, &req)))
                .unwrap_or_else(|_| Err(LicError::new(code::ENGINE, "Interner Fehler in der Lizenz-Engine")));
            let status = match &result {
                Ok(r) => r.get("status").map(|s| format!("http={s}")).unwrap_or_else(|| "ok".into()),
                Err(e) => format!(
                    "{}{}",
                    e.code,
                    e.detail.as_ref().and_then(|d| d.get("reason")).map(|r| format!("/{}", r.as_str().unwrap_or(""))).unwrap_or_default()
                ),
            };
            // Nur Host und Pfad, nie Abfrage, Header oder Inhalt
            let target = req
                .get("url")
                .and_then(|u| u.as_str())
                .and_then(http::Url::parse)
                .map(|u| format!(" host={} path={}", u.host, u.path))
                .unwrap_or_default();
            respond(&out, &id, result);
            log(&format!("op={op} id={id}{target} status={status} ms={}", started.elapsed().as_millis()));
            let (m, cv) = &*slots;
            let mut n = m.lock().unwrap_or_else(|e| e.into_inner());
            *n -= 1;
            cv.notify_one();
        }));
    }
    for h in handles {
        let _ = h.join();
    }
    log("stop");
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn zielbindung() {
        let e = Engine { allowed: Mutex::new(vec![]) };
        let http = |url: &str| e.http(&json!({"url": url, "body": "{}"}));
        // ohne Eintrag nichts
        assert_eq!(http("https://lizenz.example/v1/filemaker/activations").unwrap_err().detail.unwrap()["reason"], "not_allowed");
        e.allow(&json!({"issuer": "https://lizenz.example/kunde/"})).unwrap();
        assert_eq!(e.allowed(), vec!["https://lizenz.example/kunde".to_string()]);
        for bad in [
            "https://lizenz.example/v1/filemaker/activations",     // Pfadpräfix des Ausstellers fehlt
            "https://lizenz.example/kunde/v1/admin/x",             // anderer Pfad
            "https://lizenz.example/kunde/v1/filemakerx/a",        // kein ganzer Pfadteil
            "https://lizenz.example:8443/kunde/v1/filemaker/a",    // anderer Port
            "http://lizenz.example/kunde/v1/filemaker/a",          // Klartext
            "https://anders.example/kunde/v1/filemaker/a",         // anderer Host
            "https://lizenz.example/kunde/v1/filemaker/../admin",  // Pfad verlassen
            "https://lizenz.example/kunde/v1/managex/a?b=1",       // kein ganzer Pfadteil, auch mit Abfrage
            "https://lizenz.example/kunde/v1/manage",              // Wurzel ohne Endpunkt
        ] {
            let err = http(bad).unwrap_err();
            assert_eq!(err.code, code::ENGINE, "{bad}");
        }
        // Verwaltung (M3) mit Abfrage ist freigegeben: der Fehler kommt erst vom Netz, nicht von der Zielbindung
        let err = http("https://lizenz.invalid/kunde/v1/manage/changes?since=0").unwrap_err();
        assert_eq!(err.code, code::ENGINE);
        e.allow(&json!({"issuer": "https://lizenz.invalid/kunde"})).unwrap();
        let err = e.http(&json!({"url": "https://lizenz.invalid/kunde/v1/manage/changes?since=0", "method": "GET", "timeoutMs": 1000})).unwrap_err();
        assert_eq!(err.code, code::NETWORK);
        // Klartext nur mit Test und nur 127.0.0.1
        assert!(e.allow(&json!({"issuer": "http://127.0.0.1:8090"})).is_err());
        assert!(e.allow(&json!({"issuer": "http://localhost:8090", "test": true})).is_err());
        assert!(e.allow(&json!({"issuer": "http://127.0.0.1:8090", "test": true})).is_ok());
        assert!(e.allow(&json!({"issuer": "ftp://a.test"})).is_err());
        // Header werden geprüft, bevor eine Verbindung entsteht
        let r = e.http(&json!({"url": "http://127.0.0.1:8090/v1/filemaker/x", "headers": [["Host", "anders.test"]]}));
        assert_eq!(r.unwrap_err().detail.unwrap()["reason"], "invalid_request");
        let r = e.http(&json!({"url": "http://127.0.0.1:8090/v1/filemaker/x", "method": "DELETE"}));
        assert_eq!(r.unwrap_err().detail.unwrap()["reason"], "invalid_request");
    }
}
