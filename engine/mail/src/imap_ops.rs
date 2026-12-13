//! IMAP: Ordner, Listen, Abruf, Ablegen, Markierungen, Löschen, Verschieben.
//! Sitzungen werden je Konto bis zu 60 s offen gehalten und wiederverwendet.

use crate::mime;
use crate::net::{parse_account, sasl_oauthbearer, sasl_plain, sasl_xoauth2, tcp_connect, tls_wrap, Account, Kind, Security, Stream};
use crate::policy::Policy;
use crate::proto::{b64_encode, code, get_bool, get_text, get_text_list, get_u32_list, get_u64, invalid, io_error, MailError, Res};
use crate::utf7;
use imap::types::{Flag, Mailbox};
use imap_proto::{NameAttribute, UidSetMember};
use serde_json::{json, Map, Value};
use std::collections::HashMap;
use std::sync::Mutex;
use std::time::{Duration, Instant};

type Session = imap::Session<Stream>;

const POOL_IDLE: Duration = Duration::from_secs(60);
const POOL_CHECK: Duration = Duration::from_secs(20);

pub struct Pool {
    inner: Mutex<HashMap<String, Vec<(Session, Instant)>>>,
}

impl Pool {
    pub fn new() -> Pool {
        Pool { inner: Mutex::new(HashMap::new()) }
    }

    fn take(&self, key: &str) -> Option<(Session, Instant)> {
        let mut m = self.inner.lock().unwrap_or_else(|e| e.into_inner());
        let list = m.get_mut(key)?;
        while let Some((s, t)) = list.pop() {
            if t.elapsed() < POOL_IDLE {
                return Some((s, t));
            }
            let mut s = s;
            let _ = s.logout();
        }
        None
    }

    fn put(&self, key: String, s: Session) {
        let mut m = self.inner.lock().unwrap_or_else(|e| e.into_inner());
        let list = m.entry(key).or_default();
        if list.len() < 4 {
            list.push((s, Instant::now()));
        }
    }

    pub fn close(&self, key: Option<&str>) -> usize {
        let drained: Vec<Session> = {
            let mut m = self.inner.lock().unwrap_or_else(|e| e.into_inner());
            match key {
                Some(k) => m.remove(k).map(|v| v.into_iter().map(|(s, _)| s).collect()).unwrap_or_default(),
                None => m.drain().flat_map(|(_, v)| v.into_iter().map(|(s, _)| s)).collect(),
            }
        };
        let n = drained.len();
        for mut s in drained {
            let _ = s.logout();
        }
        n
    }

    /// Räumt Sitzungen ab, die länger als POOL_IDLE ungenutzt sind.
    pub fn sweep(&self) {
        let old: Vec<Session> = {
            let mut m = self.inner.lock().unwrap_or_else(|e| e.into_inner());
            let mut old = vec![];
            for list in m.values_mut() {
                let mut keep = vec![];
                for (s, t) in list.drain(..) {
                    if t.elapsed() < POOL_IDLE {
                        keep.push((s, t));
                    } else {
                        old.push(s);
                    }
                }
                *list = keep;
            }
            m.retain(|_, v| !v.is_empty());
            old
        };
        for mut s in old {
            let _ = s.logout();
        }
    }
}

// ---- Fehler ----

fn map_err(e: imap::Error, what: &str) -> MailError {
    match e {
        imap::Error::Io(io) => io_error(io, &format!("IMAP {what}")),
        imap::Error::TlsHandshake(h) => MailError::new(code::TLS, format!("IMAP-TLS: {h}")),
        imap::Error::Tls(t) => MailError::new(code::TLS, format!("IMAP-TLS: {t}")),
        imap::Error::No(n) => MailError::new(code::PROTOCOL, format!("IMAP {what}: {}", n.information)),
        imap::Error::Bad(b) => MailError::new(code::PROTOCOL, format!("IMAP {what} (BAD): {}", b.information)),
        imap::Error::Bye(b) => MailError::new(code::CONNECT, format!("IMAP-Server beendet die Verbindung: {}", b.information)),
        imap::Error::ConnectionLost => MailError::new(code::CONNECT, "IMAP-Verbindung verloren"),
        imap::Error::Validate(v) => invalid(format!("IMAP {what}: unzulässiges Zeichen ({v})")),
        other => MailError::new(code::PROTOCOL, format!("IMAP {what}: {other}")),
    }
}

