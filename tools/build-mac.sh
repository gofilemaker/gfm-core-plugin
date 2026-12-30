#!/bin/bash
# build-mac.sh – baut gFM Core auf macOS ohne CMake (clang++ aus den Command Line Tools).
#
# Aufruf:  tools/build-mac.sh [tests|plugin|all]      (Vorgabe: all)
#
# SDK:     FMX_SDK_DIR zeigt auf das FileMaker Plug-in SDK (Ordner, der FMWrapper.framework
#          direkt oder unter Libraries/Mac enthält). Vorgabe: _local/sdk/PlugInSDK.
#          Fehlt es, nutzt das Skript für einen Prüfbuild das FMWrapper.framework aus dem ADK
#          (nur lesend; Header-Lizenz von Claris erlaubt das Übersetzen von Plugins für
#          FileMaker-Lizenznehmer). Auslieferungsbuilds immer mit dem offiziellen SDK.
#
# Zint:    ZINT_DIR zeigt auf den Zint-Quelltext (Vorgabe: _local/third_party/zint-2.16.0, holt
#          tools/hole-zint.sh mit fester Prüfsumme). Gebaut wird nur das BSD-lizenzierte Backend,
#          ohne libpng (-DZINT_NO_PNG): PNG schreibt gFM Core selbst über ImageIO.
#
# Ergebnis: build/mac/gfm_unit_tests, build/mac/gFM Core.fmplugin (universal arm64+x86_64,
#           ad-hoc signiert).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${GFM_OUT:-$ROOT/build/mac}"
OBJ="$OUT/obj"
TARGET="${1:-all}"
CXX="${CXX:-clang++}"
# Versionsnummer: plugin/VERSION; GFM_VERSION überschreibt sie für Testbuilds (z. B. Update-Test).
VERSION="${GFM_VERSION:-$(tr -d '[:space:]' < "$ROOT/plugin/VERSION")}"
if ! [[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
  echo "FEHLER: Version \"$VERSION\" ist nicht MAJOR.MINOR.PATCH" >&2; exit 1
fi

# Ziel: FileMaker 19 und neuer. FileMaker 19 läuft ab macOS 10.15; der arm64-Teil beginnt
# ohnehin bei macOS 11. FMWrapper wird schwach gelinkt (wie bei MBS): Zur Laufzeit kommt es
# aus dem jeweiligen FileMaker, nicht aus dem SDK.
MACOS_MIN="${GFM_MACOS_MIN:-10.15}"
BUILD_TIME="${GFM_BUILD_TIME:-$(date -u +%Y-%m-%dT%H:%M:%SZ)}"
ZINT_DIR="${ZINT_DIR:-$ROOT/_local/third_party/zint-2.16.0}"
if [ ! -f "$ZINT_DIR/backend/zint.h" ]; then
  echo "FEHLER: Zint fehlt in $ZINT_DIR – zuerst tools/hole-zint.sh ausführen" >&2; exit 1
fi
# Mbed TLS (nur TF-PSA-Crypto, Lizenzmodul): MBEDTLS_DIR, Vorgabe _local/third_party/mbedtls-4.1.2 (tools/hole-mbedtls.sh)
MBEDTLS_DIR="${MBEDTLS_DIR:-$ROOT/_local/third_party/mbedtls-4.1.2}"
MBED="$MBEDTLS_DIR/tf-psa-crypto"
# Ohne Lizenzserver (GFM_OHNE_LIZENZ=1): Plugin und Unit-Tests ohne License.*, Lizenz-Engine und Mbed TLS – für
# Veröffentlichungen, solange der Lizenzserver nicht freigegeben ist.
OHNE_LIZENZ="${GFM_OHNE_LIZENZ:-0}"
if [ "$OHNE_LIZENZ" != 1 ] && [ ! -f "$MBED/include/psa/crypto.h" ]; then
  echo "FEHLER: Mbed TLS fehlt in $MBEDTLS_DIR – zuerst tools/hole-mbedtls.sh ausführen" >&2; exit 1
fi
MBED_DEF=(-DTF_PSA_CRYPTO_CONFIG_FILE='"mbedtls_config_gfm.h"')
MBED_INC=(-I"$ROOT/plugin/third_party" -isystem "$MBED/include" -isystem "$MBED/drivers/builtin/include")
CC="${CC:-clang}"
ZINT_CFLAGS=(-O2 -g -w -arch arm64 -arch x86_64 -mmacosx-version-min="$MACOS_MIN" -DZINT_NO_PNG)
COMMON=(-std=c++17 -Wall -Wextra -Wpedantic -O2 -g
        -arch arm64 -arch x86_64 -mmacosx-version-min="$MACOS_MIN"
        -DGFM_VERSION="\"$VERSION\"" -DGFM_BUILD="\"$BUILD_TIME\"" -I"$ROOT/plugin/include" -I"$ROOT/plugin/src" -isystem "$ZINT_DIR/backend" -isystem "$(xcrun --show-sdk-path)/usr/include/libxml2"
        "${MBED_DEF[@]}" "${MBED_INC[@]}")

mkdir -p "$OUT" "$OBJ" "$OBJ/zint" "$OBJ/mbedtls"

# Frameworks für Bild (ImageIO/CoreGraphics), Texterkennung (Vision) und Drucker (PrintCore)
MEDIA_FRAMEWORKS=(-framework Foundation -framework ImageIO -framework CoreGraphics -framework Vision
                  -framework ApplicationServices)
ZINT_OBJS=()
MBED_OBJS=()

# Lizenzmodul: SDK-freier Kern, auch in Unit-Tests
LICENSE_SOURCES=(
  "$ROOT/plugin/src/license/claims.cpp"
  "$ROOT/plugin/src/license/jws.cpp"
  "$ROOT/plugin/src/license/evaluate.cpp"
  "$ROOT/plugin/src/license/protocol.cpp"
  "$ROOT/plugin/src/license/sales.cpp"
  "$ROOT/plugin/src/license/routing.cpp"
  "$ROOT/plugin/src/license/manage.cpp"
)

PLUGIN_LICENSE=("$ROOT/plugin/modules/license/license_module.cpp" "$ROOT/plugin/modules/license/license_admin.cpp"
                "$ROOT/plugin/src/license/hostid.cpp" "$ROOT/plugin/src/license/secret_store.cpp"
                "$ROOT/plugin/src/license/device_key.cpp" "${LICENSE_SOURCES[@]}")
TEST_LICENSE=("${LICENSE_SOURCES[@]}" "$ROOT/plugin/src/license/hostid.cpp" "$ROOT/plugin/src/license/secret_store.cpp"
              "$ROOT/plugin/src/license/device_key.cpp")
PLUGIN_DEFS=()
if [ "$OHNE_LIZENZ" = 1 ]; then
  PLUGIN_LICENSE=()
  TEST_LICENSE=()
  PLUGIN_DEFS=(-DGFM_NO_LICENSE=1)
fi
# Feste Funktionsnummern der Einzelfunktionen (plugin/src/core/function_numbers.inc); fehlt im öffentlichen Export
if [ -f "$ROOT/tools/funktionsnummern.py" ] && [ -f "$ROOT/tools/doku.py" ]; then
  python3 -I "$ROOT/tools/funktionsnummern.py" pruefen
fi

# Komfortbefehle: SDK-freier Kern, auch in Unit-Tests und gfm_biz_tool
BIZ_SOURCES=(
  "$ROOT/plugin/src/biz/decimal.cpp"
  "$ROOT/plugin/src/biz/iban.cpp"
  "$ROOT/plugin/src/biz/text.cpp"
  "$ROOT/plugin/src/biz/payment.cpp"
  "$ROOT/plugin/src/biz/bank.cpp"
  "$ROOT/plugin/src/biz/xml_reader.cpp"
  "$ROOT/plugin/src/biz/einvoice_read.cpp"
  "$ROOT/plugin/src/biz/einvoice_calc.cpp"
  "$ROOT/plugin/src/biz/einvoice_write.cpp"
  "$ROOT/plugin/src/biz/einvoice_view.cpp"
  "$ROOT/plugin/src/biz/einvoice_normalize.cpp"
  "$ROOT/plugin/src/biz/einvoice_map.cpp"
  "$ROOT/plugin/src/biz/einvoice_catalog.cpp"
  "$ROOT/plugin/src/biz/einvoice_receive.cpp"
  "$ROOT/plugin/src/biz/einvoice_swissqr.cpp"
  "$ROOT/plugin/src/biz/swissqr.cpp"
  "$ROOT/plugin/src/biz/swissqr_bill.cpp"
  "$ROOT/plugin/src/image/png.cpp"
  "$ROOT/plugin/src/ai/ai_util.cpp"
)
# Workflow Engine (0.20.0): SDK-freier Kern, auch in Unit-Tests
WORKFLOW_SOURCES=(
  "$ROOT/plugin/src/workflow/catalog.cpp"
  "$ROOT/plugin/src/workflow/values.cpp"
  "$ROOT/plugin/src/workflow/validate.cpp"
  "$ROOT/plugin/src/workflow/runtime.cpp"
  "$ROOT/plugin/src/workflow/builder.cpp"
  "$ROOT/plugin/src/workflow/registry.cpp"
  "$ROOT/plugin/src/workflow/tool_schema.cpp"
)

# Übersetzt das Zint-Backend einmal (nur geänderte Dateien) nach build/mac/obj/zint/.
build_zint() {
  ZINT_OBJS=()
  local n=0
  for c in "$ZINT_DIR"/backend/*.c; do
    local base="$(basename "$c" .c)"
    case "$base" in png|dllversion) continue ;; esac
    local o="$OBJ/zint/$base.o"
    if [ ! -f "$o" ] || [ "$c" -nt "$o" ]; then
      "$CC" "${ZINT_CFLAGS[@]}" -c "$c" -o "$o"; n=$((n + 1))
    fi
    ZINT_OBJS+=("$o")
  done
  echo "   Zint: ${#ZINT_OBJS[@]} Dateien ($n neu übersetzt)"
}

# Übersetzt TF-PSA-Crypto einmal (nur geänderte Dateien) nach build/mac/obj/mbedtls/.
build_mbedtls() {
  MBED_OBJS=()
  local n=0 c o cfg="$ROOT/plugin/third_party/mbedtls_config_gfm.h"
  for c in "$MBED"/core/*.c "$MBED"/drivers/builtin/src/*.c "$MBED"/extras/*.c "$MBED"/platform/*.c "$MBED"/utilities/*.c; do
    o="$OBJ/mbedtls/$(basename "$(dirname "$c")")_$(basename "${c%.c}").o"
    if [ ! -f "$o" ] || [ "$c" -nt "$o" ] || [ "$cfg" -nt "$o" ]; then
      "$CC" -std=c99 -O2 -g -w -ffunction-sections -fdata-sections -arch arm64 -arch x86_64 -mmacosx-version-min="$MACOS_MIN" \
        "${MBED_DEF[@]}" -I"$ROOT/plugin/third_party" -I"$MBED/include" -I"$MBED/drivers/builtin/include" -I"$MBED/core" \
        -I"$MBED/dispatch" -I"$MBED/extras" -I"$MBED/platform" -I"$MBED/utilities" -I"$MBED/drivers/builtin/src" -c "$c" -o "$o"
      n=$((n + 1))
    fi
    MBED_OBJS+=("$o")
  done
  echo "   Mbed TLS: ${#MBED_OBJS[@]} Dateien ($n neu übersetzt)"
}

build_tests() {
  echo "== Unit-Tests"
  build_zint
  local mbed=()
  if [ "$OHNE_LIZENZ" = 1 ]; then
    echo "   ohne Lizenzserver (GFM_OHNE_LIZENZ=1): ohne Lizenztests"
  else
    build_mbedtls
    mbed=("${MBED_OBJS[@]}")
  fi
  "$CXX" "${COMMON[@]}" -x objective-c++ -fobjc-arc -c "$ROOT/plugin/src/image/image_mac.mm" -o "$OBJ/test_image_mac.o"
  "$CXX" "${COMMON[@]}" -x objective-c++ -fobjc-arc -c "$ROOT/plugin/tests/media_probe_mac.mm" -o "$OBJ/test_media_probe.o"
  "$CXX" "${COMMON[@]}" ${PLUGIN_DEFS[@]+"${PLUGIN_DEFS[@]}"} \
    "$ROOT/plugin/src/util/util.cpp" "$ROOT/plugin/src/util/archive.cpp" "$ROOT/plugin/src/xml/xml.cpp" "$ROOT/plugin/src/xml/xsd.cpp" \
    "$ROOT/plugin/src/image/image.cpp" "$ROOT/plugin/src/barcode/barcode.cpp" \
    "$ROOT/plugin/src/pdf/pdf.cpp" "$ROOT/plugin/src/pdf/pdfa.cpp" "$ROOT/plugin/src/pdf/image_pdf.cpp" \
    "$ROOT/plugin/src/process/process.cpp" "${BIZ_SOURCES[@]}" "${WORKFLOW_SOURCES[@]}" ${TEST_LICENSE[@]+"${TEST_LICENSE[@]}"} \
    "$ROOT/plugin/src/core/settings.cpp" "$ROOT/plugin/src/core/i18n.cpp" "$ROOT/plugin/src/core/typeahead.cpp" \
    "$OBJ/test_image_mac.o" "$OBJ/test_media_probe.o" "${ZINT_OBJS[@]}" ${mbed[@]+"${mbed[@]}"} \
    "$ROOT/plugin/tests/unit_tests.cpp" \
    -framework CoreFoundation "${MEDIA_FRAMEWORKS[@]}" -framework CoreText -framework Security -framework IOKit -lxml2 -lz -o "$OUT/gfm_unit_tests"
  "$OUT/gfm_unit_tests"
  echo "== Prüfwerkzeug Komfortbefehle (gfm_biz_tool)"
  "$CXX" "${COMMON[@]}" "$ROOT/plugin/src/util/util.cpp" "$ROOT/plugin/src/xml/xml.cpp" "$ROOT/plugin/src/xml/xsd.cpp" "$ROOT/plugin/src/pdf/pdf.cpp" \
    "$ROOT/plugin/src/pdf/pdfa.cpp" "${BIZ_SOURCES[@]}" "$ROOT/plugin/tests/biz_tool.cpp" \
    -framework CoreFoundation -lxml2 -lz -o "$OUT/gfm_biz_tool"
  echo "== Prozess-Selbsttest"
  "$CXX" "${COMMON[@]}" "$ROOT/plugin/src/util/util.cpp" "$ROOT/plugin/src/process/process.cpp" \
    "$ROOT/plugin/tests/process_selftest.cpp" -framework CoreFoundation -o "$OUT/gfm_process_selftest"
  "$OUT/gfm_process_selftest"
}

find_framework_dir() {
  local sdk="${FMX_SDK_DIR:-$ROOT/_local/sdk/PlugInSDK}"
  for d in "$sdk" "$sdk/Libraries/Mac" "$sdk/Frameworks"; do
    if [ -d "$d/FMWrapper.framework" ]; then echo "$d"; return 0; fi
  done
  # Tiefer suchen (SDK-Archive haben je nach Version einen Unterordner)
  local found
  found="$(find "$sdk" -maxdepth 4 -type d -name FMWrapper.framework -path "*/Mac/*" 2>/dev/null | head -1 || true)"
  if [ -n "$found" ]; then dirname "$found"; return 0; fi
  local adk="$HOME/Library/Application Support/ADK/fm-cli/Frameworks"
  if [ -d "$adk/FMWrapper.framework" ]; then
    echo "WARNUNG: offizielles SDK nicht gefunden – Prüfbuild mit FMWrapper aus dem ADK" >&2
    echo "$adk"; return 0
  fi
  echo "FEHLER: FMWrapper.framework nicht gefunden (FMX_SDK_DIR setzen)" >&2
  return 1
}

# Engines (Rust, engine/mail und engine/sql) als Universal-Binaries nach build/mac/<name>.
# Rust kommt aus _local/third_party/rust (projektlokal, ADR-0006) oder aus dem PATH.
ENGINES=(mail:gfm-mail-engine sql:gfm-sql-engine ai:gfm-ai-engine license:gfm-license-engine)
if [ "$OHNE_LIZENZ" = 1 ]; then ENGINES=(mail:gfm-mail-engine sql:gfm-sql-engine ai:gfm-ai-engine); fi

# Kopf der Fremdlizenzen; ohne Lizenzmodul (GFM_OHNE_LIZENZ=1) ohne den letzten Abschnitt (Mbed TLS).
notices_kopf() {
  local src="$ROOT/plugin/third_party/THIRD_PARTY_NOTICES.txt"
  if [ "$OHNE_LIZENZ" = 1 ]; then
    python3 -I -c '
import sys
t = open(sys.argv[1], encoding="utf-8").read()
i = t.find("\n" + "=" * 80 + "\nMbed TLS ")
if i < 0: i = len(t)  # öffentlicher Export: Abschnitt schon entfernt
sys.stdout.write(t[:i].rstrip("\n") + "\n")' "$src"
  else
    cat "$src"
  fi
}
build_engine() {
  echo "== Engines"
  local rdir="${RUST_DIR:-$ROOT/_local/third_party/rust}"
  local cargo="$rdir/cargo/bin/cargo"
  if [ -x "$cargo" ]; then
    export RUSTUP_HOME="$rdir/rustup" CARGO_HOME="$rdir/cargo"
  else
    cargo="$(command -v cargo || true)"
  fi
  if [ -z "$cargo" ]; then echo "FEHLER: cargo fehlt (Rust, siehe engine/mail/README.md)" >&2; exit 1; fi
  local e dir bin
  for e in "${ENGINES[@]}"; do
    dir="${e%%:*}"; bin="${e##*:}"
    (cd "$ROOT/engine/$dir" && MACOSX_DEPLOYMENT_TARGET="$MACOS_MIN" "$cargo" build --release --locked --quiet \
        --target aarch64-apple-darwin --target x86_64-apple-darwin)
    lipo -create -output "$OUT/$bin" \
      "$ROOT/engine/$dir/target/aarch64-apple-darwin/release/$bin" \
      "$ROOT/engine/$dir/target/x86_64-apple-darwin/release/$bin"
    echo "   $(lipo -archs "$OUT/$bin"), $("$OUT/$bin" --version)"
  done
}

build_plugin() {
  echo "== Plugin"
  local fw
  fw="$(find_framework_dir)"
  echo "   FMWrapper: $fw"
  local sources=(
    "$ROOT/plugin/src/util/util.cpp"
    "$ROOT/plugin/src/util/archive.cpp"
    "$ROOT/plugin/src/xml/xml.cpp" "$ROOT/plugin/src/xml/xsd.cpp"
    "$ROOT/plugin/src/core/fmx.cpp"
    "$ROOT/plugin/src/core/signature.cpp"
    "$ROOT/plugin/src/core/plugin.cpp"
    "$ROOT/plugin/src/core/settings.cpp"
    "$ROOT/plugin/src/core/i18n.cpp"
    "$ROOT/plugin/src/core/typeahead.cpp"
    "$ROOT/plugin/modules/core/core_module.cpp"
    "$ROOT/plugin/modules/sql/sql_module.cpp"
    "$ROOT/plugin/modules/file/file_module.cpp"
    "$ROOT/plugin/modules/xml/xml_module.cpp"
    "$ROOT/plugin/modules/system/system_module.cpp"
    "$ROOT/plugin/modules/ui/ui_mac.mm"
    "$ROOT/plugin/modules/ui/prefs_mac.mm"
    "$ROOT/plugin/src/image/image.cpp"
    "$ROOT/plugin/src/image/image_mac.mm"
    "$ROOT/plugin/src/barcode/barcode.cpp"
    "$ROOT/plugin/modules/image/image_module.cpp"
    "$ROOT/plugin/modules/printer/printer_mac.mm"
    "$ROOT/plugin/modules/pim/pim_mac.mm"
    "$ROOT/plugin/modules/scan/scan_mac.mm"
    "$ROOT/plugin/src/pdf/pdf.cpp"
    "$ROOT/plugin/src/pdf/pdfa.cpp"
    "$ROOT/plugin/modules/pdf/pdf_module.cpp"
    "$ROOT/plugin/src/process/process.cpp"
    "$ROOT/plugin/src/engine/engine_client.cpp"
    "$ROOT/plugin/modules/process/process_module.cpp"
    "$ROOT/plugin/modules/mail/mail_module.cpp"
    "$ROOT/plugin/modules/mysql/mysql_module.cpp"
    "$ROOT/plugin/modules/ai/ai_module.cpp"
    "$ROOT/plugin/modules/workflow/workflow_module.cpp" "${WORKFLOW_SOURCES[@]}"
    ${PLUGIN_LICENSE[@]+"${PLUGIN_LICENSE[@]}"}
    "$ROOT/plugin/modules/biz/biz_io.cpp"
    "$ROOT/plugin/modules/biz/payment_module.cpp"
    "$ROOT/plugin/modules/biz/text_module.cpp"
    "$ROOT/plugin/modules/biz/einvoice_module.cpp"
    "$ROOT/plugin/modules/biz/swissqr_module.cpp"
    "${BIZ_SOURCES[@]}"
  )
  build_zint
  local mbed=()
  if [ "$OHNE_LIZENZ" = 1 ]; then
    echo "   ohne Lizenzserver (GFM_OHNE_LIZENZ=1): kein License.*, keine Lizenz-Engine, kein Mbed TLS"
  else
    build_mbedtls
    mbed=("${MBED_OBJS[@]}")
  fi
  local objs=()
  rm -f "$OBJ/fehler.txt"
  for s in "${sources[@]}"; do
    local base="$(basename "$s")"
    local o="$OBJ/${base%.*}.o"
    local extra=()
    case "$s" in *.mm) extra=(-x objective-c++ -fobjc-arc) ;; esac
    # Bis zu GFM_JOBS Dateien gleichzeitig (Vorgabe 6; macOS-Bash 3.2 kennt kein wait -n, deshalb blockweise)
    { "$CXX" "${COMMON[@]}" ${PLUGIN_DEFS[@]+"${PLUGIN_DEFS[@]}"} ${extra[@]+"${extra[@]}"} -iframework "$fw" -c "$s" -o "$o" || echo "$s" >> "$OBJ/fehler.txt"; } &
    objs+=("$o")
    while [ "$(jobs -rp | wc -l)" -ge "${GFM_JOBS:-6}" ]; do sleep 0.1; done
  done
  wait
  if [ -s "$OBJ/fehler.txt" ]; then echo "FEHLER: Übersetzung fehlgeschlagen: $(tr '\n' ' ' < "$OBJ/fehler.txt")" >&2; exit 1; fi

  local bundle="$OUT/gFM Core.fmplugin"
  rm -rf "$bundle"
  mkdir -p "$bundle/Contents/MacOS"
  # Die Warnung "linking with dylib … built for newer version" betrifft nur das SDK-Framework
  # zur Linkzeit (macOS 14); sie wird ausgefiltert, alle anderen Meldungen bleiben sichtbar.
  "$CXX" "${COMMON[@]}" -bundle -F"$fw" -weak_framework FMWrapper -framework CoreFoundation -framework AppKit -framework QuartzCore -framework EventKit -framework Contacts -framework ImageCaptureCore -framework Quartz -framework Security -framework IOKit -framework SystemConfiguration "${MEDIA_FRAMEWORKS[@]}" -lxml2 -lz \
    -Wl,-exported_symbol,_FMExternCallProc \
    "${objs[@]}" "${ZINT_OBJS[@]}" ${mbed[@]+"${mbed[@]}"} -o "$bundle/Contents/MacOS/gFM Core" 2>&1 \
    | { grep -v "linking with dylib '@rpath/FMWrapper.framework" || true; } >&2
  # Keine CFString-Konstanten, die AppKit & Co. über das Entladen hinaus behalten (Absturz 16.12./19.12.)
  python3 -I "$ROOT/tools/pruefe-cfstrings.py" "$bundle/Contents/MacOS/gFM Core"

  sed -e 's/\${MACOSX_BUNDLE_EXECUTABLE_NAME}/gFM Core/' \
      -e "s/\${MACOSX_BUNDLE_GUI_IDENTIFIER}/${GFM_BUNDLE_ID:-de.gfm-business.gfmcore}/" \
      -e "s/\${MACOSX_BUNDLE_SHORT_VERSION_STRING}/$VERSION/" \
      -e "s/\${MACOSX_BUNDLE_BUNDLE_VERSION}/$VERSION/" \
      -e "s/\${GFM_MACOS_MIN}/$MACOS_MIN/" \
      "$ROOT/plugin/cmake/Info.plist.in" > "$bundle/Contents/Info.plist"
  plutil -lint "$bundle/Contents/Info.plist" >/dev/null
  mkdir -p "$bundle/Contents/Resources"

  # Engines als Hilfsprogramme im Bundle; verschachtelter Code wird vor dem Bundle signiert.
  build_engine
  # Lizenzhinweise: Kopf (Zint …) plus alle Rust-Pakete der Engines mit ihren Lizenztexten.
  local edirs=() e
  for e in "${ENGINES[@]}"; do edirs+=("$ROOT/engine/${e%%:*}"); done
  notices_kopf > "$OBJ/notices-kopf.txt"
  python3 -I "$ROOT/tools/lizenzen.py" --kopf "$OBJ/notices-kopf.txt" \
    --ziel aarch64-apple-darwin --ziel x86_64-apple-darwin \
    --ausgabe "$bundle/Contents/Resources/THIRD_PARTY_NOTICES.txt" "${edirs[@]}"
  mkdir -p "$bundle/Contents/Helpers"
  local bin
  for e in "${ENGINES[@]}"; do
    bin="${e##*:}"
    cp "$OUT/$bin" "$bundle/Contents/Helpers/$bin"
    codesign --force --sign - "$bundle/Contents/Helpers/$bin"
  done

  codesign --force --sign - "$bundle"
  echo "   $(lipo -archs "$bundle/Contents/MacOS/gFM Core")"
  echo "   Export: $(nm -gU "$bundle/Contents/MacOS/gFM Core" | grep -c FMExternCallProc) × FMExternCallProc"
  echo "   → $bundle"
}

case "$TARGET" in
  tests)  build_tests ;;
  plugin) build_plugin ;;
  all)    build_tests; build_plugin ;;
  *)      echo "Aufruf: $0 [tests|plugin|all]" >&2; exit 2 ;;
esac
