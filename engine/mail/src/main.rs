//! gFM Core Mail Engine
//!
//! Protokoll (ADR-0005): je Zeile ein JSON-Objekt auf stdin, je Zeile eine Antwort auf stdout.
//!   Anfrage:  {"id":"1","op":"smtp.send","account":{…},"message":{…}}
//!   Antwort:  {"id":"1","ok":true,"result":{…}}
//!             {"id":"1","ok":false,"error":{"code":"MAIL_AUTH","message":"…","detail":{…}}}
//! Anfragen laufen nebenläufig (höchstens 8); Antworten können in anderer Reihenfolge kommen.
//! Auf stderr stehen nur Betriebsmeldungen (Operation, Dauer, Fehlercode) – nie Inhalte oder Kennwörter.

mod address;
mod imap_ops;
mod mime;
mod net;
mod policy;
mod pop3;
mod proto;
mod smtp;
mod utf7;

use policy::Policy;
use proto::{code, invalid, MailError, Res};
use serde_json::{json, Value};
use std::io::{BufRead, Write};
use std::sync::{Arc, Condvar, Mutex};
use std::time::{Duration, Instant};

const MAX_PARALLEL: usize = 8;
const MAX_LINE: usize = 512 * 1024 * 1024;

const OPS: &[&str] = &[
    "hello", "ping", "shutdown", "policy",
    "smtp.send",
    "imap.folders", "imap.status", "imap.list", "imap.fetch", "imap.append", "imap.flags", "imap.delete",
    "imap.move", "imap.copy", "imap.createFolder", "imap.deleteFolder", "imap.renameFolder", "imap.close",
    "pop3.list", "pop3.fetch", "pop3.delete",
    "mime.build", "mime.parse", "address.validate",
];

struct Engine {
    policy: Policy,
    pool: imap_ops::Pool,
}

fn handle(engine: &Engine, op: &str, req: &Value) -> Res<Value> {
    let p = &engine.policy;
    let pool = &engine.pool;
    match op {
        "hello" => Ok(json!({
            "engine": "gfm-mail-engine",
            "version": env!("CARGO_PKG_VERSION"),
            "protocol": 1,
            "pid": std::process::id(),
            "ops": OPS,
            "policy": p.to_json(),
        })),
        "ping" => Ok(json!({"pong": true})),
        "policy" => Ok(p.to_json()),
        "smtp.send" => smtp::send(req, p),
        "imap.folders" => imap_ops::folders(pool, p, req),
        "imap.status" => imap_ops::status(pool, p, req),
        "imap.list" => imap_ops::list(pool, p, req),
        "imap.fetch" => imap_ops::fetch(pool, p, req),
        "imap.append" => imap_ops::append(pool, p, req),
        "imap.flags" => imap_ops::set_flags(pool, p, req),
        "imap.delete" => imap_ops::delete(pool, p, req),
        "imap.move" => imap_ops::move_or_copy(pool, p, req, false),
        "imap.copy" => imap_ops::move_or_copy(pool, p, req, true),
        "imap.createFolder" => imap_ops::folder_admin(pool, p, req, "create"),
        "imap.deleteFolder" => imap_ops::folder_admin(pool, p, req, "delete"),
        "imap.renameFolder" => imap_ops::folder_admin(pool, p, req, "rename"),
        "imap.close" => imap_ops::close(pool, req),
        "pop3.list" => pop3::list(p, req),
        "pop3.fetch" => pop3::fetch(p, req),
        "pop3.delete" => pop3::delete(p, req),
        "mime.build" => mime::op_build(req),
        "mime.parse" => mime::op_parse(req),
        "address.validate" => Ok(address::validate(req)),
        _ => Err(invalid(format!("Unbekannte Operation: {op}")).with(json!({"ops": OPS}))),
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
    let _ = writeln!(e, "{} gfm-mail-engine {msg}", chrono::Utc::now().format("%Y-%m-%dT%H:%M:%SZ"));
}

fn usage() -> ! {
    eprintln!("gfm-mail-engine {} – NDJSON auf stdin/stdout\n  --policy <datei>   Mail-Richtlinie (fehlt sie: Testmodus)\n  --version", env!("CARGO_PKG_VERSION"));
    std::process::exit(2)
}

fn main() {
    let mut policy_path: Option<String> = None;
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            "--policy" => policy_path = Some(args.next().unwrap_or_else(|| usage())),
            "--version" => {
                println!("gfm-mail-engine {}", env!("CARGO_PKG_VERSION"));
                return;
            }
            _ => usage(),
        }
    }
    let (policy, warning) = Policy::load(policy_path.as_deref());
    if let Some(w) = warning {
        log(&format!("warn {w}"));
    }
    log(&format!("start version={} policy={} ({})", env!("CARGO_PKG_VERSION"), policy.mode(), policy.source));
    let engine = Arc::new(Engine { policy, pool: imap_ops::Pool::new() });
    let out = Arc::new(Mutex::new(std::io::stdout()));
    let slots = Arc::new((Mutex::new(0usize), Condvar::new()));

    // Abgelaufene IMAP-Sitzungen regelmäßig schließen
    {
        let e = Arc::clone(&engine);
        std::thread::spawn(move || loop {
            std::thread::sleep(Duration::from_secs(15));
            e.pool.sweep();
        });
    }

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
            respond(&out, &Value::Null, Err(invalid("Anfrage größer als 512 MB")));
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
        // Platz frei? Sonst warten (Gegendruck auf den Aufrufer)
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
                .unwrap_or_else(|_| Err(MailError::new(code::INTERNAL, "Interner Fehler in der Mail Engine")));
            let status = match &result {
                Ok(_) => "ok".to_string(),
                Err(e) => e.code.to_string(),
            };
            respond(&out, &id, result);
            log(&format!("op={op} id={id} status={status} ms={}", started.elapsed().as_millis()));
            let (m, cv) = &*slots;
            let mut n = m.lock().unwrap_or_else(|e| e.into_inner());
            *n -= 1;
            cv.notify_one();
        }));
    }
    for h in handles {
        let _ = h.join();
    }
    let n = engine.pool.close(None);
    log(&format!("stop imapSessions={n}"));
}
