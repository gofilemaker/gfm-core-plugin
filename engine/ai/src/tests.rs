//! Integrationstests der Engine gegen einen eingebauten Mock-Server (nur 127.0.0.1, synthetische Antworten):
//! Ollama-NDJSON, OpenAI-SSE mit geteilten Tool-Calls, Werkzeugrunden mit Script-Tools, Fehlerabbildung,
//! Abbruch mitten im Stream, Weiterleitungen, Richtlinie, Cloud-Sperre, JSON-Schema mit Korrekturrunde,
//! Embeddings und Stapel.

use super::*;
use std::io::Read;
use std::net::{TcpListener, TcpStream};
use std::sync::atomic::{AtomicUsize, Ordering};

#[derive(Clone)]
struct Reply {
    status: u16,
    headers: Vec<(String, String)>,
    parts: Vec<(u64, Vec<u8>)>,
    chunked: bool,
}

impl Reply {
    fn json(status: u16, v: Value) -> Reply {
        Reply { status, headers: vec![("Content-Type".into(), "application/json".into())], parts: vec![(0, v.to_string().into_bytes())], chunked: false }
    }
    fn ndjson(lines: &[Value]) -> Reply {
        Reply {
            status: 200,
            headers: vec![("Content-Type".into(), "application/x-ndjson".into())],
            parts: lines.iter().map(|l| (5, format!("{l}\n").into_bytes())).collect(),
            chunked: true,
        }
    }
    fn sse(events: &[Value]) -> Reply {
        let mut parts: Vec<(u64, Vec<u8>)> = events.iter().map(|e| (5, format!("data: {e}\n\n").into_bytes())).collect();
        parts.push((0, b"data: [DONE]\n\n".to_vec()));
        Reply { status: 200, headers: vec![("Content-Type".into(), "text/event-stream".into())], parts, chunked: true }
    }
}

struct Req {
    method: String,
    path: String,
    headers: Vec<(String, String)>,
    body: Value,
}

struct Mock {
    port: u16,
    seen: Arc<Mutex<Vec<Req>>>,
}

impl Mock {
    fn url(&self) -> String {
        format!("http://127.0.0.1:{}", self.port)
    }
    fn paths(&self) -> Vec<String> {
        self.seen.lock().unwrap().iter().map(|r| format!("{} {}", r.method, r.path)).collect()
    }
    fn body(&self, path: &str, nth: usize) -> Value {
        self.seen.lock().unwrap().iter().filter(|r| r.path == path).nth(nth).map(|r| r.body.clone()).unwrap_or(Value::Null)
    }
    fn header(&self, path: &str, name: &str) -> Option<String> {
        let s = self.seen.lock().unwrap();
        let r = s.iter().find(|r| r.path == path)?;
        r.headers.iter().find(|(k, _)| k.eq_ignore_ascii_case(name)).map(|(_, v)| v.clone())
    }
}

fn read_request(s: &mut TcpStream) -> Option<Req> {
    let mut buf = Vec::new();
    let mut b = [0u8; 4096];
    let head_end = loop {
        let n = s.read(&mut b).ok()?;
        if n == 0 {
            return None;
        }
        buf.extend_from_slice(&b[..n]);
        if let Some(p) = buf.windows(4).position(|w| w == b"\r\n\r\n") {
            break p;
        }
    };
    let head = String::from_utf8_lossy(&buf[..head_end]).to_string();
    let mut lines = head.split("\r\n");
    let first: Vec<&str> = lines.next()?.split(' ').collect();
    let headers: Vec<(String, String)> =
        lines.filter_map(|l| l.split_once(':').map(|(k, v)| (k.trim().to_ascii_lowercase(), v.trim().to_string()))).collect();
    let len: usize = headers.iter().find(|(k, _)| k == "content-length").and_then(|(_, v)| v.parse().ok()).unwrap_or(0);
    let mut body = buf[head_end + 4..].to_vec();
    while body.len() < len {
        let n = s.read(&mut b).ok()?;
        if n == 0 {
            break;
        }
        body.extend_from_slice(&b[..n]);
    }
    Some(Req {
        method: first.first()?.to_string(),
        path: first.get(1)?.to_string(),
        headers,
        body: serde_json::from_slice(&body).unwrap_or(Value::Null),
    })
}