/// Wofür ein Ordner gebraucht wurde; entscheidet, was ein NO ohne nähere Angabe bedeutet.
#[derive(Clone, Copy, PartialEq, Debug)]
enum FolderOp {
    /// SELECT, EXAMINE, STATUS, Ziel von COPY/MOVE: ein NO heißt fast immer „gibt es nicht“.
    Use,
    Create,
    Delete,
    Rename,
}

/// Was ein NO zu einem Ordner meint. Die Antwortcodes aus RFC 5530 ([NONEXISTENT], [ALREADYEXISTS] …)
/// kennt imap-proto nicht; sie stehen dann im Text. [TRYCREATE] (RFC 3501) liefert imap-proto als Code.
#[derive(Clone, Copy, PartialEq, Debug)]
enum NoKind {
    Missing,
    Exists,
    Other,
    Unknown,
}

fn no_kind(info: &str, try_create: bool) -> NoKind {
    let up = info.to_ascii_uppercase();
    let low = info.to_lowercase();
    if try_create
        || up.contains("[NONEXISTENT]")
        || up.contains("[TRYCREATE]")
        || ["not exist", "nonexist", "no such", "doesn't exist", "unknown mailbox", "not found", "existiert nicht", "nicht gefunden"]
            .iter()
            .any(|p| low.contains(p))
    {
        return NoKind::Missing;
    }
    if up.contains("[ALREADYEXISTS]") || low.contains("exists") || low.contains("existiert bereits") {
        return NoKind::Exists;
    }
    const OTHER: [&str; 13] = [
        "[NOPERM]", "[CANNOT]", "[INUSE]", "[LIMIT]", "[OVERQUOTA]", "[UNAVAILABLE]", "[SERVERBUG]", "[CONTACTADMIN]",
        "[PRIVACYREQUIRED]", "[EXPUNGEISSUED]", "[CORRUPTION]", "[CLIENTBUG]", "[AUTHORIZATIONFAILED]",
    ];
    if OTHER.iter().any(|c| up.contains(c)) {
        return NoKind::Other;
    }
    NoKind::Unknown
}

fn folder_err_op(e: imap::Error, folder: &str, op: FolderOp) -> MailError {
    match e {
        imap::Error::No(n) => folder_no(&n.information, matches!(n.code, Some(imap_proto::ResponseCode::TryCreate)), folder, op),
        other => map_err(other, "Ordner"),
    }
}

/// Fehler zu einem NO des Servers für einen Ordner.
fn folder_no(info: &str, try_create: bool, folder: &str, op: FolderOp) -> MailError {
    let kind = no_kind(info, try_create);
    let (c, reason) = match (kind, op) {
        (NoKind::Missing, _) => (code::NOT_FOUND, "missing"),
        (NoKind::Exists, _) => (code::PROTOCOL, "exists"),
        (NoKind::Other, _) => (code::PROTOCOL, "refused"),
        // Ohne Angabe: Beim Öffnen fehlt der Ordner meist; Anlegen, Löschen und Umbenennen
        // scheitern auch an Rechten, Unterordnern oder einem schon vorhandenen Namen.
        (NoKind::Unknown, FolderOp::Use) => (code::NOT_FOUND, "missing"),
        (NoKind::Unknown, _) => (code::PROTOCOL, "refused"),
    };
    MailError::new(c, format!("Ordner {folder}: {info}")).with(json!({"folder": folder, "reason": reason}))
}

fn folder_err(e: imap::Error, folder: &str) -> MailError {
    folder_err_op(e, folder, FolderOp::Use)
}

/// Fehler, nach denen die Sitzung nicht wieder in den Pool darf.
fn breaks_session(e: &MailError) -> bool {
    [code::IO, code::TIMEOUT, code::CONNECT, code::TLS, code::INTERNAL].contains(&e.code)
}

// ---- Verbindung ----

struct Sasl(String);
impl imap::Authenticator for Sasl {
    type Response = String;
    fn process(&self, _challenge: &[u8]) -> String {
        self.0.clone()
    }
}

/// Liest eine Zeile Byte für Byte (nach STARTTLS darf nichts vorab gepuffert sein).
fn read_line_raw(tcp: &mut std::net::TcpStream) -> Res<String> {
    use std::io::Read;
    let mut line = Vec::new();
    let mut b = [0u8; 1];
    loop {
        let n = tcp.read(&mut b).map_err(|e| io_error(e, "IMAP lesen"))?;
        if n == 0 {
            return Err(MailError::new(code::CONNECT, "IMAP-Verbindung vom Server geschlossen"));
        }
        line.push(b[0]);
        if line.ends_with(b"\r\n") || line.len() > 8192 {
            return Ok(String::from_utf8_lossy(&line).trim_end().to_string());
        }
    }
}

