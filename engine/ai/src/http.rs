//! Kleiner HTTP/1.1-Client der AI Engine: JSON-Anfragen mit gestreamter Antwort (NDJSON von Ollama, SSE von
//! OpenAI-kompatiblen Servern).
//!
//! Bewusst ohne HTTP-Bibliothek (wie die Lizenz-Engine): eine Verbindung je Anfrage (`Connection: close`), keine
//! Weiterleitungen, keine Cookies, keine Proxys aus Umgebungsvariablen. TLS über `native-tls` (Zertifikate des
//! Systems, mindestens 1.2) oder ein festgelegter SHA-256-Fingerabdruck des Serverzertifikats. Vor dem Verbinden prüft
//! `policy::Policy::check` die aufgelösten Adressen; verbunden wird nur mit diesen.
//!
//! Abbruch: `Cancel::cancel` schließt den Socket von einem anderen Thread aus; ein wartendes `read` endet sofort.

use crate::policy::{self, Policy};
use crate::proto::{code, AiError, Res};
use serde_json::json;
use sha2::{Digest, Sha256};
use std::io::{Read, Write};
use std::net::{Shutdown, SocketAddr, TcpStream};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

const MAX_HEAD: usize = 64 * 1024;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Url {
    pub https: bool,
    pub host: String,
    pub port: u16,
    /// Basispfad, beginnt und endet mit `/` (z. B. `/` oder `/v1/`)
    pub path: String,
}

impl Url {
    /// `http(s)://host[:port][/pfad]`; keine Anmeldedaten, keine Abfrage, kein Fragment.
    pub fn parse(s: &str) -> Option<Url> {
        let s = s.trim();
        let (https, rest) = if let Some(r) = s.strip_prefix("https://") {
            (true, r)
        } else if let Some(r) = s.strip_prefix("http://") {
            (false, r)
        } else {
            return None;
        };
        if rest.contains(|c: char| c == '#' || c == '@' || c == '?' || c == '\\' || c.is_whitespace() || c.is_control()) {
            return None;
        }
        let (authority, path) = match rest.find('/') {
            Some(i) => (&rest[..i], &rest[i..]),
            None => (rest, "/"),
        };
        let (host, port) = if let Some(r) = authority.strip_prefix('[') {
            // IPv6-Literal [::1]:port
            let end = r.find(']')?;
            let h = &r[..end];
            h.parse::<std::net::Ipv6Addr>().ok()?;
            let tail = &r[end + 1..];
            let port = match tail.strip_prefix(':') {
                Some(p) => p.parse::<u16>().ok().filter(|p| *p > 0)?,
                None if tail.is_empty() => {
                    if https {
                        443
                    } else {
                        80
                    }
                }
                None => return None,
            };
            (format!("[{h}]"), port)
        } else {
            match authority.rfind(':') {
                Some(i) => (authority[..i].to_string(), authority[i + 1..].parse::<u16>().ok().filter(|p| *p > 0)?),
                None => (authority.to_string(), if https { 443 } else { 80 }),
            }
        };
        let bare = host.trim_start_matches('[').trim_end_matches(']');
        if bare.is_empty()
            || bare.len() > 253
            || (!host.starts_with('[')
                && (bare.starts_with('.') || bare.starts_with('-') || !bare.chars().all(|c| c.is_ascii_alphanumeric() || c == '.' || c == '-')))
        {
            return None;
        }
        if path.contains("//") || path.split('/').any(|seg| seg == ".." || seg == ".") {
            return None;
        }
        let mut path = path.to_string();
        if !path.ends_with('/') {
            path.push('/');
        }
        Some(Url { https, host: host.to_ascii_lowercase(), port, path })
    }

    pub fn bare_host(&self) -> &str {
        self.host.trim_start_matches('[').trim_end_matches(']')
    }

    fn host_header(&self) -> String {
        let default = if self.https { 443 } else { 80 };
        if self.port == default {
            self.host.clone()
        } else {
            format!("{}:{}", self.host, self.port)
        }
    }