fn write_reply(s: &mut TcpStream, r: &Reply) {
    let reason = match r.status {
        200 => "OK",
        302 => "Found",
        401 => "Unauthorized",
        404 => "Not Found",
        429 => "Too Many Requests",
        _ => "Status",
    };
    let mut head = format!("HTTP/1.1 {} {reason}\r\nConnection: close\r\n", r.status);
    for (k, v) in &r.headers {
        head.push_str(&format!("{k}: {v}\r\n"));
    }
    if r.chunked {
        head.push_str("Transfer-Encoding: chunked\r\n\r\n");
    } else {
        let len: usize = r.parts.iter().map(|p| p.1.len()).sum();
        head.push_str(&format!("Content-Length: {len}\r\n\r\n"));
    }
    if s.write_all(head.as_bytes()).is_err() {
        return;
    }
    for (delay, p) in &r.parts {
        if *delay > 0 {
            std::thread::sleep(Duration::from_millis(*delay));
        }
        let ok = if r.chunked { s.write_all(format!("{:x}\r\n", p.len()).as_bytes()).and_then(|_| s.write_all(p)).and_then(|_| s.write_all(b"\r\n")) } else { s.write_all(p) };
        if ok.is_err() || s.flush().is_err() {
            return;
        }
    }
    if r.chunked {
        let _ = s.write_all(b"0\r\n\r\n");
    }
}

fn mock<F>(f: F) -> Mock
where
    F: Fn(&Req, usize) -> Reply + Send + Sync + 'static,
{
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let port = l.local_addr().unwrap().port();
    let seen: Arc<Mutex<Vec<Req>>> = Arc::new(Mutex::new(vec![]));
    let f = Arc::new(f);
    let counter = Arc::new(AtomicUsize::new(0));
    let s2 = seen.clone();
    std::thread::spawn(move || {
        for c in l.incoming() {
            let Ok(mut c) = c else { continue };
            let (f, seen, counter) = (f.clone(), s2.clone(), counter.clone());
            std::thread::spawn(move || {
                let Some(req) = read_request(&mut c) else { return };
                let n = counter.fetch_add(1, Ordering::SeqCst);
                let reply = f(&req, n);
                seen.lock().unwrap().push(req);
                write_reply(&mut c, &reply);
            });
        }
    });
    Mock { port, seen }
}

fn engine() -> Arc<Engine> {
    Arc::new(Engine::new(policy::Policy::default()))
}

fn call(e: &Arc<Engine>, op: &str, req: Value) -> Res<Value> {
    handle(e, op, &req)
}

fn connect(e: &Arc<Engine>, name: &str, conf: Value) {
    call(e, "connect", json!({"name": name, "connection": conf})).unwrap();
}

fn show(caps: &[&str]) -> Reply {
    Reply::json(200, json!({"capabilities": caps, "details": {"family": "gemma"}, "model_info": {"gemma.context_length": 32768}}))
}

fn ollama_line(text: &str) -> Value {
    json!({"model": "gemma", "message": {"role": "assistant", "content": text}, "done": false})
}

fn ollama_done(p: u64, c: u64) -> Value {
    json!({"model": "gemma", "message": {"role": "assistant", "content": ""}, "done": true, "done_reason": "stop", "prompt_eval_count": p, "eval_count": c})
}

fn wait_done(e: &Arc<Engine>, job: &str) -> Value {
    for _ in 0..400 {
        let s = call(e, "job.wait", json!({"job": job, "timeoutMs": 50})).unwrap();
        if s["done"] == json!(true) {
            return s;
        }
    }
    panic!("Auftrag {job} wurde nicht fertig");
}

// ---------------------------------------------------------------------------------------------------------------------

#[test]
fn hello_reports_policy_and_ops() {
    let e = engine();
    let h = call(&e, "hello", json!({})).unwrap();
    assert_eq!(h["policy"]["mode"], "local");
    assert!(h["ops"].as_array().unwrap().iter().any(|o| o == "job.tool_result"));
    assert_eq!(h["connectorDefault"], CONNECTOR_DEFAULT);
    let c = call(&e, "connections", json!({})).unwrap();
    assert_eq!(c[0]["implicit"], true);
    assert_eq!(c[0]["nativeEndpoint"], "http://127.0.0.1:11434/v1/");
}

