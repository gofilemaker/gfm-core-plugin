// gFM Core – Lizenzmodul: Auswertung für License.Verify (Konzept 10.4), offline, ohne Zustand, Zeit als Parameter.
//
// Bildet die Referenz des Lizenzservers genau nach (Lizenzserver 2:
// service/app/Domain/FileMaker/FileMakerReferenceEvaluator.php). Die Testvektoren plugin/tests/license/vectors.json
// tragen deren Ergebnis; PT2–PT5 prüfen dieses Modul dagegen.
#pragma once

#include <string>

#include "license/jws.h"
#include "util/util.h"

namespace gfm::license {

inline constexpr long long kClockTolerance = 300;  // Sekunden unter der Zeituntergrenze, die noch gelten

struct VerifyInput {
    std::string issuer;
    std::string product;
    long long now = 0;           // Unix-Sekunden (UTC)
    long long releaseSeq = 0;    // release_seq der laufenden Lösung
    std::string hostHash;        // leer = Rechner nicht prüfen (Benutzerfunktion ohne Plugin)
    long long clockFloor = 0;    // höchste bisher gesehene Zeit dieser Installation (sicherer Speicher), 0 = keine
};

// store: {v:1, issuer, product, installationId, activationId, proofs:{lease, grant, revocation}}.
// Ergebnis: {access, run, write, updates, support, reason, accessUntil, maxReleaseSeq, addons[], warnings[], model,
//            plan, edition, seats, features{}, licensee, updatesUntil, leaseUntil, offlineDays, stateSeq}.
// Wirft Error(LicenseStoreInvalid), wenn der Speicher unbrauchbar ist (Version, Produkt, Aussteller, Installation).
json::Value evaluate(const json::Value& store, const KeySet& keys, const VerifyInput& in);

}  // namespace gfm::license
