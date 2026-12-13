//! Nachrichten bauen (lettre) und lesen (mail-parser).

use crate::address::{check, split_display, split_list};
use crate::proto::{b64_decode, b64_encode, code, crlf, get_bool, get_str, get_text, invalid, io_error, MailError, Res};
use lettre::message::header::{ContentType, HeaderName, HeaderValue};
use lettre::message::{Attachment, Mailbox, MultiPart, MultiPartBuilder, SinglePart};
use lettre::Message;
use mail_parser::{AddressList, HeaderForm, MessageParser};
use serde_json::{json, Map, Value};
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

pub struct Built {
    pub raw: Vec<u8>,
    pub message_id: String,
    pub from: String,
    pub recipients: Vec<String>,
}

// ---- Adressen ----

fn mailbox(input: &str) -> Res<Mailbox> {
    let (name, addr) = split_display(input);
    let c = check(&addr);
    if !c.valid {
        return Err(invalid(format!("Adresse ungültig: {input} ({})", c.reason)));
    }
    let a: lettre::Address = c.address.parse().map_err(|_| invalid(format!("Adresse ungültig: {input}")))?;
    Ok(Mailbox::new(if name.is_empty() { None } else { Some(name) }, a))
}

fn mailboxes(v: Option<&Value>, key: &str) -> Res<Vec<Mailbox>> {
    let Some(v) = v else { return Ok(vec![]) };
    let mut out = vec![];
    match v {
        Value::Null => {}
        Value::String(s) => {
            for item in split_list(s) {
                out.push(mailbox(&item)?);
            }
        }
        Value::Object(_) => {
            let addr = get_text(v, "address").ok_or_else(|| invalid(format!("{key}: address fehlt")))?;
            let mut m = mailbox(&addr)?;
            if let Some(n) = get_text(v, "name") {
                m.name = Some(n);
            }
            out.push(m);
        }
        Value::Array(a) => {
            for x in a {
                out.extend(mailboxes(Some(x), key)?);
            }
        }
        _ => return Err(invalid(format!("{key}: Text, Objekt oder Liste erwartet"))),
    }
    Ok(out)
}

// ---- Anhänge ----

pub fn guess_type(filename: &str) -> &'static str {
    let ext = Path::new(filename).extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
    match ext.as_str() {
        "pdf" => "application/pdf",
        "png" => "image/png",
        "jpg" | "jpeg" => "image/jpeg",
        "gif" => "image/gif",
        "webp" => "image/webp",
        "svg" => "image/svg+xml",
        "txt" => "text/plain; charset=utf-8",
        "csv" => "text/csv; charset=utf-8",
        "htm" | "html" => "text/html; charset=utf-8",
        "xml" => "application/xml",
        "json" => "application/json",
        "ics" => "text/calendar; charset=utf-8",
        "vcf" => "text/vcard; charset=utf-8",
        "eml" => "message/rfc822",
        "zip" => "application/zip",
        "doc" => "application/msword",
        "docx" => "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
        "xls" => "application/vnd.ms-excel",
        "xlsx" => "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
        "odt" => "application/vnd.oasis.opendocument.text",
        "ods" => "application/vnd.oasis.opendocument.spreadsheet",
        _ => "application/octet-stream",
    }
}

struct Att {
    filename: String,
    content_type: ContentType,
    data: Vec<u8>,
    content_id: String,
    inline: bool,
}

fn load_attachments(msg: &Value) -> Res<Vec<Att>> {
    let mut out = vec![];
    let Some(list) = msg.get("attachments") else { return Ok(out) };
    let Some(list) = list.as_array() else { return Err(invalid("attachments muss eine Liste sein")) };
    for (i, a) in list.iter().enumerate() {
        let path = get_text(a, "path");
        let data = if let Some(b) = get_str(a, "base64") {
            b64_decode(b, &format!("attachments[{i}].base64"))?
        } else if let Some(p) = &path {
            if !Path::new(p).is_absolute() {
                return Err(invalid(format!("attachments[{i}].path muss absolut sein")));
            }
            std::fs::read(p).map_err(|e| {
                if e.kind() == std::io::ErrorKind::NotFound {
                    MailError::new(code::NOT_FOUND, format!("Anhang nicht gefunden: {p}"))
                } else {
                    io_error(e, "Anhang lesen")
                }
            })?
        } else if let Some(t) = get_str(a, "text") {
            t.as_bytes().to_vec()
        } else {
            return Err(invalid(format!("attachments[{i}]: base64, path oder text fehlt")));
        };
        let filename = get_text(a, "filename")
            .or_else(|| path.as_ref().and_then(|p| Path::new(p).file_name().map(|f| f.to_string_lossy().into_owned())))
            .unwrap_or_else(|| format!("anhang-{}", i + 1));
        let ct_text = get_text(a, "contentType").unwrap_or_else(|| guess_type(&filename).to_string());
        let content_type =
            ContentType::parse(&ct_text).map_err(|_| invalid(format!("attachments[{i}].contentType ungültig: {ct_text}")))?;
        let content_id = get_text(a, "contentId").unwrap_or_default().trim_matches(|c| c == '<' || c == '>').to_string();
        let inline = get_bool(a, "inline", !content_id.is_empty());
        out.push(Att { filename, content_type, data, content_id, inline });
    }
    Ok(out)
}