    /// Basis-URL ohne abschließenden Schrägstrich (für Anzeige und Vergleich).
    pub fn base(&self) -> String {
        format!("{}://{}{}", if self.https { "https" } else { "http" }, self.host_header(), self.path.trim_end_matches('/'))
    }

    /// Pfad relativ zum Basispfad (`rel` ohne führenden Schrägstrich).
    pub fn join(&self, rel: &str) -> String {
        format!("{}{}", self.path, rel.trim_start_matches('/'))
    }
}

/// Abbruchsignal für eine laufende Anfrage (auch für ganze Aufträge mit mehreren Anfragen).
#[derive(Default)]
pub struct Cancel {
    flag: AtomicBool,
    sockets: Mutex<Vec<TcpStream>>,
}

impl Cancel {
    pub fn cancel(&self) {
        self.flag.store(true, Ordering::SeqCst);
        let socks = std::mem::take(&mut *self.sockets.lock().unwrap_or_else(|e| e.into_inner()));
        for s in socks {
            let _ = s.shutdown(Shutdown::Both);
        }
    }
    pub fn is_cancelled(&self) -> bool {
        self.flag.load(Ordering::SeqCst)
    }
    fn register(&self, s: &TcpStream) {
        if let Ok(c) = s.try_clone() {
            let mut v = self.sockets.lock().unwrap_or_else(|e| e.into_inner());
            v.retain(|x| x.peer_addr().is_ok());
            v.push(c);
        }
        if self.is_cancelled() {
            let _ = s.shutdown(Shutdown::Both);
        }
    }
}

#[derive(Debug, Clone)]
pub struct Opts {
    pub connect_timeout: Duration,
    /// Höchste Wartezeit zwischen zwei Datenblöcken (Modell laden, erstes Token)
    pub idle_timeout: Duration,
    /// Gesamtzeit der Anfrage
    pub total_timeout: Duration,
    pub verify_tls: bool,
    pub pin: Option<[u8; 32]>,
    pub max_body: usize,
}

impl Default for Opts {
    fn default() -> Self {
        Opts {
            connect_timeout: Duration::from_secs(5),
            idle_timeout: Duration::from_secs(300),
            total_timeout: Duration::from_secs(600),
            verify_tls: true,
            pin: None,
            max_body: 64 * 1024 * 1024,
        }
    }
}

trait Stream: Read + Write + Send {}
impl<T: Read + Write + Send> Stream for T {}

fn io_reason(e: &std::io::Error) -> &'static str {
    match e.kind() {
        std::io::ErrorKind::TimedOut | std::io::ErrorKind::WouldBlock => "timeout",
        std::io::ErrorKind::ConnectionRefused => "refused",
        _ => "io",
    }
}

fn net(reason: &'static str, msg: impl Into<String>, host: &str) -> AiError {
    let c = match reason {
        "timeout" => code::TIMEOUT,
        "tls" | "pin" => code::TLS,
        "cancelled" => code::CANCELLED,
        "too_large" => code::LIMIT,
        "protocol" => code::RESPONSE,
        _ => code::CONNECT,
    };
    AiError::new(c, msg).with(json!({"reason": reason, "host": host}))
}

pub fn header_ok(name: &str, value: &str) -> bool {
    !name.is_empty()
        && name.len() <= 64
        && name.chars().all(|c| c.is_ascii_alphanumeric() || c == '-')
        && !["host", "content-length", "transfer-encoding", "connection", "upgrade", "te", "trailer"].contains(&name.to_ascii_lowercase().as_str())
        && value.len() <= 4096
        && !value.chars().any(|c| c == '\r' || c == '\n' || c == '\0')
}

enum Framing {
    Length(usize),
    Chunked,
    UntilClose,
}

/// Antwort mit noch zu lesendem Inhalt.
pub struct Response {
    pub status: u16,
    pub headers: Vec<(String, String)>,
    pub body: Body,
}

impl Response {
    pub fn header(&self, name: &str) -> Option<&str> {
        self.headers.iter().find(|(k, _)| k == name).map(|(_, v)| v.as_str())
    }
}

