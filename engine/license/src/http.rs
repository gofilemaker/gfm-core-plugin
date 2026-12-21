//! Kleiner HTTP/1.1-Client für genau einen Zweck: JSON-Anfragen an den Lizenzserver.
//!
//! Bewusst ohne HTTP-Bibliothek: eine Verbindung je Anfrage (`Connection: close`), keine Weiterleitungen, keine
//! Cookies, keine Proxys aus Umgebungsvariablen. TLS über `native-tls` (Zertifikate des Systems, mindestens 1.2).

use std::io::{Read, Write};
use std::net::{SocketAddr, TcpStream, ToSocketAddrs};
use std::time::{Duration, Instant};

pub const MAX_RESPONSE: usize = 2 * 1024 * 1024;
const MAX_HEAD: usize = 64 * 1024;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Url {
    pub https: bool,
    pub host: String,
    pub port: u16,
    pub path: String,
    /// Abfrage ohne `?` (M3, Verwaltung): nur RFC-3986-Zeichen ohne Sonderbedeutung, `%XX`, `=` und `&`; leer = keine
    pub query: String,
}

impl Url {
    /// `https://host[:port]/pfad[?abfrage]` bzw. `http://…`; keine Anmeldedaten, kein Fragment. Die Abfrage darf nur
    /// kodierte Zeichen enthalten (wie `rawurlencode`), damit sie unverändert signiert und gesendet werden kann.
    pub fn parse(s: &str) -> Option<Url> {
        let (https, rest) = if let Some(r) = s.strip_prefix("https://") {
            (true, r)
        } else if let Some(r) = s.strip_prefix("http://") {
            (false, r)
        } else {
            return None;
        };
        let (rest, query) = match rest.split_once('?') {
            Some((r, q)) => (r, q),
            None => (rest, ""),
        };
        if !query.chars().all(|c| c.is_ascii_alphanumeric() || "-._~%=&".contains(c)) || query.len() > 2048 {
            return None;
        }
        if rest.contains(|c: char| c == '#' || c == '@' || c == '\\' || c.is_whitespace() || c.is_control()) {
            return None;
        }
        let (authority, path) = match rest.find('/') {
            Some(i) => (&rest[..i], &rest[i..]),
            None => (rest, "/"),
        };
        let (host, port) = match authority.rfind(':') {
            Some(i) => (&authority[..i], authority[i + 1..].parse::<u16>().ok().filter(|p| *p > 0)?),
            None => (authority, if https { 443 } else { 80 }),
        };
        if host.is_empty()
            || host.len() > 253
            || host.starts_with('.')
            || host.starts_with('-')
            || !host.chars().all(|c| c.is_ascii_alphanumeric() || c == '.' || c == '-')
        {
            return None;
        }
        if path.contains("//") || path.split('/').any(|seg| seg == ".." || seg == ".") {
            return None;
        }
        Some(Url { https, host: host.to_ascii_lowercase(), port, path: path.to_string(), query: query.to_string() })
    }

    /// Ursprung samt Pfad ohne abschließenden Schrägstrich (für den Vergleich mit Ausstellern)
    pub fn base(&self) -> String {
        let scheme = if self.https { "https" } else { "http" };
        let default = if self.https { 443 } else { 80 };
        let port = if self.port == default { String::new() } else { format!(":{}", self.port) };
        format!("{scheme}://{}{port}{}", self.host, self.path.trim_end_matches('/'))
    }

    fn host_header(&self) -> String {
        let default = if self.https { 443 } else { 80 };
        if self.port == default {
            self.host.clone()
        } else {
            format!("{}:{}", self.host, self.port)
        }
    }
}

#[derive(Debug)]
pub struct NetError {
    pub reason: &'static str, // dns, connect, tls, timeout, io, protocol, too_large
    pub message: String,
}

impl NetError {
    fn new(reason: &'static str, message: impl Into<String>) -> Self {
        NetError { reason, message: message.into() }
    }
}

#[derive(Debug)]
pub struct Response {
    pub status: u16,
    pub headers: Vec<(String, String)>,
    pub body: Vec<u8>,
}

fn io_reason(e: &std::io::Error) -> &'static str {
    match e.kind() {
        std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut => "timeout",
        _ => "io",
    }
}

fn remaining(deadline: Instant) -> Result<Duration, NetError> {
    let now = Instant::now();
    if now >= deadline {
        return Err(NetError::new("timeout", "Zeitüberschreitung"));
    }
    Ok((deadline - now).max(Duration::from_millis(10)))
}

