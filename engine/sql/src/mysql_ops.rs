//! MySQL/MariaDB: Verbindungen, Abfragen, Parameter, Transaktionen.
//!
//! Verbindungen bleiben in der Engine offen und werden über eine Nummer (handle) angesprochen –
//! wie MBS SQL.NewConnection/SQL.Connect. Anfragen an dieselbe Verbindung laufen nacheinander,
//! verschiedene Verbindungen nebenläufig. Ungenutzte Verbindungen schließt die Engine nach
//! idleMinutes (Vorgabe 60).
//!
//! Ohne Parameter läuft SQL über das Textprotokoll (mehrere Anweisungen möglich), mit Parametern
//! als vorbereitete Anweisung (Platzhalter ? bzw. :name) – Werte gelangen so nie in den SQL-Text.

use crate::policy::{is_loopback, Policy, Tls};
use crate::proto::{b64_decode, b64_encode, code, get_bool, get_text, get_u64, invalid, text_of, Res, SqlError};
use mysql::consts::{ColumnFlags, ColumnType};
use mysql::prelude::*;
use mysql::{Column, Conn, OptsBuilder, Params, SslOpts, Value as My};
use serde_json::{json, Map, Number, Value};
use std::collections::HashMap;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

const BINARY_CHARSET: u16 = 63;
const DEFAULT_MAX_ROWS: u64 = 100_000;

// ---- Verbindungen ---------------------------------------------------------------------------

pub struct Entry {
    conn: Mutex<Conn>,
    info: Value,
    opened: Instant,
    last_used: Mutex<Instant>,
    idle: Duration,
    in_tx: AtomicBool,
}

pub struct Pool {
    map: Mutex<HashMap<u64, Arc<Entry>>>,
    next: AtomicU64,
}