pub struct Body {
    stream: Box<dyn Stream>,
    raw: Vec<u8>,
    out: Vec<u8>,
    out_pos: usize,
    framing: Framing,
    chunk_left: usize,
    chunk_crlf: bool,
    done: bool,
    total: usize,
    max: usize,
    deadline: Instant,
    host: String,
    cancel: Arc<Cancel>,
}

impl Body {
    fn decode(&mut self) -> Res<()> {
        loop {
            if self.done || self.raw.is_empty() {
                return Ok(());
            }
            match self.framing {
                Framing::UntilClose => {
                    self.out.append(&mut self.raw);
                    return Ok(());
                }
                Framing::Length(ref mut left) => {
                    let n = (*left).min(self.raw.len());
                    self.out.extend(self.raw.drain(..n));
                    *left -= n;
                    if *left == 0 {
                        self.done = true;
                    }
                    return Ok(());
                }
                Framing::Chunked => {
                    if self.chunk_left > 0 {
                        let n = self.chunk_left.min(self.raw.len());
                        self.out.extend(self.raw.drain(..n));
                        self.chunk_left -= n;
                        if self.chunk_left == 0 {
                            self.chunk_crlf = true;
                        }
                        continue;
                    }
                    if self.chunk_crlf {
                        if self.raw.len() < 2 {
                            return Ok(());
                        }
                        if &self.raw[..2] != b"\r\n" {
                            return Err(net("protocol", "Chunk-Ende fehlt", &self.host));
                        }
                        self.raw.drain(..2);
                        self.chunk_crlf = false;
                        continue;
                    }
                    let Some(nl) = self.raw.windows(2).position(|w| w == b"\r\n") else {
                        if self.raw.len() > 1024 {
                            return Err(net("protocol", "Chunk-Kopf zu lang", &self.host));
                        }
                        return Ok(());
                    };
                    let line = String::from_utf8_lossy(&self.raw[..nl]).to_string();
                    self.raw.drain(..nl + 2);
                    let size_text = line.split(';').next().unwrap_or("").trim();
                    let size = usize::from_str_radix(size_text, 16).map_err(|_| net("protocol", "Chunk-Größe unlesbar", &self.host))?;
                    if size == 0 {
                        self.done = true; // Trailer werden ignoriert
                        return Ok(());
                    }
                    self.chunk_left = size;
                }
            }
        }
    }

    /// Liest weitere Bytes; false am Ende des Inhalts.
    fn fill(&mut self) -> Res<bool> {
        if self.done {
            return Ok(false);
        }
        let mut chunk = [0u8; 16 * 1024];
        loop {
            if self.cancel.is_cancelled() {
                return Err(net("cancelled", "Abgebrochen", &self.host));
            }
            let now = Instant::now();
            if now >= self.deadline {
                return Err(net("timeout", "Zeitüberschreitung (Gesamtzeit)", &self.host));
            }
            match self.stream.read(&mut chunk) {
                Ok(0) => {
                    if self.cancel.is_cancelled() {
                        return Err(net("cancelled", "Abgebrochen", &self.host));
                    }
                    return match self.framing {
                        Framing::UntilClose => {
                            self.done = true;
                            Ok(false)
                        }
                        _ => Err(net("protocol", "Verbindung vor Ende der Antwort geschlossen", &self.host)),
                    };
                }
                Ok(n) => {
                    self.total += n;
                    if self.total > self.max {
                        return Err(net("too_large", "Antwort zu groß", &self.host));
                    }
                    self.raw.extend_from_slice(&chunk[..n]);
                    self.decode()?;
                    return Ok(true);
                }
                Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
                Err(e) => {
                    if self.cancel.is_cancelled() {
                        return Err(net("cancelled", "Abgebrochen", &self.host));
                    }
                    if let Framing::UntilClose = self.framing {
                        if matches!(e.kind(), std::io::ErrorKind::UnexpectedEof | std::io::ErrorKind::ConnectionAborted) {
                            self.done = true;
                            return Ok(false);
                        }
                    }
                    let r = io_reason(&e);
                    let msg = if r == "timeout" { "Zeitüberschreitung: keine Daten vom Server".to_string() } else { format!("Empfangen: {e}") };
                    return Err(net(r, msg, &self.host));
                }
            }
        }
    }

