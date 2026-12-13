// gFM Core – Zahlungsverkehr: GiroCode, Swiss QR, SEPA-Dateien, Kontoauszüge (ohne FileMaker-SDK, ohne Netz)
#pragma once

#include <string>

#include "image/image.h"
#include "util/util.h"

namespace gfm::biz {

// ---- QR-Codes für Zahlungen ----
// GiroCode (EPC069-12): gibt den Inhalt zurück (Zeilen mit LF). Wirft SEPA_INVALID mit detail.problems.
// p: name, iban, bic, amount, purpose, reference (RF/strukturiert), text (unstrukturiert), info, version ("002"|"001")
std::string girocode_payload(const json::Value& p);
// Swiss QR-Rechnung (Implementation Guidelines 2.4, Inhalt Version 0200): Inhalt mit LF. Wirft SEPA_INVALID.
std::string swissqr_payload(const json::Value& bill);
// Text für den Swiss QR Code: typografische Zeichen ersetzt, Umbrüche zu Leerzeichen, getrimmt. Zeichen außerhalb
// des erlaubten Satzes (IG 4.1.1) bleiben stehen und werden in *rejected gemeldet (leer = alles erlaubt).
std::string swissqr_text(const std::string& utf8, std::string* rejected);
// Schweizerkreuz in die Mitte des QR-Codes (7 mm von 46 mm, ohne Ruhezone).
void draw_swiss_cross(image::Bitmap& qr);

// RF-Gläubigerreferenz (ISO 11649) und QR-Referenz (27 Ziffern, Modulo 10 rekursiv)
bool check_rf_reference(const std::string& ref);
bool check_qr_reference(const std::string& ref);
std::string rf_reference(const std::string& base);  // "RF" + Prüfziffern + base (bis 21 Zeichen A–Z/0–9)

// SEPA-Zeichensatz: "epc" (Latin-Grundzeichensatz, Umlaute werden ae/oe/ue/ss) oder "dk" (Deutsche
// Kreditwirtschaft: zusätzlich ÄÖÜäöüß&*$%). Nicht darstellbare Zeichen werden umschrieben bzw. ".".
std::string sepa_text(const std::string& utf8, const std::string& charset);

// ---- SEPA-Dateien ----
// Überweisungen (pain.001.001.09 oder .03) bzw. Lastschriften (pain.008.001.08 oder .02) aus JSON.
// Wirft SEPA_INVALID mit detail.problems. now = Zeitpunkt für CreDtTm/MsgId (ISO, leer = jetzt).
std::string sepa_credit_transfer(const json::Value& data, const json::Value* options);
std::string sepa_direct_debit(const json::Value& data, const json::Value* options);

// ---- Kontoauszüge ----
// camt.052/053/054 (alle Versionen) oder MT940/MT942 → JSON (siehe docs/ZAHLUNGSVERKEHR.md).
std::string read_bank_statement(const std::string& content, const json::Value* options);

}  // namespace gfm::biz
