#!/usr/bin/env python3
"""Lizenzhinweise der Rust-Engines für das Plugin-Bundle erzeugen.

Aufruf (aus build-mac.sh):
  python3 -I tools/lizenzen.py --kopf plugin/third_party/THIRD_PARTY_NOTICES.txt \
      --ziel aarch64-apple-darwin --ziel x86_64-apple-darwin \
      --ausgabe "<bundle>/Contents/Resources/THIRD_PARTY_NOTICES.txt" engine/mail engine/sql

Liest `cargo metadata` (Versionen fest aus Cargo.lock, nur Pakete, die für die Zielplattformen
tatsächlich gebaut werden) und hängt an den Kopf (Zint usw.) je Paket Name, Version, Lizenz und
Herkunft an, danach die Lizenztexte aus den Paketen selbst. Gleiche Texte erscheinen nur einmal,
mit der Liste der Pakete, die sie verwenden. Ohne Netz: die Quellen liegen nach dem Bauen im
Cargo-Register (CARGO_HOME).

Bricht mit Exit 1 ab, wenn ein Paket eine Lizenz außerhalb der freigegebenen Liste hat
(kein Copyleft) – so fällt eine neue Abhängigkeit beim Bauen auf.
"""
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ERLAUBT = {"MIT", "Apache-2.0", "BSD-2-Clause", "BSD-3-Clause", "ISC", "Zlib", "0BSD", "Unlicense",
           "Unicode-3.0", "Unicode-DFS-2016", "CC0-1.0", "BSL-1.0", "Apache-2.0 WITH LLVM-exception"}
DATEIMUSTER = re.compile(r"^(LICEN[CS]E|COPYING|NOTICE|UNLICENSE|COPYRIGHT)([-_.].*)?$", re.I)


def cargo():
    root = Path(__file__).resolve().parent.parent
    lokal = root / "_local/third_party/rust"
    if (lokal / "cargo/bin/cargo").exists():
        env = dict(os.environ, RUSTUP_HOME=str(lokal / "rustup"), CARGO_HOME=str(lokal / "cargo"))
        return str(lokal / "cargo/bin/cargo"), env
    return "cargo", dict(os.environ)


def lizenz_ok(ausdruck):
    """SPDX-Ausdruck mit OR/AND: erfüllbar, wenn jede AND-Gruppe eine erlaubte Wahl hat."""
    a = (ausdruck or "").replace("/", " OR ").replace("(", " ").replace(")", " ")
    for oder in re.split(r"\s+AND\s+", a):
        wahl = [x.strip() for x in re.split(r"\s+OR\s+", oder) if x.strip()]
        if not any(w in ERLAUBT or w.replace(" WITH LLVM-exception", "") in ERLAUBT for w in wahl):
            return False
    return True


def pakete(engine_dir, ziele, exe, env):
    pakete = {}
    for ziel in ziele:
        out = subprocess.run([exe, "metadata", "--format-version", "1", "--locked", "--filter-platform", ziel],
                             cwd=engine_dir, env=env, check=True, capture_output=True, text=True).stdout
        d = json.loads(out)
        eigene = set(d.get("workspace_members", []))
        knoten = {n["id"] for n in d["resolve"]["nodes"]}
        for p in d["packages"]:
            if p["id"] in knoten and p["id"] not in eigene:
                pakete[(p["name"], p["version"])] = p
    return pakete


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kopf", required=True)
    ap.add_argument("--ausgabe", required=True)
    ap.add_argument("--ziel", action="append", required=True)
    ap.add_argument("engines", nargs="+")
    a = ap.parse_args()

    exe, env = cargo()
    alle = {}
    for e in a.engines:
        for k, p in pakete(e, a.ziel, exe, env).items():
            alle.setdefault(k, (p, set()))[1].add(Path(e).name)

    verboten, liste, texte = [], [], {}
    for (name, version), (p, engines) in sorted(alle.items()):
        lic = p.get("license") or ("siehe " + p["license_file"] if p.get("license_file") else "?")
        if not lizenz_ok(p.get("license")):
            verboten.append(f"{name} {version}: {lic}")
        quelle = p.get("repository") or "crates.io"
        liste.append(f"{name} {version} – {lic} – {quelle} (in {', '.join(sorted(engines))})")
        ordner = Path(p["manifest_path"]).parent
        gefunden = sorted(f for f in ordner.iterdir() if f.is_file() and DATEIMUSTER.match(f.name))
        if not gefunden:
            urheber = ", ".join(p.get("authors") or []) or "siehe Paketquelle"
            texte.setdefault(("(ohne Lizenzdatei im Paket; es gilt der Standardtext der genannten Lizenz, "
                              "z. B. der Apache-2.0- bzw. MIT-Text oben)", f"{lic}; Urheber: {urheber}"),
                             []).append(f"{name} {version}")
        for f in gefunden:
            t = f.read_text(encoding="utf-8", errors="replace").strip()
            h = hashlib.sha256(re.sub(r"\s+", " ", t).encode()).hexdigest()
            texte.setdefault((h, t), []).append(f"{name} {version} ({f.name})")

    if verboten:
        print("FEHLER: Lizenzen außerhalb der Freigabe:\n  " + "\n  ".join(verboten), file=sys.stderr)
        return 1

    teile = [Path(a.kopf).read_text(encoding="utf-8").rstrip(), "",
             "=" * 78,
             f"Rust-Pakete der Engines ({', '.join(Path(e).name for e in a.engines)}) – {len(liste)} Pakete,",
             f"Plattformen: {', '.join(a.ziel)}. Versionen fest aus Cargo.lock.",
             "=" * 78, ""] + liste + ["", "=" * 78, "Lizenztexte", "=" * 78]
    for (schluessel, text), nutzer in sorted(texte.items(), key=lambda kv: kv[1][0]):
        teile += ["", "-" * 78, "Verwendet von: " + "; ".join(nutzer), "-" * 78,
                  text if not schluessel.startswith("(") else f"{schluessel}: {text}"]
    Path(a.ausgabe).write_text("\n".join(teile) + "\n", encoding="utf-8")
    print(f"   Lizenzen: {len(liste)} Rust-Pakete, {len(texte)} verschiedene Texte → {Path(a.ausgabe).name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