impl Pool {
    pub fn new() -> Pool {
        Pool { map: Mutex::new(HashMap::new()), next: AtomicU64::new(1) }
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, HashMap<u64, Arc<Entry>>> {
        self.map.lock().unwrap_or_else(|e| e.into_inner())
    }

    fn insert(&self, e: Entry) -> u64 {
        let h = self.next.fetch_add(1, Ordering::SeqCst);
        self.lock().insert(h, Arc::new(e));
        h
    }

    fn get(&self, req: &Value) -> Res<(u64, Arc<Entry>)> {
        let h = handle_of(req)?;
        match self.lock().get(&h) {
            Some(e) => Ok((h, Arc::clone(e))),
            None => Err(SqlError::new(code::UNKNOWN_HANDLE, format!("Verbindung {h} ist nicht offen"))
                .with(json!({"handle": h, "hint": "MySQL.Connect liefert eine neue Nummer"}))),
        }
    }

    pub fn remove(&self, h: u64) -> bool {
        self.lock().remove(&h).is_some()
    }

    pub fn close_all(&self) -> usize {
        let mut m = self.lock();
        let n = m.len();
        m.clear();
        n
    }

    /// Schließt Verbindungen, die länger als ihre Leerlaufzeit unbenutzt sind (und gerade frei).
    pub fn sweep(&self) -> usize {
        let mut m = self.lock();
        let before = m.len();
        m.retain(|_, e| {
            let idle = e.last_used.lock().map(|t| t.elapsed()).unwrap_or_default();
            idle < e.idle || e.conn.try_lock().is_err()
        });
        before - m.len()
    }

    pub fn list(&self) -> Value {
        let m = self.lock();
        let mut hs: Vec<_> = m.keys().copied().collect();
        hs.sort_unstable();
        Value::Array(
            hs.iter()
                .map(|h| {
                    let e = &m[h];
                    let mut v = e.info.clone();
                    v["handle"] = json!(h);
                    v["openSeconds"] = json!(e.opened.elapsed().as_secs());
                    v["idleSeconds"] = json!(e.last_used.lock().map(|t| t.elapsed().as_secs()).unwrap_or(0));
                    v["inTransaction"] = json!(e.in_tx.load(Ordering::SeqCst));
                    v
                })
                .collect(),
        )
    }
}

fn handle_of(req: &Value) -> Res<u64> {
    let h = req.get("handle").ok_or_else(|| invalid("handle fehlt"))?;
    let n = match h {
        Value::Number(n) => n.as_u64(),
        Value::String(s) => s.trim().parse::<u64>().ok(),
        _ => None,
    };
    n.filter(|n| *n > 0).ok_or_else(|| invalid("handle muss eine Verbindungsnummer sein"))
}

/// Führt f mit der gesperrten Verbindung aus. Reißt sie ab, wird die Nummer ungültig.
fn with_conn<R>(pool: &Pool, req: &Value, f: impl FnOnce(&mut Conn, &Entry) -> Res<R>) -> Res<R> {
    let (h, e) = pool.get(req)?;
    let r = {
        let mut conn = e.conn.lock().unwrap_or_else(|p| p.into_inner());
        let r = f(&mut conn, &e);
        if let Ok(mut t) = e.last_used.lock() {
            *t = Instant::now();
        }
        r
    };
    match r {
        Err(err) if err.code == code::CONNECTION_LOST => {
            pool.remove(h);
            Err(err.add("handle", json!(h)).add("handleClosed", json!(true)))
        }
        other => other,
    }
}

// ---- Verbindungsangaben ----------------------------------------------------------------------

#[derive(Debug, Clone, PartialEq)]
pub struct Spec {
    pub host: String,
    pub port: u16,
    pub socket: Option<String>,
    pub database: Option<String>,
    pub user: String,
    pub password: String,
    pub tls: Tls,
    pub ca_file: Option<String>,
    pub connect_timeout: Duration,
    pub read_timeout: Duration,
    pub idle: Duration,
}

/// MBS-/SQLAPI-Schreibweise "server@datenbank": server = host, host:port, [ipv6]:port oder Socket-Pfad.
pub fn parse_dsn(dsn: &str) -> Res<(String, Option<u16>, Option<String>)> {
    let (server, db) = match dsn.split_once('@') {
        Some((s, d)) => (s.trim(), Some(d.trim())),
        None => (dsn.trim(), None),
    };
    let db = db.filter(|d| !d.is_empty()).map(str::to_string);
    let port_of = |p: &str| -> Res<u16> {
        p.trim().parse::<u16>().ok().filter(|p| *p > 0).ok_or_else(|| invalid(format!("Port ungültig: {p}")))
    };
    if server.is_empty() {
        return Ok(("localhost".into(), None, db));
    }
    if server.starts_with('/') {
        return Ok((server.to_string(), None, db));
    }
    if let Some(rest) = server.strip_prefix('[') {
        let (h, after) = rest.split_once(']').ok_or_else(|| invalid("IPv6-Adresse ohne ]"))?;
        let port = match after.strip_prefix(':') {
            Some(p) => Some(port_of(p)?),
            None if after.is_empty() => None,
            None => return Err(invalid(format!("Server ungültig: {server}"))),
        };
        return Ok((h.to_string(), port, db));
    }
    if server.matches(':').count() == 1 {
        let (h, p) = server.split_once(':').unwrap_or((server, ""));
        return Ok((h.trim().to_string(), Some(port_of(p)?), db));
    }
    Ok((server.to_string(), None, db))
}

fn clamp_ms(c: &Value, key: &str, default: u64, min: u64, max: u64) -> Duration {
    Duration::from_millis(get_u64(c, key).unwrap_or(default).clamp(min, max))
}

pub fn spec_from(c: &Value) -> Res<Spec> {
    let (mut host, mut port, mut database) = (None, None, None);
    if let Some(d) = get_text(c, "dsn") {
        let (h, p, db) = parse_dsn(&d)?;
        host = Some(h);
        port = p;
        database = db;
    }
    if let Some(h) = get_text(c, "host") {
        host = Some(h.trim().trim_start_matches('[').trim_end_matches(']').to_string());
    }
    if c.get("port").map(|p| !p.is_null() && text_of(p).map(|t| !t.is_empty()).unwrap_or(true)).unwrap_or(false) {
        let p = get_u64(c, "port").filter(|p| (1..=65535).contains(p)).ok_or_else(|| invalid("port muss 1–65535 sein"))?;
        port = Some(p as u16);
    }
    if let Some(d) = get_text(c, "database") {
        database = Some(d);
    }
    let mut socket = get_text(c, "socket");
    let host = match (host, &socket) {
        (Some(h), _) => h,
        (None, Some(s)) => s.clone(),
        (None, None) => return Err(invalid("host (oder dsn \"server@datenbank\") fehlt")),
    };
    if socket.is_none() && host.starts_with('/') {
        socket = Some(host.clone());
    }
    let user = get_text(c, "user").ok_or_else(|| invalid("user fehlt"))?;
    let password = c.get("password").and_then(text_of).unwrap_or_default();
    let tls = match get_text(c, "tls") {
        _ if socket.is_some() => Tls::Off, // Unix-Socket: lokal, ohne Netz
        Some(t) => Tls::parse(&t).ok_or_else(|| invalid(format!("tls unbekannt: {t} (off, require, verify_ca, verify)")))?,
        None if is_loopback(&host) => Tls::Off,
        None => Tls::Verify,
    };
    Ok(Spec {
        host,
        port: port.unwrap_or(3306),
        socket,
        database,
        user,
        password,
        tls,
        ca_file: get_text(c, "caFile"),
        connect_timeout: clamp_ms(c, "connectTimeoutMs", 15_000, 1_000, 120_000),
        read_timeout: clamp_ms(c, "readTimeoutMs", 300_000, 1_000, 3_600_000),
        idle: Duration::from_secs(get_u64(c, "idleMinutes").unwrap_or(60).clamp(1, 24 * 60) * 60),
    })
}

fn ssl_opts(s: &Spec) -> Option<SslOpts> {
    let with_ca = |o: SslOpts| match &s.ca_file {
        Some(ca) => o.with_root_cert_path(Some(std::path::PathBuf::from(ca))),
        None => o,
    };
    match s.tls {
        Tls::Off => None,
        Tls::Require => Some(SslOpts::default().with_danger_accept_invalid_certs(true).with_danger_skip_domain_validation(true)),
        Tls::VerifyCa => Some(with_ca(SslOpts::default()).with_danger_skip_domain_validation(true)),
        Tls::Verify => Some(with_ca(SslOpts::default())),
    }
}

pub fn connect(pool: &Pool, policy: &Policy, req: &Value) -> Res<Value> {
    let c = req.get("connection").filter(|v| v.is_object()).ok_or_else(|| invalid("connection fehlt (JSON-Objekt)"))?;
    let s = spec_from(c)?;
    policy.check_host(&s.host)?;
    policy.check_tls(&s.host, s.tls)?;
    if let Some(ca) = &s.ca_file {
        if !std::path::Path::new(ca).is_file() {
            return Err(invalid("caFile nicht gefunden").with(json!({"caFile": ca})));
        }
    }
    let mut b = OptsBuilder::new()
        .user(Some(s.user.clone()))
        .pass(Some(s.password.clone()))
        .db_name(s.database.clone())
        .prefer_socket(false)
        .tcp_connect_timeout(Some(s.connect_timeout))
        .read_timeout(Some(s.read_timeout))
        .write_timeout(Some(s.read_timeout))
        .init(vec!["SET NAMES utf8mb4"])
        .stmt_cache_size(32usize)
        .ssl_opts(ssl_opts(&s));
    b = match &s.socket {
        Some(sock) => b.socket(Some(sock.clone())),
        None => {
            // Der Treiber versucht ohne Bindeadresse nur die erste Adresse eines Namens (bei localhost
            // oft ::1). Mit Bindeadresse probiert er alle Adressen einer Familie und dann die andere.
            // Der Hostname bleibt erhalten, die Zertifikatsprüfung läuft also weiter gegen ihn.
            use std::net::{SocketAddr, ToSocketAddrs};
            let addrs: Vec<SocketAddr> = (s.host.as_str(), s.port)
                .to_socket_addrs()
                .map_err(|e| SqlError::new(code::CONNECT, format!("Host {} nicht auflösbar: {e}", s.host)))?
                .collect();
            let bind: SocketAddr = if addrs.iter().any(|a| a.is_ipv4()) {
                ([0u8, 0, 0, 0], 0).into()
            } else {
                ([0u16; 8], 0).into()
            };
            b.ip_or_hostname(Some(s.host.clone())).tcp_port(s.port).bind_address(Some(bind))
        }
    };
    let started = Instant::now();
    let conn = Conn::new(b).map_err(map_error)?;
    let (ma, mi, pa) = conn.server_version();
    let info = json!({
        "host": s.host,
        "port": if s.socket.is_some() { Value::Null } else { json!(s.port) },
        "database": s.database,
        "user": s.user,
        "tls": s.tls.name(),
        "serverVersion": format!("{ma}.{mi}.{pa}"),
        "connectionId": conn.connection_id(),
    });
    let h = pool.insert(Entry {
        conn: Mutex::new(conn),
        info: info.clone(),
        opened: Instant::now(),
        last_used: Mutex::new(Instant::now()),
        idle: s.idle,
        in_tx: AtomicBool::new(false),
    });
    let mut out = info;
    out["handle"] = json!(h);
    out["connectMs"] = json!(started.elapsed().as_millis() as u64);
    Ok(out)
}

// ---- Fehler --------------------------------------------------------------------------------------

pub fn map_error(e: mysql::Error) -> SqlError {
    use mysql::DriverError as D;
    use mysql::Error as E;
    use std::io::ErrorKind as K;
    match e {
        E::MySqlError(m) => {
            let c = match m.code {
                1044 | 1045 | 1251 | 1524 | 1698 | 1820 | 1862 | 2061 => code::AUTH, // Zugriff, Plugin, Kennwort abgelaufen
                3159 => code::TLS,                                                      // Server verlangt sichere Verbindung
                1040 | 1129 | 1130 | 1203 => code::CONNECT, // zu viele Verbindungen, Host gesperrt/nicht erlaubt
                2006 | 2013 => code::CONNECTION_LOST,
                1205 | 3024 => code::TIMEOUT, // Sperre bzw. max_execution_time
                _ => code::SERVER,
            };
            SqlError::new(c, m.message.clone()).with(json!({"errno": m.code, "sqlstate": m.state}))
        }
        E::IoError(io) => match io.kind() {
            K::TimedOut | K::WouldBlock => SqlError::new(code::TIMEOUT, "Zeitüberschreitung im Netz"),
            K::ConnectionRefused => SqlError::new(code::CONNECT, "Verbindung abgelehnt (läuft der Server, stimmt der Port?)"),
            K::ConnectionReset | K::ConnectionAborted | K::BrokenPipe | K::UnexpectedEof | K::NotConnected => {
                SqlError::new(code::CONNECTION_LOST, format!("Verbindung abgerissen: {io}"))
            }
            _ => SqlError::new(code::IO, format!("Netzfehler: {io}")),
        },
        E::DriverError(d) => match d {
            D::ConnectTimeout => SqlError::new(code::TIMEOUT, "Zeitüberschreitung beim Verbindungsaufbau"),
            D::Timeout => SqlError::new(code::TIMEOUT, "Zeitüberschreitung"),
            D::CouldNotConnect(x) => {
                let why = x.map(|(_, desc, _)| desc).unwrap_or_default();
                SqlError::new(code::CONNECT, format!("Server nicht erreichbar {why}").trim().to_string())
            }
            D::TlsNotSupported => SqlError::new(code::TLS, "Der Server unterstützt kein TLS"),
            D::MismatchedStmtParams(want, got) => {
                invalid(format!("Die Anweisung erwartet {want} Parameter, übergeben wurden {got}"))
                    .with(json!({"expected": want, "given": got}))
            }
            D::MixedParams => invalid("Platzhalter ? und :name gemischt"),
            D::Params(p) => invalid(format!("Parameter passen nicht zur Anweisung: {p}")),
            D::UnknownAuthPlugin(p) => SqlError::new(code::AUTH, format!("Anmeldeverfahren {p} wird nicht unterstützt")),
            D::OldMysqlPasswordDisabled | D::CleartextPluginDisabled => {
                SqlError::new(code::AUTH, "Server verlangt ein unsicheres Anmeldeverfahren")
            }
            D::PacketOutOfSync | D::UnexpectedPacket | D::PacketTooLarge => {
                SqlError::new(code::CONNECTION_LOST, format!("Protokollfehler: {d}"))
            }
            other => SqlError::new(code::INTERNAL, format!("Treiberfehler: {other}")),
        },
        E::TlsError(t) => SqlError::new(code::TLS, format!("TLS: {t}")).with(json!({
            "hint": "Zertifikat des Servers: eigene CA per caFile angeben; macOS verlangt den Hostnamen im Zertifikat \
                     (subjectAltName) und höchstens 825 Tage Laufzeit – die automatisch erzeugten MySQL-Zertifikate \
                     (10 Jahre) gehen nur mit tls \"require\" (sql-policy.json: allowInsecureTls)"
        })),
        E::CodecError(c) => SqlError::new(code::CONNECTION_LOST, format!("Protokollfehler: {c}")),
        E::UrlError(u) => invalid(format!("Verbindungsangaben ungültig: {u}")),
        other => SqlError::new(code::INTERNAL, format!("{other}")),
    }
}

// ---- Parameter -----------------------------------------------------------------------------------

fn json_to_my(v: &Value) -> Res<My> {
    Ok(match v {
        Value::Null => My::NULL,
        Value::Bool(b) => My::Int(*b as i64),
        Value::Number(n) => {
            if let Some(i) = n.as_i64() {
                My::Int(i)
            } else if let Some(u) = n.as_u64() {
                My::UInt(u)
            } else {
                // Dezimalzahl als Text: der Server rechnet exakt (DECIMAL), keine Rundung über f64
                My::Bytes(n.to_string().into_bytes())
            }
        }
        Value::String(s) => My::Bytes(s.as_bytes().to_vec()),
        Value::Object(m) if m.len() == 1 && m.contains_key("base64") => {
            My::Bytes(b64_decode(m["base64"].as_str().unwrap_or(""), "Parameter base64")?)
        }
        other => My::Bytes(serde_json::to_vec(other).unwrap_or_default()), // JSON-Spalten
    })
}

pub fn to_params(v: Option<&Value>) -> Res<Params> {
    match v {
        None | Some(Value::Null) => Ok(Params::Empty),
        Some(Value::Array(a)) if a.is_empty() => Ok(Params::Empty),
        Some(Value::Array(a)) => Ok(Params::Positional(a.iter().map(json_to_my).collect::<Res<Vec<_>>>()?)),
        Some(Value::Object(m)) if m.is_empty() => Ok(Params::Empty),
        Some(Value::Object(m)) => {
            let mut named = HashMap::new();
            for (k, v) in m {
                named.insert(k.trim_start_matches(':').as_bytes().to_vec(), json_to_my(v)?);
            }
            Ok(Params::Named(named))
        }
        Some(_) => Err(invalid("params muss ein JSON-Array (für ?) oder -Objekt (für :name) sein")),
    }
}

// ---- Werte ---------------------------------------------------------------------------------------

fn is_int(t: ColumnType) -> bool {
    use ColumnType::*;
    matches!(t, MYSQL_TYPE_TINY | MYSQL_TYPE_SHORT | MYSQL_TYPE_LONG | MYSQL_TYPE_INT24 | MYSQL_TYPE_LONGLONG | MYSQL_TYPE_YEAR)
}

fn is_decimal(t: ColumnType) -> bool {
    use ColumnType::*;
    matches!(t, MYSQL_TYPE_DECIMAL | MYSQL_TYPE_NEWDECIMAL | MYSQL_TYPE_FLOAT | MYSQL_TYPE_DOUBLE)
}

fn is_binary(c: &Column) -> bool {
    use ColumnType::*;
    c.character_set() == BINARY_CHARSET
        && matches!(
            c.column_type(),
            MYSQL_TYPE_VARCHAR
                | MYSQL_TYPE_VAR_STRING
                | MYSQL_TYPE_STRING
                | MYSQL_TYPE_TINY_BLOB
                | MYSQL_TYPE_MEDIUM_BLOB
                | MYSQL_TYPE_LONG_BLOB
                | MYSQL_TYPE_BLOB
                | MYSQL_TYPE_GEOMETRY
                | MYSQL_TYPE_VECTOR
        )
}

pub fn type_name(c: &Column) -> &'static str {
    use ColumnType::*;
    let bin = is_binary(c);
    match c.column_type() {
        MYSQL_TYPE_TINY => "TINYINT",
        MYSQL_TYPE_SHORT => "SMALLINT",
        MYSQL_TYPE_INT24 => "MEDIUMINT",
        MYSQL_TYPE_LONG => "INT",
        MYSQL_TYPE_LONGLONG => "BIGINT",
        MYSQL_TYPE_FLOAT => "FLOAT",
        MYSQL_TYPE_DOUBLE => "DOUBLE",
        MYSQL_TYPE_DECIMAL | MYSQL_TYPE_NEWDECIMAL => "DECIMAL",
        MYSQL_TYPE_DATE | MYSQL_TYPE_NEWDATE => "DATE",
        MYSQL_TYPE_DATETIME | MYSQL_TYPE_DATETIME2 => "DATETIME",
        MYSQL_TYPE_TIMESTAMP | MYSQL_TYPE_TIMESTAMP2 => "TIMESTAMP",
        MYSQL_TYPE_TIME | MYSQL_TYPE_TIME2 => "TIME",
        MYSQL_TYPE_YEAR => "YEAR",
        MYSQL_TYPE_BIT => "BIT",
        MYSQL_TYPE_JSON => "JSON",
        MYSQL_TYPE_ENUM => "ENUM",
        MYSQL_TYPE_SET => "SET",
        MYSQL_TYPE_GEOMETRY => "GEOMETRY",
        MYSQL_TYPE_VECTOR => "VECTOR",
        MYSQL_TYPE_NULL => "NULL",
        MYSQL_TYPE_VARCHAR | MYSQL_TYPE_VAR_STRING => {
            if bin {
                "VARBINARY"
            } else {
                "VARCHAR"
            }
        }
        MYSQL_TYPE_STRING => {
            if c.flags().contains(ColumnFlags::ENUM_FLAG) {
                "ENUM"
            } else if c.flags().contains(ColumnFlags::SET_FLAG) {
                "SET"
            } else if bin {
                "BINARY"
            } else {
                "CHAR"
            }
        }
        MYSQL_TYPE_TINY_BLOB | MYSQL_TYPE_MEDIUM_BLOB | MYSQL_TYPE_LONG_BLOB | MYSQL_TYPE_BLOB => {
            if bin {
                "BLOB"
            } else {
                "TEXT"
            }
        }
        _ => "UNKNOWN",
    }
}