fn starttls(tcp: &mut std::net::TcpStream) -> Res<()> {
    use std::io::Write;
    let greeting = read_line_raw(tcp)?;
    if !greeting.starts_with("* OK") {
        return Err(MailError::new(code::PROTOCOL, format!("IMAP-Begrüßung unerwartet: {greeting}")));
    }
    tcp.write_all(b"g0 STARTTLS\r\n").map_err(|e| io_error(e, "IMAP schreiben"))?;
    loop {
        let line = read_line_raw(tcp)?;
        if line.starts_with("g0 ") {
            if line.starts_with("g0 OK") {
                return Ok(());
            }
            return Err(MailError::new(code::TLS, format!("Server lehnt STARTTLS ab: {line}")));
        }
    }
}

fn connect(acc: &Account) -> Res<Session> {
    let tcp = tcp_connect(acc)?;
    let mut client = match acc.security {
        Security::Tls => {
            let mut c = imap::Client::new(tls_wrap(acc, tcp)?);
            c.read_greeting().map_err(|e| map_err(e, "Begrüßung"))?;
            c
        }
        Security::None => {
            let mut c = imap::Client::new(Stream::Plain(tcp));
            c.read_greeting().map_err(|e| map_err(e, "Begrüßung"))?;
            c
        }
        Security::StartTls => {
            let mut tcp = tcp;
            starttls(&mut tcp)?;
            let mut c = imap::Client::new(tls_wrap(acc, tcp)?);
            c.greeting_read = true;
            c
        }
    };
    let _ = &mut client;
    let result = if acc.uses_oauth() {
        if acc.auth == "oauthbearer" {
            client.authenticate("OAUTHBEARER", &Sasl(sasl_oauthbearer(&acc.user, &acc.host, acc.port, &acc.access_token)))
        } else {
            client.authenticate("XOAUTH2", &Sasl(sasl_xoauth2(&acc.user, &acc.access_token)))
        }
    } else if acc.auth == "plain" {
        client.authenticate("PLAIN", &Sasl(sasl_plain(&acc.user, &acc.password)))
    } else {
        client.login(&acc.user, &acc.password)
    };
    result.map_err(|(e, _)| match e {
        imap::Error::No(n) => MailError::new(code::AUTH, format!("IMAP-Anmeldung abgelehnt: {}", n.information)),
        imap::Error::Bad(b) => MailError::new(code::AUTH, format!("IMAP-Anmeldung abgelehnt: {}", b.information)),
        other => map_err(other, "Anmeldung"),
    })
}

fn with_session<T>(pool: &Pool, policy: &Policy, req: &Value, f: impl FnOnce(&mut Session) -> Res<T>) -> Res<T> {
    let acc = parse_account(req, Kind::Imap)?;
    policy.check_host(&acc.host)?;
    let key = acc.pool_key();
    let mut session = match pool.take(&key) {
        Some((mut s, t)) => {
            if t.elapsed() > POOL_CHECK && s.noop().is_err() {
                connect(&acc)?
            } else {
                s
            }
        }
        None => connect(&acc)?,
    };
    match f(&mut session) {
        Ok(v) => {
            pool.put(key, session);
            Ok(v)
        }
        Err(e) => {
            if !breaks_session(&e) {
                pool.put(key, session);
            }
            Err(e)
        }
    }
}

// ---- Hilfen ----

fn folder_param(req: &Value, key: &str) -> Res<String> {
    let f = get_text(req, key).unwrap_or_else(|| if key == "folder" { "INBOX".into() } else { String::new() });
    if f.is_empty() {
        return Err(invalid(format!("{key} fehlt")));
    }
    if f.contains(['\r', '\n', '\0']) {
        return Err(invalid(format!("{key} enthält Steuerzeichen")));
    }
    Ok(utf7::encode(&f))
}

/// UID-Liste kompakt: 1:3,7,9:10
pub fn uid_set(uids: &[u32]) -> String {
    let mut v: Vec<u32> = uids.to_vec();
    v.sort_unstable();
    v.dedup();
    let mut parts = vec![];
    let mut i = 0;
    while i < v.len() {
        let start = v[i];
        let mut end = start;
        while i + 1 < v.len() && v[i + 1] == end + 1 {
            i += 1;
            end = v[i];
        }
        parts.push(if start == end { start.to_string() } else { format!("{start}:{end}") });
        i += 1;
    }
    parts.join(",")
}