fn att_part(a: Att) -> SinglePart {
    if a.inline {
        let cid = if a.content_id.is_empty() { a.filename.clone() } else { a.content_id };
        Attachment::new_inline_with_name(cid, a.filename).body(a.data, a.content_type)
    } else {
        Attachment::new(a.filename).body(a.data, a.content_type)
    }
}

enum Part {
    S(SinglePart),
    M(MultiPart),
}

fn start(b: MultiPartBuilder, p: Part) -> MultiPart {
    match p {
        Part::S(s) => b.singlepart(s),
        Part::M(m) => b.multipart(m),
    }
}

fn add(mp: MultiPart, p: Part) -> MultiPart {
    match p {
        Part::S(s) => mp.singlepart(s),
        Part::M(m) => mp.multipart(m),
    }
}

fn header_line(s: &str) -> String {
    s.replace(['\r', '\n'], " ").trim().to_string()
}

fn parse_date(s: &str) -> Res<SystemTime> {
    let dt = chrono::DateTime::parse_from_rfc3339(s.trim())
        .or_else(|_| chrono::DateTime::parse_from_rfc2822(s.trim()))
        .map_err(|_| invalid(format!("date ungültig: {s} (RFC 3339 oder RFC 2822)")))?;
    let secs = dt.timestamp();
    if secs < 0 {
        return Err(invalid("date vor 1970"));
    }
    Ok(UNIX_EPOCH + std::time::Duration::from_secs(secs as u64))
}

fn new_message_id(domain: &str) -> String {
    use std::collections::hash_map::RandomState;
    use std::hash::{BuildHasher, Hasher};
    let t = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0);
    let mut h = RandomState::new().build_hasher();
    h.write_u128(t);
    h.write_u32(std::process::id());
    let r1 = h.finish();
    let mut h2 = RandomState::new().build_hasher();
    h2.write_u64(r1);
    format!("<{:x}.{:016x}{:016x}@{}>", t, r1, h2.finish(), domain)
}

const RESERVED: [&str; 12] = ["content-type", "content-transfer-encoding", "mime-version", "from", "to", "cc", "bcc",
                              "subject", "date", "message-id", "reply-to", "sender"];

