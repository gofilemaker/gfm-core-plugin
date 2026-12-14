# gFM Core

**Free, open-source plug-in for Claris FileMaker Pro and FileMaker Server.** E-invoicing with ZUGFeRD/Factur-X and XRechnung, PDF/A-3, e-mail (SMTP, IMAP, POP3), MySQL/MariaDB, SEPA, barcodes, OCR and more – 191 functions in 31 modules, all called the same way:

```
GFM ( "Module.Function" ; parameter ; … )

GFM ( "Core.Version" )
GFM ( "PDF.ToPDFA" ; Invoices::PDF )      // PDF → PDF/A-3b
```

Instead of "?", a failed call returns a JSON object such as `{"gfmError":{"code":"FILE_NOT_FOUND","num":2001,"message":"…"}}`, so scripts can check `gfmError.code`.

> **Status: pre-release 0.14.8** (adds ZUGFeRD 2.6 / Factur-X 1.10). Tested and confirmed with FileMaker Pro 26 on macOS; on Windows 10 (x64), FileMaker Pro 21 was confirmed with 0.14.7 (0.14.8 changes only the e-invoice code). FileMaker 19 and later and the Linux builds for FileMaker Server are intended but not tested yet. The macOS plug-in is one file for Apple silicon and Intel. The macOS package is signed with Developer ID and notarized by Apple; the Windows plug-in is not Authenticode-signed yet.

## Modules

| Module | What it does | Functions | Platforms |
|---|---|---:|---|
| `Archive` | Extract ZIP, TAR and TAR.GZ archives from containers or files | 1 | macOS, Windows, Linux¹ |
| `Bank` | Read electronic bank statements (camt, MT940, MT942) into uniform JSON | 1 | macOS, Windows, Linux¹ |
| `Barcode` | Barcodes, QR codes and DataMatrix as PNG, plus GiroCode and Swiss QR code | 5 | macOS, Windows, Linux¹ |
| `Calendar` | Read, create, change and delete events and calendars on the Mac | 11 | macOS |
| `Clipboard` | Take text and images from the clipboard straight into fields | 2 | macOS, Windows |
| `Contacts` | Read, create, change and delete contacts, groups and accounts on the Mac | 9 | macOS |
| `Core` | Version and build info, last error, logging, delayed script calls | 8 | macOS, Windows, Linux¹ |
| `CSV` | Write CSV files from JSON with your choice of delimiter, encoding and decimal separator | 1 | macOS, Windows, Linux¹ |
| `Date` | Public holidays and working days for Germany, Austria and Switzerland | 5 | macOS, Windows, Linux¹ |
| `Dialog` | Native open, save and folder dialogs | 3 | macOS, Windows |
| `EInvoice` | Create, validate, read and display e-invoices to EN 16931: XRechnung, ZUGFeRD/Factur-X and more | 15 | macOS, Windows, Linux¹ |
| `File` | Check, create, read, write, rename and delete files and folders from calculations | 9 | macOS, Windows, Linux¹ |
| `Hash` | SHA-256 of a file on disk | 1 | macOS, Windows, Linux¹ |
| `IBAN` | Validate and format IBANs, build them from bank code and account number | 2 | macOS, Windows, Linux¹ |
| `Image` | Scale, rotate, overlay, convert and save images | 6 | macOS, Windows |
| `Mail` | Send, fetch and manage e-mail (SMTP, IMAP, POP3), read and write MIME | 25 | macOS, Windows, Linux¹ |
| `MySQL` | Connect to MySQL and MariaDB servers, query and write – no ODBC driver needed | 14 | macOS, Linux¹ |
| `OCR` | Recognize text in images and scans with the operating system's OCR | 1 | macOS, Windows |
| `Payment` | Validate payment identifiers and build payment references | 2 | macOS, Windows, Linux¹ |
| `PDF` | Read PDF files and convert them to PDF/A-3b, optionally with an embedded e-invoice | 7 | macOS, Windows, Linux¹ |
| `Printer` | List printers, query and switch the default printer | 3 | macOS, Windows |
| `Process` | Start helper programs and talk to them via stdin/stdout | 17 | macOS, Windows, Linux¹ |
| `Progress` | Progress window with bar and cancel button for long scripts | 12 | macOS, Windows, Linux¹ |
| `Scan` | Use scanners through the operating system and import scans | 5 | macOS, Windows, Linux¹ |
| `SEPA` | SEPA credit transfer and direct debit files (pain.001, pain.008, ISO 20022) from JSON | 2 | macOS, Windows, Linux¹ |
| `SQL` | Insert, update and delete records via SQL, without a layout | 8 | macOS, Windows, Linux¹ |
| `SwissQR` | Create, validate and read Swiss QR-bills (IG QR-bill 2.4) | 5 | macOS, Windows, Linux¹ |
| `System` | Operating system, hardware, FileMaker application, environment and user folders | 4 | macOS, Windows, Linux¹ |
| `Text` | Format numbers and dates by pattern, fill text templates with data | 2 | macOS, Windows, Linux¹ |
| `Window` | Information about FileMaker Pro windows | 1 | macOS, Windows |
| `XML` | Query XML with XPath, pretty-print and validate against an XML schema | 4 | macOS, Windows, Linux¹ |

¹ Linux (FileMaker Server, x86_64 and arm64): built, not yet tested.

## Documentation

The handbook – introduction, installation, security, practical recipes and the complete function reference with examples and error codes – is published on gofilemaker.de, in German and as machine translations in nine more languages, online and as PDF:

**https://gofilemaker.de/plugins/gfm-core/dokumentation/**

