//! Asynchrone Aufträge: Streaming, Fortschritt, Ergebnis, Abbruch, Stapel mit paralleler Verarbeitung und
//! Werkzeugrunden mit FileMaker-Scripts (das Plugin startet die Scripts, die Engine wartet auf ihre Ergebnisse).

use crate::backend::Call;
use crate::http::Cancel;
use crate::proto::{code, AiError, Res};
use serde_json::{json, Value};
use std::collections::HashMap;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Condvar, Mutex};
use std::time::{Duration, Instant};

pub const MAX_JOBS: usize = 256;
const KEEP_FINISHED: Duration = Duration::from_secs(30 * 60);

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum State {
    Queued,
    Running,
    WaitingTool,
    Done,
    Error,
    Cancelled,
}

impl State {
    pub fn name(self) -> &'static str {
        match self {
            State::Queued => "queued",
            State::Running => "running",
            State::WaitingTool => "waiting_tool",
            State::Done => "done",
            State::Error => "error",
            State::Cancelled => "cancelled",
        }
    }
    pub fn terminal(self) -> bool {
        matches!(self, State::Done | State::Error | State::Cancelled)
    }
}

pub struct Pending {
    pub call: Call,
    pub dispatched: bool,
    pub result: Option<String>,
}

pub struct Data {
    pub state: State,
    pub text: String,
    pub text_chars: usize,
    pub thinking: String,
    pub read_pos: usize,
    pub done: usize,
    pub total: usize,
    pub tokens: u64,
    pub rounds: u32,
    pub pending: Vec<Pending>,
    pub result: Option<Value>,
    pub error: Option<AiError>,
    pub seq: u64,
    pub started: Option<Instant>,
    pub finished: Option<Instant>,
    pub done_reported: bool,
}

pub struct Job {
    pub id: String,
    pub kind: String,
    pub owner: String,
    pub label: String,
    pub auto_tools: bool,
    pub tool_timeout: Duration,
    pub cancel: Arc<Cancel>,
    pub created: Instant,
    pub data: Mutex<Data>,
    pub cond: Condvar,
}