pub fn build(msg: &Value) -> Res<Built> {
    if !msg.is_object() {
        return Err(invalid("'message' muss ein JSON-Objekt sein"));
    }
    let from = mailboxes(msg.get("from"), "from")?;
    let Some(from) = from.into_iter().next() else { return Err(invalid("message.from fehlt")) };
    let to = mailboxes(msg.get("to"), "to")?;
    let cc = mailboxes(msg.get("cc"), "cc")?;
    let bcc = mailboxes(msg.get("bcc"), "bcc")?;
    if to.is_empty() && cc.is_empty() && bcc.is_empty() {
        return Err(invalid("Kein Empfänger (to, cc oder bcc)"));
    }
    let domain = from.email.domain().to_string();
    let message_id = match get_text(msg, "messageId") {
        Some(id) => {
            let id = header_line(&id);
            if id.starts_with('<') { id } else { format!("<{id}>") }
        }
        None => new_message_id(&domain),
    };
    let mut b = Message::builder().from(from).message_id(Some(message_id.clone()));
    for m in to {
        b = b.to(m);
    }
    for m in cc {
        b = b.cc(m);
    }
    for m in bcc {
        b = b.bcc(m);
    }
    for m in mailboxes(msg.get("replyTo"), "replyTo")? {
        b = b.reply_to(m);
    }
    b = b.subject(header_line(get_str(msg, "subject").unwrap_or("")));
    b = match get_text(msg, "date") {
        Some(d) => b.date(parse_date(&d)?),
        None => b.date_now(),
    };
    if let Some(v) = get_text(msg, "inReplyTo") {
        b = b.in_reply_to(header_line(&v));
    }
    if let Some(v) = get_text(msg, "references") {
        b = b.references(header_line(&v));
    }
    if let Some(p) = get_text(msg, "priority") {
        let (xp, imp) = match p.to_ascii_lowercase().as_str() {
            "1" | "2" | "high" | "hoch" => ("1 (Highest)", "high"),
            "4" | "5" | "low" | "niedrig" => ("5 (Lowest)", "low"),
            _ => ("3 (Normal)", "normal"),
        };
        b = b.raw_header(HeaderValue::new(HeaderName::new_from_ascii_str("X-Priority"), xp.into()));
        b = b.raw_header(HeaderValue::new(HeaderName::new_from_ascii_str("Importance"), imp.into()));
    }
    if let Some(r) = get_text(msg, "readReceiptTo") {
        let m = mailbox(&r)?;
        b = b.raw_header(HeaderValue::new(HeaderName::new_from_ascii_str("Disposition-Notification-To"), m.to_string()));
    }
    if let Some(h) = msg.get("headers") {
        let Some(obj) = h.as_object() else { return Err(invalid("headers muss ein Objekt sein")) };
        for (k, v) in obj {
            if RESERVED.contains(&k.to_ascii_lowercase().as_str()) {
                return Err(invalid(format!("Kopfzeile {k} wird über eigene Felder gesetzt")));
            }
            let name = HeaderName::new_from_ascii(k.clone()).map_err(|_| invalid(format!("Kopfzeilenname ungültig: {k}")))?;
            let value = crate::proto::text_of(v).unwrap_or_default();
            b = b.raw_header(HeaderValue::new(name, header_line(&value)));
        }
    }
    if get_bool(msg, "keepBcc", false) {
        b = b.keep_bcc();
    }

    let text = get_str(msg, "text").map(crlf);
    let html = get_str(msg, "html").map(crlf);
    let atts = load_attachments(msg)?;
    let (mut inline, mut regular): (Vec<Att>, Vec<Att>) = atts.into_iter().partition(|a| a.inline);
    if html.is_none() {
        regular.append(&mut inline); // ohne HTML gibt es nichts, worauf cid:-Verweise zeigen
    }
    let html_part = html.map(|h| {
        if inline.is_empty() {
            Part::S(SinglePart::html(h))
        } else {
            let mut mp = MultiPart::related().singlepart(SinglePart::html(h));
            for a in inline.drain(..) {
                mp = mp.singlepart(att_part(a));
            }
            Part::M(mp)
        }
    });
    let text_part = text.map(|t| Part::S(SinglePart::plain(t)));
    let body = match (text_part, html_part) {
        (Some(t), Some(h)) => Part::M(add(start(MultiPart::alternative(), t), h)),
        (Some(t), None) => t,
        (None, Some(h)) => h,
        (None, None) => Part::S(SinglePart::plain(String::new())),
    };
    let body = if regular.is_empty() {
        body
    } else {
        let mut mp = start(MultiPart::mixed(), body);
        for a in regular {
            mp = mp.singlepart(att_part(a));
        }
        Part::M(mp)
    };
    let message = match body {
        Part::S(s) => b.singlepart(s),
        Part::M(m) => b.multipart(m),
    }
    .map_err(|e| invalid(format!("Nachricht nicht erzeugbar: {e}")))?;
    let env = message.envelope();
    let recipients = env.to().iter().map(|a| a.to_string()).collect();
    let from = env.from().map(|a| a.to_string()).unwrap_or_default();
    Ok(Built { raw: message.formatted(), message_id, from, recipients })
}

// ---- Lesen ----

fn addresses(list: Option<AddressList<'_>>) -> Value {
    let Some(list) = list else { return json!([]) };
    Value::Array(
        list.mailboxes()
            .map(|m| json!({"name": m.name().unwrap_or(""), "address": m.address().unwrap_or("")}))
            .collect(),
    )
}

pub fn sanitize_filename(name: &str) -> String {
    let mut s: String = name
        .chars()
        .map(|c| if c.is_control() || "/\\:*?\"<>|".contains(c) { '_' } else { c })
        .collect();
    s = s.trim().trim_matches('.').trim().to_string();
    if s.is_empty() {
        s = "anhang".into();
    }
    if s.chars().count() > 150 {
        let p = Path::new(&s);
        let ext = p.extension().map(|e| format!(".{}", e.to_string_lossy())).unwrap_or_default();
        let stem: String = s.chars().take(150 - ext.chars().count().min(20)).collect();
        s = format!("{stem}{ext}");
    }
    s
}

