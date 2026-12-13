#!/bin/bash
# hole-zint.sh – lädt die Barcode-Bibliothek Zint (BSD-3, nur das Backend wird gebaut) als
# Quelltext nach _local/third_party/ und prüft die feste SHA-256-Prüfsumme.
#
# Aufruf: tools/hole-zint.sh        Ergebnis: _local/third_party/zint-<version>/
# Die Prüfsumme gilt für das GitHub-Archiv des Tags; eine neue Version braucht eine neue Prüfsumme.
set -euo pipefail

VERSION="2.16.0"
SHA256="e1077fd5846bdd0128fef3ab8c3c28e93e450d2efaf1424d0aa96e0c9e514591"
URL="https://codeload.github.com/zint/zint/tar.gz/refs/tags/$VERSION"

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DL="$ROOT/_local/third_party/download"
DEST="$ROOT/_local/third_party/zint-$VERSION"
TGZ="$DL/zint-$VERSION.tar.gz"

if [ -f "$DEST/backend/zint.h" ]; then echo "Zint $VERSION liegt bereits in $DEST"; exit 0; fi
mkdir -p "$DL"
if [ ! -f "$TGZ" ]; then curl -fsSL --proto '=https' -o "$TGZ.part" "$URL"; mv "$TGZ.part" "$TGZ"; fi
echo "$SHA256  $TGZ" | shasum -a 256 -c - >/dev/null || { echo "FEHLER: Prüfsumme stimmt nicht ($TGZ)" >&2; exit 1; }
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
tar -xzf "$TGZ" -C "$tmp"
mv "$tmp/zint-$VERSION" "$DEST"
echo "Zint $VERSION → $DEST"
