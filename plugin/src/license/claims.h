// gFM Core – Lizenzmodul: Ansprüche (JSON) lesen wie die Referenz des Lizenzservers (PHP json_decode)
#pragma once

#include <string>

#include "util/util.h"

namespace gfm::license {

// Wert eines Schlüssels; bei doppelten Schlüsseln gilt wie in PHP der letzte. nullptr, wenn o kein Objekt ist
// oder der Schlüssel fehlt.
const json::Value* claim(const json::Value& o, const std::string& key);
// fehlt oder JSON null
bool claim_null(const json::Value& o, const std::string& key);
bool claim_is_string(const json::Value& o, const std::string& key);
std::string claim_string(const json::Value& o, const std::string& key);  // leer, wenn kein String
// Ganze Zahl wie PHP is_int: JSON-Zahl ohne Bruch und Exponent, die in int64 passt.
bool claim_int(const json::Value& o, const std::string& key, long long& out);
bool value_int(const json::Value* v, long long& out);
// Zeitpunkt „YYYY-MM-DDTHH:MM:SSZ“ (UTC) → Unix-Sekunden; false bei anderem Format oder ungültigem Datum.
bool parse_utc(const json::Value* v, long long& out);
std::string format_utc(long long unixSeconds);

}  // namespace gfm::license