fn uids_param(req: &Value) -> Res<Vec<u32>> {
    let mut v = get_u32_list(req, "uids")?;
    if v.is_empty() {
        if let Some(u) = get_u64(req, "uid") {
            v.push(u as u32);
        }
    }
    if v.is_empty() || v.contains(&0) {
        return Err(invalid("uid bzw. uids fehlt"));
    }
    Ok(v)
}

fn flag_text(f: &Flag<'_>) -> String {
    f.to_string()
}

fn flag_token(s: &str) -> Res<String> {
    let t = s.trim();
    // Systemmarkierungen in der üblichen Schreibweise, auch deutsch. Vor der Zeichenprüfung,
    // weil „gelöscht“ ein ö enthält und sonst als ungültig abgewiesen würde.
    let system = match t.to_lowercase().as_str() {
        "\\seen" | "seen" | "gelesen" => Some("\\Seen"),
        "\\answered" | "answered" | "beantwortet" => Some("\\Answered"),
        "\\flagged" | "flagged" | "markiert" => Some("\\Flagged"),
        "\\deleted" | "deleted" | "gelöscht" => Some("\\Deleted"),
        "\\draft" | "draft" | "entwurf" => Some("\\Draft"),
        _ => None,
    };
    if let Some(f) = system {
        return Ok(f.into());
    }
    // Eigene Schlüsselwörter: nur ASCII ohne IMAP-Sonderzeichen
    let body = t.strip_prefix('\\').unwrap_or(t);
    if body.is_empty() || !body.chars().all(|c| c.is_ascii_graphic() && !"(){%*\"\\]".contains(c)) {
        return Err(invalid(format!("Markierung ungültig: {s}")));
    }
    Ok(t.to_string())
}

fn mailbox_json(m: &Mailbox) -> Value {
    json!({"exists": m.exists, "recent": m.recent, "unseen": m.unseen, "uidNext": m.uid_next, "uidValidity": m.uid_validity})
}

fn quote(s: &str) -> Res<String> {
    if !s.is_ascii() {
        return Err(invalid("Suchbegriffe mit Umlauten werden noch nicht unterstützt (nur ASCII)"));
    }
    if s.contains(['\r', '\n']) {
        return Err(invalid("Suchbegriff enthält Zeilenumbruch"));
    }
    Ok(format!("\"{}\"", s.replace('\\', "\\\\").replace('"', "\\\"")))
}

fn imap_date(iso: &str) -> Res<String> {
    let d = chrono::NaiveDate::parse_from_str(iso.trim().get(..10).unwrap_or(iso), "%Y-%m-%d")
        .map_err(|_| invalid(format!("Datum ungültig: {iso} (JJJJ-MM-TT)")))?;
    Ok(d.format("%d-%b-%Y").to_string())
}

fn search_query(req: &Value) -> Res<String> {
    let mut q = vec![];
    if let Some(raw) = get_text(req, "search") {
        if raw.contains(['\r', '\n']) {
            return Err(invalid("search enthält Zeilenumbruch"));
        }
        q.push(raw);
    }
    if let Some(d) = get_text(req, "since") {
        q.push(format!("SINCE {}", imap_date(&d)?));
    }
    if let Some(d) = get_text(req, "before") {
        q.push(format!("BEFORE {}", imap_date(&d)?));
    }
    if let Some(u) = get_u64(req, "uidFrom") {
        q.push(format!("UID {}:*", u.max(1)));
    }
    if req.get("unseen").is_some() {
        q.push(if get_bool(req, "unseen", true) { "UNSEEN".into() } else { "SEEN".into() });
    }
    if req.get("flagged").is_some() {
        q.push(if get_bool(req, "flagged", true) { "FLAGGED".into() } else { "UNFLAGGED".into() });
    }
    for (key, word) in [("from", "FROM"), ("to", "TO"), ("subject", "SUBJECT"), ("text", "TEXT")] {
        if let Some(v) = get_text(req, key) {
            q.push(format!("{word} {}", quote(&v)?));
        }
    }
    if let Some(id) = get_text(req, "messageId") {
        q.push(format!("HEADER Message-ID {}", quote(&id)?));
    }
    Ok(if q.is_empty() { "ALL".into() } else { q.join(" ") })
}