/// Zahl als JSON-Zahl mit unverändertem Text (DECIMAL bleibt exakt); sonst Text.
fn num(s: &str) -> Value {
    let s = s.trim();
    if let Ok(n) = serde_json::from_str::<Number>(s) {
        return Value::Number(n);
    }
    // ZEROFILL u. Ä.: führende Nullen entfernen
    let (sign, body) = s.strip_prefix('-').map(|b| ("-", b)).unwrap_or(("", s));
    let t = body.trim_start_matches('0');
    let t = if t.is_empty() || t.starts_with('.') { format!("0{t}") } else { t.to_string() };
    serde_json::from_str::<Number>(&format!("{sign}{t}")).map(Value::Number).unwrap_or_else(|_| Value::String(s.to_string()))
}

fn fmt_date(t: ColumnType, y: u16, mo: u8, d: u8, h: u8, mi: u8, s: u8, us: u32) -> String {
    use ColumnType::*;
    let date_only = matches!(t, MYSQL_TYPE_DATE | MYSQL_TYPE_NEWDATE) || (h == 0 && mi == 0 && s == 0 && us == 0 && !matches!(
        t,
        MYSQL_TYPE_DATETIME | MYSQL_TYPE_DATETIME2 | MYSQL_TYPE_TIMESTAMP | MYSQL_TYPE_TIMESTAMP2
    ));
    if date_only {
        format!("{y:04}-{mo:02}-{d:02}")
    } else if us > 0 {
        format!("{y:04}-{mo:02}-{d:02} {h:02}:{mi:02}:{s:02}.{us:06}")
    } else {
        format!("{y:04}-{mo:02}-{d:02} {h:02}:{mi:02}:{s:02}")
    }
}