#[test]
fn ollama_chat_streams_and_counts() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        "/api/chat" => Reply::ndjson(&[ollama_line("Hal"), ollama_line("lo"), ollama_done(7, 2)]),
        _ => Reply::json(404, json!({"error": "nicht da"})),
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url(), "model": "gemma"}));
    let r = call(&e, "chat", json!({"connection": "m", "messages": "Sag Hallo", "temperature": 0.2, "system": "kurz"})).unwrap();
    assert_eq!(r["text"], "Hallo");
    assert_eq!(r["usage"]["totalTokens"], 9);
    assert_eq!(r["finishReason"], "stop");
    assert_eq!(r["connection"], "m");
    let b = m.body("/api/chat", 0);
    assert_eq!(b["messages"][0]["role"], "system");
    assert_eq!(b["messages"][1]["content"], "Sag Hallo");
    assert_eq!(b["options"]["temperature"], 0.2);
    assert_eq!(b["stream"], true);
}

#[test]
fn ollama_job_delivers_deltas_and_result() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        _ => Reply::ndjson(&[ollama_line("Eins "), ollama_line("zwei "), ollama_line("drei"), ollama_done(3, 3)]),
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url()}));
    let j = call(&e, "job.start", json!({"kind": "chat", "request": {"connection": "m", "model": "gemma", "messages": "zähle"}})).unwrap();
    let id = j["job"].as_str().unwrap().to_string();
    let mut streamed = String::new();
    for _ in 0..400 {
        let s = call(&e, "job.wait", json!({"job": id, "timeoutMs": 50})).unwrap();
        streamed.push_str(s["delta"].as_str().unwrap_or(""));
        if s["done"] == json!(true) {
            assert_eq!(s["result"]["text"], "Eins zwei drei");
            break;
        }
    }
    assert_eq!(streamed, "Eins zwei drei");
    let r = call(&e, "job.result", json!({"job": id})).unwrap();
    assert_eq!(r["usage"]["completionTokens"], 3);
    assert_eq!(call(&e, "jobs.poll", json!({"jobs": [id]})).unwrap()["events"][0]["type"], "done");
    call(&e, "job.release", json!({"job": id})).unwrap();
    assert_eq!(call(&e, "job.status", json!({"job": id})).unwrap_err().code, code::JOB_UNKNOWN);
}

#[test]
fn openai_sse_tool_calls_are_assembled() {
    let m = mock(|r, _| match r.path.as_str() {
        "/v1/chat/completions" => Reply::sse(&[
            json!({"model": "gpt-oss:20b", "choices": [{"index": 0, "delta": {"role": "assistant", "tool_calls": [{"index": 0, "id": "call_a", "type": "function", "function": {"name": "kunde_suchen", "arguments": "{\"na"}}]}}]}),
            json!({"choices": [{"index": 0, "delta": {"tool_calls": [{"index": 0, "function": {"arguments": "me\":\"Muster\"}"}}]}}]}),
            json!({"choices": [{"index": 0, "delta": {}, "finish_reason": "tool_calls"}]}),
            json!({"choices": [], "usage": {"prompt_tokens": 40, "completion_tokens": 12}}),
        ]),
        _ => Reply::json(404, json!({"error": {"message": "nicht da"}})),
    });
    let e = engine();
    connect(&e, "o", json!({"type": "openai", "url": format!("{}/v1/", m.url()), "apiKey": "test-schluessel"}));
    let tools = json!([{"name": "kunde_suchen", "description": "Kunde nach Name", "parameters": {"type": "object", "properties": {"name": {"type": "string"}}}}]);
    let r = call(&e, "chat", json!({"connection": "o", "model": "gpt-oss:20b", "messages": "Finde Muster", "tools": tools})).unwrap();
    assert_eq!(r["finishReason"], "tool_calls");
    assert_eq!(r["toolCalls"][0]["name"], "kunde_suchen");
    assert_eq!(r["toolCalls"][0]["arguments"]["name"], "Muster");
    assert_eq!(r["toolCalls"][0]["id"], "call_a");
    assert_eq!(r["usage"]["promptTokens"], 40);
    assert_eq!(m.header("/v1/chat/completions", "authorization").as_deref(), Some("Bearer test-schluessel"));
    let b = m.body("/v1/chat/completions", 0);
    assert_eq!(b["tools"][0]["type"], "function");
    assert_eq!(b["stream_options"]["include_usage"], true);
}