impl Job {
    fn lock(&self) -> std::sync::MutexGuard<'_, Data> {
        self.data.lock().unwrap_or_else(|e| e.into_inner())
    }

    pub fn update<F: FnOnce(&mut Data)>(&self, f: F) {
        let mut d = self.lock();
        f(&mut d);
        d.seq += 1;
        drop(d);
        self.cond.notify_all();
    }

    pub fn set_state(&self, s: State) {
        self.update(|d| {
            if !d.state.terminal() {
                if s == State::Running && d.started.is_none() {
                    d.started = Some(Instant::now());
                }
                d.state = s;
            }
        });
    }

    pub fn append(&self, text: &str, thinking: &str) {
        self.update(|d| {
            d.text.push_str(text);
            d.text_chars += text.chars().count();
            d.thinking.push_str(thinking);
            if !text.is_empty() || !thinking.is_empty() {
                d.tokens += 1;
            }
        });
    }

    pub fn finish(&self, r: Res<Value>) {
        let cancelled = self.cancel.is_cancelled();
        self.update(|d| {
            if d.state.terminal() {
                return;
            }
            d.finished = Some(Instant::now());
            d.pending.clear();
            match r {
                Ok(v) => {
                    d.state = State::Done;
                    d.result = Some(v);
                }
                Err(e) if cancelled || e.code == code::CANCELLED => {
                    d.state = State::Cancelled;
                    d.error = Some(AiError::new(code::CANCELLED, "Auftrag abgebrochen"));
                }
                Err(e) => {
                    d.state = State::Error;
                    d.error = Some(e);
                }
            }
        });
    }

    /// Werkzeugaufrufe an das Plugin melden und auf alle Ergebnisse warten.
    pub fn wait_tools(&self, calls: &[Call]) -> Res<Vec<String>> {
        self.update(|d| {
            d.state = State::WaitingTool;
            d.rounds += 1;
            d.pending = calls.iter().map(|c| Pending { call: c.clone(), dispatched: false, result: None }).collect();
        });
        let deadline = Instant::now() + self.tool_timeout;
        let mut d = self.lock();
        loop {
            if self.cancel.is_cancelled() {
                return Err(AiError::new(code::CANCELLED, "Abgebrochen"));
            }
            if !d.pending.is_empty() && d.pending.iter().all(|p| p.result.is_some()) {
                let out: Vec<String> = d.pending.iter().map(|p| p.result.clone().unwrap_or_default()).collect();
                d.pending.clear();
                d.state = State::Running;
                d.seq += 1;
                drop(d);
                self.cond.notify_all();
                return Ok(out);
            }
            let now = Instant::now();
            if now >= deadline {
                let missing: Vec<String> = d.pending.iter().filter(|p| p.result.is_none()).map(|p| p.call.name.clone()).collect();
                return Err(AiError::new(code::TOOL, "Kein Ergebnis der Werkzeug-Scripts innerhalb der Wartezeit (AI.ToolResult)")
                    .with(json!({"missing": missing, "toolTimeoutMs": self.tool_timeout.as_millis() as u64})));
            }
            let (g, _) = self.cond.wait_timeout(d, (deadline - now).min(Duration::from_millis(500))).unwrap_or_else(|e| e.into_inner());
            d = g;
        }
    }

    /// Zustand als JSON. `advance`: Delta seit der letzten Abfrage liefern und Lesestand weitersetzen.
    pub fn status(&self, advance: bool, since: Option<usize>, with_text: bool, with_result: bool) -> Value {
        let mut d = self.lock();
        let from = since.unwrap_or(d.read_pos).min(d.text_chars);
        let delta: String = d.text.chars().skip(from).collect();
        if advance {
            d.read_pos = d.text_chars;
        }
        let elapsed = d.started.map(|s| d.finished.unwrap_or_else(Instant::now).duration_since(s).as_millis() as u64).unwrap_or(0);
        let tps = if elapsed > 0 && d.tokens > 0 { json!((d.tokens as f64 * 10_000.0 / elapsed as f64).round() / 10.0) } else { Value::Null };
        let mut o = json!({
            "job": self.id,
            "kind": self.kind,
            "label": self.label,
            "state": d.state.name(),
            "done": d.state.terminal(),
            "delta": delta,
            "offset": d.text_chars,
            "progress": {"done": d.done, "total": d.total, "tokens": d.tokens, "tokensPerSecond": tps, "elapsedMs": elapsed,
                         "queuedMs": d.started.map(|s| s.duration_since(self.created).as_millis() as u64).unwrap_or_else(|| self.created.elapsed().as_millis() as u64)},
            "rounds": d.rounds,
            "pendingTools": d.pending.iter().filter(|p| p.result.is_none()).map(|p| json!({"callId": p.call.id, "name": p.call.name, "arguments": p.call.args})).collect::<Vec<_>>(),
        });
        if with_text {
            o["text"] = json!(d.text);
            if !d.thinking.is_empty() {
                o["thinking"] = json!(d.thinking);
            }
        }
        if let Some(e) = &d.error {
            o["error"] = e.to_json();
        }
        if with_result {
            if let Some(r) = &d.result {
                o["result"] = r.clone();
            }
        }
        o
    }
}

pub struct Jobs {
    map: Mutex<HashMap<String, Arc<Job>>>,
    next: AtomicU64,
}

impl Default for Jobs {
    fn default() -> Self {
        Jobs { map: Mutex::new(HashMap::new()), next: AtomicU64::new(1) }
    }
}