fn fmt_time(neg: bool, days: u32, h: u8, mi: u8, s: u8, us: u32) -> String {
    let hours = days as u64 * 24 + h as u64;
    let sign = if neg { "-" } else { "" };
    if us > 0 {
        format!("{sign}{hours:02}:{mi:02}:{s:02}.{us:06}")
    } else {
        format!("{sign}{hours:02}:{mi:02}:{s:02}")
    }
}

pub fn cell(v: My, c: &Column) -> Value {
    let t = c.column_type();
    match v {
        My::NULL => Value::Null,
        My::Int(i) => json!(i),
        My::UInt(u) => json!(u),
        My::Float(f) => num(&f.to_string()),
        My::Double(d) => num(&d.to_string()),
        My::Date(y, mo, d, h, mi, s, us) => Value::String(fmt_date(t, y, mo, d, h, mi, s, us)),
        My::Time(neg, days, h, mi, s, us) => Value::String(fmt_time(neg, days, h, mi, s, us)),
        My::Bytes(b) => {
            if t == ColumnType::MYSQL_TYPE_BIT && b.len() <= 8 {
                return json!(b.iter().fold(0u64, |a, x| (a << 8) | *x as u64));
            }
            if is_int(t) || is_decimal(t) {
                if let Ok(s) = std::str::from_utf8(&b) {
                    return num(s);
                }
            }
            if is_binary(c) {
                return Value::String(b64_encode(&b));
            }
            Value::String(String::from_utf8(b).unwrap_or_else(|e| String::from_utf8_lossy(e.as_bytes()).into_owned()))
        }
    }
}

