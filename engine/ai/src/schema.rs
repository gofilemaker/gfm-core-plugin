//! Prüfung strukturierter Antworten gegen ein JSON-Schema (Teilmenge, wie sie für Modellausgaben üblich ist):
//! `type` (auch Liste), `properties`, `required`, `additionalProperties: false`, `items`, `enum`, `const`,
//! `minItems`/`maxItems`, `minLength`/`maxLength`, `minimum`/`maximum`, `anyOf`/`oneOf`, `nullable`.
//! `$ref` und Formate werden nicht geprüft.

use serde_json::Value;

fn type_ok(v: &Value, t: &str) -> bool {
    match t {
        "string" => v.is_string(),
        "number" => v.is_number(),
        "integer" => v.as_f64().map(|f| f.fract() == 0.0).unwrap_or(false),
        "boolean" => v.is_boolean(),
        "object" => v.is_object(),
        "array" => v.is_array(),
        "null" => v.is_null(),
        _ => true,
    }
}

pub fn validate(v: &Value, schema: &Value) -> Vec<String> {
    let mut out = vec![];
    check(v, schema, "$", &mut out);
    out.truncate(20);
    out
}

fn check(v: &Value, s: &Value, path: &str, out: &mut Vec<String>) {
    let Some(o) = s.as_object() else { return };
    if v.is_null() && o.get("nullable").and_then(Value::as_bool) == Some(true) {
        return;
    }
    if let Some(any) = o.get("anyOf").or_else(|| o.get("oneOf")).and_then(Value::as_array) {
        if !any.iter().any(|alt| validate(v, alt).is_empty()) {
            out.push(format!("{path}: passt zu keiner erlaubten Form"));
        }
    }
    match o.get("type") {
        Some(Value::String(t)) if !type_ok(v, t) => {
            out.push(format!("{path}: {t} erwartet"));
            return;
        }
        Some(Value::Array(ts)) if !ts.iter().filter_map(Value::as_str).any(|t| type_ok(v, t)) => {
            out.push(format!("{path}: Typ passt nicht"));
            return;
        }
        _ => {}
    }
    if let Some(e) = o.get("enum").and_then(Value::as_array) {
        if !e.contains(v) {
            out.push(format!("{path}: Wert nicht erlaubt"));
        }
    }
    if let Some(c) = o.get("const") {
        if c != v {
            out.push(format!("{path}: Wert muss {c} sein"));
        }
    }
    if let Some(s) = v.as_str() {
        let n = s.chars().count() as u64;
        if o.get("minLength").and_then(Value::as_u64).map(|m| n < m).unwrap_or(false) {
            out.push(format!("{path}: zu kurz"));
        }
        if o.get("maxLength").and_then(Value::as_u64).map(|m| n > m).unwrap_or(false) {
            out.push(format!("{path}: zu lang"));
        }
    }
    if let Some(x) = v.as_f64() {
        if o.get("minimum").and_then(Value::as_f64).map(|m| x < m).unwrap_or(false) {
            out.push(format!("{path}: kleiner als erlaubt"));
        }
        if o.get("maximum").and_then(Value::as_f64).map(|m| x > m).unwrap_or(false) {
            out.push(format!("{path}: größer als erlaubt"));
        }
    }
    if let Some(obj) = v.as_object() {
        let props = o.get("properties").and_then(Value::as_object);
        if let Some(req) = o.get("required").and_then(Value::as_array) {
            for r in req.iter().filter_map(Value::as_str) {
                if !obj.contains_key(r) {
                    out.push(format!("{path}.{r}: fehlt"));
                }
            }
        }
        for (k, val) in obj {
            match props.and_then(|p| p.get(k)) {
                Some(ps) => check(val, ps, &format!("{path}.{k}"), out),
                None => {
                    if o.get("additionalProperties") == Some(&Value::Bool(false)) {
                        out.push(format!("{path}.{k}: nicht vorgesehen"));
                    }
                }
            }
        }
    }
    if let Some(arr) = v.as_array() {
        let n = arr.len() as u64;
        if o.get("minItems").and_then(Value::as_u64).map(|m| n < m).unwrap_or(false) {
            out.push(format!("{path}: zu wenige Einträge"));
        }
        if o.get("maxItems").and_then(Value::as_u64).map(|m| n > m).unwrap_or(false) {
            out.push(format!("{path}: zu viele Einträge"));
        }
        if let Some(items) = o.get("items") {
            for (i, it) in arr.iter().enumerate() {
                check(it, items, &format!("{path}[{i}]"), out);
            }
        }
    }
}

/// JSON aus einer Modellantwort lösen: ganzer Text, sonst ein ```json-Block, sonst der erste {…}/[…]-Bereich.
pub fn extract_json(text: &str) -> Option<Value> {
    let t = text.trim();
    if let Ok(v) = serde_json::from_str::<Value>(t) {
        return Some(v);
    }
    if let Some(start) = t.find("```") {
        let rest = &t[start + 3..];
        let rest = rest.strip_prefix("json").unwrap_or(rest);
        if let Some(end) = rest.find("```") {
            if let Ok(v) = serde_json::from_str::<Value>(rest[..end].trim()) {
                return Some(v);
            }
        }
    }
    for (open, close) in [('{', '}'), ('[', ']')] {
        if let (Some(a), Some(b)) = (t.find(open), t.rfind(close)) {
            if a < b {
                if let Ok(v) = serde_json::from_str::<Value>(&t[a..=b]) {
                    return Some(v);
                }
            }
        }
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn validates_common_schema() {
        let s = json!({"type": "object", "properties": {"name": {"type": "string", "minLength": 1}, "alter": {"type": "integer", "minimum": 0},
                       "tags": {"type": "array", "items": {"type": "string"}, "maxItems": 2}, "art": {"enum": ["a", "b"]}},
                       "required": ["name", "alter"], "additionalProperties": false});
        assert!(validate(&json!({"name": "Erika", "alter": 40, "tags": ["x"], "art": "a"}), &s).is_empty());
        let p = validate(&json!({"name": "", "alter": 1.5, "tags": ["x", "y", 3], "art": "c", "extra": 1}), &s);
        assert!(p.iter().any(|x| x.contains("$.name: zu kurz")));
        assert!(p.iter().any(|x| x.contains("$.alter: integer")));
        assert!(p.iter().any(|x| x.contains("$.tags: zu viele")));
        assert!(p.iter().any(|x| x.contains("$.tags[2]")));
        assert!(p.iter().any(|x| x.contains("$.art")));
        assert!(p.iter().any(|x| x.contains("$.extra")));
        assert!(validate(&json!({"name": "x"}), &s).iter().any(|x| x.contains("$.alter: fehlt")));
    }

    #[test]
    fn extracts_json_from_text() {
        assert_eq!(extract_json("{\"a\":1}").unwrap()["a"], 1);
        assert_eq!(extract_json("Hier:\n```json\n{\"a\":2}\n```").unwrap()["a"], 2);
        assert_eq!(extract_json("Ergebnis: {\"a\":3} fertig").unwrap()["a"], 3);
        assert!(extract_json("kein json").is_none());
    }
}