#[test]
fn script_tool_round_in_job() {
    let m = mock(|r, n| match r.path.as_str() {
        "/v1/chat/completions" if n == 0 || r.body["messages"].as_array().map(|a| a.len()).unwrap_or(0) < 3 => Reply::json(
            200,
            json!({"model": "m", "choices": [{"message": {"role": "assistant", "content": null,
                    "tool_calls": [{"id": "c1", "type": "function", "function": {"name": "umsatz", "arguments": "{\"jahr\":2026}"}}]},
                    "finish_reason": "tool_calls"}], "usage": {"prompt_tokens": 10, "completion_tokens": 5}}),
        ),
        _ => Reply::json(
            200,
            json!({"model": "m", "choices": [{"message": {"role": "assistant", "content": "Umsatz 2026: 42"}, "finish_reason": "stop"}],
                   "usage": {"prompt_tokens": 20, "completion_tokens": 6}}),
        ),
    });
    let e = engine();
    connect(&e, "o", json!({"type": "openai", "url": format!("{}/v1/", m.url())}));
    let tools = json!([{"type": "script", "name": "umsatz", "description": "Umsatz eines Jahres", "parameters": {"type": "object"}}]);
    let j = call(&e, "job.start", json!({"kind": "chat", "owner": "t", "request": {"connection": "o", "model": "m", "messages": "Umsatz?", "tools": tools}})).unwrap();
    let id = j["job"].as_str().unwrap().to_string();
    let mut ev = json!({});
    for _ in 0..200 {
        ev = call(&e, "jobs.poll", json!({"jobs": [id]})).unwrap();
        if !ev["events"].as_array().unwrap().is_empty() {
            break;
        }
        std::thread::sleep(Duration::from_millis(10));
    }
    assert_eq!(ev["events"][0]["type"], "tool");
    assert_eq!(ev["events"][0]["arguments"]["jahr"], 2026);
    let call_id = ev["events"][0]["callId"].as_str().unwrap();
    call(&e, "job.tool_result", json!({"job": id, "callId": call_id, "result": {"umsatz": 42}})).unwrap();
    let s = wait_done(&e, &id);
    assert_eq!(s["state"], "done");
    let r = &s["result"];
    assert_eq!(r["text"], "Umsatz 2026: 42");
    assert_eq!(r["rounds"], 1);
    assert_eq!(r["usage"]["totalTokens"], 41);
    // Verlauf für weitere Runden: user, assistant(tool_calls), tool, assistant
    let msgs = r["messages"].as_array().unwrap();
    assert_eq!(msgs.len(), 4);
    assert_eq!(msgs[2]["role"], "tool");
    let second = m.body("/v1/chat/completions", 1);
    assert_eq!(second["messages"][2]["tool_call_id"], "c1");
    assert_eq!(second["messages"][2]["content"], "{\"umsatz\":42}");
}

#[test]
fn manual_tools_return_to_caller_in_sync_chat() {
    let m = mock(|_, _| {
        Reply::json(200, json!({"choices": [{"message": {"role": "assistant", "content": "", "tool_calls": [{"id": "x", "type": "function", "function": {"name": "f", "arguments": "{}"}}]}, "finish_reason": "tool_calls"}]}))
    });
    let e = engine();
    connect(&e, "o", json!({"type": "openai", "url": format!("{}/v1/", m.url())}));
    let tools = json!([{"type": "script", "name": "f"}]);
    let r = call(&e, "chat", json!({"connection": "o", "model": "m", "messages": "x", "tools": tools, "includeMessages": true})).unwrap();
    assert_eq!(r["finishReason"], "tool_calls");
    assert_eq!(r["messages"].as_array().unwrap().len(), 2);
}