For AI agents and coding assistants, the complete function reference is also available as a single Markdown file in English – all functions with signatures, parameters, return values, error codes and examples, the chapters on installation, security and fundamentals, and the FileMaker basics needed around the calls: [docs/gFM-Core-Function-Reference-en.md](docs/gFM-Core-Function-Reference-en.md)

**Example file for e-invoices:** [filemaker/beispiele](filemaker/beispiele) contains a small FileMaker app (German user interface, fictitious data) that creates, checks, receives and maps e-invoices with gFM Core 0.14.8 or later; every step is in its scripts. Each release from 0.14.8 on also carries it as a ZIP. Description with screenshots: https://gofilemaker.de/plugins/gfm-core/beispieldatei-e-rechnung/

**Building-blocks file:** [filemaker/bausteine/gFM_Core_Bausteine.fmp12](filemaker/bausteine/gFM_Core_Bausteine.fmp12) contains the custom functions and helper scripts from the handbook chapter on building blocks (JSON, paths, text, dates, HTTP, files, error checks, scanner), including the `gfm_Mail_*` functions for moving from Mailit. Import them into your own solution: first the custom functions, then the scripts. The file holds no data. Description: https://gofilemaker.de/plugins/gfm-core/dokumentation/bausteine/

The documentation sources will move into this repository.

## Installation

Download the package for your platform from [Releases](https://github.com/gofilemaker/gfm-core-plugin/releases): macOS (Apple silicon and Intel, notarized), Windows x64 (not signed yet) and Linux x64/arm64 for FileMaker Server (built, not tested yet). Each release lists the SHA-256 checksums of its packages in `SHA256SUMS`. Install them like any FileMaker plug-in (by hand or with the script step *Install Plug-In File*), then check with `GFM ( "Core.Version" )`.

## Building

The plug-in needs the **Claris FileMaker Plug-in SDK**, which is not part of this repository – download it from Claris. The unit tests build without it. Zint 2.16.0 (BSD-3-Clause) is fetched with a fixed SHA-256 checksum:

```bash
tools/hole-zint.sh
```

**macOS** (Xcode Command Line Tools; this is the path used for the confirmed builds):

```bash
tools/build-mac.sh tests                                  # unit tests, no SDK needed
FMX_SDK_DIR=/path/to/PlugInSDK tools/build-mac.sh plugin  # gFM Core.fmplugin (arm64 + x86_64, ad-hoc signed)
```

**Engines** (Rust 1.98 or later; `build-mac.sh plugin` builds and embeds them on macOS):

```bash
cd engine/mail && cargo test        # mail engine (SMTP, IMAP, POP3)
cd engine/sql  && cargo test        # SQL engine (MySQL, MariaDB)
```

**Windows and Linux:** the release packages are cross-built on a Mac; those scripts will follow. `plugin/CMakeLists.txt` (CMake 3.21+, C++17, libxml2, zlib) is meant for native builds but is not confirmed yet:

```bash
cmake -S plugin -B build -DFMX_SDK_DIR=/path/to/PlugInSDK   # or -DGFM_BUILD_PLUGIN=OFF for the unit tests only
cmake --build build --config Release && ctest --test-dir build --output-on-failure
```

## How gFM Core was made

gFM Core was developed for the ERP software gFM-Business, to replace several commercial plug-ins with one consistent plug-in. It was written largely with AI coding assistants, under the direction and review of the maintainer. Changes are checked by unit tests, by test runs inside FileMaker and by comparison runs against the plug-ins it replaces. If something looks wrong, please open an issue.

## Kurz auf Deutsch

gFM Core ist ein kostenloses Open-Source-Plugin für Claris FileMaker Pro und FileMaker Server: E-Rechnung mit ZUGFeRD und XRechnung, PDF/A-3, E-Mail, MySQL, SEPA, Barcodes, Texterkennung und mehr – 191 Funktionen mit einer einheitlichen Schreibweise `GFM ( "Modul.Funktion" ; … )`. Das Handbuch mit vollständiger Funktionsreferenz steht auf [gofilemaker.de](https://gofilemaker.de/plugins/gfm-core/dokumentation/), online und als PDF; die Pakete gibt es unter [Releases](https://github.com/gofilemaker/gfm-core-plugin/releases). Eine Beispieldatei für E-Rechnungen liegt unter [filemaker/beispiele](filemaker/beispiele), die Bausteine-Datei mit den eigenen Funktionen und Hilfsscripts unter [filemaker/bausteine](filemaker/bausteine/gFM_Core_Bausteine.fmp12). Getestet und bestätigt sind macOS und Windows x64; Linux ist gebaut, aber noch nicht getestet. Fehler und Wünsche bitte als Issue, Sicherheitslücken vertraulich (siehe [SECURITY.md](SECURITY.md)).

## License

gFM Core is licensed under the [Apache License 2.0](LICENSE); see [NOTICE](NOTICE). The mail and SQL engines are dual-licensed `MIT OR Apache-2.0`. Third-party components and their licenses are listed in [plugin/third_party/THIRD_PARTY_NOTICES.txt](plugin/third_party/THIRD_PARTY_NOTICES.txt). The FileMaker Plug-in SDK is not included.

Names and trademarks: see [TRADEMARKS.md](TRADEMARKS.md). FileMaker and Claris are trademarks of Claris International Inc.; gFM Core is an independent project and not affiliated with or endorsed by Claris.

## Contributing and security

Contributions are welcome – see [CONTRIBUTING.md](CONTRIBUTING.md) (Developer Certificate of Origin, `git commit -s`). Please report security vulnerabilities privately as described in [SECURITY.md](SECURITY.md).
