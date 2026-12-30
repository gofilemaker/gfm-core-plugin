# gFM Core – Build
#
#   cmake -S plugin -B build -DFMX_SDK_DIR=<Pfad zum FileMaker Plug-in SDK>
#   cmake --build build --config Release
#   ctest --test-dir build --output-on-failure
#
# Ohne SDK (-DGFM_BUILD_PLUGIN=OFF) werden nur die Unit-Tests gebaut.
#
# Auslieferung: macOS über tools/build-mac.sh und tools/release-mac.sh, Windows/Linux über
# tools/build-cross.sh und tools/release-cross.sh (Querbau auf dem Mac, Engines eingebettet). Dieser
# CMake-Weg ist für einen nativen Bau auf Windows/Linux gedacht; er bettet die Engines nicht ein
# (sie liegen dann in „gFM Core Engines“ neben der Bibliothek) und ist nicht bestätigt.
cmake_minimum_required(VERSION 3.21)

if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal Binary")
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Mindestversion macOS (FileMaker 19 ab macOS 10.15)")
  set(GFM_MACOS_MIN "${CMAKE_OSX_DEPLOYMENT_TARGET}")   # für LSMinimumSystemVersion im Info.plist
endif()

file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/VERSION" GFM_VERSION_FILE LIMIT_COUNT 1)
string(STRIP "${GFM_VERSION_FILE}" GFM_VERSION_FILE)
project(gFMCore VERSION ${GFM_VERSION_FILE} LANGUAGES C CXX)
string(TIMESTAMP GFM_BUILD_TIME "%Y-%m-%dT%H:%M:%SZ" UTC)
add_compile_definitions(GFM_VERSION="${PROJECT_VERSION}" GFM_BUILD="${GFM_BUILD_TIME}")   # Quelle: plugin/VERSION

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GFM_BUILD_PLUGIN "FileMaker-Plugin bauen (braucht das Plug-in SDK)" ON)
set(FMX_SDK_DIR "" CACHE PATH "FileMaker Plug-in SDK (enthält FMWrapper.framework bzw. Headers/ und Libraries/)")
set(GFM_BUNDLE_ID "de.gfm-business.gfmcore" CACHE STRING "Bundle-ID (macOS) – vor Auslieferung bestätigen")

if(MSVC)
  add_compile_options(/W4 /utf-8 /permissive-)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---- SDK-unabhängige Hilfsbibliothek + Unit-Tests -----------------------------------
add_library(gfm_util STATIC src/util/util.cpp src/util/archive.cpp src/xml/xml.cpp src/xml/xsd.cpp
  # Komfortbefehle (Block 10b), SDK-frei
  src/biz/decimal.cpp src/biz/iban.cpp src/biz/text.cpp src/biz/payment.cpp src/biz/bank.cpp src/biz/xml_reader.cpp src/biz/einvoice_read.cpp src/biz/einvoice_calc.cpp src/biz/einvoice_write.cpp src/biz/einvoice_view.cpp src/biz/einvoice_normalize.cpp src/biz/einvoice_map.cpp src/biz/einvoice_catalog.cpp
  src/biz/einvoice_swissqr.cpp src/biz/swissqr.cpp
  # Einstellungen und Texte in 10 Sprachen (seit 0.15.0), SDK-frei
  src/core/settings.cpp src/core/i18n.cpp
  # Einzelfunktionen GFM_Modul_Funktion mit festen Nummern (seit 0.15.1), SDK-frei
  src/core/typeahead.cpp
  # Modul AI (Block 13): Nachrichten, Optionen, Script-Freigabe, SDK-frei
  src/ai/ai_util.cpp
  # Workflow Engine (0.20.0): Definition, Prüfung, Laufzeit, Builder, Ablage, SDK-frei
  src/workflow/catalog.cpp src/workflow/values.cpp src/workflow/validate.cpp src/workflow/runtime.cpp src/workflow/builder.cpp
  src/workflow/registry.cpp src/workflow/tool_schema.cpp)