#[test]
fn http_errors_are_mapped() {
    let m = mock(|r, _| match r.path.as_str() {
        "/a/v1/chat/completions" => Reply::json(401, json!({"error": {"message": "invalid api key", "type": "authentication_error"}})),
        "/b/v1/chat/completions" => Reply::json(404, json!({"error": {"message": "model 'nix' not found", "code": "model_not_found"}})),
        "/c/v1/chat/completions" => {
            let mut x = Reply::json(429, json!({"error": {"message": "busy", "code": "capacity_busy"}}));
            x.headers.push(("Retry-After".into(), "3".into()));
            x
        }
        "/d/v1/chat/completions" => {
            let mut x = Reply::json(302, json!({}));
            x.headers.push(("Location".into(), "https://example.com/".into()));
            x
        }
        // Fehlercodes des Local Connectors (local_api_v1) gehen vor dem HTTP-Status
        "/e/v1/chat/completions" => Reply::json(403, json!({"error": {"message": "Cloud", "type": "authentication_error", "code": "cloud_model_denied"}})),
        "/f/v1/chat/completions" => Reply::json(503, json!({"error": {"message": "pausiert", "type": "server_error", "code": "connector_paused"}})),
        "/g/v1/chat/completions" => Reply::json(400, json!({"error": {"message": "nur data:", "type": "invalid_request_error", "code": "image_url_denied"}})),
        "/h/v1/chat/completions" => Reply::json(404, json!({"error": {"message": "KI-Rechner fehlt", "type": "not_found_error", "code": "host_not_found"}})),
        _ => Reply::json(500, json!({"error": "kaputt"})),
    });
    let e = engine();
    for (p, want) in [
        ("a", code::AUTH),
        ("b", code::MODEL_NOT_FOUND),
        ("c", code::BUSY),
        ("d", code::SERVER),
        ("e", code::POLICY),
        ("f", code::BUSY),
        ("g", code::INVALID_REQUEST),
        ("h", code::NOT_CONFIGURED),
        ("z", code::SERVER),
    ] {
        connect(&e, p, json!({"type": "openai", "url": format!("{}/{p}/v1/", m.url())}));
        let err = call(&e, "chat", json!({"connection": p, "model": "nix", "messages": "x"})).unwrap_err();
        assert_eq!(err.code, want, "Pfad {p}: {:?}", err.to_json());
    }
    // die Weiterleitung wurde nicht verfolgt
    assert!(!m.paths().iter().any(|p| p.contains("example")));
}

#[test]
fn cancel_stops_running_stream() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        _ => {
            let mut x = Reply::ndjson(&[ollama_line("Anfang ")]);
            for _ in 0..50 {
                x.parts.push((200, format!("{}\n", ollama_line("weiter ")).into_bytes()));
            }
            x
        }
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url()}));
    let j = call(&e, "job.start", json!({"kind": "chat", "request": {"connection": "m", "model": "gemma", "messages": "lang"}})).unwrap();
    let id = j["job"].as_str().unwrap().to_string();
    for _ in 0..100 {
        let s = call(&e, "job.wait", json!({"job": id, "timeoutMs": 50})).unwrap();
        if s["text"].as_str().unwrap_or("").starts_with("Anfang") {
            break;
        }
    }
    let t = Instant::now();
    assert_eq!(call(&e, "job.cancel", json!({"job": id})).unwrap()["cancelled"], true);
    let s = wait_done(&e, &id);
    assert_eq!(s["state"], "cancelled");
    assert!(t.elapsed() < Duration::from_secs(3), "Abbruch dauerte {:?}", t.elapsed());
    assert_eq!(call(&e, "job.result", json!({"job": id})).unwrap_err().code, code::CANCELLED);
}

#[test]
fn incomplete_stream_is_an_error() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        _ => Reply::ndjson(&[ollama_line("abgeschnitten")]),
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url()}));
    let err = call(&e, "chat", json!({"connection": "m", "model": "gemma", "messages": "x"})).unwrap_err();
    assert_eq!(err.code, code::RESPONSE);
}

#[test]
fn policy_blocks_foreign_hosts_and_cloud_models() {
    let e = engine();
    let err = call(&e, "connect", json!({"name": "x", "connection": {"type": "openai", "url": "http://10.1.2.3:8080/v1/"}})).unwrap_err();
    assert_eq!(err.code, code::POLICY);
    let err = call(&e, "connect", json!({"name": "x", "connection": {"type": "openai", "url": "https://203.0.113.9/v1/"}})).unwrap_err();
    assert_eq!(err.code, code::POLICY);
    let err = call(&e, "connect", json!({"name": "x", "connection": {"type": "connector"}})).unwrap_err();
    assert_eq!(err.code, code::AUTH);
    let err = call(&e, "connect", json!({"name": "x", "connection": {"type": "ollama", "geheim": 1}})).unwrap_err();
    assert_eq!(err.code, code::INVALID_REQUEST);

    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" if r.body["model"] == "fern" => Reply::json(200, json!({"capabilities": ["completion"], "remote_host": "https://ollama.com"})),
        "/api/show" => show(&["completion"]),
        _ => Reply::ndjson(&[ollama_done(1, 1)]),
    });
    connect(&e, "m", json!({"type": "ollama", "url": m.url()}));
    assert_eq!(call(&e, "chat", json!({"connection": "m", "model": "gpt-oss:120b-cloud", "messages": "x"})).unwrap_err().code, code::POLICY);
    assert_eq!(call(&e, "chat", json!({"connection": "m", "model": "fern", "messages": "x"})).unwrap_err().code, code::POLICY);
    assert!(!m.paths().iter().any(|p| p.contains("/api/chat")), "kein Chat an ein Cloud-Modell");
    connect(&e, "c", json!({"type": "ollama", "url": m.url(), "allowCloudModels": true}));
    assert!(call(&e, "chat", json!({"connection": "c", "model": "fern", "messages": "x"})).is_ok());
}