impl Jobs {
    fn lock(&self) -> std::sync::MutexGuard<'_, HashMap<String, Arc<Job>>> {
        self.map.lock().unwrap_or_else(|e| e.into_inner())
    }

    pub fn create(&self, kind: &str, owner: &str, label: &str, auto_tools: bool, tool_timeout: Duration, total: usize) -> Res<Arc<Job>> {
        let mut m = self.lock();
        m.retain(|_, j| {
            let d = j.data.lock().unwrap_or_else(|e| e.into_inner());
            !(d.state.terminal() && d.finished.map(|f| f.elapsed() > KEEP_FINISHED).unwrap_or(false))
        });
        if m.len() >= MAX_JOBS {
            return Err(AiError::new(code::LIMIT, format!("Zu viele Aufträge (höchstens {MAX_JOBS}); fertige mit AI.Release freigeben")));
        }
        let id = format!("ai-{}", self.next.fetch_add(1, Ordering::SeqCst));
        let job = Arc::new(Job {
            id: id.clone(),
            kind: kind.to_string(),
            owner: owner.to_string(),
            label: label.to_string(),
            auto_tools,
            tool_timeout,
            cancel: Arc::new(Cancel::default()),
            created: Instant::now(),
            data: Mutex::new(Data {
                state: State::Queued,
                text: String::new(),
                text_chars: 0,
                thinking: String::new(),
                read_pos: 0,
                done: 0,
                total,
                tokens: 0,
                rounds: 0,
                pending: vec![],
                result: None,
                error: None,
                seq: 0,
                started: None,
                finished: None,
                done_reported: false,
            }),
            cond: Condvar::new(),
        });
        m.insert(id, job.clone());
        Ok(job)
    }

    pub fn get(&self, id: &str) -> Res<Arc<Job>> {
        self.lock()
            .get(id)
            .cloned()
            .ok_or_else(|| AiError::new(code::JOB_UNKNOWN, format!("Auftrag unbekannt oder freigegeben: {id}")).with(json!({"job": id})))
    }

    pub fn release(&self, id: &str) -> Res<Value> {
        let j = self.lock().remove(id).ok_or_else(|| AiError::new(code::JOB_UNKNOWN, format!("Auftrag unbekannt oder freigegeben: {id}")))?;
        j.cancel.cancel();
        j.cond.notify_all();
        Ok(json!({"released": id}))
    }

    pub fn all(&self) -> Vec<Arc<Job>> {
        let mut v: Vec<Arc<Job>> = self.lock().values().cloned().collect();
        v.sort_by_key(|j| j.created);
        v
    }

    pub fn cancel_all(&self) {
        for j in self.all() {
            j.cancel.cancel();
            j.cond.notify_all();
        }
    }

    /// Wartet, bis neuer Text, ein Werkzeugaufruf oder das Ende vorliegt (höchstens `timeout`).
    pub fn wait(&self, id: &str, timeout: Duration, since: Option<usize>) -> Res<Value> {
        let job = self.get(id)?;
        let deadline = Instant::now() + timeout;
        {
            let mut d = job.lock();
            loop {
                let from = since.unwrap_or(d.read_pos);
                let news = d.text_chars > from || d.state.terminal() || d.pending.iter().any(|p| p.result.is_none() && !p.dispatched);
                if news {
                    break;
                }
                let now = Instant::now();
                if now >= deadline {
                    break;
                }
                let (g, _) = job.cond.wait_timeout(d, deadline - now).unwrap_or_else(|e| e.into_inner());
                d = g;
            }
        }
        Ok(job.status(true, since, true, true))
    }

    /// Ereignisse für das Plugin (Leerlauf): neue Werkzeugaufrufe (danach als zugestellt markiert) und Enden.
    pub fn poll(&self, ids: &[String]) -> Value {
        let mut events = vec![];
        for id in ids {
            let Ok(job) = self.get(id) else {
                events.push(json!({"job": id, "type": "gone"}));
                continue;
            };
            let mut d = job.lock();
            for p in d.pending.iter_mut().filter(|p| !p.dispatched && p.result.is_none()) {
                p.dispatched = true;
                events.push(json!({"job": id, "type": "tool", "callId": p.call.id, "name": p.call.name, "arguments": p.call.args}));
            }
            if d.state.terminal() && !d.done_reported {
                d.done_reported = true;
                events.push(json!({"job": id, "type": "done", "state": d.state.name()}));
            }
        }
        json!({"events": events})
    }

    pub fn tool_result(&self, id: &str, call_id: &str, result: String) -> Res<Value> {
        let job = self.get(id)?;
        let mut d = job.lock();
        if d.state != State::WaitingTool {
            return Err(AiError::new(code::TOOL, "Der Auftrag wartet auf kein Werkzeugergebnis").with(json!({"job": id, "state": d.state.name()})));
        }
        let p = d
            .pending
            .iter_mut()
            .find(|p| p.call.id == call_id)
            .ok_or_else(|| AiError::new(code::TOOL, format!("Werkzeugaufruf unbekannt: {call_id}")).with(json!({"job": id, "callId": call_id})))?;
        if p.result.is_some() {
            return Err(AiError::new(code::TOOL, "Ergebnis für diesen Werkzeugaufruf schon übergeben").with(json!({"callId": call_id})));
        }
        if result.len() > 1024 * 1024 {
            return Err(AiError::new(code::LIMIT, "Werkzeugergebnis zu groß (höchstens 1 MB)"));
        }
        p.result = Some(result);
        let open = d.pending.iter().filter(|p| p.result.is_none()).count();
        d.seq += 1;
        drop(d);
        job.cond.notify_all();
        Ok(json!({"job": id, "callId": call_id, "open": open}))
    }
}

/// Zähler für gleichzeitige Anfragen an KI-Server (ai-policy.json: maxParallel).
pub struct Slots {
    max: usize,
    used: Mutex<usize>,
    cond: Condvar,
}

pub struct SlotGuard<'a>(&'a Slots);

impl Drop for SlotGuard<'_> {
    fn drop(&mut self) {
        let mut u = self.0.used.lock().unwrap_or_else(|e| e.into_inner());
        *u = u.saturating_sub(1);
        drop(u);
        self.0.cond.notify_all();
    }
}

