// gFM Core – Lizenzmodul: Maschinenkennung und Host-Hash (Planung 4.5)
#pragma once

#include <string>

namespace gfm::license {

// Kennung des Rechners: macOS IOPlatformUUID, Windows MachineGuid (64-Bit-Ansicht), Linux /etc/machine-id.
// Wirft Error(LicenseHostId), wenn sie nicht lesbar ist. Die Kennung selbst verlässt das Plugin nie.
std::string machine_id();

// SHA-256 (hex, klein) über "gfm-license-host:v1\n" + issuer + "\n" + product + "\n" + kennung. Je Aussteller und Produkt
// verschieden, damit Hersteller untereinander keine Rechner wiedererkennen.
std::string host_hash(const std::string& issuer, const std::string& product, const std::string& machineId);

}  // namespace gfm::license