fn cell_text(v: My, c: &Column) -> String {
    match cell(v, c) {
        Value::Null => String::new(),
        Value::String(s) => s,
        Value::Number(n) => n.to_string(),
        other => other.to_string(),
    }
}

fn column_meta(c: &Column) -> Value {
    let mut m = Map::new();
    m.insert("name".into(), json!(c.name_str()));
    m.insert("type".into(), json!(type_name(c)));
    m.insert("nullable".into(), json!(!c.flags().contains(ColumnFlags::NOT_NULL_FLAG)));
    if c.flags().contains(ColumnFlags::UNSIGNED_FLAG) && (is_int(c.column_type()) || is_decimal(c.column_type())) {
        m.insert("unsigned".into(), json!(true));
    }
    if is_binary(c) {
        m.insert("binary".into(), json!(true));
    }
    let table = c.org_table_str();
    if !table.is_empty() {
        m.insert("table".into(), json!(table));
    }
    Value::Object(m)
}

// ---- Ausführen -----------------------------------------------------------------------------------

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Format {
    Rows,
    Objects,
    Text,
}

pub struct Collector {
    pub format: Format,
    max_rows: u64,
    col_sep: String,
    row_sep: String,
    pub columns: Option<Vec<Value>>,
    pub rows: Vec<Value>,
    pub text: String,
    pub count: u64,
    pub truncated: bool,
}