fn save_raw(dir: &std::path::Path, name: &str, raw: &[u8]) -> Res<String> {
    let p = mime::unique_path(dir, &mime::sanitize_filename(name));
    std::fs::write(&p, raw).map_err(|e| io_error(e, "EML speichern"))?;
    Ok(p.to_string_lossy().into_owned())
}

// ---- Operationen ----

pub fn folders(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let with_status = get_bool(req, "status", false);
    with_session(pool, policy, req, |s| {
        let names = s.list(Some(""), Some("*")).map_err(|e| map_err(e, "LIST"))?;
        let mut out = vec![];
        let mut raw_names = vec![];
        for n in names.iter() {
            let mut attrs = vec![];
            let mut special = String::new();
            let mut selectable = true;
            for a in n.attributes() {
                let t = match a {
                    NameAttribute::NoInferiors => "\\Noinferiors".to_string(),
                    NameAttribute::NoSelect => {
                        selectable = false;
                        "\\Noselect".to_string()
                    }
                    NameAttribute::Marked => "\\Marked".to_string(),
                    NameAttribute::Unmarked => "\\Unmarked".to_string(),
                    NameAttribute::All => "\\All".to_string(),
                    NameAttribute::Archive => "\\Archive".to_string(),
                    NameAttribute::Drafts => "\\Drafts".to_string(),
                    NameAttribute::Flagged => "\\Flagged".to_string(),
                    NameAttribute::Junk => "\\Junk".to_string(),
                    NameAttribute::Sent => "\\Sent".to_string(),
                    NameAttribute::Trash => "\\Trash".to_string(),
                    NameAttribute::Extension(e) => e.to_string(),
                    other => format!("{other:?}"),
                };
                let low = t.to_ascii_lowercase();
                if ["\\sent", "\\drafts", "\\trash", "\\junk", "\\archive", "\\all", "\\flagged"].contains(&low.as_str()) {
                    special = low.trim_start_matches('\\').to_string();
                }
                if low == "\\nonexistent" {
                    selectable = false;
                }
                attrs.push(t);
            }
            if n.name().eq_ignore_ascii_case("INBOX") {
                special = "inbox".into();
            }
            raw_names.push((n.name().to_string(), selectable));
            out.push(json!({
                "name": utf7::decode(n.name()),
                "delimiter": n.delimiter().unwrap_or(""),
                "attributes": attrs,
                "specialUse": special,
                "selectable": selectable,
            }));
        }
        if with_status {
            for (i, (raw, selectable)) in raw_names.iter().enumerate() {
                if !*selectable {
                    continue;
                }
                if let Ok(m) = s.status(raw, "(MESSAGES UNSEEN UIDNEXT UIDVALIDITY)") {
                    out[i]["status"] = mailbox_json(&m);
                }
            }
        }
        Ok(json!({"folders": out}))
    })
}

pub fn status(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    with_session(pool, policy, req, |s| {
        let m = s.status(&folder, "(MESSAGES UNSEEN UIDNEXT UIDVALIDITY RECENT)").map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        let mut v = mailbox_json(&m);
        v["folder"] = json!(utf7::decode(&folder));
        Ok(v)
    })
}

pub fn list(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    let query = search_query(req)?;
    let limit = get_u64(req, "limit").unwrap_or(100).clamp(1, 5000) as usize;
    let oldest_first = get_text(req, "order").map(|o| o.eq_ignore_ascii_case("asc")).unwrap_or(false);
    with_session(pool, policy, req, |s| {
        let mb = s.examine(&folder).map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        let mut uids: Vec<u32> = s.uid_search(&query).map_err(|e| map_err(e, "SEARCH"))?.into_iter().collect();
        uids.sort_unstable();
        let total = uids.len();
        let chosen: Vec<u32> = if oldest_first {
            uids.iter().take(limit).copied().collect()
        } else {
            uids.iter().rev().take(limit).copied().collect()
        };
        let mut items: HashMap<u32, Value> = HashMap::new();
        if !chosen.is_empty() {
            let fetches = s
                .uid_fetch(uid_set(&chosen), "(UID FLAGS RFC822.SIZE INTERNALDATE BODY.PEEK[HEADER])")
                .map_err(|e| map_err(e, "FETCH"))?;
            for f in fetches.iter() {
                let Some(uid) = f.uid else { continue };
                let mut m = f.header().map(mime::parse_headers).unwrap_or_default();
                let flags: Vec<String> = f.flags().iter().map(flag_text).collect();
                m.insert("uid".into(), json!(uid));
                m.insert("seen".into(), json!(flags.iter().any(|x| x == "\\Seen")));
                m.insert("flagged".into(), json!(flags.iter().any(|x| x == "\\Flagged")));
                m.insert("answered".into(), json!(flags.iter().any(|x| x == "\\Answered")));
                m.insert("flags".into(), json!(flags));
                m.insert("size".into(), json!(f.size));
                m.insert("internalDate".into(), json!(f.internal_date().map(|d| d.to_rfc3339()).unwrap_or_default()));
                items.insert(uid, Value::Object(m));
            }
        }
        let messages: Vec<Value> = chosen.iter().filter_map(|u| items.remove(u)).collect();
        Ok(json!({
            "folder": utf7::decode(&folder),
            "uidValidity": mb.uid_validity,
            "exists": mb.exists,
            "matched": total,
            "count": messages.len(),
            "messages": messages,
        }))
    })
}