/// Freier Dateiname im Ordner ("name.pdf", "name (2).pdf", …).
pub fn unique_path(dir: &Path, name: &str) -> PathBuf {
    let p = dir.join(name);
    if !p.exists() {
        return p;
    }
    let path = Path::new(name);
    let stem = path.file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_else(|| name.to_string());
    let ext = path.extension().map(|e| format!(".{}", e.to_string_lossy())).unwrap_or_default();
    for n in 2.. {
        let q = dir.join(format!("{stem} ({n}){ext}"));
        if !q.exists() {
            return q;
        }
    }
    unreachable!()
}

pub fn save_dir(opts: &Value) -> Res<Option<PathBuf>> {
    let Some(d) = get_text(opts, "saveDir") else { return Ok(None) };
    let p = PathBuf::from(&d);
    if !p.is_absolute() {
        return Err(invalid("saveDir muss ein absoluter Pfad sein"));
    }
    std::fs::create_dir_all(&p).map_err(|e| io_error(e, "saveDir anlegen"))?;
    Ok(Some(p))
}

/// opts: attachments = "meta" (Vorgabe) | "base64" | "save" (mit saveDir), headers = true/false
pub fn parse(raw: &[u8], opts: &Value) -> Res<Value> {
    let msg = MessageParser::new()
        .unknown_headers(HeaderForm::Text)
        .parse(raw)
        .ok_or_else(|| MailError::new(code::PARSE, "Nachricht nicht lesbar"))?;
    let mode = get_text(opts, "attachments").unwrap_or_else(|| "meta".into()).to_ascii_lowercase();
    if !["meta", "base64", "save", "none"].contains(&mode.as_str()) {
        return Err(invalid("attachments: meta, base64, save oder none"));
    }
    let dir = if mode == "save" {
        Some(save_dir(opts)?.ok_or_else(|| invalid("attachments \"save\" braucht saveDir"))?)
    } else {
        None
    };
    let has_html = msg.html_body().any(|p| p.is_content_type("text", "html"));
    let has_text = msg.text_body().any(|p| p.is_content_type("text", "plain"));
    let mut out = Map::new();
    out.insert("messageId".into(), json!(msg.message_id().unwrap_or("")));
    out.insert("subject".into(), json!(msg.subject().unwrap_or("")));
    out.insert("date".into(), json!(msg.date().map(|d| d.to_rfc3339()).unwrap_or_default()));
    out.insert("from".into(), addresses(msg.from()));
    out.insert("to".into(), addresses(msg.to()));
    out.insert("cc".into(), addresses(msg.cc()));
    out.insert("bcc".into(), addresses(msg.bcc()));
    out.insert("replyTo".into(), addresses(msg.reply_to()));
    out.insert("inReplyTo".into(), json!(msg.in_reply_to().map(|l| l.iter().map(|s| s.to_string()).collect::<Vec<_>>()).unwrap_or_default()));
    out.insert("references".into(), json!(msg.references().map(|l| l.iter().map(|s| s.to_string()).collect::<Vec<_>>()).unwrap_or_default()));
    out.insert("text".into(), json!(msg.body_text(0).map(|c| c.into_owned()).unwrap_or_default()));
    out.insert("textFromHtml".into(), json!(!has_text && has_html));
    out.insert("html".into(), json!(if has_html { msg.body_html(0).map(|c| c.into_owned()).unwrap_or_default() } else { String::new() }));
    out.insert("size".into(), json!(raw.len()));
    if get_bool(opts, "headers", true) {
        let hs: Vec<Value> = msg
            .headers()
            .iter()
            .map(|h| {
                let raw_v = String::from_utf8_lossy(h.raw_value()).into_owned();
                let unfolded = raw_v.replace("\r\n", "").replace('\n', "");
                let value = h.value().as_text().map(|t| t.to_string()).unwrap_or_else(|| unfolded.trim().to_string());
                json!({"name": h.raw_name(), "value": value})
            })
            .collect();
        out.insert("headers".into(), Value::Array(hs));
    }
    let mut atts = vec![];
    if mode != "none" {
        for (i, part) in msg.attachments().enumerate() {
            let ct = part
                .content_type()
                .map(|c| match c.subtype() {
                    Some(s) => format!("{}/{}", c.ctype(), s),
                    None => c.ctype().to_string(),
                })
                .unwrap_or_else(|| "application/octet-stream".into())
                .to_ascii_lowercase();
            let default_name = if ct == "message/rfc822" { format!("nachricht-{}.eml", i + 1) } else { format!("anhang-{}", i + 1) };
            let filename = part.attachment_name().map(|s| s.to_string()).unwrap_or(default_name);
            let data = part.decoded();
            let mut a = Map::new();
            a.insert("index".into(), json!(i));
            a.insert("filename".into(), json!(filename));
            a.insert("contentType".into(), json!(ct));
            a.insert("size".into(), json!(data.len()));
            a.insert("contentId".into(), json!(part.content_id().unwrap_or("")));
            a.insert("inline".into(), json!(part.is_inline()));
            match mode.as_str() {
                "base64" => {
                    a.insert("base64".into(), json!(b64_encode(&data)));
                }
                "save" => {
                    let d = dir.as_ref().expect("saveDir");
                    let p = unique_path(d, &sanitize_filename(&filename));
                    std::fs::write(&p, &data).map_err(|e| io_error(e, "Anhang speichern"))?;
                    a.insert("path".into(), json!(p.to_string_lossy()));
                }
                _ => {}
            }
            atts.push(Value::Object(a));
        }
    }
    out.insert("hasAttachments".into(), json!(!atts.is_empty() || msg.has_attachments()));
    out.insert("attachments".into(), Value::Array(atts));
    Ok(Value::Object(out))
}