    /// Nächste Zeile des Inhalts ohne Zeilenende (`\n`, `\r\n`); None am Ende.
    pub fn read_line(&mut self, max: usize) -> Res<Option<Vec<u8>>> {
        loop {
            if let Some(i) = self.out[self.out_pos..].iter().position(|b| *b == b'\n') {
                let start = self.out_pos;
                let mut line = self.out[start..start + i].to_vec();
                self.out_pos = start + i + 1;
                if self.out_pos > 64 * 1024 {
                    self.out.drain(..self.out_pos);
                    self.out_pos = 0;
                }
                if line.last() == Some(&b'\r') {
                    line.pop();
                }
                return Ok(Some(line));
            }
            if self.out.len() - self.out_pos > max {
                return Err(net("too_large", "Antwortzeile zu lang", &self.host));
            }
            if !self.fill()? {
                if self.out_pos < self.out.len() {
                    let line = self.out[self.out_pos..].to_vec();
                    self.out_pos = self.out.len();
                    return Ok(Some(line));
                }
                return Ok(None);
            }
        }
    }

    /// Ganzer restlicher Inhalt.
    pub fn read_all(&mut self, max: usize) -> Res<Vec<u8>> {
        while self.fill()? {
            if self.out.len() - self.out_pos > max {
                return Err(net("too_large", "Antwort zu groß", &self.host));
            }
        }
        let v = self.out[self.out_pos..].to_vec();
        self.out_pos = self.out.len();
        Ok(v)
    }
}

fn find_head_end(buf: &[u8]) -> Option<usize> {
    buf.windows(4).position(|w| w == b"\r\n\r\n").map(|i| i + 4)
}

fn parse_head(head: &[u8], host: &str) -> Res<(u16, Vec<(String, String)>)> {
    let text = std::str::from_utf8(head).map_err(|_| net("protocol", "Antwortkopf ist kein Text", host))?;
    let mut lines = text.split("\r\n");
    let status_line = lines.next().unwrap_or("");
    let mut parts = status_line.splitn(3, ' ');
    let proto = parts.next().unwrap_or("");
    if !proto.starts_with("HTTP/1.") {
        return Err(net("protocol", "Antwort ist kein HTTP/1.x", host));
    }
    let status: u16 = parts.next().and_then(|s| s.parse().ok()).ok_or_else(|| net("protocol", "Statuszeile unlesbar", host))?;
    let mut headers = vec![];
    for l in lines {
        if l.is_empty() {
            continue;
        }
        if let Some((k, v)) = l.split_once(':') {
            headers.push((k.trim().to_ascii_lowercase(), v.trim().to_string()));
        }
    }
    Ok((status, headers))
}