impl Collector {
    pub fn new(format: Format, max_rows: u64, col_sep: &str, row_sep: &str) -> Collector {
        Collector {
            format,
            max_rows,
            col_sep: col_sep.into(),
            row_sep: row_sep.into(),
            columns: None,
            rows: vec![],
            text: String::new(),
            count: 0,
            truncated: false,
        }
    }

    fn push(&mut self, vals: Vec<My>, cols: &[Column]) {
        if self.count >= self.max_rows {
            self.truncated = true;
            return;
        }
        self.count += 1;
        match self.format {
            Format::Rows => self.rows.push(Value::Array(vals.into_iter().zip(cols).map(|(v, c)| cell(v, c)).collect())),
            Format::Objects => {
                let mut m = Map::new();
                for (v, c) in vals.into_iter().zip(cols) {
                    m.insert(c.name_str().into_owned(), cell(v, c));
                }
                self.rows.push(Value::Object(m));
            }
            Format::Text => {
                if self.count > 1 {
                    self.text.push_str(&self.row_sep);
                }
                for (i, (v, c)) in vals.into_iter().zip(cols).enumerate() {
                    if i > 0 {
                        self.text.push_str(&self.col_sep);
                    }
                    self.text.push_str(&cell_text(v, c));
                }
            }
        }
    }
}

#[derive(Default, Debug)]
pub struct Summary {
    pub affected: u64,
    pub last_insert_id: Option<u64>,
    pub warnings: u64,
    pub info: String,
    pub sets: u64,
}

fn drain<T: mysql::prelude::Protocol>(mut res: mysql::QueryResult<'_, '_, '_, T>, mut col: Option<&mut Collector>) -> Res<Summary> {
    let mut s = Summary::default();
    while let Some(mut set) = res.iter() {
        s.sets += 1;
        s.affected += set.affected_rows();
        if let Some(id) = set.last_insert_id().filter(|id| *id > 0) {
            s.last_insert_id = Some(id);
        }
        s.warnings += set.warnings() as u64;
        let info = set.info_str();
        if !info.is_empty() {
            s.info = info.into_owned();
        }
        let cols: Vec<Column> = set.columns().as_ref().to_vec();
        let take = match col.as_deref_mut() {
            Some(c) if c.columns.is_none() && !cols.is_empty() => {
                c.columns = Some(cols.iter().map(column_meta).collect());
                true
            }
            _ => false,
        };
        for row in &mut set {
            let row = row.map_err(map_error)?;
            if take {
                if let Some(c) = col.as_deref_mut() {
                    c.push(row.unwrap(), &cols);
                }
            }
        }
    }
    Ok(s)
}

fn run(conn: &mut Conn, sql: &str, params: Params, col: Option<&mut Collector>) -> Res<Summary> {
    if matches!(params, Params::Empty) {
        let res = conn.query_iter(sql).map_err(map_error)?;
        drain(res, col)
    } else {
        let res = conn.exec_iter(sql, params).map_err(map_error)?;
        drain(res, col)
    }
}

fn sql_of(req: &Value) -> Res<String> {
    match req.get("sql") {
        Some(Value::String(s)) if !s.trim().is_empty() => Ok(s.clone()),
        _ => Err(invalid("sql fehlt")),
    }
}

fn show_warnings(conn: &mut Conn) -> Vec<Value> {
    conn.query_map("SHOW WARNINGS LIMIT 20", |(level, code, message): (String, u32, String)| {
        json!({"level": level, "code": code, "message": message})
    })
    .unwrap_or_default()
}

pub fn execute(pool: &Pool, req: &Value) -> Res<Value> {
    let sql = sql_of(req)?;
    if let Some(Value::Array(rows)) = req.get("batch") {
        return batch(pool, req, &sql, rows);
    }
    let params = to_params(req.get("params"))?;
    let started = Instant::now();
    let (s, warns) = with_conn(pool, req, |conn, _| {
        let s = run(conn, &sql, params, None)?;
        let w = if s.warnings > 0 { show_warnings(conn) } else { vec![] };
        Ok((s, w))
    })?;
    let mut out = json!({
        "affectedRows": s.affected,
        "lastInsertId": s.last_insert_id,
        "warnings": s.warnings,
        "resultSets": s.sets,
        "ms": started.elapsed().as_millis() as u64,
    });
    if !warns.is_empty() {
        out["warningList"] = Value::Array(warns);
    }
    if !s.info.is_empty() {
        out["info"] = json!(s.info);
    }
    Ok(out)
}

