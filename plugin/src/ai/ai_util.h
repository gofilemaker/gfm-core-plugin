// gFM Core – Modul AI: SDK-freie Hilfen (Nachrichten, Optionen, Script-Werkzeuge, Bilder, Vektoren)
//
// Getrennt von modules/ai/ai_module.cpp, damit die Unit-Tests sie ohne FileMaker-SDK prüfen können.
#pragma once

#include <functional>
#include <map>
#include <set>
#include <string>

#include "util/util.h"

namespace gfm::ai {

// Nachrichten: JSON-Array oder -Objekt (Verlauf im OpenAI- bzw. Ollama-Format) oder schlichter Text (eine
// Nutzernachricht). Text, der nur wie JSON aussieht, bleibt Text.
json::Value messages_value(const std::string& text);

// Bekannte Schlüssel der Optionen von AI.Chat, AI.Generate, AI.JSON, AI.Embed, AI.Vision, AI.Start und
// AI.StartBatch; ein unbekannter Schlüssel wirft INVALID_PARAMETER (Tippfehler sollen auffallen).
void check_options(const json::Value& options);
// Schlüssel, die nur das Plugin auswertet und die nicht an die Engine gehen.
void strip_plugin_keys(json::Value& request);

// Script-Werkzeuge (type "script") einer Anfrage: prüft jedes gegen die Freigabe (allowed(datei, script)),
// entfernt script und file aus der Definition und liefert Werkzeugname → (Datei, Script). Ohne file gilt
// currentFile, ohne script der Werkzeugname. Nicht freigegeben: AI_SCRIPT_NOT_ALLOWED.
struct ScriptRef {
    std::string file, script;
};
std::map<std::string, ScriptRef> script_tools(json::Value& request, const std::string& currentFile,
                                              const std::function<bool(const std::string&, const std::string&)>& allowed);

// Liste für AI.AllowScripts: JSON-Array oder ein Name je Zeile (Leerraum am Rand wird entfernt).
std::set<std::string> parse_script_list(const std::string& text);

// Bildtyp aus den ersten Bytes: image/png, image/jpeg, image/gif, image/webp oder leer.
std::string image_mime(const std::string& bytes);
// data:<mime>;base64,<daten> zerlegen; false, wenn es keine solche Adresse ist.
bool parse_data_url(const std::string& url, std::string& mime, std::string& base64);
// Bildteil für Nachrichten: {"type":"image","mime":…,"data":…[,"width","height"]}
json::Value image_part(const std::string& mime, const std::string& base64, int width, int height);

// AI.AddMessage: Nachricht an einen Verlauf (OpenAI-Format) anhängen. content: Text, Ergebnis von AI.Chat (bei
// role assistant) oder eine fertige Nachricht (Objekt mit role). options: images (Bildteile, Base64 oder
// data:-URLs), toolCallId (Pflicht bei role tool), name.
json::Value add_message(const std::string& history, const std::string& role, const std::string& content,
                        const json::Value& options);

// Kosinus-Ähnlichkeit zweier Vektoren als JSON-Arrays von Zahlen (gleiche Länge, kein Nullvektor).
double cosine_similarity(const std::string& a, const std::string& b);

}  // namespace gfm::ai
