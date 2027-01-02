# gFM Core

**Free, open-source plug-in for Claris FileMaker Pro and FileMaker Server.** E-invoicing with ZUGFeRD/Factur-X and XRechnung, PDF/A-3, e-mail (SMTP, IMAP, POP3), MySQL/MariaDB, SEPA, barcodes, OCR, local AI models, licensing for your own solutions, your own functions built from FileMaker, gFM Core and other plug-ins, and more – 276 functions in 35 modules, all called the same way:

```
GFM ( "Module.Function" ; parameter ; … )

GFM ( "Core.Version" )
GFM ( "PDF.ToPDFA" ; Invoices::PDF )      // PDF → PDF/A-3b
```

Instead of "?", a failed call returns a JSON object such as `{"gfmError":{"code":"FILE_NOT_FOUND","num":2001,"message":"…"}}`, so scripts can check `gfmError.code`.

Since 0.15.1 every function is also available on its own, for example `GFM_PDF_ToPDFA ( Invoices::PDF )`, so FileMaker suggests gFM functions as you type in the calculation window.

> **Status: 0.20.3** (workflows can use SQL after a calculation). Tested and confirmed with FileMaker Pro 19, 20, 21, 22 and 26 on macOS, with FileMaker Pro 21 on Windows 10 (x64) and with FileMaker Server 21 on Linux arm64 and x86_64 (Ubuntu 22.04; x86_64 on an emulated processor), there with every command available on Linux. FileMaker 19 is the minimum version; on Linux, FileMaker Server 20.1 (x86_64) or 21.0 (arm64). The macOS plug-in is one file for Apple silicon and Intel. The macOS package is signed with Developer ID and notarized by Apple; the Windows plug-in is not Authenticode-signed yet.

## Modules

| Module | What it does | Functions | Platforms |
|---|---|---:|---|
| `AI` | Local AI models via Ollama, the Schall AI Local Connector or any OpenAI-compatible endpoint: chat, JSON output, vision, embeddings, tool calling, background jobs with streaming; also as provider for FileMaker's own AI script steps | 27 | macOS, Windows, Linux¹ |
| `Archive` | Extract ZIP, TAR and TAR.GZ archives from containers or files | 1 | macOS, Windows, Linux¹ |
| `Bank` | Read electronic bank statements (camt, MT940, MT942) into uniform JSON | 1 | macOS, Windows, Linux¹ |
| `Barcode` | Barcodes, QR codes and DataMatrix as PNG, plus GiroCode and Swiss QR code | 5 | macOS, Windows, Linux¹ |
| `Calendar` | Read, create, change and delete events and calendars on the Mac | 11 | macOS |
| `Clipboard` | Take text and images from the clipboard straight into fields | 2 | macOS, Windows |
| `Contacts` | Read, create, change and delete contacts, groups and accounts on the Mac | 9 | macOS |
| `Core` | Version and build info, settings, last error, logging, delayed script calls | 10 | macOS, Windows, Linux¹ |
| `CSV` | Write CSV files from JSON with your choice of delimiter, encoding and decimal separator | 1 | macOS, Windows, Linux¹ |
| `Date` | Public holidays and working days for Germany, Austria and Switzerland | 5 | macOS, Windows, Linux¹ |
| `Dialog` | Native open, save and folder dialogs | 3 | macOS, Windows |
| `EInvoice` | Create, validate, read and display e-invoices to EN 16931: XRechnung, ZUGFeRD/Factur-X and more | 15 | macOS, Windows, Linux¹ |
| `File` | Check, create, read, write, rename and delete files and folders from calculations | 9 | macOS, Windows, Linux¹ |
| `Hash` | SHA-256 of a file on disk | 1 | macOS, Windows, Linux¹ |
| `IBAN` | Validate and format IBANs, build them from bank code and account number | 2 | macOS, Windows, Linux¹ |
| `Image` | Scale, rotate, overlay, convert and save images | 6 | macOS, Windows |
| `License` | License and sell your own FileMaker solutions through a license server: activation, offline check, renewal, trial, purchase and subscriptions with checkout from FileMaker, server mode on FileMaker Server | 17 | macOS, Windows, Linux¹ |
| `LicenseAdmin` | Manage a license server from FileMaker: paired device with a key in the system key store | 5 | macOS, Windows |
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
| `Workflow` | Build your own functions from FileMaker functions, gFM Core and any installed plug-in: JSON format, builder functions, dry run, release with stated effects, import and export, tool descriptions for MCP | 33 | macOS, Windows, Linux¹ |
| `XML` | Query XML with XPath, pretty-print and validate against an XML schema | 4 | macOS, Windows, Linux¹ |