target_include_directories(gfm_util PUBLIC include src)
set_target_properties(gfm_util PROPERTIES POSITION_INDEPENDENT_CODE ON)
# libxml2 (MIT): macOS bringt sie mit; Windows z. B. über vcpkg (libxml2:x64-windows-static),
# Linux über das Paket libxml2-dev.
find_package(LibXml2 REQUIRED)
find_package(ZLIB REQUIRED)  # util/archive.cpp (Archive.Extract)
target_link_libraries(gfm_util PUBLIC LibXml2::LibXml2 ZLIB::ZLIB)
if(APPLE)
  target_link_libraries(gfm_util PUBLIC "-framework CoreFoundation")   # utf::to_nfc
endif()

# ---- Bild und Barcode (Block 6) -----------------------------------------------------
# Zint (BSD-3): nur das Backend, ohne libpng; Quelltext über tools/hole-zint.sh (feste Prüfsumme).
set(ZINT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../_local/third_party/zint-2.16.0" CACHE PATH "Zint-Quelltext")
if(NOT EXISTS "${ZINT_DIR}/backend/zint.h")
  message(FATAL_ERROR "Zint fehlt in ${ZINT_DIR} – zuerst tools/hole-zint.sh ausführen oder -DZINT_DIR setzen.")
endif()
file(GLOB ZINT_SOURCES "${ZINT_DIR}/backend/*.c")
list(FILTER ZINT_SOURCES EXCLUDE REGEX "/(png|dllversion)\\.c$")
add_library(gfm_zint STATIC ${ZINT_SOURCES})
target_compile_definitions(gfm_zint PRIVATE ZINT_NO_PNG)
target_include_directories(gfm_zint SYSTEM PUBLIC "${ZINT_DIR}/backend")
set_target_properties(gfm_zint PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
if(MSVC)
  target_compile_options(gfm_zint PRIVATE /W0)
else()
  target_compile_options(gfm_zint PRIVATE -w)
endif()

# Bildkodierung/Texterkennung: macOS ImageIO + Vision; Windows/Linux folgen (Stub meldet
# NOT_SUPPORTED_ON_PLATFORM). Geometrie, Skalieren, Drehen, Überlagern und Zint laufen überall.
set(GFM_IMAGE_SOURCES src/image/image.cpp src/barcode/barcode.cpp src/image/png.cpp)
if(APPLE)
  enable_language(OBJCXX)
  list(APPEND GFM_IMAGE_SOURCES src/image/image_mac.mm)
  set_source_files_properties(src/image/image_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
else()
  list(APPEND GFM_IMAGE_SOURCES src/image/image_stub.cpp)
endif()
add_library(gfm_image STATIC ${GFM_IMAGE_SOURCES})
target_link_libraries(gfm_image PUBLIC gfm_util gfm_zint)
set_target_properties(gfm_image PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(APPLE)
  target_link_libraries(gfm_image PUBLIC "-framework Foundation" "-framework ImageIO" "-framework CoreGraphics"
                        "-framework Vision")
endif()

# PDF lesen/schreiben, PDF/A-3b und E-Rechnung: plattformneutral, nur zlib (Zlib-Lizenz; macOS bringt sie
# mit, Windows z. B. über vcpkg zlib:x64-windows-static, Linux über zlib1g-dev).
find_package(ZLIB REQUIRED)
add_library(gfm_pdf STATIC src/pdf/pdf.cpp src/pdf/pdfa.cpp src/pdf/image_pdf.cpp
  src/biz/einvoice_receive.cpp   # E-Rechnung empfangen: liest PDF-Anhänge
  src/biz/swissqr_bill.cpp)      # QR-Rechnung: Zahlteil als PDF
target_link_libraries(gfm_pdf PUBLIC gfm_util ZLIB::ZLIB)
target_include_directories(gfm_pdf PUBLIC include src)
set_target_properties(gfm_pdf PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- Lizenzmodul: Mbed TLS (nur TF-PSA-Crypto, Apache-2.0) und SDK-freier Kern --------------
# Quelltext über tools/hole-mbedtls.sh (feste Prüfsumme); Bausteine in third_party/mbedtls_config_gfm.h.
# GFM_WITH_LICENSE=OFF: ohne License.*, Lizenztests und Mbed TLS (wie GFM_OHNE_LIZENZ=1 in tools/build-mac.sh).
option(GFM_WITH_LICENSE "Lizenzmodul (License.*) mitbauen" ON)
if(GFM_WITH_LICENSE)
set(MBEDTLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../_local/third_party/mbedtls-4.1.2" CACHE PATH "Mbed-TLS-Quelltext")
set(GFM_MBED "${MBEDTLS_DIR}/tf-psa-crypto")
if(NOT EXISTS "${GFM_MBED}/include/psa/crypto.h")
  message(FATAL_ERROR "Mbed TLS fehlt in ${MBEDTLS_DIR} – zuerst tools/hole-mbedtls.sh ausführen oder -DMBEDTLS_DIR setzen.")
endif()
file(GLOB GFM_MBED_SOURCES "${GFM_MBED}/core/*.c" "${GFM_MBED}/drivers/builtin/src/*.c" "${GFM_MBED}/extras/*.c"
     "${GFM_MBED}/platform/*.c" "${GFM_MBED}/utilities/*.c")
add_library(gfm_mbedcrypto STATIC ${GFM_MBED_SOURCES})
target_compile_definitions(gfm_mbedcrypto PUBLIC TF_PSA_CRYPTO_CONFIG_FILE="mbedtls_config_gfm.h")
target_include_directories(gfm_mbedcrypto SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party" "${GFM_MBED}/include"
                           "${GFM_MBED}/drivers/builtin/include")
target_include_directories(gfm_mbedcrypto PRIVATE "${GFM_MBED}/core" "${GFM_MBED}/dispatch" "${GFM_MBED}/extras"
                           "${GFM_MBED}/platform" "${GFM_MBED}/utilities" "${GFM_MBED}/drivers/builtin/src")
set_target_properties(gfm_mbedcrypto PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
if(MSVC)
  target_compile_options(gfm_mbedcrypto PRIVATE /W0)
else()
  target_compile_options(gfm_mbedcrypto PRIVATE -w)
endif()
add_library(gfm_license STATIC src/license/claims.cpp src/license/jws.cpp src/license/evaluate.cpp src/license/protocol.cpp
            src/license/hostid.cpp src/license/secret_store.cpp src/license/sales.cpp src/license/routing.cpp
            src/license/manage.cpp src/license/device_key.cpp)
target_link_libraries(gfm_license PUBLIC gfm_util gfm_mbedcrypto)
set_target_properties(gfm_license PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(APPLE)
  target_link_libraries(gfm_license PUBLIC "-framework Security" "-framework IOKit" "-framework CoreFoundation")
elseif(WIN32)
  target_link_libraries(gfm_license PUBLIC advapi32 bcrypt ncrypt)
endif()
set(GFM_LICENSE_LIB gfm_license)
else()
  add_compile_definitions(GFM_NO_LICENSE=1)
  set(GFM_LICENSE_LIB "")
endif()

# Kindprozesse mit Pipes (POSIX: posix_spawn; Windows: CreateProcessW mit Job-Objekt)
add_library(gfm_process STATIC src/process/process.cpp)
# Client für die Engines (Mail, SQL) – braucht die FMX-Hilfen (fmx.h), daher im Plugin-Ziel:
# src/engine/engine_client.cpp steht in GFM_PLUGIN_SOURCES.
find_package(Threads REQUIRED)
target_link_libraries(gfm_process PUBLIC gfm_util Threads::Threads)
target_include_directories(gfm_process PUBLIC include src)
set_target_properties(gfm_process PROPERTIES POSITION_INDEPENDENT_CODE ON)

enable_testing()
set(GFM_TEST_SOURCES tests/unit_tests.cpp)
if(APPLE)
  list(APPEND GFM_TEST_SOURCES tests/media_probe_mac.mm)
  set_source_files_properties(tests/media_probe_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
endif()
add_executable(gfm_unit_tests ${GFM_TEST_SOURCES})
target_link_libraries(gfm_unit_tests PRIVATE gfm_util gfm_image gfm_pdf gfm_process ${GFM_LICENSE_LIB})
if(APPLE)
  target_link_libraries(gfm_unit_tests PRIVATE "-framework CoreText")
endif()
add_test(NAME unit COMMAND gfm_unit_tests)

# Prozess-Selbsttest: startet sich selbst als Kindprozess, läuft auf allen Plattformen ohne FileMaker
add_executable(gfm_process_selftest tests/process_selftest.cpp)
target_link_libraries(gfm_process_selftest PRIVATE gfm_util gfm_process)
if(WIN32)
  target_link_libraries(gfm_process_selftest PRIVATE shell32)
endif()
add_test(NAME process COMMAND gfm_process_selftest)

if(NOT GFM_BUILD_PLUGIN)
  return()
endif()

# ---- Plugin -------------------------------------------------------------------------
set(GFM_PLUGIN_SOURCES
  src/core/plugin.cpp
  src/core/fmx.cpp
  src/core/signature.cpp
  modules/core/core_module.cpp
  modules/sql/sql_module.cpp
  modules/file/file_module.cpp
  modules/xml/xml_module.cpp
  modules/system/system_module.cpp
  modules/image/image_module.cpp
  modules/pdf/pdf_module.cpp
  modules/process/process_module.cpp
  modules/mail/mail_module.cpp
  modules/mysql/mysql_module.cpp
  modules/ai/ai_module.cpp
  modules/workflow/workflow_module.cpp
  modules/biz/biz_io.cpp
  modules/biz/payment_module.cpp
  modules/biz/text_module.cpp
  modules/biz/einvoice_module.cpp
  modules/biz/swissqr_module.cpp
  src/engine/engine_client.cpp)
if(GFM_WITH_LICENSE)
  list(APPEND GFM_PLUGIN_SOURCES modules/license/license_module.cpp modules/license/license_admin.cpp)
endif()
if(APPLE)
  list(APPEND GFM_PLUGIN_SOURCES modules/ui/ui_mac.mm modules/ui/prefs_mac.mm modules/printer/printer_mac.mm modules/pim/pim_mac.mm
       modules/scan/scan_mac.mm)
  set_source_files_properties(modules/ui/ui_mac.mm modules/ui/prefs_mac.mm modules/printer/printer_mac.mm modules/pim/pim_mac.mm
       modules/scan/scan_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
else()
  # Windows/Linux: noch keine Oberfläche und keine Druckerfunktionen
  list(APPEND GFM_PLUGIN_SOURCES modules/ui/ui_stub.cpp modules/printer/printer_stub.cpp)
endif()

if(NOT FMX_SDK_DIR)
  message(FATAL_ERROR "FMX_SDK_DIR fehlt. Bitte -DFMX_SDK_DIR=<SDK-Ordner> angeben oder -DGFM_BUILD_PLUGIN=OFF.")
endif()

if(APPLE)
  find_path(FMWRAPPER_FRAMEWORK_DIR FMWrapper.framework
            PATHS "${FMX_SDK_DIR}" "${FMX_SDK_DIR}/Libraries/Mac" "${FMX_SDK_DIR}/Frameworks"
            NO_DEFAULT_PATH REQUIRED)
  add_library(gfm_plugin MODULE ${GFM_PLUGIN_SOURCES})
  set_target_properties(gfm_plugin PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION fmplugin
    OUTPUT_NAME "gFM Core"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
    MACOSX_BUNDLE_GUI_IDENTIFIER "${GFM_BUNDLE_ID}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    RESOURCE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/THIRD_PARTY_NOTICES.txt")
  target_sources(gfm_plugin PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/THIRD_PARTY_NOTICES.txt")
  target_compile_options(gfm_plugin PRIVATE "-F${FMWRAPPER_FRAMEWORK_DIR}")
  target_link_options(gfm_plugin PRIVATE
    "-F${FMWRAPPER_FRAMEWORK_DIR}" "-Wl,-exported_symbol,_FMExternCallProc")
  target_link_libraries(gfm_plugin PRIVATE gfm_util "-Wl,-weak_framework,FMWrapper" "-framework AppKit" "-framework QuartzCore" "-framework ApplicationServices"
                        "-framework EventKit" "-framework Contacts" "-framework Security" "-framework IOKit" "-framework SystemConfiguration"
                        "-framework ImageCaptureCore" "-framework Quartz")   # wie MBS: FMWrapper kommt aus dem Host
elseif(WIN32)
  find_path(FMWRAPPER_INCLUDE_DIR FMWrapper/FMXExtern.h
            PATHS "${FMX_SDK_DIR}/Headers" "${FMX_SDK_DIR}" NO_DEFAULT_PATH REQUIRED)
  find_library(FMWRAPPER_LIB FMWrapper
               PATHS "${FMX_SDK_DIR}/Libraries/Win/x64" "${FMX_SDK_DIR}/Libraries/Win" NO_DEFAULT_PATH REQUIRED)
  # Versionsressource: FileMaker liest die Version unter Windows aus FILEVERSION
  set(MAJOR ${PROJECT_VERSION_MAJOR})
  set(MINOR ${PROJECT_VERSION_MINOR})
  set(PATCH ${PROJECT_VERSION_PATCH})
  set(VERSION ${PROJECT_VERSION})
  configure_file(cmake/version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/version.rc" @ONLY)
  add_library(gfm_plugin SHARED ${GFM_PLUGIN_SOURCES} "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
  set_target_properties(gfm_plugin PROPERTIES OUTPUT_NAME "gFM Core" PREFIX "" SUFFIX ".fmx64")
  target_include_directories(gfm_plugin PRIVATE "${FMWRAPPER_INCLUDE_DIR}")
  target_link_libraries(gfm_plugin PRIVATE gfm_util "${FMWRAPPER_LIB}" ws2_32 bcrypt shell32 ole32 uuid wintrust
                        crypt32 version)
else()
  find_path(FMWRAPPER_INCLUDE_DIR FMWrapper/FMXExtern.h
            PATHS "${FMX_SDK_DIR}/Headers" "${FMX_SDK_DIR}" NO_DEFAULT_PATH REQUIRED)
  find_library(FMWRAPPER_LIB FMWrapper
               PATHS "${FMX_SDK_DIR}/Libraries/Linux" "${FMX_SDK_DIR}/Libraries" NO_DEFAULT_PATH REQUIRED)
  add_library(gfm_plugin SHARED ${GFM_PLUGIN_SOURCES})
  # soname = Version (so liest FileMaker sie unter Linux); FMWrapper zur Laufzeit aus /opt/FileMaker/lib
  set_target_properties(gfm_plugin PROPERTIES OUTPUT_NAME "gFM Core" PREFIX "" SUFFIX ".fmx"
                        CXX_VISIBILITY_PRESET hidden NO_SONAME ON BUILD_RPATH "/opt/FileMaker/lib"
                        INSTALL_RPATH "/opt/FileMaker/lib")
  target_include_directories(gfm_plugin PRIVATE "${FMWRAPPER_INCLUDE_DIR}")
  target_link_options(gfm_plugin PRIVATE "-Wl,-soname,${PROJECT_VERSION}")
  target_link_libraries(gfm_plugin PRIVATE gfm_util "${FMWRAPPER_LIB}" dl)
endif()

target_include_directories(gfm_plugin PRIVATE include src)
target_link_libraries(gfm_plugin PRIVATE gfm_image gfm_pdf gfm_process ${GFM_LICENSE_LIB})