#[test]
fn capabilities_are_checked() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        _ => Reply::ndjson(&[ollama_done(1, 1)]),
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url()}));
    let png = "iVBORw0KGgo=";
    let err = call(&e, "chat", json!({"connection": "m", "model": "gemma", "messages": [{"role": "user", "content": "Bild?", "images": [png]}]})).unwrap_err();
    assert_eq!(err.code, code::MODEL_CAPABILITY);
    let err = call(&e, "chat", json!({"connection": "m", "model": "gemma", "messages": "x", "tools": [{"name": "f"}]})).unwrap_err();
    assert_eq!(err.code, code::MODEL_CAPABILITY);
    let err = call(&e, "embed", json!({"connection": "m", "model": "gemma", "input": "x"})).unwrap_err();
    assert_eq!(err.code, code::MODEL_CAPABILITY);
}

#[test]
fn json_output_with_schema_and_retry() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        _ => {
            let n = r.body["messages"].as_array().map(|a| a.len()).unwrap_or(0);
            let text = if n <= 2 { "Hier: {\"name\": \"Muster\"}" } else { "```json\n{\"name\": \"Muster\", \"alter\": 41}\n```" };
            Reply::ndjson(&[ollama_line(text), ollama_done(5, 5)])
        }
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url(), "model": "gemma"}));
    let schema = json!({"type": "object", "properties": {"name": {"type": "string"}, "alter": {"type": "integer"}}, "required": ["name", "alter"]});
    let r = call(&e, "json", json!({"connection": "m", "messages": "Person?", "schema": schema.to_string()})).unwrap();
    assert_eq!(r["json"]["alter"], 41);
    assert_eq!(r["attempts"], 2);
    assert_eq!(m.body("/api/chat", 0)["format"]["required"][1], "alter");
    assert!(m.body("/api/chat", 0)["messages"][0]["content"].as_str().unwrap().contains("JSON-Schema"));
    let err = call(&e, "json", json!({"connection": "m", "messages": "Person?", "schema": schema, "retries": 0})).unwrap_err();
    assert_eq!(err.code, code::RESPONSE);
    assert!(err.to_json()["detail"]["problems"][0].as_str().unwrap().contains("alter"));
}

#[test]
fn embeddings_are_normalized_and_batched() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["embedding"]),
        "/api/embed" => {
            let n = r.body["input"].as_array().map(|a| a.len()).unwrap_or(0);
            Reply::json(200, json!({"embeddings": vec![json!([3.0, 4.0]); n], "prompt_eval_count": n}))
        }
        "/v1/embeddings" => Reply::json(200, json!({"data": [{"index": 1, "embedding": [0.0, 2.0]}, {"index": 0, "embedding": [2.0, 0.0]}], "usage": {"prompt_tokens": 4}})),
        _ => Reply::json(404, json!({})),
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url(), "embeddingModel": "embeddinggemma"}));
    let r = call(&e, "embed", json!({"connection": "m", "input": "Hallo"})).unwrap();
    assert_eq!(r["embedding"], json!([0.6, 0.8]));
    assert_eq!(r["dimensions"], 2);
    let many: Vec<String> = (0..130).map(|i| format!("Text {i}")).collect();
    let r = call(&e, "embed", json!({"connection": "m", "input": many})).unwrap();
    assert_eq!(r["count"], 130);
    assert_eq!(m.paths().iter().filter(|p| p.ends_with("/api/embed")).count(), 1 + 3);
    connect(&e, "o", json!({"type": "openai", "url": format!("{}/v1/", m.url())}));
    let r = call(&e, "embed", json!({"connection": "o", "model": "e", "input": ["a", "b"], "normalize": false})).unwrap();
    assert_eq!(r["embeddings"], json!([[2.0, 0.0], [0.0, 2.0]]));
}

