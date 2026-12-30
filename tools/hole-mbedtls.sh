#!/bin/bash
# hole-mbedtls.sh – lädt Mbed TLS (Apache-2.0) als Quelltext nach _local/third_party/ und prüft die feste
# SHA-256-Prüfsumme. gFM Core nutzt daraus nur den Krypto-Teil (TF-PSA-Crypto): öffentliche Schlüssel lesen,
# RS256 prüfen (Lizenzmodul). Kein TLS, kein Netz, kein Dateisystem.
#
# Aufruf: tools/hole-mbedtls.sh        Ergebnis: _local/third_party/mbedtls-<version>/
# Version: 4.1 LTS (gepflegt bis März 2029; 3.6 LTS endet im März 2027).
# Prüfsumme: Release-Archiv von GitHub, gleich der veröffentlichten mbedtls-<version>-sha256sum.txt. Eine neue
# Version braucht eine neue Prüfsumme.
set -euo pipefail

VERSION="4.1.2"
SHA256="392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126"
URL="https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$VERSION/mbedtls-$VERSION.tar.bz2"

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DL="$ROOT/_local/third_party/download"
DEST="$ROOT/_local/third_party/mbedtls-$VERSION"
ARCHIV="$DL/mbedtls-$VERSION.tar.bz2"

if [ -f "$DEST/tf-psa-crypto/include/psa/crypto.h" ]; then echo "Mbed TLS $VERSION liegt bereits in $DEST"; exit 0; fi
mkdir -p "$DL"
if [ ! -f "$ARCHIV" ]; then curl -fsSL --proto '=https' -o "$ARCHIV.part" "$URL"; mv "$ARCHIV.part" "$ARCHIV"; fi
echo "$SHA256  $ARCHIV" | shasum -a 256 -c - >/dev/null || { echo "FEHLER: Prüfsumme stimmt nicht ($ARCHIV)" >&2; exit 1; }
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
tar -xjf "$ARCHIV" -C "$tmp"
mv "$tmp/mbedtls-$VERSION" "$DEST"
echo "Mbed TLS $VERSION → $DEST"