pub fn fetch(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    let uids = uids_param(req)?;
    let mark_seen = get_bool(req, "markSeen", false);
    let parse = get_bool(req, "parse", true);
    let include_raw = get_bool(req, "includeRaw", false);
    let dir = mime::save_dir(req)?;
    if uids.len() > 500 {
        return Err(invalid("höchstens 500 Nachrichten je Abruf"));
    }
    with_session(pool, policy, req, |s| {
        if mark_seen {
            s.select(&folder).map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        } else {
            s.examine(&folder).map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        }
        let item = if mark_seen { "(UID FLAGS RFC822.SIZE INTERNALDATE BODY[])" } else { "(UID FLAGS RFC822.SIZE INTERNALDATE BODY.PEEK[])" };
        let fetches = s.uid_fetch(uid_set(&uids), item).map_err(|e| map_err(e, "FETCH"))?;
        let mut found: HashMap<u32, Value> = HashMap::new();
        for f in fetches.iter() {
            let Some(uid) = f.uid else { continue };
            let Some(raw) = f.body() else { continue };
            let mut m = if parse {
                match mime::parse(raw, req)? {
                    Value::Object(o) => o,
                    _ => Map::new(),
                }
            } else {
                Map::new()
            };
            m.insert("uid".into(), json!(uid));
            m.insert("flags".into(), json!(f.flags().iter().map(flag_text).collect::<Vec<_>>()));
            m.insert("size".into(), json!(raw.len()));
            m.insert("internalDate".into(), json!(f.internal_date().map(|d| d.to_rfc3339()).unwrap_or_default()));
            if include_raw {
                m.insert("raw".into(), json!(b64_encode(raw)));
            }
            if let Some(d) = &dir {
                if get_bool(req, "saveEml", true) {
                    m.insert("emlPath".into(), json!(save_raw(d, &format!("{uid}.eml"), raw)?));
                }
            }
            found.insert(uid, Value::Object(m));
        }
        let mut messages = vec![];
        let mut missing = vec![];
        for u in &uids {
            match found.remove(u) {
                Some(v) => messages.push(v),
                None => missing.push(*u),
            }
        }
        Ok(json!({"folder": utf7::decode(&folder), "messages": messages, "missing": missing}))
    })
}

pub fn append(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    let raw = if req.get("message").is_some() {
        mime::build(req.get("message").unwrap_or(&Value::Null))?.raw
    } else {
        mime::raw_input(req)?
    };
    let flags: Vec<String> = get_text_list(req, "flags").iter().map(|f| flag_token(f)).collect::<Res<_>>()?;
    let date = match get_text(req, "date") {
        Some(d) => Some(
            chrono::DateTime::parse_from_rfc3339(d.trim())
                .or_else(|_| chrono::DateTime::parse_from_rfc2822(d.trim()))
                .map_err(|_| invalid("date ungültig"))?,
        ),
        None => None,
    };
    with_session(pool, policy, req, |s| {
        let mut cmd = s.append(&folder, &raw);
        cmd.flags(flags.iter().map(|f| Flag::from(f.clone())));
        if let Some(d) = date {
            cmd.internal_date(d);
        }
        let r = cmd.finish().map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        let uid = r.uids.as_ref().and_then(|v| v.first()).map(|m| match m {
            UidSetMember::Uid(u) => *u,
            UidSetMember::UidRange(r) => *r.start(),
        });
        Ok(json!({"folder": utf7::decode(&folder), "uid": uid, "uidValidity": r.uid_validity, "size": raw.len()}))
    })
}