#[test]
fn batch_runs_in_parallel_and_keeps_order() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        _ => {
            let q = r.body["messages"][0]["content"].as_str().unwrap_or("").to_string();
            let mut x = Reply::ndjson(&[ollama_line(&format!("Antwort {q}")), ollama_done(1, 1)]);
            x.parts[0].0 = 150;
            x
        }
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url(), "model": "gemma"}));
    let items: Vec<Value> = (0..6).map(|i| json!({"connection": "m", "messages": format!("{i}")})).collect();
    let t = Instant::now();
    let j = call(&e, "job.start", json!({"kind": "batch", "itemKind": "chat", "items": items, "parallel": 3})).unwrap();
    assert_eq!(j["total"], 6);
    let s = wait_done(&e, j["job"].as_str().unwrap());
    assert_eq!(s["state"], "done");
    assert_eq!(s["progress"]["done"], 6);
    let res = s["result"]["results"].as_array().unwrap();
    for (i, r) in res.iter().enumerate() {
        assert_eq!(r["text"], format!("Antwort {i}"));
    }
    // 6 Anfragen à ≥150 ms mit 3 parallel: deutlich unter der seriellen Dauer
    assert!(t.elapsed() < Duration::from_millis(800), "Stapel dauerte {:?}", t.elapsed());
}

#[test]
fn status_never_fails_and_models_are_listed() {
    let e = engine();
    // freier Port ohne Server: Status meldet reachable=false statt eines Fehlers
    let port = TcpListener::bind("127.0.0.1:0").unwrap().local_addr().unwrap().port();
    connect(&e, "tot", json!({"type": "ollama", "url": format!("http://127.0.0.1:{port}")}));
    let s = call(&e, "status", json!({"connection": "tot"})).unwrap();
    assert_eq!(s["reachable"], false);
    assert_eq!(s["error"]["code"], code::CONNECT);

    let m = mock(|r, _| match r.path.as_str() {
        "/api/version" => Reply::json(200, json!({"version": "0.40.22"})),
        "/api/ps" => Reply::json(200, json!({"models": [{"name": "gemma"}]})),
        "/api/tags" => Reply::json(200, json!({"models": [{"name": "gemma", "size": 5, "details": {"family": "gemma", "parameter_size": "4B"}}, {"name": "embed"}]})),
        "/api/show" if r.body["model"] == "embed" => show(&["embedding"]),
        "/api/show" => show(&["completion", "vision", "tools"]),
        "/v1/schall/status" => Reply::json(200, json!({"version": "0.2.0", "hosts": 2, "capacity": {"max": 1}})),
        "/v1/schall/hosts" => Reply::json(200, json!({"hosts": [{"id": "local"}, {"id": "mbp", "name": "MacBook Pro"}]})),
        "/v1/models" => Reply::json(200, json!({"object": "list", "data": [{"id": "gemma", "capabilities": ["completion"], "context_length": 32768, "host": "local"}, {"id": "embed:latest", "capabilities": ["embedding"], "host": "local"}]})),
        _ => Reply::json(404, json!({})),
    });
    connect(&e, "m", json!({"type": "ollama", "url": m.url()}));
    let s = call(&e, "status", json!({"connection": "m"})).unwrap();
    assert_eq!((s["reachable"].clone(), s["version"].clone(), s["loadedModels"].clone()), (json!(true), json!("0.40.22"), json!(1)));
    let list = call(&e, "models", json!({"connection": "m"})).unwrap();
    assert_eq!(list[0]["loaded"], true);
    assert_eq!(list[0]["contextLength"], 32768);
    let vis = call(&e, "models", json!({"connection": "m", "capability": "embedding"})).unwrap();
    assert_eq!(vis.as_array().unwrap().len(), 1);
    assert_eq!(vis[0]["name"], "embed");

    connect(&e, "k", json!({"type": "connector", "url": m.url(), "apiKey": "sac_lk_test", "host": "mbp"}));
    let s = call(&e, "status", json!({"connection": "k"})).unwrap();
    assert_eq!(s["hosts"], 2);
    assert_eq!(call(&e, "hosts", json!({"connection": "k"})).unwrap()[1]["name"], "MacBook Pro");
    assert_eq!(call(&e, "model", json!({"connection": "k", "model": "gemma"})).unwrap()["host"], "local");
    // der Connector listet Ollama-Namen mit Tag: ohne Tag gilt `:latest`, und umgekehrt
    assert_eq!(call(&e, "model", json!({"connection": "k", "model": "embed"})).unwrap()["name"], "embed:latest");
    assert_eq!(call(&e, "model", json!({"connection": "k", "model": "gemma:latest"})).unwrap()["name"], "gemma");
    assert_eq!(call(&e, "model", json!({"connection": "k", "model": "embed:v2"})).unwrap_err().code, code::MODEL_NOT_FOUND);
    assert_eq!(m.header("/v1/schall/hosts", "x-schall-host").as_deref(), Some("mbp"));
    let c = call(&e, "connections", json!({})).unwrap();
    assert!(c.to_string().contains("\"apiKey\":\"gesetzt\""));
    assert!(!c.to_string().contains("sac_lk_test"), "Schlüssel nie zurückgeben");
}