/// Nur die Kopfzeilen (für Listen): Betreff, Absender, Datum …
pub fn parse_headers(raw: &[u8]) -> Map<String, Value> {
    let mut out = Map::new();
    let Some(msg) = MessageParser::new().parse_headers(raw) else { return out };
    out.insert("messageId".into(), json!(msg.message_id().unwrap_or("")));
    out.insert("subject".into(), json!(msg.subject().unwrap_or("")));
    out.insert("date".into(), json!(msg.date().map(|d| d.to_rfc3339()).unwrap_or_default()));
    out.insert("from".into(), addresses(msg.from()));
    out.insert("to".into(), addresses(msg.to()));
    out.insert("cc".into(), addresses(msg.cc()));
    out.insert("inReplyTo".into(), json!(msg.in_reply_to().and_then(|l| l.first().map(|s| s.to_string())).unwrap_or_default()));
    let mixed = msg.content_type().map(|c| c.ctype().eq_ignore_ascii_case("multipart") && c.subtype().map(|s| s.eq_ignore_ascii_case("mixed")).unwrap_or(false)).unwrap_or(false);
    out.insert("hasAttachments".into(), json!(mixed));
    out
}

/// Rohnachricht aus req.raw (Base64) oder req.path (EML-Datei).
pub fn raw_input(req: &Value) -> Res<Vec<u8>> {
    if let Some(b) = get_str(req, "raw") {
        return b64_decode(b, "raw");
    }
    if let Some(p) = get_text(req, "path") {
        if !Path::new(&p).is_absolute() {
            return Err(invalid("path muss absolut sein"));
        }
        return std::fs::read(&p).map_err(|e| {
            if e.kind() == std::io::ErrorKind::NotFound {
                MailError::new(code::NOT_FOUND, format!("Datei nicht gefunden: {p}"))
            } else {
                io_error(e, "EML lesen")
            }
        });
    }
    Err(invalid("raw (Base64) oder path fehlt"))
}

pub fn op_build(req: &Value) -> Res<Value> {
    let msg = req.get("message").ok_or_else(|| invalid("message fehlt"))?;
    let b = build(msg)?;
    let mut out = Map::new();
    out.insert("messageId".into(), json!(b.message_id));
    out.insert("size".into(), json!(b.raw.len()));
    out.insert("recipients".into(), json!(b.recipients));
    if let Some(p) = get_text(req, "path") {
        if !Path::new(&p).is_absolute() {
            return Err(invalid("path muss absolut sein"));
        }
        std::fs::write(&p, &b.raw).map_err(|e| io_error(e, "EML schreiben"))?;
        out.insert("path".into(), json!(p));
    } else {
        out.insert("raw".into(), json!(b64_encode(&b.raw)));
    }
    Ok(Value::Object(out))
}