trait Stream: Read + Write {}
impl<T: Read + Write> Stream for T {}

/// Header-Name nach RFC 9110 (token) und Wert ohne Zeilenumbruch und NUL
pub fn header_ok(name: &str, value: &str) -> bool {
    !name.is_empty()
        && name.bytes().all(|b| b.is_ascii_alphanumeric() || b"!#$%&'*+-.^_`|~".contains(&b))
        && !value.bytes().any(|b| b == b'\r' || b == b'\n' || b == 0)
        && !["host", "content-length", "connection", "transfer-encoding", "te", "upgrade"].contains(&name.to_ascii_lowercase().as_str())
}

pub fn request(
    url: &Url,
    method: &str,
    headers: &[(String, String)],
    body: &[u8],
    timeout: Duration,
) -> Result<Response, NetError> {
    let deadline = Instant::now() + timeout;
    let addrs: Vec<SocketAddr> = (url.host.as_str(), url.port)
        .to_socket_addrs()
        .map_err(|e| NetError::new("dns", format!("Name nicht auflösbar: {} ({e})", url.host)))?
        .collect();
    if addrs.is_empty() {
        return Err(NetError::new("dns", format!("Name nicht auflösbar: {}", url.host)));
    }
    let mut last = NetError::new("connect", "keine Adresse");
    let mut tcp = None;
    for a in &addrs {
        match TcpStream::connect_timeout(a, remaining(deadline)?) {
            Ok(s) => {
                tcp = Some(s);
                break;
            }
            Err(e) => {
                last = NetError::new(if io_reason(&e) == "timeout" { "timeout" } else { "connect" }, format!("{a}: {e}"))
            }
        }
    }
    let tcp = tcp.ok_or(last)?;
    let _ = tcp.set_nodelay(true);
    tcp.set_read_timeout(Some(remaining(deadline)?)).map_err(|e| NetError::new("io", e.to_string()))?;
    tcp.set_write_timeout(Some(remaining(deadline)?)).map_err(|e| NetError::new("io", e.to_string()))?;

    let mut stream: Box<dyn Stream> = if url.https {
        let connector = native_tls::TlsConnector::builder()
            .min_protocol_version(Some(native_tls::Protocol::Tlsv12))
            .build()
            .map_err(|e| NetError::new("tls", e.to_string()))?;
        let tls = connector.connect(&url.host, tcp).map_err(|e| match e {
            native_tls::HandshakeError::Failure(f) => NetError::new("tls", f.to_string()),
            native_tls::HandshakeError::WouldBlock(_) => NetError::new("timeout", "TLS-Aushandlung: Zeitüberschreitung"),
        })?;
        Box::new(tls)
    } else {
        Box::new(tcp)
    };

    let target = if url.query.is_empty() { url.path.clone() } else { format!("{}?{}", url.path, url.query) };
    let mut head = format!(
        "{method} {} HTTP/1.1\r\nHost: {}\r\nUser-Agent: gfm-license-engine/{}\r\nConnection: close\r\nContent-Length: {}\r\n",
        target,
        url.host_header(),
        env!("CARGO_PKG_VERSION"),
        body.len()
    );
    for (k, v) in headers {
        head.push_str(k);
        head.push_str(": ");
        head.push_str(v);
        head.push_str("\r\n");
    }
    head.push_str("\r\n");
    let mut out = head.into_bytes();
    out.extend_from_slice(body);
    stream.write_all(&out).map_err(|e| NetError::new(io_reason(&e), format!("Senden: {e}")))?;
    stream.flush().map_err(|e| NetError::new(io_reason(&e), format!("Senden: {e}")))?;

    read_response(&mut stream, deadline)
}

fn find_head_end(buf: &[u8]) -> Option<usize> {
    buf.windows(4).position(|w| w == b"\r\n\r\n").map(|p| p + 4)
}

/// Kopf lesen: Status und Header (Namen klein)
pub fn parse_head(head: &[u8]) -> Result<(u16, Vec<(String, String)>), NetError> {
    let text = std::str::from_utf8(head).map_err(|_| NetError::new("protocol", "Antwortkopf ist kein Text"))?;
    let mut lines = text.split("\r\n");
    let status_line = lines.next().unwrap_or("");
    let mut parts = status_line.splitn(3, ' ');
    let version = parts.next().unwrap_or("");
    if version != "HTTP/1.1" && version != "HTTP/1.0" {
        return Err(NetError::new("protocol", "keine HTTP/1.x-Antwort"));
    }
    let status: u16 = parts
        .next()
        .and_then(|s| if s.len() == 3 { s.parse().ok() } else { None })
        .filter(|s| (100..600).contains(s))
        .ok_or_else(|| NetError::new("protocol", "Statuszeile unlesbar"))?;
    let mut headers = vec![];
    for line in lines {
        if line.is_empty() {
            continue;
        }
        let (k, v) = line.split_once(':').ok_or_else(|| NetError::new("protocol", "Headerzeile unlesbar"))?;
        if k.is_empty() || k.contains(' ') {
            return Err(NetError::new("protocol", "Headername unlesbar"));
        }
        headers.push((k.to_ascii_lowercase(), v.trim().to_string()));
    }
    Ok((status, headers))
}