¹ Linux (FileMaker Server): arm64 and x86_64 tested with FileMaker Server 21 on Ubuntu 22.04 (x86_64 on an emulated processor).

## Documentation

The handbook – introduction, installation, security, practical recipes and the complete function reference with examples and error codes – is published on gofilemaker.de, in German and as machine translations in nine more languages, online and as PDF:

**[gofilemaker.de/en/plugins/gfm-core/documentation](https://gofilemaker.de/en/plugins/gfm-core/documentation/?utm_source=github&utm_medium=referral&utm_campaign=gfm-core&utm_content=readme-en)**

For AI agents and coding assistants, the complete function reference is also available as a single Markdown file in English – all functions with signatures, parameters, return values, error codes and examples, the chapters on installation, security and fundamentals, and the FileMaker basics needed around the calls: [docs/gFM-Core-Function-Reference-en.md](docs/gFM-Core-Function-Reference-en.md)

**Example file for e-invoices:** [filemaker/beispiele](filemaker/beispiele) contains a small FileMaker app (German user interface, fictitious data) that creates, checks, receives and maps e-invoices with gFM Core 0.14.8 or later; every step is in its scripts. Each release from 0.14.8 on also carries it as a ZIP. Description with screenshots: [gofilemaker.de/en/plugins/gfm-core/beispieldatei-e-rechnung](https://gofilemaker.de/en/plugins/gfm-core/beispieldatei-e-rechnung/?utm_source=github&utm_medium=referral&utm_campaign=gfm-core&utm_content=readme-en)

**Example file for local AI:** [filemaker/beispiele/ai](filemaker/beispiele/ai) contains a small FileMaker file (German user interface, fictitious data) that shows the `AI` functions and FileMaker's own AI script steps side by side: chat, JSON output, image analysis, embeddings and semantic search, a tool round and background jobs, through Ollama or the Schall AI Local Connector. Each release from 0.18.0 on also carries it as a ZIP.

**gFM Workflow Studio:** [filemaker/beispiele/workflow](filemaker/beispiele/workflow) contains a FileMaker file for building your own functions with the `Workflow` module: a library, an editor for parameters and steps, a dry run that shows every step, JSON view, import and export. Version 1.2.0 adds a marketplace: browse the workflow packs, install them and update them without leaving the file. Before anything is saved, the Studio checks the SHA-256 checksum and shows what a pack contains and may do. The user interface comes in ten languages. It needs gFM Core 0.20.0 or later, but no AI, cloud or license; third-party plug-ins are only used if you have them installed and licensed. Each release from 0.20.0 on also carries it as a ZIP.

**Workflow packs:** nine ready-made libraries for gFM Workflow Studio, free and open, each with ten workflows in ten languages, sample data and a guide in German with an English summary. Install them from the marketplace in the Studio, or import the JSON file of your language: [Issue e-invoices](filemaker/beispiele/workflow/packs/einvoice-out) (from the record to sending), [Incoming invoices](filemaker/beispiele/workflow/packs/einvoice-in) (from the inbox to the payment proposal), [PDF tools](filemaker/beispiele/workflow/packs/pdf-tools) (merge, split, archive, stamp, protect and more; some need BaseElements or MBS with DynaPDF), [Web and APIs](filemaker/beispiele/workflow/packs/web-api) (REST, OAuth, SFTP, feeds and chat messages; needs BaseElements, one workflow MBS), [Dates and deadlines](filemaker/beispiele/workflow/packs/dates) (deadlines, delivery dates, vacation, working time, calendar files), [Understand receipts and documents](filemaker/beispiele/workflow/packs/ai-documents) (receipts, paper invoices, contracts and photos, read by a language model on your own computer), [Payments and banking](filemaker/beispiele/workflow/packs/sepa-bank) (bank statements, SEPA files, IBAN checks, cash forecast, GiroCodes), [Send e-mail](filemaker/beispiele/workflow/packs/mail-send) (templates, mail merge, invitations, drafts, large and protected attachments) and [Import and export](filemaker/beispiele/workflow/packs/data-exchange) (CSV, Excel, JSON, XML and MySQL; two workflows need gFM Core 0.20.3). Release 0.20.3 carries each pack as a ZIP.

**Building-blocks file:** [filemaker/bausteine/gFM_Core_Bausteine.fmp12](filemaker/bausteine/gFM_Core_Bausteine.fmp12) contains the custom functions and helper scripts from the handbook chapter on building blocks (JSON, paths, text, dates, HTTP, files, error checks, scanner), including the `gfm_Mail_*` functions for moving from Mailit. Import them into your own solution: first the custom functions, then the scripts. The file holds no data. Description: [gofilemaker.de/en/plugins/gfm-core/documentation/bausteine](https://gofilemaker.de/en/plugins/gfm-core/documentation/bausteine/?utm_source=github&utm_medium=referral&utm_campaign=gfm-core&utm_content=readme-en)

**License building blocks:** [filemaker/bausteine/gFM_Core_Lizenz_Bausteine.fmp12](filemaker/bausteine/gFM_Core_Lizenz_Bausteine.fmp12) contains everything for licensing and selling your own solution through a license server with the `License` module: the custom functions `gfmLicense_Verify` and `gfmLicense_Text`, the scripts `gfm.License.*` and the layouts for the license window and the purchase page, with texts in 10 languages. The `Liesmich` script in the file explains how to take them over. The file holds no data and no license server details.

The documentation sources will move into this repository.

## Installation

Download the package for your platform from the [download page on gofilemaker.de](https://gofilemaker.de/en/plugins/gfm-core/download/?utm_source=github&utm_medium=referral&utm_campaign=gfm-core&utm_content=readme-en) or from [Releases](https://github.com/gofilemaker/gfm-core-plugin/releases): macOS (Apple silicon and Intel, notarized disk image: open it and drag `gFM Core.fmplugin` into the `Extensions` folder), Windows x64 (not signed yet) and Linux x64/arm64 for FileMaker Server. Each release lists the SHA-256 checksums of its packages in `SHA256SUMS`. Install them like any FileMaker plug-in (by hand or with the script step *Install Plug-In File*), then check with `GFM ( "Core.Version" )`.

## Building

The plug-in needs the **Claris FileMaker Plug-in SDK**, which is not part of this repository – download it from Claris. The unit tests build without it. Zint 2.16.0 (BSD-3-Clause) and Mbed TLS 4.1.2 (Apache-2.0, for the `License` module) are fetched with fixed SHA-256 checksums:

```bash
tools/hole-zint.sh
tools/hole-mbedtls.sh   # not needed with GFM_OHNE_LIZENZ=1 (build without the License module)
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
cd engine/ai   && cargo test        # AI engine (Ollama, Local Connector, OpenAI-compatible)
cd engine/license && cargo test     # license engine (HTTPS to the license server)
```

**Windows and Linux:** the release packages are cross-built on a Mac; those scripts will follow. `plugin/CMakeLists.txt` (CMake 3.21+, C++17, libxml2, zlib) is meant for native builds but is not confirmed yet:

```bash
cmake -S plugin -B build -DFMX_SDK_DIR=/path/to/PlugInSDK   # or -DGFM_BUILD_PLUGIN=OFF for the unit tests only
cmake --build build --config Release && ctest --test-dir build --output-on-failure
```

## How gFM Core was made

gFM Core was developed for the ERP software gFM-Business, to replace several commercial plug-ins with one consistent plug-in. It was written largely with AI coding assistants, under the direction and review of the maintainer. Changes are checked by unit tests, by test runs inside FileMaker and by comparison runs against the plug-ins it replaces. If something looks wrong, please open an issue.

## Kurz auf Deutsch

gFM Core ist ein kostenloses Open-Source-Plugin für Claris FileMaker Pro und FileMaker Server: E-Rechnung mit ZUGFeRD und XRechnung, PDF/A-3, E-Mail, MySQL, SEPA, Barcodes, Texterkennung und mehr – 276 Funktionen mit einer einheitlichen Schreibweise `GFM ( "Modul.Funktion" ; … )`, ab 0.15.1 auch einzeln als `GFM_Modul_Funktion` mit Vorschlägen beim Tippen im Formelfenster. Das Handbuch mit vollständiger Funktionsreferenz steht auf [gofilemaker.de](https://gofilemaker.de/plugins/gfm-core/dokumentation/?utm_source=github&utm_medium=referral&utm_campaign=gfm-core&utm_content=readme-de), online und als PDF; die Pakete gibt es auf der [Download-Seite](https://gofilemaker.de/plugins/gfm-core/download/?utm_source=github&utm_medium=referral&utm_campaign=gfm-core&utm_content=readme-de) und unter [Releases](https://github.com/gofilemaker/gfm-core-plugin/releases). Neu in 0.20.0 ist das kostenlose Modul `Workflow`: Damit setzen Sie eigene Funktionen aus FileMaker, gFM Core und installierten Fremdplugins zusammen, testen sie Schritt für Schritt und geben sie frei. Eine Beispieldatei für E-Rechnungen liegt unter [filemaker/beispiele](filemaker/beispiele), eine für lokale KI unter [filemaker/beispiele/ai](filemaker/beispiele/ai), das gFM Workflow Studio in zehn Sprachen mit Marktplatz für neun kostenlose Workflow-Packs unter [filemaker/beispiele/workflow](filemaker/beispiele/workflow), die Bausteine-Datei mit den eigenen Funktionen und Hilfsscripts unter [filemaker/bausteine](filemaker/bausteine/gFM_Core_Bausteine.fmp12). Getestet und bestätigt sind macOS, Windows x64 und FileMaker Server unter Linux arm64 und x86_64 (x86_64 mit emuliertem Prozessor). Fehler und Wünsche bitte als Issue, Sicherheitslücken vertraulich (siehe [SECURITY.md](SECURITY.md)).

## License

gFM Core is licensed under the [Apache License 2.0](LICENSE); see [NOTICE](NOTICE). The mail, SQL, AI and license engines are dual-licensed `MIT OR Apache-2.0`. Third-party components and their licenses are listed in [plugin/third_party/THIRD_PARTY_NOTICES.txt](plugin/third_party/THIRD_PARTY_NOTICES.txt). The FileMaker Plug-in SDK is not included.

Names and trademarks: see [TRADEMARKS.md](TRADEMARKS.md). FileMaker and Claris are trademarks of Claris International Inc.; gFM Core is an independent project and not affiliated with or endorsed by Claris.

## Contributing and security

Contributions are welcome – see [CONTRIBUTING.md](CONTRIBUTING.md) (Developer Certificate of Origin, `git commit -s`). Please report security vulnerabilities privately as described in [SECURITY.md](SECURITY.md).