pub fn op_parse(req: &Value) -> Res<Value> {
    let raw = raw_input(req)?;
    parse(&raw, req)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sample() -> Value {
        json!({
            "from": "Anna Müller <anna@test.local>",
            "to": "bert@test.local, \"Muster, Carla\" <carla@test.local>",
            "bcc": [{"name": "Geheim", "address": "dora@test.local"}],
            "subject": "Rechnung R-1\rmit Umlauten äöü",
            "text": "Hallo\rZeile 2",
            "html": "<p>Hallo <img src=\"cid:logo\"></p>",
            "headers": {"X-gFM-Beleg": "R-1 ä"},
            "priority": "high",
            "attachments": [
                {"filename": "rechnung.pdf", "base64": "JVBERi0xLjQK"},
                {"filename": "logo.png", "base64": "iVBORw0KGgo=", "contentId": "logo"},
                {"filename": "notiz.txt", "text": "Grüße"}
            ]
        })
    }

    #[test]
    fn bauen_und_lesen() {
        let b = build(&sample()).unwrap();
        let raw = String::from_utf8_lossy(&b.raw).to_string();
        assert!(b.message_id.ends_with("@test.local>"));
        assert_eq!(b.recipients.len(), 3);
        assert!(!raw.contains("dora@test.local"), "Bcc darf nicht in der Nachricht stehen");
        assert!(raw.contains("multipart/related"));
        assert!(raw.contains("X-Priority: 1 (Highest)"));
        let p = parse(&b.raw, &json!({"attachments": "base64"})).unwrap();
        assert_eq!(p["subject"], "Rechnung R-1 mit Umlauten äöü");
        assert_eq!(p["from"][0]["name"], "Anna Müller");
        assert_eq!(p["to"][1]["name"], "Muster, Carla");
        assert_eq!(p["text"], "Hallo\r\nZeile 2");
        assert!(p["html"].as_str().unwrap().contains("cid:logo"));
        assert_eq!(p["messageId"].as_str().unwrap(), b.message_id.trim_matches(|c| c == '<' || c == '>'));
        let atts = p["attachments"].as_array().unwrap();
        assert_eq!(atts.len(), 3);
        let pdf = atts.iter().find(|a| a["filename"] == "rechnung.pdf").unwrap();
        assert_eq!(pdf["base64"], "JVBERi0xLjQK");
        assert_eq!(pdf["contentType"], "application/pdf");
        let logo = atts.iter().find(|a| a["filename"] == "logo.png").unwrap();
        assert_eq!(logo["contentId"], "logo");
        let txt = atts.iter().find(|a| a["filename"] == "notiz.txt").unwrap();
        assert_eq!(crate::proto::b64_decode(txt["base64"].as_str().unwrap(), "t").unwrap(), "Grüße".as_bytes());
        let h = p["headers"].as_array().unwrap();
        assert!(h.iter().any(|x| x["name"] == "X-gFM-Beleg" && x["value"] == "R-1 ä"));
    }

    #[test]
    fn speichern() {
        let b = build(&sample()).unwrap();
        let dir = std::env::temp_dir().join(format!("gfm-mail-save-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let opts = json!({"attachments": "save", "saveDir": dir.to_string_lossy()});
        let p1 = parse(&b.raw, &opts).unwrap();
        let p2 = parse(&b.raw, &opts).unwrap();
        let pdf = |p: &Value| {
            p["attachments"].as_array().unwrap().iter().find(|a| a["filename"] == "rechnung.pdf").unwrap()["path"]
                .as_str().unwrap().to_string()
        };
        let (a1, a2) = (pdf(&p1), pdf(&p2));
        assert_ne!(a1, a2);
        assert!(a2.ends_with("rechnung (2).pdf"));
        assert_eq!(std::fs::read(&a1).unwrap(), b"%PDF-1.4\n");
        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn fehler() {
        assert!(build(&json!({"to": "a@test.local"})).is_err());
        assert!(build(&json!({"from": "a@test.local"})).is_err());
        assert!(build(&json!({"from": "kaputt", "to": "a@test.local"})).is_err());
        assert!(build(&json!({"from": "a@test.local", "to": "b@test.local", "headers": {"Subject": "x"}})).is_err());
        assert!(build(&json!({"from": "a@test.local", "to": "b@test.local", "attachments": [{"path": "rel.pdf"}]})).is_err());
        assert!(parse(b"", &json!({})).is_err() || parse(b"", &json!({})).is_ok());
    }

    #[test]
    fn dateinamen() {
        assert_eq!(sanitize_filename("../a/b:c?.pdf"), "_a_b_c_.pdf");
        assert_eq!(sanitize_filename("  "), "anhang");
        assert_eq!(guess_type("X.PDF"), "application/pdf");
    }
}
