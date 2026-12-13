//! gFM Core SQL Engine (MySQL/MariaDB) – ersetzt MBS SQL.* für den MySQL-Abgleich.
//!
//! Protokoll wie die Mail Engine (ADR-0005): je Zeile ein JSON-Objekt auf stdin, je Zeile eine
//! Antwort auf stdout.
//!   Anfrage:  {"id":"1","op":"mysql.query","handle":1,"sql":"SELECT …","params":[…]}
//!   Antwort:  {"id":"1","ok":true,"result":{…}}
//!             {"id":"1","ok":false,"error":{"code":"MYSQL_SERVER","message":"…","detail":{"errno":1064,…}}}
//! Anfragen laufen nebenläufig (höchstens 8), Anfragen an dieselbe Verbindung nacheinander.
//! Auf stderr stehen nur Betriebsmeldungen (Operation, Verbindung, Dauer, Fehlercode) –
//! nie SQL-Text, Werte oder Kennwörter.

mod mysql_ops;
mod policy;
mod proto;

use policy::Policy;
use proto::{code, invalid, Res, SqlError};
use serde_json::{json, Value};
use std::io::{BufRead, Write};
use std::sync::{Arc, Condvar, Mutex};
use std::time::{Duration, Instant};

const MAX_PARALLEL: usize = 8;
const MAX_LINE: usize = 512 * 1024 * 1024;

const OPS: &[&str] = &[
    "hello", "ping", "shutdown", "policy",
    "mysql.connect", "mysql.execute", "mysql.query", "mysql.begin", "mysql.commit", "mysql.rollback",
    "mysql.ping", "mysql.close", "mysql.list",
];

struct Engine {
    policy: Policy,
    pool: mysql_ops::Pool,
}

fn handle(engine: &Engine, op: &str, req: &Value) -> Res<Value> {
    let (p, pool) = (&engine.policy, &engine.pool);
    match op {
        "hello" => Ok(json!({
            "engine": "gfm-sql-engine",
            "version": env!("CARGO_PKG_VERSION"),
            "protocol": 1,
            "pid": std::process::id(),
            "drivers": ["mysql"],
            "ops": OPS,
            "policy": p.to_json(),
        })),
        "ping" => Ok(json!({"pong": true})),
        "policy" => Ok(p.to_json()),
        "mysql.connect" => mysql_ops::connect(pool, p, req),
        "mysql.execute" => mysql_ops::execute(pool, req),
        "mysql.query" => mysql_ops::query(pool, req),
        "mysql.begin" => mysql_ops::transaction(pool, req, "begin"),
        "mysql.commit" => mysql_ops::transaction(pool, req, "commit"),
        "mysql.rollback" => mysql_ops::transaction(pool, req, "rollback"),
        "mysql.ping" => mysql_ops::ping(pool, req),
        "mysql.close" => mysql_ops::close(pool, req),
        "mysql.list" => Ok(json!({"connections": pool.list()})),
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
    let _ = writeln!(e, "{} gfm-sql-engine {msg}", chrono::Utc::now().format("%Y-%m-%dT%H:%M:%SZ"));
}

fn usage() -> ! {
    eprintln!("gfm-sql-engine {} – NDJSON auf stdin/stdout\n  --policy <datei>   SQL-Richtlinie (fehlt sie: Testmodus)\n  --version", env!("CARGO_PKG_VERSION"));
    std::process::exit(2)
}

fn main() {
    let mut policy_path: Option<String> = None;
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            "--policy" => policy_path = Some(args.next().unwrap_or_else(|| usage())),
            "--version" => {
                println!("gfm-sql-engine {}", env!("CARGO_PKG_VERSION"));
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
    let engine = Arc::new(Engine { policy, pool: mysql_ops::Pool::new() });
    let out = Arc::new(Mutex::new(std::io::stdout()));
    let slots = Arc::new((Mutex::new(0usize), Condvar::new()));

    // Ungenutzte Verbindungen regelmäßig schließen
    {
        let e = Arc::clone(&engine);
        std::thread::spawn(move || loop {
            std::thread::sleep(Duration::from_secs(30));
            let n = e.pool.sweep();
            if n > 0 {
                log(&format!("idle closed={n}"));
            }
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
                .unwrap_or_else(|_| Err(SqlError::new(code::INTERNAL, "Interner Fehler in der SQL Engine")));
            let status = match &result {
                Ok(_) => "ok".to_string(),
                Err(e) => e.code.to_string(),
            };
            let conn = req.get("handle").map(|h| format!(" handle={h}")).unwrap_or_default();
            let rows = match &result {
                Ok(r) => r.get("rowCount").or_else(|| r.get("affectedRows")).map(|n| format!(" rows={n}")).unwrap_or_default(),
                Err(_) => String::new(),
            };
            respond(&out, &id, result);
            log(&format!("op={op} id={id}{conn} status={status}{rows} ms={}", started.elapsed().as_millis()));
            let (m, cv) = &*slots;
            let mut n = m.lock().unwrap_or_else(|e| e.into_inner());
            *n -= 1;
            cv.notify_one();
        }));
    }
    for h in handles {
        let _ = h.join();
    }
    let n = engine.pool.close_all();
    log(&format!("stop connections={n}"));
}