/// Chunked-Kodierung auflösen; None, solange der Inhalt noch nicht vollständig ist
pub fn decode_chunked(data: &[u8]) -> Result<Option<Vec<u8>>, NetError> {
    let mut out = vec![];
    let mut i = 0;
    loop {
        let Some(rel) = data[i..].windows(2).position(|w| w == b"\r\n") else { return Ok(None) };
        let line = std::str::from_utf8(&data[i..i + rel]).map_err(|_| NetError::new("protocol", "Chunk-Kopf unlesbar"))?;
        let size_text = line.split(';').next().unwrap_or("").trim();
        let size = usize::from_str_radix(size_text, 16).map_err(|_| NetError::new("protocol", "Chunk-Größe unlesbar"))?;
        i += rel + 2;
        if size == 0 {
            // Trailer bis zur Leerzeile
            loop {
                let Some(r) = data[i..].windows(2).position(|w| w == b"\r\n") else { return Ok(None) };
                i += r + 2;
                if r == 0 {
                    return Ok(Some(out));
                }
            }
        }
        if out.len() + size > MAX_RESPONSE {
            return Err(NetError::new("too_large", "Antwort zu groß"));
        }
        if data.len() < i + size + 2 {
            return Ok(None);
        }
        out.extend_from_slice(&data[i..i + size]);
        if &data[i + size..i + size + 2] != b"\r\n" {
            return Err(NetError::new("protocol", "Chunk ohne Abschluss"));
        }
        i += size + 2;
    }
}

enum Framing {
    Length(usize),
    Chunked,
    UntilClose,
}