/// Eine Anfrage senden; liefert Status, Header und den noch zu lesenden Inhalt.
///
#[allow(clippy::too_many_arguments)]
pub fn send(
    policy: &Policy,
    url: &Url,
    method: &str,
    path: &str,
    headers: &[(String, String)],
    body: &[u8],
    opts: &Opts,
    cancel: &Arc<Cancel>,
) -> Res<Response> {
    if cancel.is_cancelled() {
        return Err(net("cancelled", "Abgebrochen", url.bare_host()));
    }
    let host = url.bare_host().to_string();
    let addrs: Vec<SocketAddr> = policy::resolve(&url.host, url.port)?;
    policy.check(&host, &addrs, url.https, opts.verify_tls, opts.pin.is_some())?;
    let started = Instant::now();
    let deadline = started + opts.total_timeout;
    let mut last = net("connect", "keine Adresse", &host);
    let mut tcp = None;
    for a in &addrs {
        match TcpStream::connect_timeout(a, opts.connect_timeout) {
            Ok(s) => {
                tcp = Some(s);
                break;
            }
            Err(e) => {
                let r = io_reason(&e);
                last = net(
                    if r == "timeout" { "timeout" } else { "connect" },
                    format!("{host}:{} nicht erreichbar ({e})", url.port),
                    &host,
                )
                .detail_set("port", json!(url.port));
            }
        }
    }
    let tcp = tcp.ok_or(last)?;
    let _ = tcp.set_nodelay(true);
    cancel.register(&tcp);
    tcp.set_read_timeout(Some(opts.idle_timeout.min(opts.total_timeout))).map_err(|e| net("io", e.to_string(), &host))?;
    tcp.set_write_timeout(Some(Duration::from_secs(60).min(opts.total_timeout))).map_err(|e| net("io", e.to_string(), &host))?;

    let mut stream: Box<dyn Stream> = if url.https {
        let mut b = native_tls::TlsConnector::builder();
        b.min_protocol_version(Some(native_tls::Protocol::Tlsv12));
        if opts.pin.is_some() || !opts.verify_tls {
            b.danger_accept_invalid_certs(true).danger_accept_invalid_hostnames(true);
        }
        let connector = b.build().map_err(|e| net("tls", e.to_string(), &host))?;
        let tls = connector.connect(&host, tcp).map_err(|e| match e {
            native_tls::HandshakeError::Failure(f) => net("tls", format!("TLS: {f}"), &host),
            native_tls::HandshakeError::WouldBlock(_) => net("timeout", "TLS-Aushandlung: Zeitüberschreitung", &host),
        })?;
        if let Some(pin) = opts.pin {
            let cert = tls.peer_certificate().ok().flatten().ok_or_else(|| net("pin", "Server liefert kein Zertifikat", &host))?;
            let der = cert.to_der().map_err(|e| net("pin", e.to_string(), &host))?;
            let got: [u8; 32] = Sha256::digest(&der).into();
            if got != pin {
                return Err(net("pin", "Fingerabdruck des Serverzertifikats stimmt nicht", &host)
                    .detail_set("expected", json!(hex(&pin)))
                    .detail_set("actual", json!(hex(&got))));
            }
        }
        Box::new(tls)
    } else {
        Box::new(tcp)
    };

    let mut head = format!(
        "{method} {path} HTTP/1.1\r\nHost: {}\r\nUser-Agent: gfm-ai-engine/{}\r\nAccept: application/json, application/x-ndjson, text/event-stream\r\nConnection: close\r\n",
        url.host_header(),
        env!("CARGO_PKG_VERSION"),
    );
    if method != "GET" || !body.is_empty() {
        head.push_str(&format!("Content-Type: application/json\r\nContent-Length: {}\r\n", body.len()));
    }
    for (k, v) in headers {
        head.push_str(k);
        head.push_str(": ");
        head.push_str(v);
        head.push_str("\r\n");
    }
    head.push_str("\r\n");
    let mut out = head.into_bytes();
    out.extend_from_slice(body);
    stream.write_all(&out).map_err(|e| if cancel.is_cancelled() { net("cancelled", "Abgebrochen", &host) } else { net(io_reason(&e), format!("Senden: {e}"), &host) })?;
    stream.flush().map_err(|e| net(io_reason(&e), format!("Senden: {e}"), &host))?;

    // Antwortkopf lesen
    let mut buf: Vec<u8> = Vec::with_capacity(8192);
    let mut chunk = [0u8; 8192];
    let end = loop {
        if let Some(end) = find_head_end(&buf) {
            break end;
        }
        if buf.len() > MAX_HEAD {
            return Err(net("protocol", "Antwortkopf zu groß", &host));
        }
        if Instant::now() >= deadline {
            return Err(net("timeout", "Zeitüberschreitung beim Warten auf die Antwort", &host));
        }
        match stream.read(&mut chunk) {
            Ok(0) => {
                if cancel.is_cancelled() {
                    return Err(net("cancelled", "Abgebrochen", &host));
                }
                return Err(net("protocol", "Verbindung ohne Antwort geschlossen", &host));
            }
            Ok(n) => buf.extend_from_slice(&chunk[..n]),
            Err(e) if e.kind() == std::io::ErrorKind::Interrupted => {}
            Err(e) => {
                if cancel.is_cancelled() {
                    return Err(net("cancelled", "Abgebrochen", &host));
                }
                let r = io_reason(&e);
                return Err(net(r, if r == "timeout" { "Zeitüberschreitung: der Server antwortet nicht".to_string() } else { format!("Empfangen: {e}") }, &host));
            }
        }
    };
    let (status, headers) = parse_head(&buf[..end - 4], &host)?;
    let get = |k: &str| headers.iter().find(|(n, _)| n == k).map(|(_, v)| v.clone());
    let framing = if get("transfer-encoding").map(|v| v.to_ascii_lowercase().contains("chunked")).unwrap_or(false) {
        Framing::Chunked
    } else if let Some(len) = get("content-length") {
        let n: usize = len.trim().parse().map_err(|_| net("protocol", "Content-Length unlesbar", &host))?;
        if n > opts.max_body {
            return Err(net("too_large", "Antwort zu groß", &host));
        }
        Framing::Length(n)
    } else if status == 204 || status == 304 || method == "HEAD" {
        Framing::Length(0)
    } else {
        Framing::UntilClose
    };
    let done = matches!(framing, Framing::Length(0));
    let mut b = Body {
        stream,
        raw: buf[end..].to_vec(),
        out: vec![],
        out_pos: 0,
        framing,
        chunk_left: 0,
        chunk_crlf: false,
        done,
        total: 0,
        max: opts.max_body,
        deadline,
        host,
        cancel: cancel.clone(),
    };
    b.decode()?;
    Ok(Response { status, headers, body: b })
}

