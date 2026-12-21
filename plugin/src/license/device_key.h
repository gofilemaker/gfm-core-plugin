// gFM Core – Lizenzmodul: Geräteschlüssel der Verwaltung (Block 12, M3, Detailplanung 4.2)
//
// ECDSA P-256, im Schlüsselspeicher des Systems erzeugt und nicht exportierbar; der private Schlüssel verlässt ihn nie.
//   macOS     Schlüsselbund (Datei-Schlüsselbund des Benutzers, Etikett de.gofilemaker.gfmcore.licenseadmin.<id>),
//             kSecAttrIsExtractable = false; ohne Entitlements nutzbar (Probe M3). Secure Enclave verlangt ein
//             Entitlement des Wirtsprogramms und bleibt deshalb aus.
//   Windows   CNG, Microsoft Software Key Storage Provider, je Benutzer, Exportrichtlinie 0 (nicht exportierbar)
//   sonst     nicht unterstützt (Error LicenseAdminUnsupported): die Verwaltung läuft am Arbeitsplatz
#pragma once

#include <string>

namespace gfm::license {

bool device_keys_supported();
// Neuer Schlüssel; Ergebnis: öffentlicher Punkt unkomprimiert (65 Byte, 0x04‖X‖Y). Wirft Error(LicenseAdminKey).
std::string create_device_key(const std::string& keyId, const std::string& label);
// Signatur über data (SHA-256 im Schlüsselspeicher bzw. vorab): DER (macOS) oder r‖s (Windows); der Server nimmt beides
std::string device_sign(const std::string& keyId, const std::string& data);
bool device_key_exists(const std::string& keyId);
void delete_device_key(const std::string& keyId);  // fehlender Schlüssel ist kein Fehler
// Für PT14: true, wenn sich der private Schlüssel exportieren ließe (darf nie so sein)
bool device_key_exportable(const std::string& keyId);
// Öffentlicher Punkt eines vorhandenen Schlüssels (65 Byte)
std::string device_public_point(const std::string& keyId);
// Prüft eine Signatur mit dem öffentlichen Punkt über die Kryptografie des Systems (Tests PT14, Diagnose)
bool device_verify(const std::string& point, const std::string& data, const std::string& signature);

}  // namespace gfm::license