pub fn set_flags(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    let uids = uids_param(req)?;
    let add: Vec<String> = get_text_list(req, "add").iter().map(|f| flag_token(f)).collect::<Res<_>>()?;
    let remove: Vec<String> = get_text_list(req, "remove").iter().map(|f| flag_token(f)).collect::<Res<_>>()?;
    if add.is_empty() && remove.is_empty() {
        return Err(invalid("add oder remove fehlt"));
    }
    with_session(pool, policy, req, |s| {
        s.select(&folder).map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        let set = uid_set(&uids);
        if !add.is_empty() {
            s.uid_store(&set, format!("+FLAGS.SILENT ({})", add.join(" "))).map_err(|e| map_err(e, "STORE"))?;
        }
        if !remove.is_empty() {
            s.uid_store(&set, format!("-FLAGS.SILENT ({})", remove.join(" "))).map_err(|e| map_err(e, "STORE"))?;
        }
        Ok(json!({"folder": utf7::decode(&folder), "uids": uids}))
    })
}

fn has_cap(s: &mut Session, cap: &str) -> bool {
    s.capabilities().map(|c| c.has_str(cap)).unwrap_or(false)
}

fn expunge_uids(s: &mut Session, set: &str) -> Res<&'static str> {
    if has_cap(s, "UIDPLUS") {
        s.uid_expunge(set).map_err(|e| map_err(e, "UID EXPUNGE"))?;
        Ok("uid")
    } else {
        s.expunge().map_err(|e| map_err(e, "EXPUNGE"))?;
        Ok("folder")
    }
}

pub fn delete(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    let uids = uids_param(req)?;
    let expunge = get_bool(req, "expunge", true);
    with_session(pool, policy, req, |s| {
        s.select(&folder).map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        let set = uid_set(&uids);
        s.uid_store(&set, "+FLAGS.SILENT (\\Deleted)").map_err(|e| map_err(e, "STORE"))?;
        let how = if expunge { expunge_uids(s, &set)? } else { "none" };
        Ok(json!({"folder": utf7::decode(&folder), "uids": uids, "expunge": how}))
    })
}

pub fn move_or_copy(pool: &Pool, policy: &Policy, req: &Value, copy: bool) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    let target = folder_param(req, "target")?;
    let uids = uids_param(req)?;
    with_session(pool, policy, req, |s| {
        s.select(&folder).map_err(|e| folder_err(e, &utf7::decode(&folder)))?;
        let set = uid_set(&uids);
        let how;
        if copy {
            s.uid_copy(&set, &target).map_err(|e| folder_err(e, &utf7::decode(&target)))?;
            how = "copy";
        } else if has_cap(s, "MOVE") {
            s.uid_mv(&set, &target).map_err(|e| folder_err(e, &utf7::decode(&target)))?;
            how = "move";
        } else {
            s.uid_copy(&set, &target).map_err(|e| folder_err(e, &utf7::decode(&target)))?;
            s.uid_store(&set, "+FLAGS.SILENT (\\Deleted)").map_err(|e| map_err(e, "STORE"))?;
            expunge_uids(s, &set)?;
            how = "copy+delete";
        }
        Ok(json!({"folder": utf7::decode(&folder), "target": utf7::decode(&target), "uids": uids, "method": how}))
    })
}

pub fn folder_admin(pool: &Pool, policy: &Policy, req: &Value, op: &str) -> Res<Value> {
    let folder = folder_param(req, "folder")?;
    let target = if op == "rename" { Some(folder_param(req, "target")?) } else { None };
    if folder.eq_ignore_ascii_case("INBOX") && op != "create" {
        return Err(invalid("INBOX kann nicht gelöscht oder umbenannt werden"));
    }
    with_session(pool, policy, req, |s| {
        match op {
            "create" => s.create(&folder).map_err(|e| folder_err_op(e, &utf7::decode(&folder), FolderOp::Create))?,
            "delete" => s.delete(&folder).map_err(|e| folder_err_op(e, &utf7::decode(&folder), FolderOp::Delete))?,
            _ => {
                let to = target.as_deref().unwrap_or("");
                s.rename(&folder, to).map_err(|e| {
                    let mut err = folder_err_op(e, &utf7::decode(&folder), FolderOp::Rename);
                    if let Some(Value::Object(m)) = err.detail.as_mut() {
                        m.insert("target".into(), json!(utf7::decode(to)));
                    }
                    err
                })?
            }
        }
        Ok(json!({"folder": utf7::decode(&folder), "target": target.map(|t| utf7::decode(&t))}))
    })
}