pub fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect()
}

/// Fingerabdruck als Hex (64 Zeichen, Doppelpunkte und Leerzeichen erlaubt).
pub fn parse_pin(s: &str) -> Option<[u8; 32]> {
    let clean: String = s.chars().filter(|c| c.is_ascii_hexdigit()).collect();
    let rest: String = s.chars().filter(|c| !c.is_ascii_hexdigit() && *c != ':' && *c != ' ').collect();
    if clean.len() != 64 || !rest.is_empty() {
        return None;
    }
    let mut out = [0u8; 32];
    for i in 0..32 {
        out[i] = u8::from_str_radix(&clean[i * 2..i * 2 + 2], 16).ok()?;
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn url_parse() {
        let u = Url::parse("http://127.0.0.1:11434").unwrap();
        assert_eq!((u.https, u.host.as_str(), u.port, u.path.as_str()), (false, "127.0.0.1", 11434, "/"));
        let u = Url::parse("https://KI.example.com/llm/v1").unwrap();
        assert_eq!((u.host.as_str(), u.port, u.path.as_str()), ("ki.example.com", 443, "/llm/v1/"));
        assert_eq!(u.join("chat/completions"), "/llm/v1/chat/completions");
        assert_eq!(u.base(), "https://ki.example.com/llm/v1");
        let u = Url::parse("http://[::1]:57210/v1/").unwrap();
        assert_eq!((u.host.as_str(), u.bare_host(), u.port), ("[::1]", "::1", 57210));
        for bad in ["ftp://x", "http://user@x/", "http://x/../y", "http://x/?a=1", "http://x:0/", "http://", "http://x y/"] {
            assert!(Url::parse(bad).is_none(), "{bad}");
        }
    }

    #[test]
    fn pins() {
        let p = "AB:".repeat(31) + "AB";
        assert!(parse_pin(&p).is_some());
        assert!(parse_pin("zz").is_none());
        assert!(parse_pin(&"a".repeat(63)).is_none());
    }

    #[test]
    fn headers() {
        assert!(header_ok("X-Schall-Host", "mac-studio"));
        assert!(!header_ok("Host", "x"));
        assert!(!header_ok("X-A", "a\r\nb"));
    }
}