impl Slots {
    pub fn new(max: usize) -> Slots {
        Slots { max: max.max(1), used: Mutex::new(0), cond: Condvar::new() }
    }

    pub fn acquire(&self, cancel: &Cancel, wait: Duration) -> Res<SlotGuard<'_>> {
        let deadline = Instant::now() + wait;
        let mut u = self.used.lock().unwrap_or_else(|e| e.into_inner());
        loop {
            if cancel.is_cancelled() {
                return Err(AiError::new(code::CANCELLED, "Abgebrochen"));
            }
            if *u < self.max {
                *u += 1;
                return Ok(SlotGuard(self));
            }
            let now = Instant::now();
            if now >= deadline {
                return Err(AiError::new(code::BUSY, format!("Alle {} Plätze der AI Engine belegt (maxParallel)", self.max)).with(json!({"reason": "engine_slots"})));
            }
            let (g, _) = self.cond.wait_timeout(u, (deadline - now).min(Duration::from_millis(250))).unwrap_or_else(|e| e.into_inner());
            u = g;
        }
    }

    pub fn in_use(&self) -> usize {
        *self.used.lock().unwrap_or_else(|e| e.into_inner())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn job_lifecycle_and_delta() {
        let jobs = Jobs::default();
        let j = jobs.create("chat", "s1", "", false, Duration::from_secs(1), 1).unwrap();
        j.set_state(State::Running);
        j.append("Hal", "");
        let s = jobs.wait(&j.id, Duration::from_millis(10), None).unwrap();
        assert_eq!(s["delta"], "Hal");
        j.append("lo", "");
        let s = j.status(true, None, true, false);
        assert_eq!((s["delta"].as_str(), s["text"].as_str()), (Some("lo"), Some("Hallo")));
        j.finish(Ok(json!({"text": "Hallo"})));
        let s = jobs.wait(&j.id, Duration::from_millis(10), None).unwrap();
        assert_eq!(s["state"], "done");
        assert_eq!(s["result"]["text"], "Hallo");
        assert_eq!(jobs.poll(&[j.id.clone()])["events"][0]["type"], "done");
        assert_eq!(jobs.poll(&[j.id.clone()])["events"].as_array().unwrap().len(), 0);
        jobs.release(&j.id).unwrap();
        assert_eq!(jobs.get(&j.id).err().unwrap().code, code::JOB_UNKNOWN);
    }

    #[test]
    fn tool_round_trip() {
        let jobs = Arc::new(Jobs::default());
        let j = jobs.create("chat", "s1", "", true, Duration::from_secs(5), 1).unwrap();
        let j2 = j.clone();
        let t = std::thread::spawn(move || j2.wait_tools(&[Call { id: "c1".into(), name: "kunde".into(), args: json!({"nr": 7}) }]));
        // auf Meldung warten
        let mut ev = json!({});
        for _ in 0..100 {
            ev = jobs.poll(&[j.id.clone()]);
            if !ev["events"].as_array().unwrap().is_empty() {
                break;
            }
            std::thread::sleep(Duration::from_millis(10));
        }
        assert_eq!(ev["events"][0]["type"], "tool");
        assert_eq!(ev["events"][0]["arguments"]["nr"], 7);
        assert!(jobs.tool_result(&j.id, "falsch", "x".into()).is_err());
        jobs.tool_result(&j.id, "c1", "Erika".into()).unwrap();
        assert_eq!(t.join().unwrap().unwrap(), vec!["Erika"]);
    }

    #[test]
    fn tool_timeout_and_cancel() {
        let jobs = Jobs::default();
        let j = jobs.create("chat", "s", "", true, Duration::from_millis(50), 1).unwrap();
        let e = j.wait_tools(&[Call { id: "c".into(), name: "x".into(), args: json!({}) }]).unwrap_err();
        assert_eq!(e.code, code::TOOL);
        let j = jobs.create("chat", "s", "", true, Duration::from_secs(5), 1).unwrap();
        j.cancel.cancel();
        assert_eq!(j.wait_tools(&[Call { id: "c".into(), name: "x".into(), args: json!({}) }]).unwrap_err().code, code::CANCELLED);
        j.finish(Err(AiError::new(code::CANCELLED, "x")));
        assert_eq!(j.status(false, None, false, false)["state"], "cancelled");
    }

    #[test]
    fn slots_limit() {
        let s = Slots::new(1);
        let c = Cancel::default();
        let g = s.acquire(&c, Duration::from_millis(10)).unwrap();
        assert_eq!(s.acquire(&c, Duration::from_millis(20)).err().unwrap().code, code::BUSY);
        drop(g);
        assert!(s.acquire(&c, Duration::from_millis(10)).is_ok());
    }
}