pub fn close(pool: &Pool, req: &Value) -> Res<Value> {
    let n = if req.get("account").is_some() {
        let acc = parse_account(req, Kind::Imap)?;
        pool.close(Some(&acc.pool_key()))
    } else {
        pool.close(None)
    };
    Ok(json!({"closed": n}))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn uid_mengen() {
        assert_eq!(uid_set(&[5, 1, 2, 3, 9, 10, 3]), "1:3,5,9:10");
        assert_eq!(uid_set(&[7]), "7");
    }

    #[test]
    fn suche() {
        assert_eq!(search_query(&json!({})).unwrap(), "ALL");
        assert_eq!(search_query(&json!({"since":"2026-12-01","unseen":true,"from":"a\"b"})).unwrap(),
                   "SINCE 01-Dec-2026 UNSEEN FROM \"a\\\"b\"");
        assert_eq!(search_query(&json!({"uidFrom": "42"})).unwrap(), "UID 42:*");
        assert!(search_query(&json!({"subject":"Grüße"})).is_err());
        assert!(search_query(&json!({"search":"ALL\r\nLOGOUT"})).is_err());
        assert!(search_query(&json!({"since":"gestern"})).is_err());
    }

    #[test]
    fn markierungen() {
        assert_eq!(flag_token("gelesen").unwrap(), "\\Seen");
        assert_eq!(flag_token("\\Flagged").unwrap(), "\\Flagged");
        assert_eq!(flag_token("$Erledigt").unwrap(), "$Erledigt");
        assert!(flag_token("a b").is_err());
        assert!(flag_token("x)").is_err());
        // deutsche Namen mit Umlaut und beliebiger Schreibweise
        assert_eq!(flag_token("gelöscht").unwrap(), "\\Deleted");
        assert_eq!(flag_token("Gelöscht").unwrap(), "\\Deleted");
        assert_eq!(flag_token(" GELÖSCHT ").unwrap(), "\\Deleted");
        assert_eq!(flag_token("Entwurf").unwrap(), "\\Draft");
        // eigene Schlüsselwörter bleiben auf ASCII beschränkt
        assert!(flag_token("$Geprüft").is_err());
    }

    #[test]
    fn ordner_fehler() {
        // RFC 5530 im Text, RFC 3501 TRYCREATE als Code
        assert_eq!(no_kind("[ALREADYEXISTS] Mailbox already exists", false), NoKind::Exists);
        assert_eq!(no_kind("[NONEXISTENT] Unknown mailbox", false), NoKind::Missing);
        assert_eq!(no_kind("Mailbox does not exist", false), NoKind::Missing);
        assert_eq!(no_kind("CREATE failed", true), NoKind::Missing);
        assert_eq!(no_kind("Folder already exists.", false), NoKind::Exists);
        assert_eq!(no_kind("[NOPERM] Permission denied", false), NoKind::Other);
        assert_eq!(no_kind("[CANNOT] Mailbox has children", false), NoKind::Other);
        assert_eq!(no_kind("Command failed", false), NoKind::Unknown);
        let no = |t: &str, op: FolderOp| folder_no(t, false, "Archiv", op);
        // Anlegen eines vorhandenen Ordners ist kein „nicht gefunden“
        let e = no("[ALREADYEXISTS] Mailbox exists", FolderOp::Create);
        assert_eq!((e.code, e.detail.as_ref().unwrap()["reason"].as_str()), (code::PROTOCOL, Some("exists")));
        assert_eq!(no("Command failed", FolderOp::Create).code, code::PROTOCOL);
        assert_eq!(no("Command failed", FolderOp::Delete).code, code::PROTOCOL);
        assert_eq!(no("[NONEXISTENT] No such mailbox", FolderOp::Delete).code, code::NOT_FOUND);
        assert_eq!(no("Command failed", FolderOp::Rename).code, code::PROTOCOL);
        // Öffnen bleibt wie bisher: ohne Angabe fehlt der Ordner
        assert_eq!(no("Mailbox unknown", FolderOp::Use).code, code::NOT_FOUND);
        assert_eq!(no("[NOPERM] no access", FolderOp::Use).code, code::PROTOCOL);
        assert_eq!(folder_no("Fehler", true, "Archiv", FolderOp::Use).code, code::NOT_FOUND);
    }
}