/// Eine vorbereitete Anweisung für viele Parameterzeilen, auf Wunsch in einer Transaktion.
fn batch(pool: &Pool, req: &Value, sql: &str, rows: &[Value]) -> Res<Value> {
    let params = rows
        .iter()
        .enumerate()
        .map(|(i, r)| match r {
            Value::Array(_) | Value::Object(_) => to_params(Some(r)).map_err(|e| e.add("row", json!(i + 1))),
            _ => Err(invalid("batch: jede Zeile muss ein Array oder Objekt sein").add("row", json!(i + 1))),
        })
        .collect::<Res<Vec<_>>>()?;
    let want_tx = get_bool(req, "transaction", true);
    let started = Instant::now();
    with_conn(pool, req, |conn, e| {
        // Läuft schon eine Transaktion (MySQL.Begin), gehört der Stapel zu ihr.
        let own_tx = want_tx && !e.in_tx.load(Ordering::SeqCst);
        let stmt = conn.prep(sql).map_err(map_error)?;
        if own_tx {
            conn.query_drop("START TRANSACTION").map_err(map_error)?;
        }
        let (mut total, mut last) = (0u64, None);
        for (i, p) in params.into_iter().enumerate() {
            if let Err(err) = conn.exec_drop(&stmt, p) {
                let rolled = own_tx && conn.query_drop("ROLLBACK").is_ok();
                return Err(map_error(err).add("row", json!(i + 1)).add("rolledBack", json!(rolled)));
            }
            total += conn.affected_rows();
            let id = conn.last_insert_id();
            if id > 0 {
                last = Some(id);
            }
        }
        if own_tx {
            conn.query_drop("COMMIT").map_err(map_error)?;
        }
        Ok(json!({
            "affectedRows": total,
            "rows": rows.len(),
            "lastInsertId": last,
            "transaction": own_tx,
            "ms": started.elapsed().as_millis() as u64,
        }))
    })
}

pub fn query(pool: &Pool, req: &Value) -> Res<Value> {
    let sql = sql_of(req)?;
    let params = to_params(req.get("params"))?;
    let format = match get_text(req, "format").map(|f| f.to_ascii_lowercase()).as_deref() {
        None | Some("rows") | Some("json") => Format::Rows,
        Some("objects") | Some("object") => Format::Objects,
        Some("text") => Format::Text,
        Some(x) => return Err(invalid(format!("format unbekannt: {x} (rows, objects, text)"))),
    };
    let max_rows = get_u64(req, "maxRows").unwrap_or(DEFAULT_MAX_ROWS).max(1);
    let col_sep = req.get("columnSeparator").and_then(|v| v.as_str()).unwrap_or("\t").to_string();
    let row_sep = req.get("rowSeparator").and_then(|v| v.as_str()).unwrap_or("\r").to_string();
    let mut col = Collector::new(format, max_rows, &col_sep, &row_sep);
    let started = Instant::now();
    let s = with_conn(pool, req, |conn, _| run(conn, &sql, params, Some(&mut col)))?;
    let mut out = json!({
        "columns": col.columns.unwrap_or_default(),
        "rowCount": col.count,
        "truncated": col.truncated,
        "resultSets": s.sets,
        "ms": started.elapsed().as_millis() as u64,
    });
    if format == Format::Text {
        out["text"] = Value::String(col.text);
    } else {
        out["rows"] = Value::Array(col.rows);
    }
    if s.affected > 0 {
        out["affectedRows"] = json!(s.affected);
    }
    Ok(out)
}

pub fn transaction(pool: &Pool, req: &Value, what: &str) -> Res<Value> {
    let sql = match what {
        "begin" => "START TRANSACTION",
        "commit" => "COMMIT",
        _ => "ROLLBACK",
    };
    with_conn(pool, req, |conn, e| {
        conn.query_drop(sql).map_err(map_error)?;
        e.in_tx.store(what == "begin", Ordering::SeqCst);
        Ok(json!({"inTransaction": what == "begin"}))
    })
}

pub fn ping(pool: &Pool, req: &Value) -> Res<Value> {
    let started = Instant::now();
    with_conn(pool, req, |conn, _| {
        conn.ping().map_err(map_error)?;
        Ok(json!({"alive": true, "ms": started.elapsed().as_millis() as u64}))
    })
}