fn read_response(stream: &mut dyn Stream, deadline: Instant) -> Result<Response, NetError> {
    let mut buf: Vec<u8> = Vec::with_capacity(16 * 1024);
    let mut chunk = [0u8; 16 * 1024];
    let mut parsed: Option<(u16, Vec<(String, String)>, usize, Framing)> = None;
    loop {
        if let Some((status, headers, start, framing)) = &parsed {
            let body = &buf[*start..];
            let done = match framing {
                Framing::Length(n) => {
                    if body.len() >= *n {
                        Some(body[..*n].to_vec())
                    } else {
                        None
                    }
                }
                Framing::Chunked => decode_chunked(body)?,
                Framing::UntilClose => None,
            };
            if let Some(b) = done {
                return Ok(Response { status: *status, headers: headers.clone(), body: b });
            }
        }
        remaining(deadline)?;
        let n = match stream.read(&mut chunk) {
            Ok(n) => n,
            Err(e) => {
                // TLS ohne close_notify am Ende einer Antwort „bis zum Schluss“ gilt als Ende
                if let Some((status, headers, start, Framing::UntilClose)) = &parsed {
                    if e.kind() == std::io::ErrorKind::UnexpectedEof || e.kind() == std::io::ErrorKind::ConnectionAborted {
                        return Ok(Response { status: *status, headers: headers.clone(), body: buf[*start..].to_vec() });
                    }
                }
                return Err(NetError::new(io_reason(&e), format!("Empfangen: {e}")));
            }
        };
        if n == 0 {
            return match parsed {
                Some((status, headers, start, Framing::UntilClose)) => Ok(Response { status, headers, body: buf[start..].to_vec() }),
                _ => Err(NetError::new("protocol", "Verbindung vor Ende der Antwort geschlossen")),
            };
        }
        buf.extend_from_slice(&chunk[..n]);
        if buf.len() > MAX_RESPONSE + MAX_HEAD {
            return Err(NetError::new("too_large", "Antwort zu groß"));
        }
        if parsed.is_none() {
            if let Some(end) = find_head_end(&buf) {
                let (status, headers) = parse_head(&buf[..end - 4])?;
                let get = |k: &str| headers.iter().find(|(n, _)| n == k).map(|(_, v)| v.clone());
                let framing = if get("transfer-encoding").map(|v| v.to_ascii_lowercase().contains("chunked")).unwrap_or(false) {
                    Framing::Chunked
                } else if let Some(len) = get("content-length") {
                    let n: usize = len.parse().map_err(|_| NetError::new("protocol", "Content-Length unlesbar"))?;
                    if n > MAX_RESPONSE {
                        return Err(NetError::new("too_large", "Antwort zu groß"));
                    }
                    Framing::Length(n)
                } else if status == 204 || status == 304 {
                    Framing::Length(0)
                } else {
                    Framing::UntilClose
                };
                parsed = Some((status, headers, end, framing));
            } else if buf.len() > MAX_HEAD {
                return Err(NetError::new("protocol", "Antwortkopf zu groß"));
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::{BufRead, BufReader};
    use std::net::TcpListener;

    #[test]
    fn url_regeln() {
        let u = Url::parse("https://Lizenz.Example.com/kunde/").unwrap();
        assert_eq!((u.https, u.host.as_str(), u.port, u.path.as_str()), (true, "lizenz.example.com", 443, "/kunde/"));
        assert_eq!(u.base(), "https://lizenz.example.com/kunde");
        let u = Url::parse("http://127.0.0.1:8090/v1/filemaker/activations").unwrap();
        assert_eq!((u.https, u.port), (false, 8090));
        assert_eq!(Url::parse("https://a.test").unwrap().path, "/");
        let q = Url::parse("https://a.test/v1/manage/changes?limit=50&since=12").unwrap();
        assert_eq!((q.path.as_str(), q.query.as_str(), q.base().as_str()), ("/v1/manage/changes", "limit=50&since=12", "https://a.test/v1/manage/changes"));
        assert_eq!(Url::parse("https://a.test/v1/manage/accounts?q=m%C3%BCller%40example.com").unwrap().query, "q=m%C3%BCller%40example.com");
        assert_eq!(Url::parse("https://a.test/x").unwrap().query, "");
        for bad in [
            "ftp://a.test/",
            "https://user@a.test/",
            "https://a.test/x?y=1#f",
            "https://a.test/x?y=a b",
            "https://a.test/x?y=ü",
            "https://a.test/x?y=1?z",
            "https://a.test/x?y=<a>",
            "https://a.test/x#f",
            "https://a.test:0/",
            "https://a.test:70000/",
            "https://a test/",
            "https:///x",
            "https://a.test/../x",
            "https://a.test//x",
            "https://-a.test/",
            "https://a.test\\x/",
        ] {
            assert!(Url::parse(bad).is_none(), "{bad}");
        }
    }

    #[test]
    fn header_regeln() {
        assert!(header_ok("X-Request-Nonce", "abc"));
        assert!(header_ok("Authorization", "Bearer sat_x"));
        assert!(!header_ok("X Bad", "x"));
        assert!(!header_ok("X-A", "a\r\nX-B: b"));
        assert!(!header_ok("Host", "evil.test"));
        assert!(!header_ok("content-length", "1"));
    }

    #[test]
    fn chunked() {
        assert_eq!(decode_chunked(b"4\r\nWiki\r\n5;x=1\r\npedia\r\n0\r\n\r\n").unwrap().unwrap(), b"Wikipedia");
        assert!(decode_chunked(b"4\r\nWiki\r\n5\r\nped").unwrap().is_none());
        assert!(decode_chunked(b"4\r\nWiki\r\n0\r\nX-T: 1\r\n").unwrap().is_none());
        assert_eq!(decode_chunked(b"0\r\nX-T: 1\r\n\r\n").unwrap().unwrap(), b"");
        assert!(decode_chunked(b"zz\r\n").is_err());
        assert!(decode_chunked(b"4\r\nWikiXX").is_err());
    }

    #[test]
    fn kopf() {
        let (s, h) = parse_head(b"HTTP/1.1 409 Conflict\r\nContent-Type: application/json\r\nX-Empty:").unwrap();
        assert_eq!(s, 409);
        assert_eq!(h[0], ("content-type".to_string(), "application/json".to_string()));
        assert_eq!(h[1].1, "");
        assert!(parse_head(b"HTTP/2 200 OK").is_err());
        assert!(parse_head(b"HTTP/1.1 2000 OK").is_err());
    }

    // Kleiner Testserver: liest eine Anfrage, antwortet mit der vorgegebenen Antwort
    fn server(answer: &'static [u8]) -> (u16, std::thread::JoinHandle<String>) {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        let h = std::thread::spawn(move || {
            let (s, _) = l.accept().unwrap();
            let mut r = BufReader::new(s.try_clone().unwrap());
            let mut head = String::new();
            let mut len = 0usize;
            loop {
                let mut line = String::new();
                r.read_line(&mut line).unwrap();
                if line.to_ascii_lowercase().starts_with("content-length:") {
                    len = line[15..].trim().parse().unwrap();
                }
                head.push_str(&line);
                if line == "\r\n" {
                    break;
                }
            }
            let mut body = vec![0u8; len];
            r.read_exact(&mut body).unwrap();
            let mut w = s;
            w.write_all(answer).unwrap();
            head + &String::from_utf8(body).unwrap()
        });
        (port, h)
    }

    #[test]
    fn rundlauf_mit_laenge_und_chunked() {
        let (port, h) = server(b"HTTP/1.1 201 Created\r\nContent-Type: application/json\r\nContent-Length: 11\r\n\r\n{\"ok\":true}");
        let url = Url::parse(&format!("http://127.0.0.1:{port}/v1/filemaker/activations")).unwrap();
        let r = request(&url, "POST", &[("X-Request-Nonce".into(), "n".into())], b"{\"a\":1}", Duration::from_secs(5)).unwrap();
        assert_eq!((r.status, r.body.as_slice()), (201, &b"{\"ok\":true}"[..]));
        let sent = h.join().unwrap();
        assert!(sent.starts_with("POST /v1/filemaker/activations HTTP/1.1\r\n"));
        assert!(sent.contains(&format!("Host: 127.0.0.1:{port}\r\n")));
        assert!(sent.contains("Connection: close\r\n") && sent.contains("Content-Length: 7\r\n") && sent.contains("X-Request-Nonce: n\r\n"));
        assert!(sent.ends_with("{\"a\":1}"));

        let (port, h) = server(b"HTTP/1.1 403 Forbidden\r\nTransfer-Encoding: chunked\r\n\r\n3\r\n{\"e\r\n2\r\n\":\r\n2\r\n1}\r\n0\r\n\r\n");
        let url = Url::parse(&format!("http://127.0.0.1:{port}/v1/filemaker/activations/validate")).unwrap();
        let r = request(&url, "POST", &[], b"", Duration::from_secs(5)).unwrap();
        assert_eq!((r.status, r.body.as_slice()), (403, &b"{\"e\":1}"[..]));
        h.join().unwrap();

        // bis zum Verbindungsende, Weiterleitung wird nicht verfolgt
        let (port, h) = server(b"HTTP/1.1 302 Found\r\nLocation: https://anders.test/\r\n\r\nweiter");
        let url = Url::parse(&format!("http://127.0.0.1:{port}/v1/filemaker/x")).unwrap();
        let r = request(&url, "POST", &[], b"", Duration::from_secs(5)).unwrap();
        assert_eq!((r.status, r.body.as_slice()), (302, &b"weiter"[..]));
        h.join().unwrap();
    }

    #[test]
    fn fehlerarten() {
        // abgebrochene Antwort
        let (port, h) = server(b"HTTP/1.1 200 OK\r\nContent-Length: 50\r\n\r\nkurz");
        let url = Url::parse(&format!("http://127.0.0.1:{port}/v1/filemaker/x")).unwrap();
        assert_eq!(request(&url, "POST", &[], b"", Duration::from_secs(5)).unwrap_err().reason, "protocol");
        h.join().unwrap();
        // niemand hört zu
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        drop(l);
        let url = Url::parse(&format!("http://127.0.0.1:{port}/v1/filemaker/x")).unwrap();
        assert_eq!(request(&url, "POST", &[], b"", Duration::from_secs(5)).unwrap_err().reason, "connect");
        // Server antwortet nicht
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        let url = Url::parse(&format!("http://127.0.0.1:{port}/v1/filemaker/x")).unwrap();
        let start = Instant::now();
        assert_eq!(request(&url, "POST", &[], b"", Duration::from_millis(400)).unwrap_err().reason, "timeout");
        assert!(start.elapsed() < Duration::from_secs(3));
        drop(l);
        // zu groß
        let (port, h) = server(b"HTTP/1.1 200 OK\r\nContent-Length: 99999999\r\n\r\n");
        let url = Url::parse(&format!("http://127.0.0.1:{port}/v1/filemaker/x")).unwrap();
        assert_eq!(request(&url, "POST", &[], b"", Duration::from_secs(5)).unwrap_err().reason, "too_large");
        h.join().unwrap();
    }
}