#[test]
fn chunked_and_plain_bodies() {
    // dieselbe Antwort einmal mit Länge, einmal ohne Streaming-Kopf
    let m = mock(|r, _| match r.path.as_str() {
        "/v1/chat/completions" => {
            let mut x = Reply::json(200, json!({"choices": [{"message": {"role": "assistant", "content": "ä€😀"}, "finish_reason": "stop"}]}));
            x.chunked = true;
            x.parts = x.parts[0].1.chunks(3).map(|c| (1, c.to_vec())).collect();
            x
        }
        _ => Reply::json(404, json!({})),
    });
    let e = engine();
    connect(&e, "o", json!({"type": "openai", "url": format!("{}/v1/", m.url())}));
    assert_eq!(call(&e, "chat", json!({"connection": "o", "model": "m", "messages": "x"})).unwrap()["text"], "ä€😀");
}

#[test]
fn unknown_job_and_bad_requests() {
    let e = engine();
    assert_eq!(call(&e, "job.status", json!({"job": "ai-999"})).unwrap_err().code, code::JOB_UNKNOWN);
    assert_eq!(call(&e, "nix", json!({})).unwrap_err().code, code::INVALID_REQUEST);
    assert_eq!(call(&e, "chat", json!({"connection": "fehlt", "messages": "x"})).unwrap_err().code, code::NOT_CONFIGURED);
    assert_eq!(call(&e, "chat", json!({"messages": "x"})).unwrap_err().code, code::NOT_CONFIGURED);
    assert_eq!(call(&e, "job.start", json!({"kind": "zaubern", "request": {}})).unwrap_err().code, code::INVALID_REQUEST);
}

#[test]
fn jobs_are_bound_to_their_owner() {
    let m = mock(|r, _| match r.path.as_str() {
        "/api/show" => show(&["completion"]),
        _ => Reply::ndjson(&[ollama_line("x"), ollama_done(1, 1)]),
    });
    let e = engine();
    connect(&e, "m", json!({"type": "ollama", "url": m.url(), "model": "gemma"}));
    let j = call(&e, "job.start", json!({"kind": "chat", "owner": "s1", "request": {"connection": "m", "messages": "x"}})).unwrap();
    let id = j["job"].as_str().unwrap().to_string();
    wait_done(&e, &id);
    assert_eq!(call(&e, "job.result", json!({"job": id, "owner": "s2"})).unwrap_err().code, code::JOB_UNKNOWN);
    assert_eq!(call(&e, "job.status", json!({"job": id, "owner": "s2"})).unwrap_err().code, code::JOB_UNKNOWN);
    assert_eq!(call(&e, "job.release", json!({"job": id, "owner": "s2"})).unwrap_err().code, code::JOB_UNKNOWN);
    assert_eq!(call(&e, "job.result", json!({"job": id, "owner": "s1"})).unwrap()["text"], "x");
    assert_eq!(call(&e, "job.list", json!({"owner": "s2"})).unwrap().as_array().unwrap().len(), 0);
    assert_eq!(call(&e, "job.release", json!({"job": "*", "owner": "s1"})).unwrap()["released"], 1);
    assert_eq!(call(&e, "job.status", json!({"job": id})).unwrap_err().code, code::JOB_UNKNOWN);
}