pub fn close(pool: &Pool, req: &Value) -> Res<Value> {
    if get_bool(req, "all", false) || req.get("handle").map(|h| h.is_null()).unwrap_or(true) {
        return Ok(json!({"closed": pool.close_all()}));
    }
    let h = handle_of(req)?;
    Ok(json!({"closed": pool.remove(h) as u8}))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn dsn() {
        assert_eq!(parse_dsn("db.intern@lager").unwrap(), ("db.intern".into(), None, Some("lager".into())));
        assert_eq!(parse_dsn("127.0.0.1:13306@test").unwrap(), ("127.0.0.1".into(), Some(13306), Some("test".into())));
        assert_eq!(parse_dsn("[::1]:3307@x").unwrap(), ("::1".into(), Some(3307), Some("x".into())));
        assert_eq!(parse_dsn("@x").unwrap(), ("localhost".into(), None, Some("x".into())));
        assert_eq!(parse_dsn("/tmp/my.sock@x").unwrap(), ("/tmp/my.sock".into(), None, Some("x".into())));
        assert_eq!(parse_dsn("host").unwrap(), ("host".into(), None, None));
        assert!(parse_dsn("host:abc@x").is_err());
        assert!(parse_dsn("host:0@x").is_err());
    }

    #[test]
    fn angaben() {
        let s = spec_from(&json!({"dsn":"127.0.0.1:13306@test","user":"u","password":"p"})).unwrap();
        assert_eq!((s.host.as_str(), s.port, s.database.as_deref(), s.tls), ("127.0.0.1", 13306, Some("test"), Tls::Off));
        let s = spec_from(&json!({"host":"db.example.com","user":"u","port":"3307"})).unwrap();
        assert_eq!((s.port, s.tls), (3307, Tls::Verify));
        let s = spec_from(&json!({"host":"db.example.com","user":"u","port":"","tls":"require"})).unwrap();
        assert_eq!((s.port, s.tls), (3306, Tls::Require));
        let s = spec_from(&json!({"socket":"/tmp/x.sock","user":"u","tls":"verify"})).unwrap();
        assert_eq!((s.host.as_str(), s.socket.as_deref(), s.tls), ("/tmp/x.sock", Some("/tmp/x.sock"), Tls::Off));
        assert!(spec_from(&json!({"user":"u"})).is_err());
        assert!(spec_from(&json!({"host":"h"})).is_err());
        assert!(spec_from(&json!({"host":"h","user":"u","port":70000})).is_err());
        assert!(spec_from(&json!({"host":"h","user":"u","tls":"vielleicht"})).is_err());
        let s = spec_from(&json!({"host":"h","user":"u","connectTimeoutMs":1,"idleMinutes":0})).unwrap();
        assert_eq!((s.connect_timeout, s.idle), (Duration::from_millis(1000), Duration::from_secs(60)));
    }

    #[test]
    fn parameter() {
        // wie aus der Anfragezeile gelesen: 1.50 bleibt als Text erhalten (arbitrary_precision)
        let v: Value = serde_json::from_str(r#"[1, -2, "ä", null, true, 1.50, 18446744073709551615, {"base64":"AP8="}, {"a":1}]"#).unwrap();
        match to_params(Some(&v)).unwrap() {
            Params::Positional(v) => {
                assert_eq!(v[0], My::Int(1));
                assert_eq!(v[1], My::Int(-2));
                assert_eq!(v[2], My::Bytes("ä".as_bytes().to_vec()));
                assert_eq!(v[3], My::NULL);
                assert_eq!(v[4], My::Int(1));
                assert_eq!(v[5], My::Bytes(b"1.50".to_vec()));
                assert_eq!(v[6], My::UInt(u64::MAX));
                assert_eq!(v[7], My::Bytes(vec![0, 255]));
                assert_eq!(v[8], My::Bytes(br#"{"a":1}"#.to_vec()));
            }
            other => panic!("{other:?}"),
        }
        assert!(matches!(to_params(Some(&json!({":id": 5}))).unwrap(), Params::Named(m) if m[&b"id".to_vec()] == My::Int(5)));
        assert!(matches!(to_params(Some(&json!([]))).unwrap(), Params::Empty));
        assert!(to_params(Some(&json!("x"))).is_err());
    }

    #[test]
    fn werte() {
        use ColumnType::*;
        let int = Column::new(MYSQL_TYPE_LONG).with_character_set(63);
        let dec = Column::new(MYSQL_TYPE_NEWDECIMAL).with_character_set(63);
        let txt = Column::new(MYSQL_TYPE_VAR_STRING).with_character_set(255);
        let bin = Column::new(MYSQL_TYPE_BLOB).with_character_set(63);
        let date = Column::new(MYSQL_TYPE_DATE).with_character_set(63);
        let dt = Column::new(MYSQL_TYPE_DATETIME).with_character_set(63);
        let bit = Column::new(MYSQL_TYPE_BIT).with_character_set(63);
        assert_eq!(cell(My::Bytes(b"42".to_vec()), &int), json!(42));
        assert_eq!(cell(My::Bytes(b"0042".to_vec()), &int), json!(42));
        assert_eq!(cell(My::Bytes(b"12345678901234567890.0100".to_vec()), &dec).to_string(), "12345678901234567890.0100");
        assert_eq!(cell(My::Bytes(b"-0.50".to_vec()), &dec).to_string(), "-0.50");
        assert_eq!(cell(My::Bytes("Grüße".as_bytes().to_vec()), &txt), json!("Grüße"));
        assert_eq!(cell(My::Bytes(vec![0, 255]), &bin), json!("AP8="));
        assert_eq!(cell(My::Date(2026, 12, 9, 0, 0, 0, 0), &date), json!("2026-12-09"));
        assert_eq!(cell(My::Date(2026, 12, 9, 0, 0, 0, 0), &dt), json!("2026-12-09 00:00:00"));
        assert_eq!(cell(My::Date(2026, 12, 9, 8, 5, 3, 120), &dt), json!("2026-12-09 08:05:03.000120"));
        assert_eq!(cell(My::Time(true, 1, 2, 3, 4, 0), &dt), json!("-26:03:04"));
        assert_eq!(cell(My::Bytes(vec![1, 2]), &bit), json!(258));
        assert_eq!(cell(My::Double(0.1), &dec).to_string(), "0.1");
        assert_eq!(cell(My::NULL, &txt), Value::Null);
        assert_eq!(type_name(&bin), "BLOB");
        assert_eq!(type_name(&Column::new(MYSQL_TYPE_BLOB).with_character_set(255)), "TEXT");
        assert_eq!(cell_text(My::NULL, &txt), "");
    }

    #[test]
    fn sammler_text() {
        let c = [Column::new(ColumnType::MYSQL_TYPE_LONG), Column::new(ColumnType::MYSQL_TYPE_VAR_STRING).with_character_set(255)];
        let mut k = Collector::new(Format::Text, 2, "\t", "\r");
        k.push(vec![My::Bytes(b"1".to_vec()), My::Bytes(b"a".to_vec())], &c);
        k.push(vec![My::Bytes(b"2".to_vec()), My::NULL], &c);
        k.push(vec![My::Bytes(b"3".to_vec()), My::NULL], &c);
        assert_eq!(k.text, "1\ta\r2\t");
        assert!(k.truncated);
        assert_eq!(k.count, 2);
    }
}
