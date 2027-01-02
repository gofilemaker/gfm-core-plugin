---
title: "gFM Core 0.20.3 – function reference for AI agents"
product: gFM Core, plug-in for Claris FileMaker
version: 0.20.3
language: en
date: 2027-01-02
functions: 276
modules: 35
documentation: https://gofilemaker.de/en/plugins/gfm-core/dokumentation/
repository: https://github.com/gofilemaker/gfm-core-plugin
plugin_license: Apache-2.0
---

# gFM Core 0.20.3 – function reference for AI agents

gFM Core is a free, open-source plug-in for Claris FileMaker Pro and FileMaker Server (Apache License 2.0). It adds one external function, `GFM`, with 276 functions in 35 modules: e-invoices (ZUGFeRD, XRechnung), PDF, mail, payments (SEPA, Swiss QR bill, IBAN), barcodes, OCR, scanners, files, XML, CSV, SQL and MySQL, processes and more.

This file is meant for AI agents and developers who write FileMaker calculations and scripts with gFM Core. It contains the complete function reference with signatures, parameters, return values, error codes and examples, the chapters on installation, security and fundamentals, and the FileMaker basics needed around the calls. It is generated from the same sources as the manual and the website (https://gofilemaker.de/en/plugins/gfm-core/dokumentation/); the PDF manual in ten languages is available there.

**Platforms (0.20.3):** Tested and confirmed: macOS, Windows 10 x64 with FileMaker Pro 21, and FileMaker Server on Linux (Ubuntu 22.04), arm64 and x86_64 (x86_64 with an emulated processor).

**Conventions:** Code blocks marked `fm` are FileMaker calculations; scripts use English script step names. Each function starts with its signature and one line with platforms, FileMaker Server support, status and the number of parameters. If an example is followed by "Result:", exactly that result is run as an automated test.

## Contents

- [Rules for writing gFM Core calls](#rules-for-writing-gfm-core-calls)
- [Installation](#installation)
- [Security and policies](#security-and-policies)
- [Fundamentals](#fundamentals)
- [FileMaker essentials](#filemaker-essentials)
- [Function index](#function-index)
- [AI module](#ai-module)
- [Archive module](#archive-module)
- [Bank module](#bank-module)
- [Barcode module](#barcode-module)
- [CSV module](#csv-module)
- [Calendar module](#calendar-module)
- [Clipboard module](#clipboard-module)
- [Contacts module](#contacts-module)
- [Core module](#core-module)
- [Date module](#date-module)
- [Dialog module](#dialog-module)
- [EInvoice module](#einvoice-module)
- [File module](#file-module)
- [Hash module](#hash-module)
- [IBAN module](#iban-module)
- [Image module](#image-module)
- [License module](#license-module)
- [LicenseAdmin module](#licenseadmin-module)
- [Mail module](#mail-module)
- [MySQL module](#mysql-module)
- [OCR module](#ocr-module)
- [PDF module](#pdf-module)
- [Payment module](#payment-module)
- [Printer module](#printer-module)
- [Process module](#process-module)
- [Progress module](#progress-module)
- [SEPA module](#sepa-module)
- [SQL module](#sql-module)
- [Scan module](#scan-module)
- [SwissQR module](#swissqr-module)
- [System module](#system-module)
- [Text module](#text-module)
- [Window module](#window-module)
- [Workflow module](#workflow-module)
- [XML module](#xml-module)
- [Error codes](#error-codes)
- [Script step names in FileMaker language versions](#script-step-names-in-filemaker-language-versions)

## Rules for writing gFM Core calls

1. gFM Core has one external function. Every call is `GFM ( "Module.Function" ; parameter1 ; parameter2 ; … )`: the function name first, as text, then the parameters in the order of the signature, separated by semicolons.
2. Optional parameters are shown in braces `{ }`. Omit trailing ones; to set a later one, pass the earlier ones explicitly.
3. A failed call returns JSON with the key `gfmError` instead of the result, and FileMaker's `Get ( LastError )` stays 0. Check `JSONGetElement ( result ; "gfmError.code" )`, or call `GFM ( "Core.LastError" )` directly after the call. Compare `code`, never the text of `message`.
4. Pass options as a JSON object built with `JSONSetElement`. The valid keys are listed for each function.
5. Check availability with `GFM ( "Core.Has" ; "Module.Function" )` and `GFM ( "Core.Functions" )` (`platforms`, `server`). Functions that need a user interface return `NOT_SUPPORTED_ON_SERVER` on FileMaker Server.
6. Mail, SQL and starting programs are restricted by policy files in the gFM Core settings folder (see Security and policies). Callbacks need the extended privilege `fmplugin`.
7. Function names and JSON keys are the same in every language; script step names depend on the FileMaker language version (see the last section).
8. Use only functions listed in this file. If a function or parameter is not described here, it does not exist in this version.

## Installation

### Requirements

| | macOS | Windows | Linux |
|---|---|---|---|
| FileMaker | FileMaker Pro and FileMaker Server 19 or later | FileMaker Pro and FileMaker Server 19 or later | FileMaker Server 20.1 or later (x86_64) or 21.0 or later (arm64) |
| Operating system | macOS 10.15 (Intel) or 11 (Apple silicon) or later | Windows 10 or 11, 64-bit | x86_64 or arm64 with glibc 2.35 or later (e.g., Ubuntu 22.04) |
| Plug-in file | `gFM Core.fmplugin` (one file for Intel and Apple silicon) | `gFM Core.fmx64` | `gFM Core.fmx` (one each for x86_64 and arm64) |

So far, gFM Core has been tested in FileMaker Pro 19, 20, 21, 22 and 26 on macOS, in FileMaker Pro 21 on Windows 10 and in FileMaker Server 21 on Ubuntu 22.04 (arm64 and x86_64).

The plug-in file contains everything gFM Core needs, including the engines for Mail and MySQL. No further installation is required.

Download gFM Core only from the official sources: the [download page on gofilemaker.de](https://gofilemaker.de/plugins/gfm-core/download/) or the releases on GitHub ([github.com/gofilemaker/gfm-core-plugin/releases](https://github.com/gofilemaker/gfm-core-plugin/releases)). Each release includes a file `SHA256SUMS` with the checksums of all packages.

### Installing manually in FileMaker Pro

1. Quit FileMaker Pro. On macOS, open the disk image (`.dmg`); on Windows and Linux, unzip the ZIP file.
2. Copy the plug-in file to the `Extensions` folder (on macOS, drag it out of the disk image window):
   - macOS: `~/Library/Application Support/FileMaker/Extensions` (for all FileMaker versions) or `~/Library/Application Support/FileMaker/FileMaker Pro/<Version>/Extensions` (for this version only)
   - Windows: `%LOCALAPPDATA%\FileMaker\Extensions` or `%LOCALAPPDATA%\FileMaker\FileMaker Pro\<Version>\Extensions`
3. Start FileMaker Pro. In “Settings” (Windows: “Preferences”), on the “Plug-ins” tab, “gFM Core” must be selected.
4. Check: evaluate `GFM ( "Core.Version" )` in the Data Viewer or in a calculation field. The result is the version number.

The quickest way to find the right folder is “Settings” › “Plug-ins” › “Show Plug-In Folder”.

### Installing and updating with a script

FileMaker can install a plug-in from a container field. This lets you distribute gFM Core with your solution and keep it up to date on all workstations:

1. Create a table with one container field per platform and place the plug-in files in it with “Insert” › “File” (not as a ZIP file).
2. When the solution opens, check the installed version and, if necessary, run the “Install Plug-In File” script step with the matching container field.

```fm
Let ( [
  plugins = ¶ & Get ( InstalledFMPlugins ) & ¶ ;
  start = Position ( plugins ; ¶ & "gFM Core;" ; 1 ; 1 )
] ;
  If ( start = 0 ; "" ; GetValue ( Middle ( plugins ; start + 1 ; 200 ) ; 1 ) )
)
```

The result is empty if gFM Core is missing; otherwise it is, for example, `gFM Core;1.0.0;Enabled`: name, version and state (`Enabled`, `Disabled`, or `Ignored` if FileMaker could not load the plug-in). `Get ( InstalledFMPluginsAsJSON )` returns the platform and architecture for choosing the container field under `environment.platform` and `environment.architecture` (FileMaker 19.2.2 or later). Do not compare versions as text (“0.9” would otherwise be greater than “0.10”); compare them part by part as numbers.

Notes:

- In “Settings” › “Plug-ins”, the option that allows solutions to install files must be enabled. If the plug-in is disabled there, FileMaker installs the new version but does not enable it.
- **No restart needed:** gFM Core can be replaced while FileMaker Pro is running. FileMaker unloads the old version and loads the new one; it moves the old file to the `Extensions/Saved` folder. gFM Core closes any open progress windows itself; running engines are stopped and restart with the new version.
- After installing, use `GFM ( "Core.Version" )` to check that the new version is running.

### FileMaker Server

1. In Admin Console, allow database server plug-ins in the plug-in settings.
2. Place the plug-in file in the `Extensions` folder of the database server:
   - macOS: `/Library/FileMaker Server/Database Server/Extensions/`
   - Windows: `C:\Program Files\FileMaker\FileMaker Server\Database Server\Extensions\`
   - Linux: `/opt/FileMaker/FileMaker Server/Database Server/Extensions/`
3. Enable “gFM Core” in Admin Console. Alternatively, the “Install Plug-In File” script step installs the plug-in from a server script if Admin Console allows this.
4. Check: a server script that writes `GFM ( "Core.Version" )` to a field.

On Linux, the FileMaker Server installer creates the account `fmserver` with the home folder `/home/fmserver`, but does not create the folder itself. In that case gFM Core keeps its settings, policies, license data, log and unpacked engines in the folder `gfm-core` next to the plug-in: `/opt/FileMaker/FileMaker Server/Database Server/Extensions/gfm-core`, readable only by the account `fmserver`. Policies such as `ai-policy.json` then belong there as well. `GFM ( "Core.Settings" )` shows which folder applies under `configFolder`. Updating the plug-in leaves the folder in place.

On Linux, restart FileMaker Server once after replacing version 0.20.1 or earlier with a newer one. The first time you stop it afterward, the script engine may crash once more; this comes from the old version. From 0.20.2 on, it stops cleanly.

There is no user interface on the server. Functions that need one (dialogs, clipboard, printers, scanners) return `NOT_SUPPORTED_ON_SERVER` there. The progress functions are the exception: on the server they display nothing and only count, so that the same script runs on client and server. For each function, the function reference states whether it runs on the server.

On macOS, FileMaker Server loads only plug-ins with a valid signature (Developer ID). Use only signed release packages there.

### Verifying the signature

`GFM ( "Core.Info" )` returns the signature status of the loaded plug-in file under `signature`:

| Platform | Check (without network access) | `status` |
|---|---|---|
| macOS | code signature of the package, including the engines | `developerId` (with `notarized`: `true` if notarized), `signed`, `adhoc`, `unsigned`, `invalid` |
| Windows | Authenticode for plug-in and engines | `signed`, `untrusted`, `unsigned`, `invalid` |
| Linux | – | `unsupported` |

The release packages for macOS are signed with a Developer ID and notarized by Apple, even in the pre-releases (0.x). They come as a disk image (`.dmg`). If macOS reports “Apple could not verify ‘gFM Core.fmplugin’ is free of malware” when FileMaker starts, the plug-in usually comes from an older ZIP package: macOS 27.2 does not recognize the notarization of a plug-in installed this way when loading it. Delete it from the `Extensions` folder and install it again from the disk image. On Windows, the pre-releases are not yet signed; signing with Authenticode is planned from version 1.0.0. The Linux packages are not signed.

### About and settings

In FileMaker Pro on macOS and Windows, gFM Core has its own dialog: choose “Settings” › “Plug-ins”, select “gFM Core” and click “Configure”. The dialog does not exist on FileMaker Server; there you change the settings with `Core.SetSetting` (see below).

The “About” tab shows the version and build time, platform, FileMaker version, signature, license, the number of functions and modules, and the engines. The buttons lead to the plug-in page, the documentation, the function reference and GitHub. “Copy info” puts the details from `Core.Info` and the settings on the clipboard – paste them into every support request. They contain folder paths with the user name.

On the “Settings” tab:

| Setting | Effect | Default |
|---|---|---|
| Language | language of the gFM Core windows: “Automatic” or one of the ten languages | Automatic |
| Log: Level | which entries go into the log: Off, Errors only, Errors and warnings, Info or Everything (debug) | Everything (debug) |
| Log: Maximum size | a new log file starts when this size is reached | 10 MB |
| Record diagnostics | log every call until FileMaker quits (see “Security and policies”, section “Log”) | off |
| Progress dialog: Appears after | wait before the progress dialog of `Progress.Start` appears | 0.5 seconds |

“Open log folder” shows the folder with `gfm-core.log`. Under “Engines”, macOS shows “Included in the plug-in”. On Windows, the dialog names the current version of the engines and any old versions that earlier releases of gFM Core unpacked; “Delete old versions” frees their space. “Allowed programs (Process.*)” only shows how many programs are allowed. You edit the list in the file `process-allow.json` (see “Security and policies”); “Open folder” shows the folder containing the file.

Changes take effect immediately. They are saved for the user account on this computer in `settings.json` in the settings folder (see “gFM Core folders”) and apply to all files. The settings do not change the results of any function.

With “Automatic”, gFM Core shows its windows in the language of FileMaker. If FileMaker runs in English and the operating system is set to Polish, Czech or Turkish, the language of the operating system applies. FileMaker reads the description of gFM Core in the list of plug-ins only at startup; after you change the language, it appears there in the new language only after you restart FileMaker.

**In scripts and on FileMaker Server**, you read the settings with `GFM ( "Core.Settings" )` and change them with `Core.SetSetting`, for example:

```fm
GFM ( "Core.SetSetting" ; "logLevel" ; "warn" )
```

On the server, the settings apply to the account of the server service. The names and values are listed in the function reference under `Core.SetSetting`.

### gFM Core folders

| Purpose | macOS | Windows | Linux |
|---|---|---|---|
| Settings (`settings.json`, policies, allowlists, bank code file) | `~/Library/Application Support/gFM Core` | `%LOCALAPPDATA%\gFM Core` | `~/.config/gfm-core` (or `$XDG_CONFIG_HOME/gfm-core`) |
| Log `gfm-core.log` (and `gfm-core.1.log`) | `~/Library/Logs/gFM Core` | `%LOCALAPPDATA%\gFM Core\Logs` | `~/.local/state/gfm-core` |
| extracted engines | in the plug-in package (`Contents/Helpers`) | `<settings>\engines\<version>` | `<settings>/engines/<version>` |

These folders belong to the user account under which FileMaker runs – on FileMaker Server, that is the account of the server service. On Windows and Linux, gFM Core extracts the engines on first use and verifies them with SHA-256 before each start; a modified file is replaced.

### Uninstalling

1. Quit FileMaker (or disable the plug-in in Admin Console).
2. Delete the plug-in file from the `Extensions` folder.
3. If required, delete the settings folder and the log folder (see the table above). They contain only your settings, policies, allowlists and the log, no data from your FileMaker files.

## Security and policies

A plug-in runs with all the privileges of the FileMaker process. That is why gFM Core is configured conservatively from the start: anything that sends data outside or starts programs is possible only after you have deliberately allowed it. These allowlists are stored in files in the settings folder, not in your FileMaker files – so a script cannot extend them unnoticed.

| Platform | Settings folder |
|---|---|
| macOS | `~/Library/Application Support/gFM Core` |
| Windows | `%LOCALAPPDATA%\gFM Core` |
| Linux | `~/.config/gfm-core` |

On FileMaker Server, the folder of the user account under which the server service runs is used. If this account has no usable home folder (the normal case on Linux after installing FileMaker Server), it is the folder `gfm-core` next to the plug-in.

### Overview

| Area | Default | Allowed via |
|---|---|---|
| Sending and fetching mail | test mode: only servers on localhost, sending only to test domains | `mail-policy.json` |
| MySQL/MariaDB | test mode: only servers on localhost | `sql-policy.json` |
| External programs (`Process.*`) | only the gFM Core engines | `process-allow.json` or SHA-256 in the call |
| Your own functions (`Workflow.*`) | run only after a release that names their effects | `Workflow.Release`, upper limits in `workflow-policy.json` |
| XML | no external entities, no loading from the network | – |
| Archives | entries outside the target folder are rejected | – |
| PDF | upper limit for extracted data | – |
| Calendar, contacts (macOS) | access only after consent in macOS | macOS privacy settings |

### Mail: `mail-policy.json`

Without this file – or if it is invalid – the Mail engine works in **test mode**. Only connections to servers on localhost are then allowed, and messages go only to test domains: `*@test.local`, `*@localhost`, `*@example.com`, `*@example.org`, `*@example.net`, `*@*.test` and `*@*.invalid`. This way, a solution under development cannot send real mail.

For live operation, create the file with the mode `production`:

```json
{"mode": "production"}
```

Optionally, restrict servers and recipients:

```json
{"mode": "production", "allowHosts": ["mail.example.com"], "allowRecipients": ["*@example.com"]}
```

- If `allowHosts` is missing, all servers are allowed; if `allowRecipients` is missing, all recipients are allowed.
- Patterns may contain `*` (any number of characters) and `?` (one character). Matching is not case-sensitive.
- A blocked recipient or server results in the error `MAIL_POLICY` before a connection is established; `detail.blocked` lists the blocked addresses.

### MySQL: `sql-policy.json`

Without this file, **test mode** applies here too: only `localhost`, `127.0.0.1`, `::1` and Unix sockets are allowed.

```json
{"mode": "production", "allowHosts": ["db.example.com"], "allowPlaintext": false, "allowInsecureTls": false}
```

- If `allowHosts` is missing, all servers are allowed in `production` mode. Patterns with `*` and `?`.
- Connections outside your own computer are encrypted by default and verify the certificate. An unencrypted connection (`tls: off`) requires `allowPlaintext: true`; an encrypted connection without certificate verification (`tls: require`) requires `allowInsecureTls: true`. Use either only on your own protected network.
- Blocked destinations result in `MYSQL_POLICY` before a connection is established.

### External programs: `process-allow.json`

`Process.Start` and `Process.Run` start a program only if at least one condition is met:

1. It is a gFM Core engine.
2. The call specifies the program's SHA-256 checksum in the options (`sha256`), and it matches.
3. The program is listed in `process-allow.json`.

```json
{"programs": [
  {"path": "/usr/bin/qpdf"},
  {"path": "/opt/tools/converter", "sha256": "…64 hex characters…"}
]}
```

- `path` is the absolute path. With `sha256`, the program starts only as long as it is unchanged; otherwise you get `PROCESS_HASH_MISMATCH`.
- Otherwise gFM Core reports `PROCESS_NOT_ALLOWED`; `detail.allowlist` contains the path of the allowlist file.
- There is no shell: the program and its arguments are passed individually. Wildcards, redirections and chaining as in a terminal have no effect – and therefore cannot be injected either.
- When stopped, the program ends together with its child processes.

### Your own functions: `workflow-policy.json`

Workflows (module `Workflow`) run only after they have been released, and the release explicitly names every effect except reading. With `workflow-policy.json` you can additionally set upper limits that no workflow on this computer exceeds. Without the file, the defaults apply.

```json
{"effects": ["read", "write"], "blockedProviders": ["mbs"], "maxDurationMs": 60000}
```

In this example, network access, programs and deleting are blocked for all workflows, as are calls to the MBS plug-in. A violation returns `WORKFLOW_PERMISSION` before any step runs. All keys are described in the introduction to the `Workflow` module in the reference. Release workflows that you receive from others only after you have read what they do in `Workflow.Preview`.

### Callbacks and the extended privilege `fmplugin`

Some functions start a FileMaker script later: `Core.ScheduleScript`, `Process.OnData`, the asynchronous requests of Mail and MySQL, and `onDone` and the script tools of the AI module. FileMaker runs such scripts only if the account has the extended privilege `fmplugin` – provided the file knows this privilege (new files have it). If it is missing, FileMaker rejects the call with error 825, and gFM Core records this in the log.

Grant `fmplugin` only to the privilege sets whose accounts need callbacks.

### Passwords and credentials

gFM Core does not store passwords. You pass Mail and MySQL credentials with each call, for example from a variable. Do not store passwords in plain text in fields that many accounts can read, and do not write them to the log.

### Calendar and contacts (macOS)

macOS protects calendars and contacts. On first access, macOS asks for permission on behalf of FileMaker Pro; with `GFM ( "Calendar.Access" ; 1 )` or `GFM ( "Contacts.Access" ; 1 )` you can trigger the prompt deliberately. Consent then applies to FileMaker Pro and can be revoked in System Settings under “Privacy & Security”. Without consent, the functions return `PIM_ACCESS_DENIED`.

### Signatures

The release packages for macOS, including the engines, are signed with a Developer ID and notarized by Apple. On Windows, signing with Authenticode is planned from version 1.0.0; the pre-releases (0.x) are not yet signed there. Check the status with `JSONGetElement ( GFM ( "Core.Info" ) ; "signature.status" )` (see “Installation”). Each release also includes a file `SHA256SUMS` with the checksums of all packages.

### Log

gFM Core writes a line at startup and notes about problems (e.g., invalid allowlist files, rejected callbacks) to the file `gfm-core.log`. You write your own entries with `GFM ( "Core.Log" ; "info" ; "Text" )`. Each line begins with the time (UTC) and the level (`debug`, `info`, `warn`, `error`).

| Platform | Log folder |
|---|---|
| macOS | `~/Library/Logs/gFM Core` |
| Windows | `%LOCALAPPDATA%\gFM Core\Logs` |
| Linux | `~/.local/state/gfm-core` |

The “Level” setting determines which levels go into the log (default: all). When the file reaches the set size (default: 10 MB), gFM Core renames it to `gfm-core.1.log` and starts a new one; an older `gfm-core.1.log` is deleted in the process. You set both in the gFM Core dialog (see “Installation”, section “About and settings”), and on FileMaker Server with `Core.SetSetting`.

**Diagnostics:** To troubleshoot, you can log every call. Turn on “Record diagnostics” in the dialog or run `GFM ( "Core.SetSetting" ; "trace" ; 1 )`. Diagnostics run until FileMaker quits or you turn them off, and they write even when the level is set to “Off”. They produce many entries and are intended for short periods only. If FileMaker already crashes while loading the plug-in, start FileMaker with the environment variable `GFM_CORE_TRACE=1` instead.

### Reporting security vulnerabilities

Please report suspected security vulnerabilities confidentially, not as a public issue: via the “Report a vulnerability” function in the GitHub repository or to info@gofilemaker.de. Describe how the problem can be reproduced, and state the version (`Core.Version`) and platform.

## Fundamentals

### Calling a function

```fm
GFM ( "Modul.Funktion" ; parameter1 ; parameter2 ; … )
```

- The function name always comes first, as text. Case does not matter: `"iban.check"` works the same as `"IBAN.Check"`.
- The parameters follow in the order of the signature. In the function reference, optional parameters are shown in curly braces: `IBAN.Check ( iban { ; output } )`. You can simply omit optional parameters at the end. If you need a later parameter, specify the ones before it explicitly – preferably with their default values. Whether empty text `""` counts as the default is stated in the function reference for each parameter.
- Too few or too many parameters result in `MISSING_PARAMETER` or `TOO_MANY_PARAMETERS`; `detail.signature` shows the correct form.

### Standalone functions and suggestions while typing

From version 0.15.1, every function is also available as a standalone function. Its name begins with `GFM_`, followed by the function name with `_` instead of the dot:

```fm
GFM_IBAN_Check ( "DE89 3704 0044 0532 0130 00" ; "valid" )
```

This works exactly like `GFM ( "IBAN.Check" ; "DE89 3704 0044 0532 0130 00" ; "valid" )`: same parameters, same result, same error codes.

- **Suggestions:** In the calculation dialog, type part of the name, for example `CheckPDF` or `EInv`. FileMaker suggests the matching functions, and the list gets more precise with every letter. The short description of the highlighted function appears at the bottom. Press the Return key to accept the call with all its parameters; then replace the parameter names with your values.
- **In the text after `GFM (`** FileMaker suggests nothing: to FileMaker, the function name in quotation marks is just text.
- **Function list:** Under the external functions in the calculation dialog, you will find all standalone functions with their parameters and descriptions. The search field above the list finds them as well.
- **Updates:** Every standalone function keeps its name and its internal number permanently. Calculations that use them remain valid after an update.
- **Older versions:** A file that uses standalone functions needs gFM Core 0.15.1 or later on every computer, and on the FileMaker Server where it runs. If a solution is also to run with older versions, stay with `GFM ( "Module.Function" ; … )`.

### Results

Depending on the function, the result is text, a number, a date, JSON (as text) or a container (file or image). What exactly is returned is described in the function reference under “Return value”. Use “Set Field” to write container results to a container field.

Evaluate JSON results with FileMaker's JSON functions:

```fm
JSONGetElement ( GFM ( "IBAN.Check" ; "DE89370400440532013000" ) ; "country" )
```

Result: `DE`

### Container, path or text

Many functions that process files (PDF, e-invoice, mail, CSV, bank statements) accept their input in three forms:

| Form | Example | Note |
|---|---|---|
| Container | `Invoices::PDF` | Content and file name come from the container field. |
| Path | `"/Users/erika/Documents/invoice.pdf"` or `"filemac:/Macintosh HD/Users/erika/Documents/invoice.pdf"` | native paths and FileMaker paths (`filemac:`, `filewin:`, `file:`); the file must exist. |
| Text | `$xml` | the content itself, e.g., an XML text |

For output, such functions often have a `target` parameter:

| `target` | Result |
|---|---|
| empty | text (e.g., the XML) |
| a path (contains `/` or `\` or is a FileMaker path) | gFM Core writes the file and returns the path. |
| a file name, e.g., `"invoice.pdf"` | a container with this file name |

`Get ( DocumentsPath )`, `Get ( TemporaryPath )` and `Get ( DesktopPath )` return paths for FileMaker; `GFM ( "System.Folder" ; "downloads" )` returns the system's folders.

### Options as JSON

Functions with many settings take them as a JSON object in the `options` parameter. Build it with `JSONSetElement` – that way, quotation marks and special characters are always correct:

```fm
GFM ( "Progress.Start" ; "Export" ; "Creating invoices" ;
  JSONSetElement ( "{}" ; [ "total" ; 250 ; JSONNumber ] ; [ "cancel" ; "Cancel" ; JSONString ] ) )
```

The function reference lists the valid keys for each function.

### Numbers and dates

- **Numbers** can be passed as a FileMaker number (the file's locale then applies) or as text with a period or comma. gFM Core calculates amounts exactly in decimal arithmetic with commercial rounding, not with floating-point numbers.
- **Numbers in calculations:** Do not write decimal numbers in calculations as `3.14` – with a German locale, that is a calculation error. Use `314 / 100` or a field.
- **Dates** are accepted by gFM Core functions as a FileMaker date or timestamp or as text (ISO `2026-12-31`, German `31.12.2026`, US `12/31/2026`). Date results are real FileMaker dates unless the function returns JSON; there, dates are in ISO format.

### Evaluating errors

If a call fails, `GFM` does not return “?” but a JSON object:

```json
{"gfmError":{"code":"FILE_NOT_FOUND","num":2001,"message":"…","function":"Hash.File","detail":{…}}}
```

FileMaker itself does not report an error in this case; `Get ( LastError )` remains 0. So check the result. There are two ways:

**1. Directly on the result**

```fm
Let ( [
  r = GFM ( "PDF.Info" ; Invoices::PDF ) ;
  errorCode = JSONGetElement ( r ; "gfmError.code" )
] ;
  If ( IsEmpty ( errorCode ) ; JSONGetElement ( r ; "pages" ) ; "Error: " & errorCode )
)
```

**2. With `Core.LastError` in a script**

```
Set Field [ Invoices::Info ; GFM ( "PDF.Info" ; Invoices::PDF ) ]
Set Variable [ $error ; Value: GFM ( "Core.LastError" ) ]
If [ not IsEmpty ( $error ) ]
  Show Custom Dialog [ "PDF not readable" ; JSONGetElement ( $error ; "gfmError.message" ) ]
End If
```

`Core.LastError` returns the error of the **last** `GFM` call in this session, and nothing otherwise. Every further call resets it – so query it directly after the call you want to check. The custom function `gfm_Core_IsError` from the building blocks encapsulates this check.

Rules for robust solutions:

- Check `gfmError.code`, never the text of `message` – it may change.
- `detail` contains additional information depending on the error, such as the path, the expected signature or, for e-invoices, a `problems` list.
- An invalid value is not always an error: validation functions such as `IBAN.Check` or `EInvoice.Check` return the result of the check as data.

All codes are listed in the chapter “Error codes”.

### Platforms and servers

Every function in the reference has a fact sheet with its platforms and server support. If you call a function where it is not available, you get `NOT_SUPPORTED_ON_PLATFORM` or `NOT_SUPPORTED_ON_SERVER` – no crash, no “?”. For solutions that run on several platforms:

```fm
If ( GFM ( "Core.Has" ; "Scan.Acquire" ) ; … ; … )
```

`Core.Has` only tells you whether the installed version knows the function on this operating system. On Windows it also returns 1 for `MySQL.*` and `File.SetPermissions`, although calling them there reports `NOT_SUPPORTED_ON_PLATFORM`. `GFM ( "Core.Functions" )` shows under `platforms` (`mac`, `win`, `linux`) on which operating systems a function works, and under `server` whether it also runs on FileMaker Server.

### Script callbacks

Some tasks take longer or deliver their result later: output from a running program, the response of a mail server. Instead of waiting, gFM Core can start a script when the result is there:

| Function | Callback |
|---|---|
| `Core.ScheduleScript` | start a script after a delay, as soon as FileMaker is idle |
| `Process.OnData` | script when a program produces output |
| `Mail.RequestAsync`, `MySQL.RequestAsync` | script with the response to a request |

Callbacks run when FileMaker is idle: at most one script at a time, and only when no other script is running. The account needs the extended privilege `fmplugin` (see “Security and policies”).

### Engines

Mail and MySQL run in separate programs alongside FileMaker, the engines. gFM Core starts them itself on the first call and stops them together with FileMaker. If an engine crashes, FileMaker is unaffected; the next call restarts it. `GFM ( "Mail.Engine" )` and `GFM ( "MySQL.Engine" )` show state and version; `Mail.EngineStop` and `MySQL.EngineStop` stop them immediately.

### Log

With `GFM ( "Core.Log" ; "info" ; "Export started" )` you write your own lines to the gFM Core log. Where it is located and how you set its scope and size is described in the chapter “Security and policies”.

## FileMaker essentials

These are the FileMaker basics you need around `GFM` calls. Everything here was checked against the Claris FileMaker Pro 26 Help (help.claris.com, English) on 13 December 2026. "FileMaker 16" and similar give the version that introduced a function. gFM Core itself requires FileMaker 19 or later.

### Calculation syntax

- Separate parameters with a semicolon: `GFM ( "Core.Log" ; "info" ; "Export started" )`. Optional parameters are shown in braces `{ }`. If you specify an optional parameter, you must also specify all optional parameters before it.
- Text constants go in double quotation marks; `""` is empty text. Text without quotation marks is read as a field or function name.
- A backslash makes an operator character literal inside a text constant: `"\"Fred " & "and Jane\""` returns `"Fred and Jane"`.
- `&` concatenates text; `¶` inserts a carriage return (paragraph break).
- Comments: `/* … */` may span lines and can be nested; `//` comments out the rest of the line.
- `Let ( [ var1 = expression1 ; var2 = expression2 ] ; calculation )` sets variables from left to right. Later variables can use earlier ones. With a single variable the brackets are optional: `Let ( x = 5 ; x * x )` returns `25`.
- `$name` is a local variable: it exists only in the script that set it (not in sub-scripts) and is cleared when that script ends. `$$name` is a global variable: it exists in the whole file and is cleared when the file is closed. Variables belong to one file and one user.

Sources: [functions](https://help.claris.com/en/pro-help/content/functions.html), [text operators](https://help.claris.com/en/pro-help/content/text-operators.html), [text constants](https://help.claris.com/en/pro-help/content/text-constants-special-characters.html), [comments](https://help.claris.com/en/pro-help/content/adding-comments.html), [Let](https://help.claris.com/en/pro-help/content/let.html), [variables](https://help.claris.com/en/pro-help/content/using-variables.html)

### JSON functions

Many gFM Core functions take options as JSON or return JSON. Build JSON with `JSONSetElement` so quoting and escaping are always correct.

| Function | Since | Purpose |
|---|---|---|
| `JSONSetElement ( json ; keyOrIndexOrPath ; value ; type )` | FileMaker 16 | Returns `json` with `value` set at the key, index or path. With `json` = `""` it creates an object, or an array if the path starts with `[`. |
| `JSONGetElement ( json ; keyOrIndexOrPath )` | FileMaker 16 | Returns an element (object, array or value). |
| `JSONListKeys ( json ; keyOrIndexOrPath )` | FileMaker 16 | Lists the keys of an object or the indexes of an array. |
| `JSONListValues ( json ; keyOrIndexOrPath )` | FileMaker 16 | Lists the values. |
| `JSONDeleteElement ( json ; keyOrIndexOrPath )` | FileMaker 16 | Removes an element. |
| `JSONFormatElements ( json )` | FileMaker 16 | Adds tabs and line endings for reading and debugging. |
| `JSONGetElementType ( json ; keyOrIndexOrPath )` | FileMaker 19.5 | Returns the type of an element (same constants as below). |
| `JSONParse ( json )`, `JSONParsedState ( json )` | FileMaker 22 | Parse once and reuse; check whether JSON is valid. |

Values for `type` in `JSONSetElement` (use the name or the number, without quotation marks):

| Constant | Number | Result |
|---|---|---|
| `JSONString` | 1 | JSON string |
| `JSONNumber` | 2 | JSON number |
| `JSONObject` | 3 | JSON object (value must be a JSON object) |
| `JSONArray` | 4 | JSON array (value must be a JSON array) |
| `JSONBoolean` | 5 | JSON Boolean (`true` or a non-zero number is true) |
| `JSONNull` | 6 | JSON null (value is ignored) |
| `JSONRaw` | 0 | value is parsed as JSON as it is; if it is not valid JSON, it becomes a string |

Several elements in one call:

```fm
JSONSetElement ( "{}" ;
  [ "total" ; 250 ; JSONNumber ] ;
  [ "cancel" ; "Cancel" ; JSONString ]
)
```

Paths for `keyOrIndexOrPath`:

| Dot notation | Bracket notation | Meaning |
|---|---|---|
| `".name"` (leading period optional) | `"['name']"` | key `name` at the root |
| `".nameA.nameB"` | `"['nameA']['nameB']"` | key `nameB` inside `nameA` |
| `".[n]"` | `"[n]"` | element at index *n* (starting at 0) of a root array |
| `"[:]"` | `"[:]"` | last element of an array |
| `"[+]"` | `"[+]"` | position after the last element; use with `JSONSetElement` to append |

Use bracket notation when a key name contains a period.

- **Errors:** if the JSON cannot be parsed, the JSON functions return `?` followed by the parser's message. Test with `Left ( result ; 1 ) = "?"`. `JSONParsedState` returns -1 for invalid JSON, 0 if not parsed, and 1–6 for the type of valid JSON.
- **Numbers:** fractional numbers in JSON always use a period as the decimal separator, whatever the system or file formats are.
- gFM Core errors are not `?` but a JSON object with the key `gfmError` (see "Evaluating errors" in Fundamentals).

Sources: [JSON functions](https://help.claris.com/en/pro-help/content/json-functions.html), [JSONSetElement](https://help.claris.com/en/pro-help/content/jsonsetelement.html), [JSONParsedState](https://help.claris.com/en/pro-help/content/jsonparsedstate.html)

### Paths

| Function | Since | Returns |
|---|---|---|
| `Get ( DocumentsPath )` | FileMaker 8 | the user's Documents folder; in server-side scripts the Documents folder of FileMaker Server, a shared location for import and export. Empty in FileMaker WebDirect, the FileMaker Data API and Custom Web Publishing. |
| `Get ( TemporaryPath )` | FileMaker 9 | a temporary folder (name starts with `S` and a number). FileMaker Pro deletes it on quit. In server-side scripts each script has its own temporary folder, deleted when the script ends. Empty in WebDirect, the Data API and Custom Web Publishing. |
| `Get ( DesktopPath )` | FileMaker 8 | the desktop folder; FileMaker Pro only (empty elsewhere). macOS: `/DriveName/Users/username/Desktop/`, Windows: `/Drive:/Users/UserName/Desktop/` |
| `ConvertFromFileMakerPath ( filemakerPath ; format )` | FileMaker 19 | the path in a standard format: `PosixPath` (1, `/directory/filename`), `WinPath` (2, `drive:\directory\filename`), `URLPath` (3, `file:///directory/filename`); `?` if it cannot be converted |
| `ConvertToFileMakerPath ( standardPath ; format )` | FileMaker 19 | the reverse; `format` takes the same values; `?` if it cannot be converted |

FileMaker paths may carry a prefix: `file`, `filemac`, `filewin`, `filelinux` for data files; `image…` for pictures and PDFs inserted with Insert Picture or Insert PDF; `movie…` for audio and video; `fmnet` for a network path to a shared FileMaker file. A prefix ending in `mac`, `win` or `linux` limits the path to that platform.

gFM Core path parameters accept native paths and FileMaker paths, with or without a prefix (see the introduction of the File module).

Sources: [Get(DocumentsPath)](https://help.claris.com/en/pro-help/content/get-documentspath.html), [Get(TemporaryPath)](https://help.claris.com/en/pro-help/content/get-temporarypath.html), [Get(DesktopPath)](https://help.claris.com/en/pro-help/content/get-desktoppath.html), [ConvertFromFileMakerPath](https://help.claris.com/en/pro-help/content/convert-from-filemaker-path.html), [ConvertToFileMakerPath](https://help.claris.com/en/pro-help/content/convert-to-filemaker-path.html), [file paths](https://help.claris.com/en/pro-help/content/creating-file-paths.html)

### Containers and Base64

| Function | Since | Notes |
|---|---|---|
| `Base64Encode ( data )` | FileMaker 13 | Converts text to UTF-8 first (container data is encoded as it is). Output follows RFC 2045, with a line break (CR LF) after every 76 characters. The file name of a container is not kept. |
| `Base64EncodeRFC ( RFCNumber ; data )` | FileMaker 16 | `4648` or `3548`: no line breaks (usually what web APIs and JSON expect). `2045`: lines of 76 characters with CR LF. `1421`: lines of 64 characters with CR LF. `4880`: lines of 76 characters, CR LF and a 24-bit CRC. |
| `Base64Decode ( text { ; fileNameWithExtension } )` | FileMaker 13 | With a file name the result is container data (a file); without one it is text (the encoded text must have been UTF-8). |

To store a container result of `GFM`, write it to a container field with Set Field, or keep it in a variable.

Sources: [Base64Encode](https://help.claris.com/en/pro-help/content/base64encode.html), [Base64EncodeRFC](https://help.claris.com/en/pro-help/content/base64encoderfc.html), [Base64Decode](https://help.claris.com/en/pro-help/content/base64decode.html)

### Get functions and script control

| Item | Since | Notes |
|---|---|---|
| `Get ( InstalledFMPlugins )` | FileMaker 12 | one line per plug-in: name, version and state separated by semicolons, for example `MyPlugin1;1.0;Enabled`. State is `Enabled`, `Disabled` or `Ignored` (failed to load). |
| `Get ( InstalledFMPluginsAsJSON )` | FileMaker 19.2.2 | the same as JSON, with additional information |
| `Get ( SystemPlatform )` | FileMaker 6 or earlier | `1` macOS, `-2` Windows, `3` iOS or iPadOS, `4` FileMaker WebDirect, `5` CentOS Linux, `8` Ubuntu Linux |
| `Get ( LastError )`, `Get ( LastErrorDetail )` | FileMaker 6 or earlier | the FileMaker error of the last script step. Check it right after the step: a later successful step can clear it. gFM Core errors do not set it. |
| Set Error Capture [ On ] | FileMaker 6 or earlier | suppresses FileMaker's error dialogs so the script can handle errors. Server-side scripts and scripts run through the Data API or Custom Web Publishing always behave as if it were On. |
| `Get ( ScriptParameter )` | FileMaker 7 | the parameter passed to the script |
| Exit Script [ Text Result: … ] and `Get ( ScriptResult )` | FileMaker 6 or earlier; ScriptResult FileMaker 8 | Exit Script returns a result to the calling script, which reads it with `Get ( ScriptResult )`. |
| Perform Script on Server | FileMaker 13 | runs a script on FileMaker Server or FileMaker Cloud. The file must be hosted there, otherwise the step returns an error. In that script, use only gFM Core functions marked "FileMaker Server: yes"; the plug-in must be installed and enabled on the server (see Installation). |
| Install Plug-In File [ container ] | FileMaker 12 | installs a plug-in from a container field into the user's `Extensions` folder. Users can turn off "Allow Solutions to Install Files" in the plug-in settings. |

Sources: [Get(InstalledFMPlugins)](https://help.claris.com/en/pro-help/content/get-installedfmplugins.html), [Get(InstalledFMPluginsAsJSON)](https://help.claris.com/en/pro-help/content/get-installedfmpluginsasjson.html), [Get(SystemPlatform)](https://help.claris.com/en/pro-help/content/get-systemplatform.html), [Get(LastError)](https://help.claris.com/en/pro-help/content/get-lasterror.html), [Set Error Capture](https://help.claris.com/en/pro-help/content/set-error-capture.html), [Get(ScriptParameter)](https://help.claris.com/en/pro-help/content/get-scriptparameter.html), [Get(ScriptResult)](https://help.claris.com/en/pro-help/content/get-scriptresult.html), [Exit Script](https://help.claris.com/en/pro-help/content/exit-script.html), [Perform Script on Server](https://help.claris.com/en/pro-help/content/perform-script-on-server.html), [Install Plug-In File](https://help.claris.com/en/pro-help/content/install-plug-in-file.html), [installing plug-ins](https://help.claris.com/en/pro-help/content/installing-plug-ins.html)

## Function index

All functions, grouped by module in the order of the module sections below.

| Function | Signature | Purpose | Platforms | Server |
|---|---|---|---|---|
| `AI.AddMessage` | `AI.AddMessage ( history ; role ; content { ; options } )` | Appends a message to a history in OpenAI format, the format that FileMaker also uses for the message history. | macOS, Windows, Linux | yes |
| `AI.AllowScripts` | `AI.AllowScripts ( scripts { ; file } )` | Allows FileMaker scripts that a model may call as a script tool in this session. | macOS, Windows, Linux | yes |
| `AI.Cancel` | `AI.Cancel ( job )` | Cancels a running job. | macOS, Windows, Linux | yes |
| `AI.Chat` | `AI.Chat ( connection ; model ; messages { ; options } )` | Sends messages to a language model and returns the response with all details. | macOS, Windows, Linux | yes |
| `AI.Connect` | `AI.Connect ( name ; connection )` | Creates an AI connection under a name or replaces it. | macOS, Windows, Linux | yes |
| `AI.Connections` | `AI.Connections` | Lists the connections that have been created, without API keys. | macOS, Windows, Linux | yes |
| `AI.Disconnect` | `AI.Disconnect { ( name ) }` | Removes a connection. | macOS, Windows, Linux | yes |
| `AI.Embed` | `AI.Embed ( connection ; model ; text { ; options } )` | Calculates embeddings. | macOS, Windows, Linux | yes |
| `AI.Engine` | `AI.Engine` | Shows the state of the AI Engine. | macOS, Windows, Linux | yes |
| `AI.EngineStop` | `AI.EngineStop` | Stops the AI Engine. | macOS, Windows, Linux | yes |
| `AI.Generate` | `AI.Generate ( connection ; model ; prompt { ; options } )` | Like `AI.Chat`, but returns only the text of the response. | macOS, Windows, Linux | yes |
| `AI.Hosts` | `AI.Hosts { ( connection ) }` | Lists the AI computers of a connection. | macOS, Windows, Linux | yes |
| `AI.Image` | `AI.Image ( image { ; options } )` | Prepares an image as a message part. | macOS, Windows, Linux | yes |
| `AI.JSON` | `AI.JSON ( connection ; model ; prompt { ; schema ; options } )` | Structured output. | macOS, Windows, Linux | yes |
| `AI.Job` | `AI.Job ( job )` | Queries the state of a job. | macOS, Windows, Linux | yes |
| `AI.Jobs` | `AI.Jobs` | Lists the jobs of the calling session. | macOS, Windows, Linux | yes |
| `AI.ModelInfo` | `AI.ModelInfo ( connection ; model )` | Returns the capabilities and key data of a model. | macOS, Windows, Linux | yes |
| `AI.Models` | `AI.Models { ( connection ; options ) }` | Lists the available models with capabilities, context length and load state. | macOS, Windows, Linux | yes |
| `AI.Release` | `AI.Release ( job )` | Releases a job and cancels it if it is still running. | macOS, Windows, Linux | yes |
| `AI.Result` | `AI.Result ( job )` | Fetches the result of a finished job. | macOS, Windows, Linux | yes |
| `AI.Similarity` | `AI.Similarity ( a ; b )` | Calculates the cosine similarity of two vectors, e.g., two embeddings from `AI.Embed`. | macOS, Windows, Linux | yes |
| `AI.Start` | `AI.Start ( function ; parameter1 { ; parameter2 ; … } )` | Starts `AI.Chat`, `AI.Generate`, `AI.JSON`, `AI.Embed` or `AI.Vision` as a job in the background and immediately returns the job number. | macOS, Windows, Linux | yes |
| `AI.StartBatch` | `AI.StartBatch ( function ; connection ; model ; inputs { ; options } )` | Processes many prompts or texts in one job, several at the same time. | macOS, Windows, Linux | yes |
| `AI.Status` | `AI.Status { ( connection ) }` | Checks whether the server of a connection responds and returns version, latency and key data. | macOS, Windows, Linux | yes |
| `AI.ToolResult` | `AI.ToolResult ( job ; callId ; result )` | Delivers the result of a tool call to the waiting job. | macOS, Windows, Linux | yes |
| `AI.Vision` | `AI.Vision ( connection ; model ; image ; prompt { ; options } )` | Image analysis. | macOS, Windows, Linux | yes |
| `AI.Wait` | `AI.Wait ( job { ; timeoutMs } )` | Waits until a job delivers new text, reports a tool call or ends, for at most the given time. | macOS, Windows, Linux | yes |
| `Archive.Extract` | `Archive.Extract ( archive ; fileList ; targetFolder )` | Extracts an archive from a container or a file into a folder, either completely or only selected entries. | macOS, Windows, Linux | yes |
| `Bank.ReadStatement` | `Bank.ReadStatement ( statement { ; options } )` | Reads a bank statement in camt.052, camt.053, camt.054, MT940 or MT942 format and returns it as JSON. | macOS, Windows, Linux | yes |
| `Barcode.Generate` | `Barcode.Generate ( type ; text { ; width ; height ; rotation ; scale ; transparent ; humanReadable ; encoding ; option1 ; option2 ; option3 ; fileName } )` | Generates a barcode or 2D code as a PNG container. | macOS, Windows, Linux | yes |
| `Barcode.GiroCode` | `Barcode.GiroCode ( recipient ; iban ; amount ; remittanceInfo { ; options } )` | Generates a GiroCode. | macOS, Windows, Linux | yes |
| `Barcode.SwissQR` | `Barcode.SwissQR ( bill { ; options } )` | Generates the Swiss QR Code of the Swiss QR bill, with the Swiss cross in the center. | macOS, Windows, Linux | yes |
| `Barcode.Types` | `Barcode.Types ( { withLegacyNames } )` | Lists all code types that `Barcode.Generate` knows, with their Zint names. | macOS, Windows, Linux | yes |
| `Barcode.Version` | `Barcode.Version` | Returns the version of the built-in barcode library Zint. | macOS, Windows, Linux | yes |
| `CSV.Write` | `CSV.Write ( rows { ; options ; target } )` | Generates CSV from a JSON array of rows and outputs it as text, as a container or as a file. | macOS, Windows, Linux | yes |
| `Calendar.Access` | `Calendar.Access { ( request ) }` | Returns whether FileMaker Pro may access the calendars and, on request, has macOS ask once. | macOS | no |
| `Calendar.Calendars` | `Calendar.Calendars` | Returns all calendars for events, for example for a selection list of the calendar an event belongs to. | macOS | no |
| `Calendar.CreateCalendar` | `Calendar.CreateCalendar ( name { ; options } )` | Creates a new calendar, for example a separate calendar for events from FileMaker. | macOS | no |
| `Calendar.Delete` | `Calendar.Delete ( id { ; options } )` | Deletes an event. | macOS | no |
| `Calendar.DeleteCalendar` | `Calendar.DeleteCalendar ( id )` | Deletes a calendar with all its events. | macOS | no |
| `Calendar.Event` | `Calendar.Event ( id )` | Returns an event with all its details. | macOS | no |
| `Calendar.Events` | `Calendar.Events ( from ; to { ; calendar } )` | Returns all events in a period, sorted by start, optionally only from specific calendars. | macOS | no |
| `Calendar.FindExternal` | `Calendar.FindExternal ( externalId )` | Searches for events by their external ID (`externalId`). | macOS | no |
| `Calendar.Reset` | `Calendar.Reset` | Discards the cached calendar data. | macOS | no |
| `Calendar.Save` | `Calendar.Save ( event { ; options } )` | Creates an event or changes an existing one. | macOS | no |
| `Calendar.Sources` | `Calendar.Sources` | Returns the calendar sources, i.e. | macOS | no |
| `Clipboard.GetImage` | `Clipboard.GetImage { ( format ; fileName ) }` | Returns the image on the clipboard as a container, either as PNG or as JPEG. | macOS, Windows | no |
| `Clipboard.GetText` | `Clipboard.GetText` | Returns the text on the clipboard. | macOS, Windows | no |
| `Contacts.Access` | `Contacts.Access { ( request ) }` | Returns whether FileMaker Pro may access the contacts and, on request, has macOS ask once. | macOS | no |
| `Contacts.Containers` | `Contacts.Containers` | Returns the accounts in which contacts are stored (e.g. | macOS | no |
| `Contacts.CreateGroup` | `Contacts.CreateGroup ( name { ; options } )` | Creates a contact group, for example to group contacts from FileMaker. | macOS | no |
| `Contacts.Delete` | `Contacts.Delete ( id )` | Deletes a contact. | macOS | no |
| `Contacts.DeleteGroup` | `Contacts.DeleteGroup ( id )` | Deletes a contact group. | macOS | no |
| `Contacts.Get` | `Contacts.Get ( id )` | Returns a contact with all its details. | macOS | no |
| `Contacts.Groups` | `Contacts.Groups` | Returns all contact groups. | macOS | no |
| `Contacts.List` | `Contacts.List { ( options ) }` | Returns contacts as a JSON array. | macOS | no |
| `Contacts.Save` | `Contacts.Save ( contact { ; options } )` | Creates a contact or changes an existing one. | macOS | no |
| `Core.CancelScheduledScript` | `Core.CancelScheduledScript ( number )` | Removes a script call scheduled with `Core.ScheduleScript`, as long as it has not yet started. | macOS, Windows, Linux | no |
| `Core.Functions` | `Core.Functions` | Returns all functions that gFM Core knows on this computer, with signature and short description. | macOS, Windows, Linux | yes |
| `Core.Has` | `Core.Has ( function )` | Checks whether a function exists. | macOS, Windows, Linux | yes |
| `Core.Info` | `Core.Info` | Returns information about the loaded plug-in. | macOS, Windows, Linux | yes |
| `Core.LastError` | `Core.LastError` | Returns the error of the last failed `GFM` call. | macOS, Windows, Linux | yes |
| `Core.Log` | `Core.Log ( level ; text )` | Writes a line to the gFM Core log. | macOS, Windows, Linux | yes |
| `Core.ScheduleScript` | `Core.ScheduleScript ( file ; script { ; parameter ; delayMs } )` | Starts a FileMaker script later. | macOS, Windows, Linux | no |
| `Core.SetSetting` | `Core.SetSetting ( name ; value )` | Changes a gFM Core setting – the same values as on the “Settings” tab of the gFM Core dialog (see manual, chapter “Installation”). | macOS, Windows, Linux | yes |
| `Core.Settings` | `Core.Settings` | Returns the gFM Core settings for the signed-in user, the language actually in use, and the folders for settings and log. | macOS, Windows, Linux | yes |
| `Core.Version` | `Core.Version` | Returns the version number of the loaded plug-in. | macOS, Windows, Linux | yes |
| `Date.AddWorkdays` | `Date.AddWorkdays ( date ; days { ; region ; workdays } )` | Counts a number of working days forward or backward from a date and returns the result as a date. | macOS, Windows, Linux | yes |
| `Date.HolidayName` | `Date.HolidayName ( date { ; region } )` | Returns the name of the public holiday on a date, or empty text if the day is not a public holiday. | macOS, Windows, Linux | yes |
| `Date.Holidays` | `Date.Holidays ( year { ; region } )` | Returns all public holidays of a year for a region as a JSON array, sorted by date. | macOS, Windows, Linux | yes |
| `Date.IsWorkday` | `Date.IsWorkday ( date { ; region ; workdays } )` | Checks whether a day is a working day. | macOS, Windows, Linux | yes |
| `Date.Workdays` | `Date.Workdays ( from ; to { ; region ; workdays } )` | Counts the working days in a period; the first and the last day are included. | macOS, Windows, Linux | yes |
| `Dialog.OpenFile` | `Dialog.OpenFile { ( title ; startFolder ; fileTypes ; multiple ; format ) }` | Lets the user select one or more existing files. | macOS, Windows | no |
| `Dialog.SaveFile` | `Dialog.SaveFile { ( title ; fileName ; startFolder ; fileTypes ; format ) }` | Lets the user choose the folder and name for a new file. | macOS, Windows | no |
| `Dialog.SelectFolder` | `Dialog.SelectFolder { ( title ; startFolder ; format ) }` | Lets the user select a folder; in the dialog, the user can also create a new one. | macOS, Windows | no |
| `EInvoice.Attachment` | `EInvoice.Attachment ( invoice ; attachment { ; output } )` | Returns an attachment of an incoming e-invoice as a container, Base64 or text, or its details as JSON. | macOS, Windows, Linux | yes |
| `EInvoice.Attachments` | `EInvoice.Attachments ( invoice )` | Lists the attachments of an incoming e-invoice. | macOS, Windows, Linux | yes |
| `EInvoice.Check` | `EInvoice.Check ( invoice { ; format ; options } )` | Checks an invoice for mandatory information, calculation rules, code lists and the rules of the selected format. | macOS, Windows, Linux | yes |
| `EInvoice.Complete` | `EInvoice.Complete ( invoice )` | Calculates a model. | macOS, Windows, Linux | yes |
| `EInvoice.Create` | `EInvoice.Create ( invoice ; format { ; options ; target } )` | Creates the invoice XML from the model in the desired format. | macOS, Windows, Linux | yes |
| `EInvoice.Detect` | `EInvoice.Detect ( file )` | Detects whether a file is an e-invoice, and in which format. | macOS, Windows, Linux | yes |
| `EInvoice.Explain` | `EInvoice.Explain ( { rule } )` | Explains a validation rule, a key of the model or a BT number – with a title and a hint on what to do. | macOS, Windows, Linux | yes |
| `EInvoice.Formats` | `EInvoice.Formats` | Lists the formats that `EInvoice.Create` can create. | macOS, Windows, Linux | yes |
| `EInvoice.Map` | `EInvoice.Map ( mapping { ; options } )` | Builds the invoice model from the current record. | macOS, Windows, Linux | yes |
| `EInvoice.PDF` | `EInvoice.PDF ( pdf ; invoice { ; format ; options ; resultName } )` | Creates a ZUGFeRD/Factur-X or XRechnung PDF in one step. | macOS, Windows, Linux | yes |
| `EInvoice.Read` | `EInvoice.Read ( invoice )` | Reads an e-invoice – XML or PDF, in any format – and returns it as a model (JSON). | macOS, Windows, Linux | yes |
| `EInvoice.Receive` | `EInvoice.Receive ( invoice { ; options } )` | Processes an incoming e-invoice in one call. | macOS, Windows, Linux | yes |
| `EInvoice.SwissQR` | `EInvoice.SwissQR ( invoice { ; options ; pdf } )` | Turns the invoice model (or an e-invoice that has been read) into a Swiss QR bill. | macOS, Windows, Linux | yes |
| `EInvoice.Template` | `EInvoice.Template ( { format ; options } )` | Returns a complete model with sample values. | macOS, Windows, Linux | yes |
| `EInvoice.View` | `EInvoice.View ( invoice { ; options } )` | Creates a readable HTML view of an e-invoice for the web viewer and for printing – for example for a pure XML invoice without a PDF. | macOS, Windows, Linux | yes |
| `File.CreateFolder` | `File.CreateFolder ( path { ; recursive } )` | Creates a folder. | macOS, Windows, Linux | yes |
| `File.Delete` | `File.Delete ( path { ; recursive } )` | Deletes a file, a symbolic link or an empty folder. | macOS, Windows, Linux | yes |
| `File.Exists` | `File.Exists ( path { ; type } )` | Checks whether there is a file or folder at a path. | macOS, Windows, Linux | yes |
| `File.List` | `File.List ( folder { ; format ; hidden ; type } )` | Lists the contents of a folder as JSON or as a list of names. | macOS, Windows, Linux | yes |
| `File.Read` | `File.Read ( path { ; format ; filename } )` | Reads a file as text, as Base64 or hex, or as a container. | macOS, Windows, Linux | yes |
| `File.Rename` | `File.Rename ( path ; newName )` | Gives a file or folder a new name in the same folder. | macOS, Windows, Linux | yes |
| `File.SetPermissions` | `File.SetPermissions ( path ; mode )` | Sets the Unix access permissions of a file or folder, like `chmod` with an octal number. | macOS, Linux | yes |
| `File.Size` | `File.Size ( path )` | Returns the size of a file in bytes. | macOS, Windows, Linux | yes |
| `File.Write` | `File.Write ( path ; data { ; encoding } )` | Writes the content of a container or a text to a file. | macOS, Windows, Linux | yes |
| `Hash.File` | `Hash.File ( path { ; algorithm } )` | Calculates the SHA-256 checksum of a file. | macOS, Windows, Linux | yes |
| `IBAN.Check` | `IBAN.Check ( iban { ; output } )` | Checks an IBAN and returns – depending on `output` – all details as JSON, only 1/0, or the IBAN in a particular format. | macOS, Windows, Linux | yes |
| `IBAN.Create` | `IBAN.Create ( country ; bankCode ; account )` | Creates an IBAN from country, bank code and account number, and checks the result. | macOS, Windows, Linux | yes |
| `Image.Composite` | `Image.Composite ( image ; overlay { ; gravity ; operator ; filename } )` | Places one image over another, e.g. | macOS, Windows | yes |
| `Image.Convert` | `Image.Convert ( image ; format { ; filename ; quality } )` | Converts an image to PNG or JPEG. | macOS, Windows | yes |
| `Image.Info` | `Image.Info ( image )` | Returns the width, height, resolution and representations of an image container as JSON. | macOS, Windows | yes |
| `Image.Rotate` | `Image.Rotate ( image ; degrees { ; filename } )` | Rotates an image clockwise by a multiple of 90 degrees. | macOS, Windows | yes |
| `Image.Save` | `Image.Save ( image ; path { ; format ; quality } )` | Writes the image of a container to a file, converted to PNG or JPEG if desired. | macOS, Windows | yes |
| `Image.Scale` | `Image.Scale ( image ; geometry { ; filename } )` | Changes the size of an image. | macOS, Windows | yes |
| `License.Configure` | `License.Configure ( json )` | Sets the integration package and the solution for this FileMaker session. | macOS, Windows, Linux | yes |
| `License.Activate` | `License.Activate ( key { ; options } )` | Activates this installation with a license key at the license server. | macOS, Windows, Linux | yes |
| `License.Validate` | `License.Validate ( store )` | Renews the proofs at the license server. | macOS, Windows, Linux | yes |
| `License.Deactivate` | `License.Deactivate ( store )` | Releases this installation at the license server. | macOS, Windows, Linux | yes |
| `License.Verify` | `License.Verify ( store )` | Checks the license store **offline**. | macOS, Windows, Linux | yes |
| `License.State` | `License.State` | The last state of this session from `Verify`, `Activate`, `Validate`, or `Deactivate`. | macOS, Windows, Linux | yes |
| `License.Allowed` | `License.Allowed ( permission )` | Checks a permission against the last state of this session. | macOS, Windows, Linux | yes |
| `License.Feature` | `License.Feature ( name )` | Reads an attribute of the plan from the last state of this session. | macOS, Windows, Linux | yes |
| `License.HostHash` | `License.HostHash` | The identifier of this computer for this product. | macOS, Windows, Linux | yes |
| `License.Forget` | `License.Forget ( installationId )` | Deletes the token and pending operations of an installation **only on this computer**, without asking the server. | macOS, Windows, Linux | yes |
| `License.AvailablePlans` | `License.AvailablePlans ( { options } )` | Plans and add-on modules from the license server’s signed catalog, for example for a price table in the solution. | macOS, Windows, Linux | yes |
| `License.CheckoutURL` | `License.CheckoutURL ( plan { ; options } )` | Purchase address for a plan. | macOS, Windows, Linux | yes |
| `License.CheckoutStatus` | `License.CheckoutStatus ( purchaseId { ; options } )` | Queries the state of a purchase started by `License.CheckoutURL`. | macOS, Windows, Linux | yes |
| `License.UpgradeURL` | `License.UpgradeURL ( store ; targetPlan { ; options } )` | Signed address for a change to your own license. | macOS, Windows, Linux | yes |
| `License.PortalURL` | `License.PortalURL ( store { ; area } )` | Signed address of the license portal for this license. | macOS, Windows, Linux | yes |
| `License.StartTrial` | `License.StartTrial ( { options } )` | Fetches a trial license or free license directly from the solution and activates this installation, without a license key. | macOS, Windows, Linux | yes |
| `License.Diagnose` | `License.Diagnose` | Information for support, without secrets. | macOS, Windows, Linux | yes |
| `LicenseAdmin.Pair` | `LicenseAdmin.Pair ( connection ; serverURL ; access { ; options } )` | Pairs this computer with a license server and stores the connection under a name. | macOS, Windows, Linux | yes |
| `LicenseAdmin.Call` | `LicenseAdmin.Call ( connection ; method ; path { ; json { ; options } } )` | Sends a signed request to the management API of the license server. | macOS, Windows, Linux | yes |
| `LicenseAdmin.Status` | `LicenseAdmin.Status ( { connection } )` | Shows the connections on this computer without asking the server. | macOS, Windows, Linux | yes |
| `LicenseAdmin.Unpair` | `LicenseAdmin.Unpair ( connection )` | Unregisters this computer from the server and deletes the key and the connection. | macOS, Windows, Linux | yes |
| `LicenseAdmin.ConsoleURL` | `LicenseAdmin.ConsoleURL ( connection ; totp )` | Returns a link that opens the license server’s web console without signing in again. | macOS, Windows, Linux | yes |
| `Mail.Append` | `Mail.Append ( account ; folder ; message { ; options } )` | Stores a message in an IMAP folder, for example a sent message in the folder for sent messages, or a draft. | macOS, Windows, Linux | yes |
| `Mail.Build` | `Mail.Build ( message { ; options } )` | Builds a finished message in EML format (MIME) from JSON without sending it. | macOS, Windows, Linux | yes |
| `Mail.Close` | `Mail.Close { ( account ) }` | Immediately closes IMAP connections that are being kept open, instead of after 60 seconds. | macOS, Windows, Linux | yes |
| `Mail.Copy` | `Mail.Copy ( account ; folder ; uids ; target )` | Copies messages to another IMAP folder. | macOS, Windows, Linux | yes |
| `Mail.CreateFolder` | `Mail.CreateFolder ( account ; folder )` | Creates an IMAP folder. | macOS, Windows, Linux | yes |
| `Mail.Delete` | `Mail.Delete ( account ; folder ; uids { ; options } )` | Permanently deletes messages on the IMAP server. | macOS, Windows, Linux | yes |
| `Mail.DeleteFolder` | `Mail.DeleteFolder ( account ; folder )` | Deletes an IMAP folder on the server. | macOS, Windows, Linux | yes |
| `Mail.Engine` | `Mail.Engine` | Shows the status of the Mail Engine. | macOS, Windows, Linux | yes |
| `Mail.EngineStop` | `Mail.EngineStop` | Stops the Mail Engine. | macOS, Windows, Linux | yes |
| `Mail.Fetch` | `Mail.Fetch ( account ; folder ; uids { ; options } )` | Fetches messages from an IMAP folder and parses them like `Mail.Parse`. | macOS, Windows, Linux | yes |
| `Mail.Folders` | `Mail.Folders ( account { ; options } )` | Lists all IMAP folders of the account with their special role (Sent, Drafts, Trash …), with counters if desired. | macOS, Windows, Linux | yes |
| `Mail.IsValidAddress` | `Mail.IsValidAddress ( address )` | Checks the syntax of an e-mail address and returns 1 or 0. | macOS, Windows, Linux | yes |
| `Mail.List` | `Mail.List ( account { ; folder ; options } )` | Lists the messages of an IMAP folder with header data and flags, newest first. | macOS, Windows, Linux | yes |
| `Mail.Move` | `Mail.Move ( account ; folder ; uids ; target )` | Moves messages to another IMAP folder. | macOS, Windows, Linux | yes |
| `Mail.Parse` | `Mail.Parse ( eml { ; options } )` | Reads a saved message (EML) and splits it into header data, text, HTML and attachments. | macOS, Windows, Linux | yes |
| `Mail.POP3Delete` | `Mail.POP3Delete ( account ; numbers { ; options } )` | Deletes messages on a POP3 server. | macOS, Windows, Linux | yes |
| `Mail.POP3Fetch` | `Mail.POP3Fetch ( account ; numbers { ; options } )` | Fetches messages from a POP3 server and parses them like `Mail.Parse`. | macOS, Windows, Linux | yes |
| `Mail.POP3List` | `Mail.POP3List ( account )` | Lists all messages of a POP3 mailbox with number, size and unique identifier (UIDL). | macOS, Windows, Linux | yes |
| `Mail.RenameFolder` | `Mail.RenameFolder ( account ; folder ; newName )` | Renames an IMAP folder or moves it within the folder hierarchy. | macOS, Windows, Linux | yes |
| `Mail.Request` | `Mail.Request ( request { ; timeoutMs } )` | Sends any request as JSON to the Mail Engine. | macOS, Windows, Linux | yes |
| `Mail.RequestAsync` | `Mail.RequestAsync ( request ; file ; script )` | Sends a request like `Mail.Request` in the background. | macOS, Windows, Linux | no |
| `Mail.Send` | `Mail.Send ( account ; message { ; options } )` | Sends a message via SMTP. | macOS, Windows, Linux | yes |
| `Mail.SetFlags` | `Mail.SetFlags ( account ; folder ; uids ; add { ; remove } )` | Sets or removes flags on IMAP messages, e.g. | macOS, Windows, Linux | yes |
| `Mail.Status` | `Mail.Status ( account { ; folder } )` | Returns the counters of an IMAP folder without reading any messages. | macOS, Windows, Linux | yes |
| `Mail.ValidateAddress` | `Mail.ValidateAddress ( address )` | Checks the syntax of an e-mail address and returns details as JSON. | macOS, Windows, Linux | yes |
| `MySQL.Begin` | `MySQL.Begin ( handle )` | Starts a transaction on the connection. | macOS, Linux | yes |
| `MySQL.Close` | `MySQL.Close { ( handle ) }` | Closes a connection or, without a handle, all connections. | macOS, Linux | yes |
| `MySQL.Commit` | `MySQL.Commit ( handle )` | Commits the transaction started with `MySQL.Begin`. | macOS, Linux | yes |
| `MySQL.Connect` | `MySQL.Connect ( connection { ; user ; password ; options } )` | Opens a connection to a MySQL or MariaDB server and returns its handle. | macOS, Linux | yes |
| `MySQL.Connections` | `MySQL.Connections` | Lists the open connections of the SQL Engine, without passwords. | macOS, Linux | yes |
| `MySQL.Engine` | `MySQL.Engine` | Shows the state of the SQL Engine. | macOS, Linux | yes |
| `MySQL.EngineStop` | `MySQL.EngineStop` | Stops the SQL Engine and closes all connections in the process. | macOS, Linux | yes |
| `MySQL.Execute` | `MySQL.Execute ( handle ; sql { ; parameters ; options } )` | Executes a statement that changes data or tables. | macOS, Linux | yes |
| `MySQL.ExecuteBatch` | `MySQL.ExecuteBatch ( handle ; sql ; rows { ; options } )` | Executes a statement for many parameter rows, e.g. | macOS, Linux | yes |
| `MySQL.Ping` | `MySQL.Ping ( handle )` | Checks whether the connection still exists. | macOS, Linux | yes |
| `MySQL.Query` | `MySQL.Query ( handle ; sql { ; parameters ; options } )` | Executes a query and returns columns and rows as JSON or, like `ExecuteSQL`, as text. | macOS, Linux | yes |
| `MySQL.Request` | `MySQL.Request ( request { ; timeoutMs } )` | Sends any request as JSON to the SQL Engine. | macOS, Linux | yes |
| `MySQL.RequestAsync` | `MySQL.RequestAsync ( request ; file ; script )` | Sends a request like `MySQL.Request` in the background. | macOS, Linux | no |
| `MySQL.Rollback` | `MySQL.Rollback ( handle )` | Discards all changes since `MySQL.Begin`. | macOS, Linux | yes |
| `OCR.Text` | `OCR.Text ( image { ; languages ; mode } )` | Recognizes the text in an image and returns it line by line in reading order. | macOS, Windows | yes |
| `PDF.Attachment` | `PDF.Attachment ( pdf ; name\|number { ; output } )` | Returns a file embedded in a PDF as text or a container, or a single detail about it. | macOS, Windows, Linux | yes |
| `PDF.Attachments` | `PDF.Attachments ( pdf )` | Lists all files embedded in a PDF as a JSON array. | macOS, Windows, Linux | yes |
| `PDF.CheckPDFA` | `PDF.CheckPDFA ( pdf { ; icc } )` | Checks whether a PDF can be converted to PDF/A-3b, without converting it. | macOS, Windows, Linux | yes |
| `PDF.EInvoice` | `PDF.EInvoice ( pdf ; xml { ; resultName ; profile ; language ; icc } )` | Turns a PDF and a finished invoice XML (CII) into a PDF/A-3b with an embedded invoice. | macOS, Windows, Linux | yes |
| `PDF.Info` | `PDF.Info ( pdf )` | Returns the version, page count, metadata, PDF/A and e-invoice identification and the number of attachments of a PDF as JSON. | macOS, Windows, Linux | yes |
| `PDF.InvoiceProfile` | `PDF.InvoiceProfile ( xml )` | Detects the profile, file name and syntax of an invoice XML (ZUGFeRD, Factur-X, XRechnung in CII). | macOS, Windows, Linux | yes |
| `PDF.InvoiceXML` | `PDF.InvoiceXML ( pdf )` | Returns the invoice XML of a ZUGFeRD, Factur-X or XRechnung PDF as text. | macOS, Windows, Linux | yes |
| `PDF.ToPDFA` | `PDF.ToPDFA ( pdf { ; resultName ; language ; icc } )` | Converts a PDF to PDF/A-3b without embedding invoice data – for example for archive copies of letters or receipts. | macOS, Windows, Linux | yes |
| `Payment.RFReference` | `Payment.RFReference ( base )` | Creates an RF creditor reference according to ISO 11649 from your own identifier, such as an invoice or customer number. | macOS, Windows, Linux | yes |
| `Payment.Validate` | `Payment.Validate ( type ; value )` | Checks the structure and check digit of a BIC, creditor ID, Leitweg-ID, RF reference, QR reference or IBAN. | macOS, Windows, Linux | yes |
| `Printer.Default` | `Printer.Default ( { type } )` | Returns the default printer of the logged-in user. | macOS, Windows | no |
| `Printer.List` | `Printer.List ( { type } )` | Lists all printers known to the system. | macOS, Windows | no |
| `Printer.SetDefault` | `Printer.SetDefault ( printer )` | Makes a printer the default printer of the logged-in user. | macOS, Windows | no |
| `Process.Available` | `Process.Available ( handle )` | Returns the number of bytes in standard output that have arrived but have not yet been fetched. | macOS, Windows, Linux | yes |
| `Process.CloseInput` | `Process.CloseInput ( handle )` | Closes the program's input as soon as all queued data has been written. | macOS, Windows, Linux | yes |
| `Process.ExitCode` | `Process.ExitCode ( handle )` | Returns the exit code of the program as soon as it has ended. | macOS, Windows, Linux | yes |
| `Process.IsRunning` | `Process.IsRunning ( handle )` | Checks whether the program is still running. | macOS, Windows, Linux | yes |
| `Process.List` | `Process.List` | Lists all processes that gFM Core has started and not yet released. | macOS, Windows, Linux | yes |
| `Process.OnData` | `Process.OnData ( handle ; file ; script { ; parameter } )` | Starts a FileMaker script as soon as the program delivers new output and when it ends. | macOS, Windows, Linux | no |
| `Process.Read` | `Process.Read ( handle { ; maxBytes ; encoding } )` | Fetches the standard output of the program that has arrived so far, without waiting. | macOS, Windows, Linux | yes |
| `Process.ReadError` | `Process.ReadError ( handle { ; maxBytes ; encoding } )` | Fetches the error output (stderr) of the program that has arrived so far, without waiting. | macOS, Windows, Linux | yes |
| `Process.ReadLine` | `Process.ReadLine ( handle )` | Fetches the next complete line of standard output without waiting – useful for programs that respond line by line. | macOS, Windows, Linux | yes |
| `Process.Release` | `Process.Release ( handle )` | Releases the handle. | macOS, Windows, Linux | yes |
| `Process.Run` | `Process.Run ( program ; arguments { ; options ; input ; timeoutMs } )` | Starts an allowed program, writes `input` to its input, waits for it to end and returns the exit code and the outputs as JSON. | macOS, Windows, Linux | yes |
| `Process.Start` | `Process.Start ( program ; arguments { ; options } )` | Starts an allowed program without a shell and returns the handle with which you address it through the other Process functions. | macOS, Windows, Linux | yes |
| `Process.Status` | `Process.Status ( handle )` | Returns the state of a process as JSON. | macOS, Windows, Linux | yes |
| `Process.Terminate` | `Process.Terminate ( handle { ; immediately } )` | Ends the program together with the programs it started itself. | macOS, Windows, Linux | yes |
| `Process.Wait` | `Process.Wait ( handle ; ms )` | Waits until the program ends – at most for the specified time. | macOS, Windows, Linux | yes |
| `Process.Write` | `Process.Write ( handle ; text { ; encoding } )` | Writes text or bytes to the program's input. | macOS, Windows, Linux | yes |
| `Process.WriteLine` | `Process.WriteLine ( handle ; text )` | Writes a text and a line ending (LF) to the program's input – suitable for programs that read line by line, for example with JSON lines (NDJSON). | macOS, Windows, Linux | yes |
| `Progress.Cancelled` | `Progress.Cancelled` | Queries whether the user has clicked the cancel button since the window was last shown. | macOS, Windows | yes |
| `Progress.End` | `Progress.End` | Ends a progress started with `Progress.Start` and closes the window. | macOS, Windows, Linux | yes |
| `Progress.Hide` | `Progress.Hide` | Hides the progress window. | macOS, Windows | yes |
| `Progress.SetBottomText` | `Progress.SetBottomText ( text )` | Sets the text below the bar, for example “Step 2 of 5”. | macOS, Windows | yes |
| `Progress.SetButton` | `Progress.SetButton ( text )` | Sets the label of the button or hides the button. | macOS, Windows | yes |
| `Progress.SetTitle` | `Progress.SetTitle ( text )` | Sets the window title. | macOS, Windows | yes |
| `Progress.SetTopText` | `Progress.SetTopText ( text )` | Sets the highlighted text above the bar; it usually describes the current task. | macOS, Windows | yes |
| `Progress.SetValue` | `Progress.SetValue ( value )` | Sets the position of the bar in percent or switches to an activity indicator if the total amount is unknown. | macOS, Windows | yes |
| `Progress.Show` | `Progress.Show { ( title ; topText ; bottomText ; button ) }` | Shows the progress window. | macOS, Windows | yes |
| `Progress.Start` | `Progress.Start ( title ; text { ; options } )` | Begins a progress with a known or unknown total. | macOS, Windows, Linux | yes |
| `Progress.Step` | `Progress.Step { ( text ; steps ) }` | Counts on, updates the bar and the remaining time and reports whether the user has canceled. | macOS, Windows, Linux | yes |
| `Progress.Update` | `Progress.Update` | Redraws the window and accepts a click on the cancel button. | macOS, Windows | yes |
| `SEPA.CreditTransfer` | `SEPA.CreditTransfer ( data { ; options ; target } )` | Creates a SEPA credit transfer file (pain.001) with one or more credit transfers from your account. | macOS, Windows, Linux | yes |
| `SEPA.DirectDebit` | `SEPA.DirectDebit ( data { ; options ; target } )` | Creates a SEPA direct debit file (pain.008) with which you collect amounts from the accounts of your customers or members. | macOS, Windows, Linux | yes |
| `SQL.Delete` | `SQL.Delete ( file ; table ; keyField ; keyValue )` | Deletes exactly one record that has the key value in the key field. | macOS, Windows, Linux | yes |
| `SQL.DeleteAll` | `SQL.DeleteAll ( file ; table ; keyField ; keyValue )` | Deletes all records that have the key value in the key field. | macOS, Windows, Linux | yes |
| `SQL.Execute` | `SQL.Execute ( file ; sql { ; columnSeparator ; rowSeparator ; parameter1 ; … } )` | Executes any FileMaker SQL statement. | macOS, Windows, Linux | yes |
| `SQL.ExecuteOnIdle` | `SQL.ExecuteOnIdle ( file ; sql )` | Executes a schema change (ALTER, CREATE or DROP) as soon as FileMaker is idle. | macOS, Windows, Linux | yes |
| `SQL.Insert` | `SQL.Insert ( file ; table ; field1 ; value1 { ; field2 ; value2 … } )` | Creates a new record and fills the specified fields. | macOS, Windows, Linux | yes |
| `SQL.LastIdleError` | `SQL.LastIdleError` | Returns the result of the statement last executed with `SQL.ExecuteOnIdle`. | macOS, Windows, Linux | yes |
| `SQL.Update` | `SQL.Update ( file ; table ; keyField ; keyValue ; field1 ; value1 { ; … } )` | Changes exactly one record that has the key value in the key field. | macOS, Windows, Linux | yes |
| `SQL.UpdateAll` | `SQL.UpdateAll ( file ; table ; keyField ; keyValue ; field1 ; value1 { ; … } )` | Changes all records that have the key value in the key field. | macOS, Windows, Linux | yes |
| `Scan.Acquire` | `Scan.Acquire { ( options ) }` | Scans without a window using fixed settings. | macOS, Windows | no |
| `Scan.Devices` | `Scan.Devices { ( waitTime ) }` | Lists the scanners the system knows. | macOS, Windows | no |
| `Scan.ImportFolder` | `Scan.ImportFolder ( folder { ; options } )` | Returns the files that a network scanner has scanned into a folder, oldest first, and optionally moves them to a folder for processed files. | macOS, Windows, Linux | yes |
| `Scan.Panel` | `Scan.Panel { ( options ) }` | Opens the system's scan window with preview. | macOS, Windows | no |
| `Scan.SelectDevice` | `Scan.SelectDevice { ( title ) }` | Shows a window for choosing the scanner. | macOS, Windows | no |
| `SwissQR.Bill` | `SwissQR.Bill ( bill { ; options ; pdf } )` | Creates the payment part with receipt of a QR bill. | macOS, Windows, Linux | yes |
| `SwissQR.BillInformation` | `SwissQR.BillInformation ( data )` | Creates bill information in the S1 syntax from JSON, or splits S1 text into JSON. | macOS, Windows, Linux | yes |
| `SwissQR.Check` | `SwissQR.Check ( bill )` | Checks the data of a QR bill according to the same rules as `SwissQR.Bill` and returns all findings with a hint on what to do. | macOS, Windows, Linux | yes |
| `SwissQR.Read` | `SwissQR.Read ( content )` | Reads the content of a Swiss QR Code, for example from a handheld scanner or from text recognition, and checks it. | macOS, Windows, Linux | yes |
| `SwissQR.Reference` | `SwissQR.Reference ( base { ; output } )` | Creates a QR reference (27 digits) from your own number, e.g. | macOS, Windows, Linux | yes |
| `System.Env` | `System.Env ( name )` | Reads an environment variable of the FileMaker process. | macOS, Windows, Linux | yes |
| `System.Folder` | `System.Folder ( type { ; format } )` | Returns the path of a standard folder of the logged-in user, e.g. | macOS, Windows, Linux | yes |
| `System.Hardware` | `System.Hardware` | Returns the computer name, the logged-in user, the model, the serial number (macOS), the memory and the number of processor cores. | macOS, Windows, Linux | yes |
| `System.Info` | `System.Info` | Returns the operating system, the architecture and the FileMaker application in which gFM Core is running. | macOS, Windows, Linux | yes |
| `Text.Format` | `Text.Format ( value ; pattern { ; language } )` | Formats a number, a date or a timestamp according to a pattern. | macOS, Windows, Linux | yes |
| `Text.Template` | `Text.Template ( template ; data { ; options } )` | Fills a text template with values from JSON. | macOS, Windows, Linux | yes |
| `Window.ID` | `Window.ID` | Returns a number for the frontmost FileMaker window. | macOS, Windows | no |
| `Workflow.AddCondition` | `Workflow.AddCondition ( draft ; stepID ; condition )` | Defines when a step of a draft runs (`when`). | macOS, Windows, Linux | yes |
| `Workflow.AddParameter` | `Workflow.AddParameter ( draft ; name { ; type ; info } )` | Adds an input parameter to a draft. | macOS, Windows, Linux | yes |
| `Workflow.AddStep` | `Workflow.AddStep ( draft ; step { ; position } )` | Adds a step to a draft. | macOS, Windows, Linux | yes |
| `Workflow.Delete` | `Workflow.Delete ( name { ; storage ; revision } )` | Deletes a saved workflow together with its release. | macOS, Windows, Linux | yes |
| `Workflow.Dependencies` | `Workflow.Dependencies ( workflow { ; storage } )` | Lists what a workflow needs. | macOS, Windows, Linux | yes |
| `Workflow.Discard` | `Workflow.Discard ( draft )` | Closes a draft without saving it. | macOS, Windows, Linux | yes |
| `Workflow.Edit` | `Workflow.Edit ( workflow { ; storage } )` | Opens a saved workflow or a definition as a draft for the builder functions. | macOS, Windows, Linux | yes |
| `Workflow.Execute` | `Workflow.Execute ( name { ; parameterJSON ; name1 ; value1 ; ... } )` | Runs a released workflow and returns its result with the type from `return`. | macOS, Windows, Linux | yes |
| `Workflow.Export` | `Workflow.Export ( name { ; storage ; options } )` | Returns the definition of one workflow or a library of several. | macOS, Windows, Linux | yes |
| `Workflow.Functions` | `Workflow.Functions ( provider { ; search } )` | Lists the functions of a provider that can be used in workflows, with their effects. | macOS, Windows, Linux | yes |
| `Workflow.Import` | `Workflow.Import ( json { ; storage ; options } )` | Imports a workflow or a library. | macOS, Windows, Linux | yes |
| `Workflow.Info` | `Workflow.Info ( name { ; storage } )` | Returns the details of a saved workflow. | macOS, Windows, Linux | yes |
| `Workflow.LastRun` | `Workflow.LastRun ( )` | Returns the log of the last run in this session and file, even after an error. | macOS, Windows, Linux | yes |
| `Workflow.List` | `Workflow.List ( { storage } )` | Lists the saved workflows. | macOS, Windows, Linux | yes |
| `Workflow.MoveStep` | `Workflow.MoveStep ( draft ; stepID ; position )` | Moves a step of a draft, including into or out of a branch. | macOS, Windows, Linux | yes |
| `Workflow.New` | `Workflow.New ( name { ; info } )` | Starts a new workflow as a draft. | macOS, Windows, Linux | yes |
| `Workflow.Plugins` | `Workflow.Plugins ( { options } )` | Lists the plug-ins installed in FileMaker. | macOS, Windows, Linux | yes |
| `Workflow.Policy` | `Workflow.Policy ( )` | Shows the upper limits in effect and the available storage locations. | macOS, Windows, Linux | yes |
| `Workflow.Preview` | `Workflow.Preview ( workflow { ; storage } )` | Shows the sequence of a workflow in readable form without running anything. | macOS, Windows, Linux | yes |
| `Workflow.Register` | `Workflow.Register ( definition { ; storage ; options } )` | Saves a definition as a new workflow and, if requested, releases it immediately. | macOS, Windows, Linux | yes |
| `Workflow.Release` | `Workflow.Release ( workflow { ; storage ; options } )` | Releases a workflow so that it can be run. | macOS, Windows, Linux | yes |
| `Workflow.RemoveParameter` | `Workflow.RemoveParameter ( draft ; name )` | Removes an input parameter from a draft. | macOS, Windows, Linux | yes |
| `Workflow.RemoveStep` | `Workflow.RemoveStep ( draft ; stepID )` | Removes a step, including the steps inside it, from a draft. | macOS, Windows, Linux | yes |
| `Workflow.Revoke` | `Workflow.Revoke ( name { ; storage } )` | Revokes the release. | macOS, Windows, Linux | yes |
| `Workflow.Save` | `Workflow.Save ( draft { ; storage ; options } )` | Saves a draft without releasing it. | macOS, Windows, Linux | yes |
| `Workflow.Schema` | `Workflow.Schema ( )` | Returns the JSON Schema (Draft 2020-12) of the `gfm-workflow` format, for editors that check as you type and for tools that generate workflows. | macOS, Windows, Linux | yes |
| `Workflow.SetInfo` | `Workflow.SetInfo ( draft ; info )` | Sets the descriptive entries of a draft. | macOS, Windows, Linux | yes |
| `Workflow.SetReturn` | `Workflow.SetReturn ( draft ; expression { ; type } )` | Defines the return value of a draft. | macOS, Windows, Linux | yes |
| `Workflow.Test` | `Workflow.Test ( workflow { ; parameterJSON ; options ; name1 ; value1 ; ... } )` | Runs a workflow, a draft or a definition as a dry run and returns the log with all values. | macOS, Windows, Linux | yes |
| `Workflow.ToolSchema` | `Workflow.ToolSchema ( name { ; format ; storage } )` | Describes a workflow as a tool for language models. | macOS, Windows, Linux | yes |
| `Workflow.Update` | `Workflow.Update ( name ; definition { ; storage ; options } )` | Saves a new version of an existing workflow as a draft. | macOS, Windows, Linux | yes |
| `Workflow.UpdateStep` | `Workflow.UpdateStep ( draft ; stepID ; changes )` | Changes individual entries of a step. | macOS, Windows, Linux | yes |
| `Workflow.Validate` | `Workflow.Validate ( workflow { ; storage } )` | Checks a workflow completely without running anything. | macOS, Windows, Linux | yes |
| `XML.Format` | `XML.Format ( xml )` | Outputs XML indented and easy to read, e.g. | macOS, Windows, Linux | yes |
| `XML.Validate` | `XML.Validate ( xml { ; schema ; output } )` | Validates XML against an XML schema (XSD 1.0). | macOS, Windows, Linux | yes |
| `XML.XPath` | `XML.XPath ( xml ; xpath { ; namespaces ; asText } )` | Evaluates an XPath 1.0 expression and returns the first match as text. | macOS, Windows, Linux | yes |
| `XML.XPathAll` | `XML.XPathAll ( xml ; xpath { ; namespaces ; format } )` | Evaluates an XPath 1.0 expression and returns all matches – as a JSON array or as a list with one value per line. | macOS, Windows, Linux | yes |

## AI module

Use local AI models directly from FileMaker: chat, structured JSON output, image analysis, embeddings and semantic search, tool calling, and background jobs with streaming, progress, batch processing and cancellation. The module talks directly to **Ollama**, to the **Schall AI Local Connector** through its local API, and to any **OpenAI-compatible endpoint** (e.g., Ollama `/v1/`, LM Studio, llama.cpp, vLLM).

The AI module is **free and open source**. It needs no license and works in any FileMaker solution.

**Platforms:** macOS, Windows and Linux, including on FileMaker Server. On the server, `onDone` and script tools are blocked (see `AI.Start`).

**AI Engine:** The work is done by a separate program, the AI Engine. On macOS it is located in the plug-in bundle. On Windows and Linux it is embedded in the plug-in file and is unpacked into the gFM Core settings folder on first use. It starts on the first call of an `AI` function that needs a connection. This keeps network access, TLS and reading the responses outside FileMaker. If the engine crashes, the next call restarts it. Connections and jobs are then lost. `AI.Engine` shows the state, `AI.EngineStop` stops the engine.

**Connections:** Without `AI.Connect`, Ollama on this computer applies (`http://127.0.0.1:11434`). Wherever a parameter `connection` appears, you choose a connection created with `AI.Connect` by its name. Empty means the connection `default`, or Ollama on this computer. Connections apply to all files and sessions until FileMaker quits.

| Key | Meaning |
|---|---|
| `type` | `ollama` (default), `connector` (Schall AI Local Connector) or `openai` (any OpenAI-compatible endpoint) |
| `url` | Address of the server. Defaults: Ollama `http://127.0.0.1:11434`, connector `http://127.0.0.1:57210`. Required for `openai`, e.g., `http://127.0.0.1:1234/v1/` |
| `apiKey` | API key, sent as `Authorization: Bearer`. Required for the connector (`sac_lk_…`, created in the connector under *Local API*) |
| `model` | Default model for chat and text when the parameter `model` is empty |
| `embeddingModel`, `visionModel` | Default models for `AI.Embed` and for requests with images. If not given, `model` applies |
| `host` | connector only: the AI computer to which the connector forwards requests (`id` from `AI.Hosts`). If not given, the connector chooses |
| `timeoutMs` | Time limit of a request, 1000–3600000, default 600000 (10 minutes) |
| `idleTimeoutMs` | longest pause between two parts of the response, 1000–1800000, default 300000 |
| `connectTimeoutMs` | Time limit for establishing the connection, 200–60000, default 5000 |
| `tlsPin` | SHA-256 fingerprint of the server certificate (64 hex characters). Counts as verification, even for self-signed certificates |
| `verifyTls` | `false` = do not verify the certificate. Only with `allowInsecureTls` in the policy |
| `allowCloudModels` | Ollama only: `true` allows cloud models (`…-cloud`, `:cloud`). Default `false` |

API keys never appear in a result or in the log. Instead of the key, the result shows `"apiKey": "gesetzt"` (German for “set”). Prompts and responses are not logged either.

**Policy `ai-policy.json`:** The engine connects only to permitted targets. If the file is missing, it reaches only this computer (`localhost`, `127.0.0.0/8`, `::1`), that is, Ollama and the connector on the same device, but nothing on the network. The file is located in the gFM Core settings folder (macOS: `~/Library/Application Support/gFM Core`, Windows: `%LOCALAPPDATA%\gFM Core`, Linux: `~/.config/gfm-core`), namely that of the user account under which FileMaker or FileMaker Server runs. The engine reads it at startup. After a change, call `AI.EngineStop`.

| Key | Meaning |
|---|---|
| `mode` | `local` (default) or `lan`: additionally private addresses (10/8, 172.16/12, 192.168/16, 169.254/16, fc00::/7, fe80::/10). A name counts as private only if all of its addresses are private |
| `allowHosts` | additional permitted hosts: names with `*` and `?` or IPv4 networks `a.b.c.d/n`, including public ones |
| `allowPlaintext` | plain-text HTTP outside this computer: `true` or a list of host patterns. Default: HTTPS only |
| `allowInsecureTls` | `true` allows `verifyTls: false`. Default `false` |
| `maxParallel` | requests that the engine sends to servers at the same time, 1–16, default 4 |

```json
{"mode": "lan", "allowPlaintext": ["192.168.10.*"], "maxParallel": 4}
```

The engine never follows redirects (HTTP 3xx). A cloud is never reachable automatically: cloud models in Ollama require `allowCloudModels`, and the connector always rejects cloud models in its local API. The engine sends images only as data and does not load addresses.

**Options (`options`):** The request functions take a JSON object with options as their last parameter. Unknown keys result in `INVALID_PARAMETER`.

| Key | Meaning |
|---|---|
| `system` | system instruction |
| `temperature`, `topP`, `topK`, `seed` | controlling the response (numbers; in FileMaker, write decimal values e.g. as `2 / 10`) |
| `maxTokens` | maximum length of the response in tokens |
| `numCtx` | Ollama only: context length |
| `stop` | stop word or list of up to 8 stop words |
| `format` | `"json"` or a JSON schema: the response as JSON. `AI.JSON` offers more |
| `tools`, `toolChoice` | tools (see below) and `auto`, `none`, `required` or a specific tool |
| `maxRounds` | maximum number of tool rounds with script tools, 1–32, default 8 |
| `includeMessages` | `true` = return the complete history in `messages` |
| `think` | thinking mode for models that support it: `true`, `false` or a level such as `"low"` |
| `keepAlive` | Ollama only: how long the model stays loaded, e.g., `"10m"` |
| `options` | further model options, passed unchanged to the server |
| `timeoutMs` | time limit of this request (overrides the connection) |
| `queueTimeoutMs` | how long the request waits for a free slot of the engine, default 600000 |
| `full` | for `AI.Generate`, `AI.JSON`, `AI.Embed` and `AI.Vision`: `true` = the complete JSON result instead of just text, JSON or vector |
| `retries`, `instruct`, `schema` | `AI.JSON` only |
| `dimensions`, `normalize` | `AI.Embed` only |
| `maxSize`, `quality`, `imageFormat` | image downscaling for `AI.Vision` and `AI.Image` |
| `onDone`, `file`, `label`, `toolTimeoutMs`, `parallel` | `AI.Start` and `AI.StartBatch` only |

**Messages:** Where `messages` appears, pass a text (one user message) or a history as a JSON array in OpenAI format, as “Generate Response from Model” stores it under “Save Message History To”: `[{"role":"user","content":"…"}, {"role":"assistant","content":"…"}]`. The roles are `system`, `user`, `assistant` and `tool`. `AI.AddMessage` builds a history step by step.

**Tools (`tools`):** A JSON array with up to 64 tools. There are two kinds:

- **Function tools** in OpenAI format (`{"type":"function","function":{"name","description","parameters"}}`) or in short form `{"name","description","parameters"}`. If the model calls them, the response comes back with `toolCalls`. You run the tool yourself and send the result along in the next request with `AI.AddMessage` (role `tool`).
- **Script tools** `{"type":"script","name","description","parameters","script","file"}` call a FileMaker script. They run only in jobs (`AI.Start`) in FileMaker Pro, and only if the script was previously allowed in this session with `AI.AllowScripts`. Without `script`, `name` is taken as the script name; without `file`, the current file applies. The script receives `{"job","callId","name","arguments"}` as its parameter and returns its result with `AI.ToolResult`. The engine then runs the rounds itself until the model responds or `maxRounds` is reached.

Tool names consist of A–Z, a–z, 0–9, `_` and `-` (at most 64 characters). The plug-in has no agent loop of its own: rounds run only for allowed scripts, and your script decides everything else.

**Privileges:** Script tools and `onDone` start FileMaker scripts. If the file that contains the script has the extended privilege `fmplugin`, it must be enabled in the privilege set of the logged-in account (or `fmpluginGFMC`). New files contain it, but it is not enabled for any privilege set. If it is missing, FileMaker refuses to start the script (error 825), and gFM Core notes this in the log `gfm-core.log`. A tool call then remains unanswered until the job ends with `AI_TOOL` after `toolTimeoutMs`.

**Jobs:** `AI.Start` and `AI.StartBatch` start a request in the background and immediately return a job number. FileMaker remains usable. You query progress with `AI.Job` (e.g., from an OnTimer script), wait with `AI.Wait` and fetch the result with `AI.Result`. A job belongs to the session that started it. States: `queued` (waiting for a slot), `running`, `waiting_tool` (waiting for `AI.ToolResult`), `done`, `error`, `cancelled`. Finished jobs remain retrievable for 30 minutes or until `AI.Release`. At most 256 jobs at the same time.

**FileMaker 21 and 22:** For the native AI script steps, set up Ollama or the connector as the model provider **Custom**. This applies to “Configure AI Account”, “Insert Embedding in Found Set” and “Perform Semantic Find” from FileMaker 21 and to “Generate Response from Model” from FileMaker 22. The matching endpoint is provided by `AI.Connect`, `AI.Connections` and `AI.Status` under `nativeEndpoint`: `http://127.0.0.1:11434/v1/` for Ollama, `http://127.0.0.1:57210/v1/` for the connector. FileMaker requires an API key. For the connector, this is the key of the local API; Ollama does not check the key (any text will do). The local API is available from Connector 0.2.0. You turn it on in the connector app under “Local API” (tick “Turn on local API”, then “Apply”) and create a separate key there for each program. It offers `/v1/models`, `/v1/chat/completions` (also streamed), `/v1/responses` and `/v1/embeddings`. For “Generate Response from Model”, FileMaker Pro 26.1.2 calls only `/v1/chat/completions`.

**Tools in the native step:** The agentic mode of “Generate Response from Model” is supported from FileMaker 26. In it, FileMaker itself runs custom functions and the predefined tools. FileMaker (tested with 26.1.2) reads the model’s tool call from the fields `name` and `parameters` of the response. The connector adds these fields. Ollama `/v1/` used directly returns only the OpenAI field `function`, and FileMaker stops with error 882 (“type must be string, but is null”). For tools in the native step you therefore need the connector. Responses without tools and streaming also work with Ollama directly. Write the tool definitions in OpenAI format `{"type":"function","function":{"name","description","parameters"}}`.

**Thinking models:** Small thinking models such as `gemma4:e2b` sometimes put the answer to short questions only into the thinking text and leave the actual answer empty. `AI.Chat` then returns it under `thinking`, and “Generate Response from Model” returns an empty result without an error. Remedy: turn thinking off, with `think: false` for `AI.Chat` and with `{"reasoning_effort": "none"}` under “Parameters” in the native step (Ollama and the connector pass the value on). Or use a larger model.

**Connection errors:** All functions that access a server report, as needed, `AI_CONNECT` (server not reachable), `AI_TLS`, `AI_AUTH` (key missing or wrong), `AI_TIMEOUT`, `AI_POLICY` (target or model not allowed), `AI_BUSY` (server or engine at capacity), `AI_SERVER` (other rejection, `detail.status` gives the HTTP status) and `AI_ENGINE`. `detail` contains the server’s message, where available.

### AI.AddMessage

```fm
AI.AddMessage ( history ; role ; content { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 3–4

Appends a message to a history in OpenAI format, the format that FileMaker also uses for the message history. This lets you build conversations across several requests and return tool results.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `history` | JSON | previous history as a JSON array; empty starts a new one |
| `role` | Text | `user`, `assistant`, `system` or `tool` |
| `content` | Text or JSON | the text of the message. For `assistant`, also the result of `AI.Chat`: its `message` is then taken over, including tool calls. A finished message as a JSON object with the same role is taken over unchanged |
| `options` (optional) | JSON | `images`: list of images (Base64, `data:` URL or result of `AI.Image`). `toolCallId`: required for `tool`, the `id` of the tool call. `name`: name of the tool |

#### Return value

The extended history as a JSON array.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `role` is missing, or for `tool`, `toolCallId` is missing. |
| `INVALID_PARAMETER` | `history` is not a JSON array, the role is unknown, `options` contains other keys, or an adopted message has a different role. |
| `IMAGE_NOT_AN_IMAGE` | An image in `images` is not a JPEG, PNG, GIF or WebP. |

#### Example

```fm
GFM ( "AI.AddMessage" ; "" ; "user" ; "Hello" )
```

Result: `[{"role":"user","content":"Hello"}]`

Returning a tool result:

```fm
Let ( [
  ~history = GFM ( "AI.AddMessage" ; $history ; "assistant" ; $response ) ;
  ~call = JSONGetElement ( $response ; "toolCalls[0]" )
] ;
  GFM ( "AI.AddMessage" ; ~history ; "tool" ; "Warehouse Hamburg: 12 units" ;
    JSONSetElement ( "{}" ;
      [ "toolCallId" ; JSONGetElement ( ~call ; "id" ) ; JSONString ] ;
      [ "name" ; JSONGetElement ( ~call ; "name" ) ; JSONString ] ) )
)
```

### AI.AllowScripts

```fm
AI.AllowScripts ( scripts { ; file } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Allows FileMaker scripts that a model may call as a script tool in this session. Without this permission, a job with a script tool is rejected.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `scripts` | Text or JSON | Script names, one per line or as a JSON array. Empty withdraws the permission for the file |
| `file` (optional) | Text | File that contains the scripts. Default: the current file |

#### Return value

JSON `{"file", "scripts"}` with the file and the allowed scripts.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | The JSON array is malformed. |

#### Example

```fm
GFM ( "AI.AllowScripts" ; "Werkzeug Kunde suchen¶Werkzeug Lagerbestand" )
```

Result: `{"file":"…","scripts":["Werkzeug Kunde suchen","Werkzeug Lagerbestand"]}`.

#### Notes

Each call replaces the list for this file. The permission applies only to the calling session and ends with it. Allow only scripts that are meant for a language model: the model determines the arguments. Check them in the script like any user input.

### AI.Cancel

```fm
AI.Cancel ( job )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Cancels a running job. The job ends in the state `cancelled`. An `onDone` script receives this state.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `job` | Text | Job number from `AI.Start` or `AI.StartBatch`; `*` cancels all jobs of this session |

#### Return value

JSON `{"job", "cancelled"}`: `cancelled` is `true` if the job was still running. For `*`: `{"cancelled": count}`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `job` is missing. |
| `AI_JOB_UNKNOWN` | The job does not exist (any more), or it belongs to another session. |

#### Example

```fm
GFM ( "AI.Cancel" ; $$JOB )
```

### AI.Chat

```fm
AI.Chat ( connection ; model ; messages { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 3–4

Sends messages to a language model and returns the response with all details: text, tool calls, tokens, duration.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection; empty = default (see the module introduction) |
| `model` | Text | Model name; empty = `model` of the connection |
| `messages` | Text or JSON | a user message or a history (see the module introduction) |
| `options` (optional) | JSON | see the module introduction, e.g., `system`, `temperature`, `tools`, `format` |

#### Return value

JSON:

| Key | Content |
|---|---|
| `text` | the response |
| `message` | the response as an assistant message for the history (with `tool_calls`) |
| `toolCalls` | tool calls as a list `{"id", "name", "arguments"}`, otherwise empty |
| `finishReason` | e.g., `stop`, `length` or `tool_calls` |
| `usage` | `promptTokens`, `completionTokens`, `totalTokens` |
| `model`, `connection`, `host` | model, connection and (for the connector) the AI computer |
| `durationMs`, `tokensPerSecond` | duration and speed |
| `rounds` | number of tool rounds |
| `thinking` | thinking models only: the thinking text |
| `messages` | with `includeMessages` or after tool rounds: the complete history |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `messages` is missing. |
| `INVALID_PARAMETER` | `options` is not a JSON object, contains an unknown key, or `tools` is malformed. |
| `AI_NOT_CONFIGURED` | The connection does not exist, or no model is specified. |
| `AI_MODEL_NOT_FOUND` | The model is not installed. |
| `AI_MODEL_CAPABILITY` | The model does not support tools or images. |
| `AI_SCRIPT_NOT_ALLOWED` | A script tool is not allowed with `AI.AllowScripts`. |
| `AI_LIMIT` | More than 64 tools. |
| `AI_RESPONSE` | The server’s response is unreadable or incomplete. |

Plus the connection errors (see the module introduction).

#### Example

```fm
Let ( [
  ~options = JSONSetElement ( "{}" ;
    [ "system" ; "Answer briefly and in English." ; JSONString ] ;
    [ "temperature" ; 2 / 10 ; JSONNumber ] ) ;
  ~response = GFM ( "AI.Chat" ; "" ; "llama3.2" ; "What does the abbreviation CSV stand for?" ; ~options )
] ;
  JSONGetElement ( ~response ; "text" )
)
```

Result: the model’s response as text.

#### Notes

Script tools are not executed in `AI.Chat`; the calls come back in `toolCalls`. For rounds with scripts, start the request with `AI.Start`. FileMaker waits for the response, by default for up to 10 minutes. For long responses or streaming, use `AI.Start`.

### AI.Connect

```fm
AI.Connect ( name ; connection )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Creates an AI connection under a name or replaces it. The target is checked against the policy right away. Whether the server responds is shown only by `AI.Status`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name of the connection (at most 64 characters); empty = `default` |
| `connection` (optional) | JSON | For the keys, see the module introduction. If not given: Ollama on this computer |

#### Return value

JSON with the connection: `name`, `type`, `url`, `apiKey` (`gesetzt` or `null`), `model`, `embeddingModel`, `visionModel`, `timeoutMs`, `idleTimeoutMs`, `tlsPin`, `verifyTls`, `host`, `allowCloudModels`, `implicit` and `nativeEndpoint` (endpoint for “Configure AI Account”).

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `connection` is not a JSON object. |
| `AI_INVALID_REQUEST` | Unknown key, invalid `type`, invalid `url`, `tlsPin` or `host`, missing `url` for `openai`, name too long. |
| `AI_AUTH` | `apiKey` is missing for the connector. |
| `AI_POLICY` | The policy does not allow the target, e.g., a computer on the network without `mode: "lan"`, or HTTP without `allowPlaintext`. |
| `AI_CONNECT` | The name of the server cannot be resolved. |

#### Example

Connecting the Schall AI Local Connector using the key from a global variable:

```fm
GFM ( "AI.Connect" ; "local" ;
  JSONSetElement ( "{}" ;
    [ "type" ; "connector" ; JSONString ] ;
    [ "apiKey" ; $$AI_API_KEY ; JSONString ] ;
    [ "model" ; "llama3.2" ; JSONString ] ;
    [ "embeddingModel" ; "embeddinggemma" ; JSONString ] ) )
```

Result: the connection with `"nativeEndpoint":"http://127.0.0.1:57210/v1/"`.

#### Notes

Do not store the API key in fields or scripts. Ask for it or read it from a protected location, and create the connection at the start of the session. The connection applies to all files until FileMaker quits or the engine restarts.

### AI.Connections

```fm
AI.Connections
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0

Lists the connections that have been created, without API keys. If `default` is missing, the built-in connection to Ollama on this computer comes first (`implicit: true`).

#### Parameters

none

#### Return value

JSON array of connections, structured as in `AI.Connect`.

#### Errors

No errors of its own.

#### Example

```fm
JSONGetElement ( GFM ( "AI.Connections" ) ; "[0].nativeEndpoint" )
```

Result: without connections of your own, `http://127.0.0.1:11434/v1/`.

### AI.Disconnect

```fm
AI.Disconnect { ( name ) }
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0–1

Removes a connection. Running jobs that use this connection continue to run.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` (optional) | Text | Name of the connection; empty = `default` |

#### Return value

JSON `{"name", "removed"}`; `removed` is `false` if the connection did not exist.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "AI.Disconnect" ; "local" )
```

### AI.Embed

```fm
AI.Embed ( connection ; model ; text { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 3–4

Calculates embeddings: vectors that represent the meaning of a text. You compare them with `AI.Similarity`, e.g., for a semantic search.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection; empty = default |
| `model` | Text | Embedding model; empty = `embeddingModel` or `model` of the connection |
| `text` | Text or JSON | a text or a JSON array of up to 10000 texts |
| `options` (optional) | JSON | `normalize`: scale vectors to length 1, default `true`. `dimensions`: desired length, if the model supports it. `full`: complete result |

#### Return value

Without `full`, the vector as a JSON array of numbers; for an array of texts, a list of vectors in the same order. With `full`, JSON with `embedding` or `embeddings`, `model`, `dimensions`, `count`, `normalized`, `usage`, `durationMs` and `connection`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `text` is missing. |
| `AI_INVALID_REQUEST` | The array contains something other than texts. |
| `AI_NOT_CONFIGURED` | The connection does not exist, or no model is specified. |
| `AI_MODEL_NOT_FOUND` | The model is not installed. |
| `AI_MODEL_CAPABILITY` | The model does not produce embeddings. |
| `AI_LIMIT` | More than 10000 texts. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "AI.Embed" ; "" ; "embeddinggemma" ; Notes::Title & ¶ & Notes::Content )
```

Result: the vector as a JSON array, e.g., with 768 numbers. Store it in a text field.

#### Notes

Compare only vectors from the same model. For many texts, one call with an array is faster than many individual calls. In the background, this works with `AI.StartBatch` and `AI.Embed`.

### AI.Engine

```fm
AI.Engine
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0

Shows the state of the AI Engine: whether it is running, which version it is and which policy applies. The call does not start the engine.

#### Parameters

none

#### Return value

JSON:

| Key | Content |
|---|---|
| `running` | `true` if the engine is running |
| `pid` | process number, otherwise `null` |
| `path` | path of the program |
| `starts` | how often gFM Core has started the engine since the plug-in was loaded |
| `hello` | only if it is running: `engine`, `version`, `protocol`, `pid`, `ops`, `ollamaDefault`, `connectorDefault` and `policy` with `mode` (`local` or `lan`), `file`, `loaded`, `problem`, `allowHosts`, `allowPlaintext`, `allowInsecureTls` and `maxParallel` |

#### Errors

No errors of its own.

#### Example

```fm
JSONGetElement ( GFM ( "AI.Engine" ) ; "hello.policy.mode" )
```

Result: `local` or `lan`, if the engine is running.

### AI.EngineStop

```fm
AI.EngineStop
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0

Stops the AI Engine. All connections and jobs are lost. The next call restarts the engine.

#### Parameters

none

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "AI.EngineStop" )
```

#### Notes

This is necessary after a change to `ai-policy.json`, because the engine reads the policy only at startup. Running jobs with `onDone` then report the state `error` with `AI_ENGINE`.

### AI.Generate

```fm
AI.Generate ( connection ; model ; prompt { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 3–4

Like `AI.Chat`, but returns only the text of the response. For simple questions and formulas.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection; empty = default |
| `model` | Text | Model name; empty = `model` of the connection |
| `prompt` | Text or JSON | the question or a history |
| `options` (optional) | JSON | as for `AI.Chat`; `full` returns the complete result of `AI.Chat` |

#### Return value

The text of the response.

#### Errors

As for `AI.Chat`.

#### Example

```fm
GFM ( "AI.Generate" ; "" ; "llama3.2" ; "Suggest three short subject lines for an appointment confirmation." )
```

Result: the model’s response as text.

### AI.Hosts

```fm
AI.Hosts { ( connection ) }
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0–1

Lists the AI computers of a connection. With the Local Connector, these are your own computer and the paired computers on the network; with Ollama and OpenAI-compatible endpoints, it is the one server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` (optional) | Text | Name of the connection; empty = default |

#### Return value

JSON array. For the connector, the connector’s details for each computer (including `id`, `name`, reachability, models). For Ollama and `openai`, one entry with `id` (`local`), `name`, `url`, `type`, `reachable`, `version`, `latencyMs` and `error`.

#### Errors

| Code | When |
|---|---|
| `AI_NOT_CONFIGURED` | The connection does not exist. |

Plus, for the connector, the connection errors (see the module introduction).

#### Example

```fm
GFM ( "AI.Hosts" ; "local" )
```

#### Notes

With the `id` of a computer as `host` in `AI.Connect`, all requests of this connection go to that computer. Which computers the connector reaches and whether it forwards requests is set in the connector.

### AI.Image

```fm
AI.Image ( image { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Prepares an image as a message part: downscaled, as JPEG or PNG, in Base64. You can use the result in `AI.AddMessage` (option `images`), in `AI.Vision` or in a history.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container or text | Image in a container, Base64 or `data:` URL |
| `options` (optional) | JSON | `maxSize`: longest side in pixels, default 1536 (0 = do not downscale). `quality`: JPEG quality 1–100, default 85. `imageFormat`: `jpeg` or `png`; default JPEG, PNG for transparency |

#### Return value

JSON `{"type":"image", "mime", "data", "width", "height"}`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `image` is missing. |
| `INVALID_PARAMETER` | `image` is a path or an address, the `data:` URL is invalid, or `imageFormat` is neither `jpeg` nor `png`. |
| `IMAGE_NOT_AN_IMAGE` | The container or Base64 does not contain an image. |
| `NOT_SUPPORTED_ON_PLATFORM` | On Linux, if the image would have to be converted. |

#### Example

```fm
GFM ( "AI.Image" ; Products::Photo ; JSONSetElement ( "{}" ; "maxSize" ; 1024 ; JSONNumber ) )
```

#### Notes

The function deliberately does not load paths and addresses. Read files into a container first. On Linux there is no image conversion: JPEG, PNG, GIF and WebP pass through unchanged.

### AI.JSON

```fm
AI.JSON ( connection ; model ; prompt { ; schema ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 3–5

Structured output: The model responds with JSON that matches a JSON schema. The engine checks the response against the schema and has it corrected if there are errors.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection; empty = default |
| `model` | Text | Model name; empty = `model` of the connection |
| `prompt` | Text or JSON | the task or a history |
| `schema` (optional) | JSON | JSON schema of the response; empty = any valid JSON |
| `options` (optional) | JSON | as for `AI.Chat`, without `tools`. `retries`: correction rounds 0–3, default 1. `instruct`: `false` = do not write an instruction about the schema into the system instruction. `full`: complete result |

#### Return value

Without `full`, the JSON of the response. With `full`, the result of `AI.Chat` plus `json` and `attempts` (number of attempts).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `prompt` is missing. |
| `INVALID_PARAMETER` | `schema` is not a JSON object, or `options` contains `tools`. |
| `AI_RESPONSE` | Even after the correction rounds, the response does not match the schema; `detail.problems` lists the deviations. |

Plus the errors of `AI.Chat`.

#### Example

```fm
Let ( [
  ~schema = "{\"type\":\"object\",\"required\":[\"name\",\"city\"],\"properties\":{\"name\":{\"type\":\"string\"},\"city\":{\"type\":\"string\"}}}" ;
  ~text = "Max Beispiel from Musterstadt asks for a callback."
] ;
  GFM ( "AI.JSON" ; "" ; "llama3.2" ; "Read the name and city from this text: " & ~text ; ~schema )
)
```

Result: e.g., `{"name":"Max Beispiel","city":"Musterstadt"}`.

#### Notes

The check knows these JSON Schema keys: `type`, `properties`, `required`, `additionalProperties`, `items`, `enum`, `const`, `minimum`, `maximum`, `minLength`, `maxLength`, `minItems` and `maxItems`. Other keys (e.g., `pattern`) are passed to the model but are not checked. The schema is also sent to the server as `format`; Ollama then keeps the response in shape while it is being generated.

### AI.Job

```fm
AI.Job ( job )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Queries the state of a job. `delta` contains the text that has been added since the last query. This lets you display a response as it is being produced (streaming).

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `job` | Text | Job number |

#### Return value

JSON:

| Key | Content |
|---|---|
| `job`, `kind`, `label` | job number, kind (`chat`, `json`, `embed`, `batch`) and label |
| `state`, `done` | state (see the module introduction) and `true` if the job has ended |
| `delta`, `offset` | new text since the last query and total length in characters |
| `progress` | `done` and `total` (for batches and embeddings), `tokens`, `tokensPerSecond`, `elapsedMs`, `queuedMs` |
| `rounds` | number of tool rounds |
| `pendingTools` | open tool calls `{"callId", "name", "arguments"}` |
| `error` | for `error`: the error as `{"code", "num", "message", …}` |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `job` is missing. |
| `AI_JOB_UNKNOWN` | The job does not exist (any more), or it belongs to another session. |

#### Example

Appending the new text from an OnTimer script:

```fm
Let ( ~s = GFM ( "AI.Job" ; $$JOB ) ;
  Settings::Response & JSONGetElement ( ~s ; "delta" )
)
```

### AI.Jobs

```fm
AI.Jobs
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0

Lists the jobs of the calling session.

#### Parameters

none

#### Return value

JSON array with the state of each job, structured as in `AI.Job`. If the engine is not running, an empty array.

#### Errors

No errors of its own.

#### Example

```fm
ValueCount ( JSONListKeys ( GFM ( "AI.Jobs" ) ; "" ) )
```

Result: the number of jobs in this session.

### AI.ModelInfo

```fm
AI.ModelInfo ( connection ; model )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 2

Returns the capabilities and key data of a model.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection; empty = default |
| `model` | Text | Model name |

#### Return value

JSON with `name`, `capabilities` (e.g., `completion`, `vision`, `tools`, `embedding`, `thinking`), `contextLength`, `family`, `parameterSize`, `quantization`, `cloud` and, for Ollama, `parameters` (the model’s defaults). Which details are available depends on the server.

#### Errors

| Code | When |
|---|---|
| `AI_NOT_CONFIGURED` | The connection does not exist, or `model` is empty. |
| `AI_MODEL_NOT_FOUND` | The model is not installed. |

Plus the connection errors (see the module introduction).

#### Example

```fm
JSONGetElement ( GFM ( "AI.ModelInfo" ; "" ; "llama3.2" ) ; "capabilities" )
```

### AI.Models

```fm
AI.Models { ( connection ; options ) }
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0–2

Lists the available models with capabilities, context length and load state. This helps you find the right model for tools, images or embeddings.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` (optional) | Text | Name of the connection; empty = default |
| `options` (optional) | JSON | `details`: for Ollama, query the capabilities of each model, default `true` (`false` is faster). `capability`: only models with this capability, e.g., `tools`, `vision` or `embedding` |

#### Return value

JSON array; for each model, among others, `name`, `capabilities`, `contextLength`, `loaded` (loaded), `cloud` (cloud model) and, depending on the server, `family`, `parameterSize`, `quantization`, `sizeBytes`; for the connector also `host` and `hostName`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `options` contains keys other than `details` and `capability`. |
| `AI_NOT_CONFIGURED` | The connection does not exist. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "AI.Models" ; "" ; JSONSetElement ( "{}" ; "capability" ; "embedding" ; JSONString ) )
```

Result: the installed embedding models.

### AI.Release

```fm
AI.Release ( job )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Releases a job and cancels it if it is still running. Afterwards its result can no longer be retrieved.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `job` | Text | Job number; `*` releases all jobs of this session |

#### Return value

JSON `{"released": job number}`; for `*`, the count.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `job` is missing. |
| `AI_JOB_UNKNOWN` | The job does not exist (any more), or it belongs to another session. |

#### Example

```fm
GFM ( "AI.Release" ; $$JOB )
```

#### Notes

When a session is closed, gFM Core releases its jobs itself.

### AI.Result

```fm
AI.Result ( job )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Fetches the result of a finished job. If the job ended with an error or through cancellation, that error is returned.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `job` | Text | Job number |

#### Return value

JSON like the result of the function that was started, with `full` (so for `AI.JSON` with `json`, for `AI.Embed` with `embedding` or `embeddings`). For batches, `{"results", "count", "failed"}`: `results` contains, for each input in the same order, the result or `{"error": …}`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `job` is missing. |
| `AI_JOB_UNKNOWN` | The job does not exist (any more), or it belongs to another session. |
| `AI_JOB_RUNNING` | The job is still running. |
| `AI_CANCELLED` | The job was cancelled. |

Plus the error with which the job ended.

#### Example

```fm
JSONGetElement ( GFM ( "AI.Result" ; $$JOB ) ; "text" )
```

### AI.Similarity

```fm
AI.Similarity ( a ; b )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 2

Calculates the cosine similarity of two vectors, e.g., two embeddings from `AI.Embed`. 1 means the same direction, 0 no similarity, −1 opposite.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `a` | JSON | first vector as a JSON array of numbers |
| `b` | JSON | second vector, same length |

#### Return value

Number between −1 and 1.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `a` or `b` is missing. |
| `INVALID_PARAMETER` | Not an array of numbers, different lengths, empty, or a zero vector. |

#### Example

```fm
GFM ( "AI.Similarity" ; "[3,4]" ; "[6,8]" )
```

Result: `1`

#### Notes

The function calculates locally in the plug-in and needs no connection. For a semantic search, calculate the embeddings of the records once and store them. To search, calculate only the embedding of the question and sort by similarity.

### AI.Start

```fm
AI.Start ( function ; parameter1 { ; parameter2 ; … } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 2–6

Starts `AI.Chat`, `AI.Generate`, `AI.JSON`, `AI.Embed` or `AI.Vision` as a job in the background and immediately returns the job number. Streaming, `onDone` callbacks and script tools run only in jobs.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `function` | Text | `AI.Chat`, `AI.Generate`, `AI.JSON`, `AI.Embed` or `AI.Vision` |
| `parameter1` … | | the parameters of this function in the same order, options last. Additional options: `onDone` (script that is called at the end), `file` (file of the script, default the current one), `label` (label), `toolTimeoutMs` (time to wait for a tool result, default 120000) |

#### Return value

The job number.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `function` or a required parameter of the function is missing. |
| `INVALID_PARAMETER` | Unknown function or malformed options. |
| `AI_SCRIPT_NOT_ALLOWED` | A script tool is not allowed with `AI.AllowScripts`. |
| `NOT_SUPPORTED_ON_SERVER` | `onDone` or script tools on FileMaker Server. |
| `AI_LIMIT` | More than 256 jobs. |
| `AI_NOT_CONFIGURED` | The connection does not exist. |

Errors of the request itself are reported by the job (`AI.Job`, `AI.Result`).

#### Example

Streaming a response, with a callback at the end:

```fm
GFM ( "AI.Start" ; "AI.Chat" ; "" ; "llama3.2" ; Settings::Prompt ;
  JSONSetElement ( "{}" ;
    [ "onDone" ; "Job finished ( job ; state )" ; JSONString ] ;
    [ "label" ; "stream" ; JSONString ] ) )
```

Result: the job number. An OnTimer script appends the new text with `AI.Job`. At the end, gFM Core calls the script “Job finished ( job ; state )” with the state of the job as its parameter (as in `AI.Job`).

#### Notes

gFM Core calls a script tool in the session that started the job, as soon as FileMaker is free. The script returns its result with `AI.ToolResult`. If no result arrives within `toolTimeoutMs`, the job ends with `AI_TOOL`. On FileMaker Server, script tools are blocked. There you query jobs with `AI.Wait` or `AI.Job` and work with function tools: the calls are in `toolCalls` of the response; you append the result to the history with `AI.AddMessage` (role `tool`) and send it again.

### AI.StartBatch

```fm
AI.StartBatch ( function ; connection ; model ; inputs { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 4–5

Processes many prompts or texts in one job, several at the same time. Example: summarize every note or embed all records.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `function` | Text | `AI.Chat`, `AI.Generate`, `AI.JSON` or `AI.Embed` |
| `connection` | Text | Name of the connection; empty = default |
| `model` | Text | Model name; empty = default of the connection |
| `inputs` | JSON | JSON array: one prompt (text) or history per entry; for `AI.Embed`, the texts |
| `options` (optional) | JSON | as for the function, plus `parallel` (simultaneous requests, 1–16, default 2), `onDone`, `file`, `label`. Function tools are allowed, script tools are not. For `AI.JSON`, the schema goes under `schema` |

#### Return value

The job number. `AI.Job` shows progress in `progress.done` and `progress.total`; `AI.Result` returns `{"results", "count", "failed"}`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `function` or `inputs` is missing. |
| `INVALID_PARAMETER` | `inputs` is not a non-empty JSON array, unknown function, or script tools in the options. |
| `NOT_SUPPORTED_ON_SERVER` | `onDone` on FileMaker Server. |
| `AI_LIMIT` | More than 256 jobs. |

#### Example

```fm
GFM ( "AI.StartBatch" ; "AI.Generate" ; "" ; "llama3.2" ;
  "[\"Summarize: text one\",\"Summarize: text two\"]" ;
  JSONSetElement ( "{}" ; "parallel" ; 3 ; JSONNumber ) )
```

#### Notes

How many requests actually run at the same time is additionally limited by `maxParallel` in the policy. Depending on its setting (`OLLAMA_NUM_PARALLEL`), Ollama processes requests for the same model one after another. An error for one input does not end the batch: it appears in `results` in its place and counts toward `failed`.

### AI.Status

```fm
AI.Status { ( connection ) }
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0–1

Checks whether the server of a connection responds and returns version, latency and key data. A server that cannot be reached is not an error but appears in the result.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` (optional) | Text | Name of the connection; empty = default |

#### Return value

JSON:

| Key | Content |
|---|---|
| `connection`, `type`, `url` | the connection |
| `nativeEndpoint` | endpoint for “Configure AI Account” (model provider Custom) |
| `reachable` | `true` if the server has responded |
| `latencyMs` | response time |
| `version` | version of the server (Ollama, connector) |
| `loadedModels` | Ollama only: number of loaded models |
| `models` | OpenAI-compatible: number of models |
| `protocol`, `hosts`, `capacity`, `localApi`, `ollama`, `paused` | connector only: details from its status |
| `engine` | `slotsInUse`, `maxParallel`, `jobs` |
| `error` | for `reachable: false`, the error, e.g., with code `AI_CONNECT` or `AI_AUTH` |

#### Errors

| Code | When |
|---|---|
| `AI_NOT_CONFIGURED` | The connection does not exist. |
| `AI_ENGINE` | The AI Engine is missing or does not start. |

#### Example

```fm
JSONGetElement ( GFM ( "AI.Status" ) ; "reachable" )
```

Result: `1` if Ollama is running on this computer, otherwise `0`.

### AI.ToolResult

```fm
AI.ToolResult ( job ; callId ; result )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 3

Delivers the result of a tool call to the waiting job. The script tool calls the function at its end. FileMaker Pro only, because FileMaker Server has no script tools.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `job` | Text | Job number (`job` from the script parameter) |
| `callId` | Text | Identifier of the call (`callId` from the script parameter) |
| `result` | Text | the result for the model, as text or JSON |

#### Return value

JSON `{"job", "callId", "open"}`; `open` is the number of calls of this round that are still open.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `job` or `callId` is missing. |
| `AI_JOB_UNKNOWN` | The job does not exist (any more), or it belongs to another session. |
| `AI_TOOL` | The job is not waiting for a tool result, the `callId` is unknown, or its result has already been delivered. |

#### Example

In the script tool:

```fm
Let ( [
  ~p = Get ( ScriptParameter ) ;
  ~query = JSONGetElement ( ~p ; "arguments.searchTerm" )
] ;
  GFM ( "AI.ToolResult" ; JSONGetElement ( ~p ; "job" ) ; JSONGetElement ( ~p ; "callId" ) ; $result )
)
```

#### Notes

Return a result even for errors, e.g., `No matches`. Otherwise the job waits until `toolTimeoutMs`.

### AI.Vision

```fm
AI.Vision ( connection ; model ; image ; prompt { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 4–5

Image analysis: sends an image with a question to a model that understands images and returns the response as text.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection; empty = default |
| `model` | Text | Model with the capability `vision`; empty = `visionModel` or `model` of the connection |
| `image` | Container or text | Image in a container (is downscaled), Base64, `data:` URL or result of `AI.Image` |
| `prompt` | Text | the question about the image |
| `options` (optional) | JSON | as for `AI.Chat`, plus `maxSize`, `quality`, `imageFormat` (see `AI.Image`) and `full` |

#### Return value

The text of the response; with `full`, the result of `AI.Chat`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `image` or `prompt` is missing. |
| `INVALID_PARAMETER` | `image` is a path or an address, or the options are malformed. |
| `IMAGE_NOT_AN_IMAGE` | The container or Base64 does not contain an image. |
| `AI_MODEL_CAPABILITY` | The model does not understand images. |

Plus the errors of `AI.Chat`.

#### Example

```fm
GFM ( "AI.Vision" ; "" ; "gemma3" ; Receipt::Scan ; "What amount is shown on this receipt?" )
```

Result: the model’s response as text.

### AI.Wait

```fm
AI.Wait ( job { ; timeoutMs } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Waits until a job delivers new text, reports a tool call or ends, for at most the given time. Afterwards, the function returns the state as `AI.Job` does. Intended for scripts on FileMaker Server and for loops without OnTimer.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `job` | Text | Job number |
| `timeoutMs` (optional) | Number | maximum wait time in milliseconds, 0–60000, default 1000 |

#### Return value

JSON as for `AI.Job`, with `delta` since the last query.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `job` is missing. |
| `AI_JOB_UNKNOWN` | The job does not exist (any more), or it belongs to another session. |

#### Example

In a script loop, until the job is finished:

```fm
JSONGetElement ( GFM ( "AI.Wait" ; $job ; 5000 ) ; "done" )
```

Result: `1` as soon as the job has ended.

#### Notes

FileMaker is busy while waiting. In FileMaker Pro, an OnTimer script with `AI.Job` is usually more pleasant, because the interface remains usable.

## Archive module

Extract archives: ZIP, TAR and gzip-compressed TAR archives (`.tar.gz`, `.tgz`). The archive can be in a container or in a file. gFM Core detects the format from the content, not from the file extension. The module cannot create archives.

Supported formats:

- **ZIP:** stored and Deflate-compressed entries, including ZIP64 (large archives). Names in UTF-8 or in the old DOS character set (CP437). Encrypted entries are not supported.
- **TAR:** ustar, GNU (long names) and pax, uncompressed or with gzip.

**Protection:** Archives often come from outside sources. Every entry must stay within the target folder: gFM Core rejects absolute paths, drive letters, `..` and control characters in the name (“Zip Slip”). Symbolic links are allowed only with a relative target that stays within the target folder; hard links and device files are rejected. A total of at most 4 GB is extracted (protection against archive bombs). Entries under `__MACOSX/` (Finder metadata) are skipped.

Paths (archive file and target folder) can be native paths or FileMaker paths, as described in the File module.

### Archive.Extract

```fm
Archive.Extract ( archive ; fileList ; targetFolder )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 3

Extracts an archive from a container or a file into a folder, either completely or only selected entries.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `archive` | Container or path | the archive; as a file, at most 1 GB |
| `fileList` | Text | empty: extract everything; otherwise the desired entries, one per line, each with its full path in the archive and `/` as the separator (e.g. `docs/liesmich.txt`) |
| `targetFolder` | Path | the target folder; it is created if it does not exist |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `ARCHIVE_UNSUPPORTED` | Not a ZIP, TAR or TAR.GZ; an entry is encrypted or compressed with a method other than Deflate; a hard link or a device file; on Windows, a symbolic link. |
| `ARCHIVE_CORRUPT` | The structure, CRC-32 checksum or size does not match; the extracted data exceed 4 GB; a file would replace an existing folder. |
| `ARCHIVE_UNSAFE_PATH` | An entry or link would end up outside the target folder; on Windows, also a name with characters that Windows does not allow in file names (e.g. `:` or `?`). `detail.entry` names the entry. |
| `MISSING_PARAMETER` | The container in `archive` is empty. |
| `FILE_NOT_FOUND` | The archive file does not exist. |
| `INVALID_PARAMETER` | The path does not point to a file, the file is larger than 1 GB, or the container contains no file data. |
| `ACCESS_DENIED` | The archive cannot be read, or the target folder cannot be written to. |
| `IO_ERROR` | Read or write error. |
| `PATH_INVALID` | A FileMaker path cannot be converted. |

#### Example

Extract a ZIP from a container field completely:

```fm
GFM ( "Archive.Extract" ; $zip ; "" ; Get ( TemporaryPath ) & "extracted" )
```

Get only two entries from an archive file:

```fm
GFM ( "Archive.Extract" ; Get ( DocumentsPath ) & "paket.tar.gz" ; List ( "bin/werkzeug" ; "docs/liesmich.txt" ) ; Get ( TemporaryPath ) & "paket" )
```

#### Notes

**Selection:** An entry in `fileList` must match the path in the archive exactly. A folder name alone does not extract its contents. Entries that do not exist in the archive are skipped without an error. A `\` counts as `/`, and a trailing `/` is ignored.

**Existing files:** Files with the same name in the target folder are replaced; existing folders remain. Symbolic links in the target are replaced, not followed.

**Abort:** The entries are written one after the other. If extraction aborts with an error, the entries extracted up to that point are already in the target folder—in the case of a checksum error, the affected file as well. So extract archives from untrusted sources into a separate, empty folder and discard it if an error occurs.

**Permissions:** On macOS and Linux, gFM Core applies the Unix permissions from the archive, without setuid, setgid and sticky. The owner always keeps read and write permission. Entries without permission information get 644 (files) or 755 (folders).

#### Replaces

MBS `Archive.Extract` with the same parameter order.

## Bank module

Read electronic bank statements. `Bank.ReadStatement` detects the format itself and returns the same JSON for all formats, with account, balances and entries. This lets you match incoming payments to invoices or copy transactions into a table without worrying about the differences between the formats. Everything runs locally, without network access, and also on FileMaker Server.

The formats:

- **camt.053** (Bank to Customer Statement): daily statement in ISO 20022 format (XML), the successor to MT940.
- **camt.052** (Bank to Customer Account Report): intraday transactions, including pending entries.
- **camt.054** (Bank to Customer Debit Credit Notification): individual notifications, e.g. the breakdown of a batch booking.
- **MT940**: daily statement in the older SWIFT format (text with fields such as `:61:` and `:86:`).
- **MT942**: intraday transactions in SWIFT format.

camt files are read in all versions (e.g. `camt.053.001.02` or `camt.053.001.08`).

### Bank.ReadStatement

```fm
Bank.ReadStatement ( statement { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Reads a bank statement in camt.052, camt.053, camt.054, MT940 or MT942 format and returns it as JSON.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `statement` | Text, container or path | the bank statement: its content as text, a container with the file, or the path of a file (FileMaker path or native path) |
| `options` (optional) | JSON | currently has no effect; if specified, must be valid JSON. Default: empty |

#### Return value

A JSON object. Information that is missing from the statement is also missing from the JSON.

| Key | Content |
|---|---|
| `format` | detected format: for camt, the name from the namespace, e.g. `camt.053.001.08`; otherwise `mt940` or `mt942` |
| `messageId`, `created` | ID and creation time of the message (camt only) |
| `statements` | array of statements (one file can contain several) |

Each statement in `statements`:

| Key | Content |
|---|---|
| `id` | statement ID (camt `Id`, MT940 field `:20:`) |
| `number`, `sequence` | statement number and sequence number (camt `LglSeqNb` and `ElctrncSeqNb`, MT940 field `:28C:`) |
| `created`, `from`, `to` | creation time and period of the statement, if specified |
| `account` | account: `iban` or `number`, `currency`, for camt also `name`, `owner` and `bic`, for MT940 with an account number `bankCode` |
| `balances` | balances, each with `amount`, `currency` and `date`: `opening` (opening balance), `closing` (closing balance), `available` (available), `interim` and `interimAvailable` (intraday), `forwardAvailable` (available in the future) |
| `entries` | array of entries |

Each entry in `entries`:

| Key | Content |
|---|---|
| `amount` | amount as a number; debits are negative |
| `creditDebit` | `CRDT` (credit) or `DBIT` (debit) |
| `currency` | currency of the entry (camt only) |
| `bookingDate`, `valueDate` | booking date and value date (`YYYY-MM-DD`; for camt also a timestamp if the bank provides one) |
| `status` | `BOOK` (booked), `PDNG` (pending), etc.; always `BOOK` for MT940/MT942 |
| `reversal` | `true` for a reversal entry |
| `bookingText` | booking text, e.g. `SEPA-LASTSCHRIFT` |
| `transactionCode` | transaction type: for camt `domain`, `family`, `subFamily`, `proprietary`, `issuer`; for MT940 `swift` (e.g. `NDDT`) and `textKeyExtension`; in both cases `gvc`, the three-digit business transaction code (GVC) of the German Banking Industry Committee (Deutsche Kreditwirtschaft) |
| `counterparty` | counterparty: `name`, `iban` (otherwise `account`), `bic` (for MT940 otherwise `bankCode`), `ultimateName` (different ultimate payer or payee) |
| `remittance` | remittance information |
| `reference` | structured reference, e.g. an RF reference (camt only) |
| `endToEndId` | end-to-end ID of the payer (omitted for `NOTPROVIDED`) |
| `mandateId`, `creditorId` | mandate reference and creditor identifier for direct debits |
| `customerReference`, `bankReference`, `entryReference` | references of the customer and of the bank |
| `instructionId`, `paymentInformationId`, `transactionId`, `transactionBankReference` | further references of the individual payment (camt only) |
| `purposeCode`, `returnReason` | purpose code and return reason (camt only) |
| `primaNota` | prima nota number (MT940 only) |
| `additionalInfo` | additional information |
| `batch` | only for split batch bookings: `index` and `count` (number of this individual payment and total number of individual payments), `total` (amount of the batch booking), `reference` |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `statement` is empty or the container is empty. |
| `FILE_NOT_FOUND` | `statement` is a FileMaker path with no file at that location. |
| `ACCESS_DENIED` | The file cannot be read. |
| `INVALID_PARAMETER` | `options` is not valid JSON, an amount in the statement is not a number, or the container contains no file. |
| `BANK_STATEMENT_UNKNOWN_FORMAT` | The content is neither camt.052/053/054 nor MT940/MT942, or it contains no statement. This also applies to a native path with no file at that location: it is then read as text. |
| `BANK_STATEMENT_PARSE_ERROR` | The XML is not well-formed, or a date in an MT940/MT942 statement cannot be read. |

#### Example

Amount of the first entry of an MT940 statement; the debit of 25.50 is negative:

```fm
JSONGetElement ( GFM ( "Bank.ReadStatement" ; ":20:X¶:25:37040044/0532013000¶:28C:1¶:60F:C261209EUR1000,00¶:61:2612101210D25,50NDDTNONREF¶:86:105?00LASTSCHRIFT?20SVWZ+Beitrag?32Muster Verein¶:62F:C261210EUR974,50¶-" ) ; "statements[0].entries[0].amount" )
```

Result (pattern): `^-25[.,]50?$`

A text that is not a bank statement:

```fm
GFM ( "Bank.ReadStatement" ; "Hello" )
```

Result (pattern): `"code":"BANK_STATEMENT_UNKNOWN_FORMAT"`

Read a camt file and determine the number of entries in the first statement; `$file` contains a container or the path of the file:

```fm
Let ( statement = GFM ( "Bank.ReadStatement" ; $file ) ;
  ValueCount ( JSONListKeys ( statement ; "statements[0].entries" ) )
)
```

#### Notes

**Batch bookings:** If a camt entry contains several individual payments (e.g. a batch credit transfer or collected direct debits), each individual payment appears as a separate entry in `entries`, with its own amount and the `batch` part. This lets you match each payment to an invoice.

**Remittance information in MT940:** The subfields of `:86:` (`?00` booking text, `?10` prima nota, `?20` to `?29` and `?60` to `?63` remittance information, `?30` to `?33` bank, account and name of the counterparty, `?34` text key extension) are split up. The SEPA identifiers in the remittance information are evaluated: `EREF+` (end-to-end ID), `MREF+` (mandate), `CRED+` (creditor identifier), `KREF+` (customer reference), `ABWA+`/`ABWE+` (different names), `IBAN+`, `BIC+` and `SVWZ+` (actual remittance information, ends up in `remittance`).

**Character set:** MT940 files are often not saved in UTF-8. If the content is not valid UTF-8, gFM Core reads it as ISO-8859-1 (Latin-1).

**Dates:** Two-digit years in MT940 from 80 onward are treated as 19xx, all others as 20xx.

#### Replaces

Reading camt files step by step with XPath, for example with BaseElements `BE_XPath` or MBS `XML.Parse` and `XML.Query`: one call returns all entries, including balances, counterparty, end-to-end ID, mandate and creditor identifier.

## Barcode module

Barcodes and 2D codes as PNG images: from EAN and Code 128 through QR Code and DataMatrix to PDF417. Plus ready-made payment QR codes: the GiroCode for SEPA credit transfers and the Swiss QR Code of the Swiss QR bill.

Drawing is done with the built-in library Zint (open source, BSD license). All functions run without any additional installation on macOS, Windows and Linux, also on FileMaker Server. The result is an image container (PNG) that you write directly into a container field or display on a layout.

**Image size:** Zint draws 2 × `scale` pixels per module (narrowest bar or smallest square). The PNG carries 72 dpi. For printing, it is best to set the size in the layout and let the image fit proportionally.

### Barcode.Generate

```fm
Barcode.Generate ( type ; text { ; width ; height ; rotation ; scale ; transparent ; humanReadable ; encoding ; option1 ; option2 ; option3 ; fileName } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–13

Generates a barcode or 2D code as a PNG container. The parameters follow the order of the Zint settings.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `type` | Text or number | code type as a Zint name, e.g. `QRCODE`, `CODE128`, `DATAMATRIX`, `PDF417`, `EAN13`, or as a Zint number. Case, `_`, `-`, spaces and a leading `BARCODE_` do not matter. `Barcode.Types` returns all names. |
| `text` | Text | content of the code |
| `width` (optional) | Number | minimum width of the code in modules; barcodes are padded on the right with a quiet zone, 2D codes determine their size themselves. 0 to 10000. Default: 0 (no minimum width) |
| `height` (optional) | Number | bar height in modules (X). 0 to 10000. Default: 50. QR Code, DataMatrix and other matrix codes ignore the height. |
| `rotation` (optional) | Number | clockwise rotation: 0, 90, 180 or 270 (also -90 etc.). Default: 0 |
| `scale` (optional) | Number | Zint scale; 2 × `scale` pixels per module, so 0.5 = one pixel per module. Empty or 0: Zint default (1) |
| `transparent` (optional) | Number | colors: 0 black on white (default), 1 black on transparent, 2 white on black, 3 white on transparent |
| `humanReadable` (optional) | 1/0 | show readable text below the barcode (1) or not (0). Empty: Zint default |
| `encoding` (optional) | Text | how `text` is converted to bytes: `UTF-8` (default), `ISO-8859-1` (also `Latin1`), `Windows-1252` (also `ANSI`, `CP1252`), `Hex` (text is hexadecimal, e.g. `48 65 6c`), `Base64`. Characters that do not exist in ISO-8859-1 or Windows-1252 become `?`. |
| `option1` (optional) | Number | Zint option 1, meaning depends on the type. For `QRCODE`, the error correction: 1 = L, 2 = M, 3 = Q, 4 = H. Default: 0 |
| `option2` (optional) | Number | Zint option 2, meaning depends on the type. Default: 0 |
| `option3` (optional) | Number | Zint option 3, meaning depends on the type. Default: 0 |
| `fileName` (optional) | Text | file name of the image. Default: `barcode.png` |

#### Return value

An image container (PNG, 72 dpi) with the code.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `type` or `text` is empty. |
| `BARCODE_UNKNOWN_TYPE` | The type does not exist; `detail.hint` refers to `Barcode.Types`. |
| `BARCODE_ERROR` | Zint rejects the content, e.g. letters in an EAN code or too many characters; the message contains the text from Zint. |
| `INVALID_PARAMETER` | `rotation` is not a multiple of 90, `transparent` is not between 0 and 3, `width` or `height` is not between 0 and 10000, `encoding` is unknown (`detail.supported` names the possible values), or the text is not valid hex or Base64. |
| `IMAGE_TOO_LARGE` | The image would be wider or taller than 32767 pixels. |

#### Example

QR code with error correction M and 4 pixels per module:

```fm
GFM ( "Barcode.Generate" ; "QRCODE" ; "https://www.example.com" ; "" ; "" ; "" ; 2 ; "" ; "" ; "" ; 2 ; "" ; "" ; "qr.png" )
```

The result is an image container `qr.png`.

Code 128 for a receipt number, without human-readable text, bar height 30:

```fm
GFM ( "Barcode.Generate" ; "CODE128" ; "RE-2026-0001" ; 0 ; 30 ; 0 ; 2 ; 0 ; 0 )
```

#### Notes

**EAN13 and EAN8:** These two names select the type with automatic length detection (Zint `EANX`): 1–2 digits result in an EAN-2 code, 3–5 in an EAN-5 code, 6–8 in an EAN-8 code and longer input in an EAN-13 code. A 12-digit input gets the check digit automatically. You get Zint's strict EAN-13 type via number `15`.

**Umlauts:** The text goes into the code as bytes, without a character set identifier (ECI). Many scanners then misinterpret umlauts encoded in UTF-8; if the scanner expects ISO-8859-1, specify this encoding.

**Options with 0:** `option1` to `option3` are passed to Zint even with the value 0. For `PDF417`, `option1` = 0 therefore means error correction level 0.

#### Replaces

MBS `Barcode.Generate` with the same parameter order. gFM Core returns a PNG container directly instead of an image number; a check such as `GetAsNumber ( $image ) > 0` therefore no longer applies. Check for an error JSON instead. MBS `Barcode.SetOptions` is no longer needed: the three values go directly into the call as `option1` to `option3`.

### Barcode.GiroCode

```fm
Barcode.GiroCode ( recipient ; iban ; amount ; remittanceInfo { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 3–5

Generates a GiroCode: the EPC QR code for SEPA credit transfers according to EPC069-12, which banking apps can scan. Recipient, IBAN, amount and lengths are checked before drawing.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `recipient` | Text | name of the payee, at most 70 characters |
| `iban` | Text | IBAN of the recipient, with or without spaces; must be valid and within the SEPA area |
| `amount` | Number | amount in euros, 0.01 to 999,999,999.99, at most two decimal places. Empty: code without an amount |
| `remittanceInfo` | Text | remittance information, at most 140 characters. If the text is a valid RF reference (e.g. `RF18 5390 0754 7034`), it is written as a structured reference. |
| `options` (optional) | JSON | further details, see below |

**Options:**

| Key | Meaning |
|---|---|
| `bic` | BIC of the recipient; required with `version` `001` |
| `reference` | structured reference (at most 35 characters) instead of remittance information. With `reference`, `remittanceInfo` must be empty. |
| `purpose` | purpose code of four uppercase letters, e.g. `GDDS` or `SUPP` |
| `info` | note to the payer, at most 70 characters |
| `version` | `002` (default) or `001` |
| `ecc` | error correction `L`, `M` (default), `Q` or `H` |
| `scale` | Zint scale, greater than 0 and at most 50. Default: 4 |
| `output` | `png` (default) or `text`: only the content of the code, lines separated by line feeds |
| `filename` | file name of the image. Default: `girocode.png` |

#### Return value

An image container (PNG) with the QR code or, with `output` = `text`, the content of the code as text. The currency is always euro.

#### Errors

| Code | When |
|---|---|
| `SEPA_INVALID` | A value is invalid: recipient missing or too long, IBAN invalid or not in the SEPA area, BIC invalid, amount out of range, reference and remittance information at the same time, content longer than 331 bytes. `detail.problems` lists all problems. |
| `INVALID_PARAMETER` | `options` is not valid JSON, or `ecc`, `scale` or `output` has an invalid value. |

#### Example

```fm
Let ( c = GFM ( "Barcode.GiroCode" ; "Muster GmbH" ; "DE89370400440532013000" ; 125 / 10 ; "Donation" ) ; GetAsText ( c ) & "|" & ( GetWidth ( c ) > 100 ) )
```

Result: `girocode.png|1`

View only the content; the RF reference in the remittance information is written as a reference:

```fm
GFM ( "Barcode.GiroCode" ; "Muster GmbH" ; "DE89370400440532013000" ; 1 ; "RF18 5390 0754 7034" ; "{\"output\":\"text\"}" )
```

Result (pattern): `[\r\n]EUR1\.00[\r\n]+RF18539007547034$`

An incorrect check digit in the IBAN:

```fm
JSONGetElement ( GFM ( "Barcode.GiroCode" ; "Muster GmbH" ; "DE89370400440532013001" ; 1 ; "" ) ; "gfmError.code" )
```

Result: `SEPA_INVALID`

#### Notes

Pass the amount as a number (field of type Number or Calculation). Text such as `12,50` is also read. Error correction M is the default of EPC069-12; higher levels make the code larger and denser.

### Barcode.SwissQR

```fm
Barcode.SwissQR ( bill { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Generates the Swiss QR Code of the Swiss QR bill, with the Swiss cross in the center. The data are checked against the rules of the QR bill before drawing.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `bill` | JSON | the payment data, see below |
| `options` (optional) | JSON | `scale` (greater than 0, at most 50; default 4), `output` (`png` or `text`), `filename` (default `swissqr.png`), `ecc` (only `M` allowed) |

**Keys of `bill`:**

| Key | Content |
|---|---|
| `iban` | IBAN or QR-IBAN of the creditor (Switzerland or Liechtenstein only) |
| `creditor` | creditor: `name`, `street`, `buildingNumber`, `postcode`, `city`, `country` |
| `amount` | amount; empty: without an amount |
| `currency` | `CHF` (default) or `EUR` |
| `debtor` | debtor, same keys as `creditor`; optional |
| `reference` | QR reference (27 digits, only with a QR-IBAN) or RF reference |
| `referenceType` | `QRR`, `SCOR` or `NON`; default: derived from the reference |
| `message` | unstructured message; together with `billInformation` at most 140 characters |
| `billInformation` | billing information according to syntax S1 as text (`//S1/…`); `SwissQR.BillInformation` generates it from JSON |
| `alternativeSchemes` | at most two alternative schemes, each as text or `{"name", "instruction"}`, at most 100 characters |

#### Return value

An image container (PNG) with the code and the Swiss cross (7 mm at a code size of 46 mm) or, with `output` = `text`, the content of the code.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `bill` is empty. |
| `SEPA_INVALID` | The data violate the rules of the QR bill, e.g. IBAN not from CH/LI, QR-IBAN without a QR reference, invalid characters. `detail.problems` lists all problems. |
| `INVALID_PARAMETER` | `bill` or `options` is not valid JSON, a value cannot be read, or `ecc` is not `M`, or `scale` or `output` is invalid. |

#### Example

```fm
GetAsText ( GFM ( "Barcode.SwissQR" ; "{\"iban\":\"CH4431999123000889012\",\"amount\":\"1949.75\",\"reference\":\"210000000003139471430009017\",\"creditor\":{\"name\":\"Beispiel AG\",\"street\":\"Musterweg\",\"buildingNumber\":\"1\",\"postcode\":\"2501\",\"city\":\"Biel\",\"country\":\"CH\"}}" ) )
```

Result: `swissqr.png`

#### Notes

The code on its own is intended for your own layout. `SwissQR.Bill` generates the complete payment part with receipt as a PDF; `EInvoice.SwissQR` creates the data from an e-invoice. Since version 2.4 of the Swiss Implementation Guidelines, QR-IBAN and QR reference are intended for CHF only; for EUR, use a regular IBAN with an RF reference or without a reference.

### Barcode.Types

```fm
Barcode.Types ( { withLegacyNames } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0–1

Lists all code types that `Barcode.Generate` knows, with their Zint names.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `withLegacyNames` (optional) | 1/0 | 1: append older Zint names with the suffix “ (alt)”. Default: 0 |

#### Return value

The names as a list, one name per line (¶), e.g. `CODE128`, `QRCODE`, `DATAMATRIX`. With `withLegacyNames` = 1, the older names follow, e.g. `EANX (alt)`; they are also valid in `Barcode.Generate`.

#### Errors

No errors of its own.

#### Example

```fm
ValueCount ( FilterValues ( GFM ( "Barcode.Types" ) ; "QRCODE" ) )
```

Result: `1`

```fm
ValueCount ( FilterValues ( GFM ( "Barcode.Types" ; 1 ) ; "EANX (alt)" ) )
```

Result: `1`

#### Notes

The list is suitable as a value list for a selection field.

### Barcode.Version

```fm
Barcode.Version
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns the version of the built-in barcode library Zint.

#### Parameters

None

#### Return value

The version as text, e.g. `2.16.0`.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Barcode.Version" )
```

Result (pattern): `^\d+\.\d+\.\d+$`

## CSV module

Create CSV files from JSON: the whole file in one call, instead of assembling it line by line from text. Delimiter, quote character, line ending, decimal separator and character set (UTF-8, Windows-1252, ISO-8859-1) are configurable. Numbers and texts go into the file exactly as they appear in the JSON, regardless of the locale of the FileMaker file.

The result can be text, a container or a file on disk. Paths can be native paths or FileMaker paths, as described in the File module.

### CSV.Write

```fm
CSV.Write ( rows { ; options ; target } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Generates CSV from a JSON array of rows and outputs it as text, as a container or as a file.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `rows` | JSON | array of rows. A row is an array (values in this order) or an object (values by column, see `columns`). |
| `options` (optional) | JSON | object with settings (table below); empty = defaults |
| `target` (optional) | Text | empty (default): CSV as text; a file name without `/` and `\`, e.g. `export.csv`: CSV as a container with this name; a path (contains `/` or `\` or is a FileMaker path): write the CSV to this file |

Options:

| Key | Meaning |
|---|---|
| `delimiter` | delimiter; default `;`. The value `tab` stands for the tab character. |
| `quote` | character for enclosing a field; default `"`. Empty: fields are never enclosed. |
| `quoteAll` | `true`: enclose every field. Default: only fields that contain delimiters, quotation marks or line breaks. |
| `lineEnd` | line ending: `crlf` (default), `lf` or `cr`; any other text is used literally. |
| `finalLineEnd` | `false`: no line ending after the last row; default `true`. |
| `decimalSeparator` | decimal separator for JSON numbers; default `.` |
| `columns` | array of the keys that appear as columns for object rows, in this order. Default: the keys of the first object row. |
| `header` | `true`: prepend a header row with the column names; default `false`. |
| `headerNames` | array of custom column headings; turns on the header row. |
| `encoding` | character set for container and file: `utf-8` (default), `utf-8-bom` (UTF-8 with byte order mark), `windows-1252` (also `cp1252`, `ansi`), `iso-8859-1` (also `latin1`). |

For `quoteAll`, `finalLineEnd` and `header`, both `true` and `1` (or `false` and `0`) are accepted.

The values of the rows: texts unchanged, JSON numbers as they appear in the JSON (with `decimalSeparator`), `true`/`false` as `1`/`0`. `null` and missing keys result in an empty field, nested arrays and objects in their JSON text. Quotation marks within an enclosed field are doubled.

#### Return value

Depending on `target`:

- empty: the CSV as text, always in Unicode (UTF-8); `encoding` does not apply here;
- file name: a container with the CSV file in the selected character set;
- path: the file is written (an existing file is replaced); the result is the path that was passed.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `rows` is not valid JSON or not an array, `options` is not valid JSON, or `encoding` is unknown. |
| `ACCESS_DENIED` | The target file cannot be created, e.g. because the folder is missing or write-protected. |
| `IO_ERROR` | Write error. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Rows as arrays, comma as the decimal separator; the field with the semicolon is enclosed:

```fm
GFM ( "CSV.Write" ; "[[\"a\",\"b;c\"],[1,2.5]]" ; "{\"decimalSeparator\":\",\"}" )
```

Result (pattern): `^a;"b;c"[\r\n]+1;2,5[\r\n]*$`

These are the rows `a;"b;c"` and `1;2,5`, each with CR LF at the end.

As a container in Windows-1252: `ä` becomes one byte, plus CR LF, for a total of 3 bytes:

```fm
Let ( c = GFM ( "CSV.Write" ; "[[\"ä\"]]" ; "{\"encoding\":\"windows-1252\"}" ; "export.csv" ) ; GetAsText ( c ) & "|" & GetContainerAttribute ( c ; "fileSize" ) )
```

Result: `export.csv|3`

Write objects with a header row directly to a file:

```fm
GFM ( "CSV.Write" ;
  "[{\"nr\":\"RE-2026-0001\",\"betrag\":1234.5},{\"nr\":\"RE-2026-0002\",\"betrag\":99}]" ;
  "{\"header\":true,\"decimalSeparator\":\",\",\"encoding\":\"windows-1252\"}" ;
  Get ( DocumentsPath ) & "rechnungen.csv" )
```

The file contains the rows `nr;betrag`, `RE-2026-0001;1234,5` and `RE-2026-0002;99`.

#### Notes

**Column order:** Without `columns`, it follows the keys of the first object row, as they appear in the JSON. Specify `columns` if the order must be fixed. For rows made of arrays, specify the headings with `headerNames`; `header` alone results in an empty header row there.

**Numbers as text:** `decimalSeparator` applies only to JSON numbers. If a number is in quotation marks (`"1234.5"`), it remains unchanged.

**Character set:** Characters that do not exist in Windows-1252 or ISO-8859-1 become `?`.

## Calendar module

Read, create, change and delete macOS events and calendars. gFM Core works with the Mac's calendar store (EventKit). This includes all calendars set up in the Calendar app, such as iCloud, Exchange, CalDAV or “On My Mac”. macOS itself handles synchronization with the server.

The module is available only on macOS and only in FileMaker Pro, not on FileMaker Server.

**Events as JSON:** An event is a JSON object, a list of events is a JSON array. You read the values with `JSONGetElement` and assemble new events with `JSONSetElement`. When you change an event, `Calendar.Save` applies only the keys you specify.

**Access and privacy:** macOS protects the calendars. Before a program may read them, the user must give consent. Because the plug-in runs in FileMaker Pro, macOS asks on behalf of FileMaker Pro, and the permission applies to FileMaker Pro. Proceed as follows:

1. `GFM ( "Calendar.Access" )` returns the current status without asking.
2. If it is `notDetermined`, `GFM ( "Calendar.Access" ; 1 )` has macOS ask once. The function returns immediately with `wait`; the macOS dialog appears alongside.
3. Then query again until the result is no longer `wait`. With `fullAccess`, you can use all functions.

gFM Core has macOS ask only while the status is `notDetermined`. If the user has declined, they must change the permission themselves under System Settings › Privacy & Security › Calendars for FileMaker Pro (Full Access).

Without access, the functions report `PIM_ACCESS_DENIED`; `detail.status` gives the status, `detail.hint` the way to grant permission. With `writeOnly` (add events only), only `Calendar.Save` works; all other functions except `Calendar.Access` and `Calendar.Reset` require full access.

**Date and time:** gFM Core accepts input as a FileMaker date or timestamp or as text, e.g. `2026-12-09 10:30`, `2026-12-09T10:30:00+01:00` or `09.12.2026 10:30`. Output is text in local time, `YYYY-MM-DD hh:mm:ss`, and all-day events as `YYYY-MM-DD`.

**Line breaks:** In title, location and notes, gFM Core converts the FileMaker paragraph mark (¶) into a line feed (LF) when saving. Notes come back with LF; for a FileMaker field, replace it with `Substitute ( notes ; Char ( 10 ) ; ¶ )`.

If macOS raises an internal exception during a call, the function reports `INTERNAL_ERROR` with the macOS description.

Structure of an event:

| Key | Content |
|---|---|
| `id` | ID of the event on this Mac (for reading, changing and deleting) |
| `eventId` | another ID of the event; `Calendar.Event` also finds an event by this ID |
| `externalId` | ID of the event on the calendar server; the same on all devices (see `Calendar.FindExternal`) |
| `calendarId`, `calendar` | ID and name of the calendar |
| `title`, `location`, `notes`, `url` | title, location, notes, web address |
| `allDay` | `true` for an all-day event |
| `start`, `end` | start and end; for all-day events, `end` is the last day |
| `timeZone` | time zone of the event, e.g. `Europe/Berlin`; empty for events without a fixed time zone |
| `created`, `lastModified` | created and last modified |
| `status` | `confirmed`, `tentative`, `canceled` or `none` |
| `recurring` | `true` for a recurring event |
| `occurrence` | start of this occurrence of a recurring event |
| `alarms` | alerts as an array: minutes before the start, e.g. `[15, 60]`; alerts at a fixed point in time are not included here |

### Calendar.Access

```fm
Calendar.Access { ( request ) }
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0–1

Returns whether FileMaker Pro may access the calendars and, on request, has macOS ask once.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `request` (optional) | 1/0 | 1: macOS asks the user if they have not yet decided. Default: 0 (only return the status) |

#### Return value

The status as text:

| Value | Meaning |
|---|---|
| `fullAccess` | full access; all functions are possible |
| `writeOnly` | add events only |
| `denied` | denied; can only be changed in System Settings |
| `restricted` | restricted, for example by device management; the user cannot change it |
| `notDetermined` | not yet asked |
| `wait` | macOS is currently asking; query again after the decision |
| `unknown` | a status that gFM Core does not know |

#### Errors

No errors of its own.

#### Example

Request access; if it has already been decided, only the status is returned:

```fm
GFM ( "Calendar.Access" ; 1 )
```

#### Notes

The dialog appears only while the status is `notDetermined`. In a script, keep querying in a loop with a short pause until the result is no longer `wait`.

#### Replaces

MBS `Events.AuthorizationStatusForEntityType` and `Events.requestAccessToEntityType`. The values have different names (`fullAccess` instead of `Authorized`, etc.).

### Calendar.Calendars

```fm
Calendar.Calendars
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0

Returns all calendars for events, for example for a selection list of the calendar an event belongs to.

#### Parameters

None

#### Return value

A JSON array. Each calendar:

| Key | Content |
|---|---|
| `id` | ID of the calendar |
| `title` | name |
| `type` | `local`, `calDAV`, `exchange`, `subscription` or `birthday` |
| `source` | source (account) with `id`, `title` and `type`, see `Calendar.Sources` |
| `color` | color as `#RRGGBB` |
| `allowsModify` | `true` if events in this calendar may be changed |
| `subscribed` | `true` for a subscribed calendar |
| `default` | `true` for the default calendar for new events |

#### Errors

| Code | When |
|---|---|
| `PIM_ACCESS_DENIED` | no full access to the calendars |

#### Example

Names of all calendars as a list:

```fm
While ( [ k = GFM ( "Calendar.Calendars" ) ; n = ValueCount ( JSONListKeys ( k ; "" ) ) ; i = 0 ; names = "" ] ; i < n ; [ names = List ( names ; JSONGetElement ( k ; "[" & i & "].title" ) ) ; i = i + 1 ] ; names )
```

#### Replaces

MBS `Events.Calendars` with `Events.Calendar.GetTitle`, `Events.Calendar.GetType`, `Events.Calendar.GetSource` and `Events.Source.Title`: one call returns all details.

### Calendar.CreateCalendar

```fm
Calendar.CreateCalendar ( name { ; options } )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1–2

Creates a new calendar, for example a separate calendar for events from FileMaker.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | name of the calendar |
| `options` (optional) | JSON | `source`: source (account) as ID or name, see `Calendar.Sources`; `color`: color as `#RRGGBB`. Default: empty |

Without `source`, gFM Core creates the calendar in the “On My Mac” source if it exists, otherwise in the source of the default calendar (often iCloud).

#### Return value

The new calendar as a JSON object, with the same structure as for `Calendar.Calendars`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `name` is empty. |
| `INVALID_PARAMETER` | `options` is not a JSON object, or `color` is not in the form `#RRGGBB`. |
| `PIM_ACCESS_DENIED` | no full access to the calendars |
| `PIM_NOT_FOUND` | The source in `source` does not exist. |
| `PIM_SAVE_FAILED` | There is no source, or macOS refuses to create the calendar (e.g. because the source does not allow new calendars). |

#### Example

```fm
JSONGetElement ( GFM ( "Calendar.CreateCalendar" ; "Projects" ; "{\"color\":\"#1E90FF\"}" ) ; "id" )
```

The result is the ID of the new calendar; store it so that you can create events there later.

### Calendar.Delete

```fm
Calendar.Delete ( id { ; options } )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1–2

Deletes an event.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `id` | Text | ID of the event (`id` or `eventId`) |
| `options` (optional) | JSON | `span`: `future` also deletes all subsequent occurrences of a recurring event; otherwise only this one. Default: empty |

#### Return value

Empty text when the event has been deleted.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `id` is empty. |
| `INVALID_PARAMETER` | `options` is not a JSON object. |
| `PIM_ACCESS_DENIED` | no full access to the calendars |
| `PIM_NOT_FOUND` | The event does not exist (anymore). |
| `PIM_SAVE_FAILED` | macOS refuses the deletion, e.g. in a read-only calendar. |

#### Example

```fm
GFM ( "Calendar.Delete" ; $eventId )
```

End a series from this occurrence onward:

```fm
GFM ( "Calendar.Delete" ; $eventId ; "{\"span\":\"future\"}" )
```

#### Replaces

MBS `Events.RemoveEvent`.

### Calendar.DeleteCalendar

```fm
Calendar.DeleteCalendar ( id )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1

Deletes a calendar with all its events. To prevent mix-ups, the function accepts only the ID, not the name.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `id` | Text | ID of the calendar (from `Calendar.Calendars` or `Calendar.CreateCalendar`) |

#### Return value

Empty text when the calendar has been deleted.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `id` is empty. |
| `PIM_ACCESS_DENIED` | no full access to the calendars |
| `PIM_NOT_FOUND` | There is no calendar with this ID. |
| `PIM_SAVE_FAILED` | macOS refuses the deletion. |

#### Example

```fm
GFM ( "Calendar.DeleteCalendar" ; $calendarId )
```

#### Notes

The deletion cannot be undone. macOS synchronizes it with the calendar server; with iCloud or Exchange, the calendar is then gone on all devices.

### Calendar.Event

```fm
Calendar.Event ( id )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1

Returns an event with all its details.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `id` | Text | ID of the event: `id` or `eventId` from an earlier call |

#### Return value

The event as a JSON object (for the structure, see the module introduction).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `id` is empty. |
| `PIM_ACCESS_DENIED` | no full access to the calendars |
| `PIM_NOT_FOUND` | The event does not exist (anymore). |

#### Example

```fm
JSONGetElement ( GFM ( "Calendar.Event" ; $eventId ) ; "start" )
```

The start as a FileMaker timestamp, regardless of the file's locale:

```fm
Let ( t = JSONGetElement ( GFM ( "Calendar.Event" ; $eventId ) ; "start" ) ;
  Timestamp ( Date ( Middle ( t ; 6 ; 2 ) ; Middle ( t ; 9 ; 2 ) ; Left ( t ; 4 ) ) ; Time ( Middle ( t ; 12 ; 2 ) ; Middle ( t ; 15 ; 2 ) ; Middle ( t ; 18 ; 2 ) ) )
)
```

#### Replaces

MBS `Events.Item.GetTitle`, `Events.Item.GetLocation`, `Events.Item.GetNotes`, `Events.Item.GetURL`, `Events.Event.GetStartDate`, `Events.Event.GetEndDate`, `Events.Event.GetAllDay`, `Events.Item.CalendarItemIdentifier`, `Events.Item.CalendarItemExternalIdentifier` and `Events.Item.lastModifiedDate`: instead of one function per value, you read the keys with `JSONGetElement`. MBS returns timestamps, gFM Core returns text in local time.

### Calendar.Events

```fm
Calendar.Events ( from ; to { ; calendar } )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 2–3

Returns all events in a period, sorted by start, optionally only from specific calendars.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `from` | Date, timestamp or text | start of the period; a date without a time counts from 0:00 |
| `to` | Date, timestamp or text | end of the period; a date without a time includes the whole day |
| `calendar` (optional) | Text or JSON | one calendar (ID or name) or a JSON array with several. Default: empty (all calendars) |

#### Return value

A JSON array of the events (for the structure, see the module introduction), sorted by start. Recurring events appear with every occurrence in the period; `occurrence` gives the start of the occurrence.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `from` or `to` is empty. |
| `INVALID_PARAMETER` | `from` or `to` is not a readable date, `to` is not after `from`, the period is longer than four years, or `calendar` is not valid JSON. |
| `PIM_ACCESS_DENIED` | no full access to the calendars |
| `PIM_NOT_FOUND` | One of the calendars in `calendar` does not exist. |

#### Example

All events in December 2026 from the “Work” calendar:

```fm
GFM ( "Calendar.Events" ; Date ( 12 ; 1 ; 2026 ) ; Date ( 12 ; 31 ; 2026 ) ; "Work" )
```

Count the events of the next seven days from two calendars:

```fm
ValueCount ( JSONListKeys ( GFM ( "Calendar.Events" ; Get ( CurrentDate ) ; Get ( CurrentDate ) + 6 ; "[\"Work\",\"Personal\"]" ) ; "" ) )
```

#### Notes

The period may cover at most four years; this is a macOS limit. Read longer periods in several steps.

If there are several calendars with the same name, gFM Core takes the first one. In that case, use the ID.

#### Replaces

MBS `Events.Events`. gFM Core returns the events themselves instead of a list of IDs.

### Calendar.FindExternal

```fm
Calendar.FindExternal ( externalId )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1

Searches for events by their external ID (`externalId`). The external ID is assigned by the calendar server; it is the same on all devices, whereas `id` applies only on this Mac. Useful for finding an event stored in FileMaker again on another Mac.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `externalId` | Text | external ID of the event |

#### Return value

A JSON array of the matching events (for the structure, see the module introduction); empty (`[]`) if there are none. An event can appear more than once, for example if the same event is in several calendars.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `externalId` is empty. |
| `PIM_ACCESS_DENIED` | no full access to the calendars |

#### Example

ID of the first match:

```fm
JSONGetElement ( GFM ( "Calendar.FindExternal" ; $externalId ) ; "[0].id" )
```

#### Replaces

MBS `Events.CalendarItemsWithExternalIdentifier`.

### Calendar.Reset

```fm
Calendar.Reset
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0

Discards the cached calendar data. gFM Core then reads calendars and events anew. Call the function when events have been changed outside FileMaker, for example in the Calendar app or on another device, and the change is not yet visible.

#### Parameters

None

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Calendar.Reset" )
```

#### Replaces

MBS `Events.Reset`.

### Calendar.Save

```fm
Calendar.Save ( event { ; options } )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1–2

Creates an event or changes an existing one. Without `id`, a new event is created; with `id`, gFM Core changes only the keys specified.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `event` | JSON | the event; for the keys, see below |
| `options` (optional) | JSON | `span`: `future` also changes all subsequent occurrences of a recurring event; otherwise only this one. Default: empty |

Keys of `event`:

| Key | Meaning |
|---|---|
| `id` | ID of an existing event (`id` or `eventId`); empty or missing: new event |
| `calendarId` | calendar as ID or name (also under the key `calendar`); default for new events: the default calendar |
| `title`, `location`, `notes` | title, location, notes |
| `url` | web address; empty removes it |
| `start` | start as text; required for new events |
| `end` | end as text; default: one hour after `start`, for all-day events the same day |
| `allDay` | `true` for an all-day event; default: `true` if `start` is a date without a time |
| `timeZone` | time zone, e.g. `Europe/Berlin`; empty or unknown name: no fixed time zone |
| `alarms` | alerts as an array: minutes before the start, e.g. `[15]`; replaces all existing alerts, `[]` removes them |

#### Return value

The saved event as a JSON object (for the structure, see the module introduction); for a new event, with its new `id`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `event` is empty, or `start` is missing for a new event. |
| `INVALID_PARAMETER` | `event` or `options` is not a JSON object, `start` or `end` is not a readable date, or `end` is before `start`. |
| `PIM_ACCESS_DENIED` | neither full access nor `writeOnly` |
| `PIM_NOT_FOUND` | The event in `id` or the calendar in `calendarId` does not exist. |
| `PIM_SAVE_FAILED` | There is no default calendar, or macOS refuses to save (e.g. read-only calendar). |

#### Example

Create a new event and remember its ID:

```fm
Let ( event = GFM ( "Calendar.Save" ; JSONSetElement ( "{}" ;
    [ "title" ; "Meeting with Erika Mustermann" ; JSONString ] ;
    [ "location" ; "Muster GmbH" ; JSONString ] ;
    [ "start" ; "2026-12-15 10:00" ; JSONString ] ;
    [ "end" ; "2026-12-15 11:30" ; JSONString ] ;
    [ "alarms" ; "[15]" ; JSONArray ]
  ) ) ;
  JSONGetElement ( event ; "id" )
)
```

Create an all-day event in a specific calendar:

```fm
GFM ( "Calendar.Save" ; JSONSetElement ( "{}" ;
  [ "calendarId" ; $calendarId ; JSONString ] ;
  [ "title" ; "Inventory count" ; JSONString ] ;
  [ "start" ; "2026-12-30" ; JSONString ]
) )
```

Change only the title of an existing event:

```fm
GFM ( "Calendar.Save" ; JSONSetElement ( "{}" ; [ "id" ; $eventId ; JSONString ] ; [ "title" ; "Meeting (postponed)" ; JSONString ] ) )
```

#### Notes

If you change `start` of an existing event, also specify `end`. Otherwise gFM Core resets the end: to one hour after the start or, for all-day events, to the same day.

A FileMaker timestamp in the JSON must be text. `GetAsText ( timestamp )` from a file with a German date format is read (`15.12.2026 10:00:00`); the form `2026-12-15 10:00` is unambiguous.

#### Replaces

MBS `Events.NewEvent` with `Events.Item.Set…`, `Events.Event.Set…`, `Events.Item.SetCalendar` and `Events.SaveEvent`: one call with a JSON object instead of an object that is filled step by step.

### Calendar.Sources

```fm
Calendar.Sources
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0

Returns the calendar sources, i.e. the accounts in which calendars are stored (e.g. iCloud, Exchange, “On My Mac”). You need the ID for `Calendar.CreateCalendar`.

#### Parameters

None

#### Return value

A JSON array. Each source:

| Key | Content |
|---|---|
| `id` | ID of the source |
| `title` | name, e.g. `iCloud` |
| `type` | `local`, `exchange`, `calDAV`, `mobileMe`, `subscribed` or `birthdays` |

#### Errors

| Code | When |
|---|---|
| `PIM_ACCESS_DENIED` | no full access to the calendars |

#### Example

```fm
GFM ( "Calendar.Sources" )
```

## Clipboard module

Read text and images from the operating system's clipboard, for example to put a screenshot or a copied image directly into a container field without going through a file. The functions only read; they do not change the clipboard.

They are available on macOS and Windows in FileMaker Pro. On FileMaker Server, they report `NOT_SUPPORTED_ON_SERVER`.

### Clipboard.GetImage

```fm
Clipboard.GetImage { ( format ; fileName ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–2

Returns the image on the clipboard as a container, either as PNG or as JPEG.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `format` (optional) | Text | `PNG` (default) or `JPEG` (also `JPG`); not case-sensitive, empty counts as PNG |
| `fileName` (optional) | Text | file name in the container. Default: `image.png` or `image.jpg` |

#### Return value

A container with the image, its size in pixels and the file name. JPEG is written with quality 90. The resolution (dpi) of the original is preserved.

#### Errors

| Code | When |
|---|---|
| `CLIPBOARD_NO_IMAGE` | There is no image on the clipboard. |
| `INVALID_PARAMETER` | `format` is neither PNG nor JPEG. |
| `ACCESS_DENIED` | Windows only: another program is currently holding the clipboard. |
| `IMAGE_DECODE_ERROR` | The image data on the clipboard cannot be read. |
| `IMAGE_TOO_LARGE` | The image is wider or taller than 32767 pixels (FileMaker limit). |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

With “Set Field” into a container field:

```fm
GFM ( "Clipboard.GetImage" ; "JPEG" ; "Screenshot.jpg" )
```

The result is a container with the image as `Screenshot.jpg`.

Empty instead of an error if there is no image:

```fm
Let ( [
  image = GFM ( "Clipboard.GetImage" ) ;
  error = GFM ( "Core.LastError" )
] ;
  If ( IsEmpty ( error ) ; image ; "" )
)
```

#### Notes

On macOS, PNG, JPEG and TIFF are read, as well as all other image types that macOS can read from the clipboard; on Windows, the “PNG” format and bitmaps (DIB), as placed there by screenshots and most programs.

In case of an error, the result is not a container but the error JSON as text. So check `Core.LastError` before you write the result to a field.

#### Replaces

MBS `Clipboard.GetPicture`.

### Clipboard.GetText

```fm
Clipboard.GetText
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0

Returns the text on the clipboard.

#### Parameters

None

#### Return value

The text on the clipboard without formatting; empty if there is no text on it.

#### Errors

| Code | When |
|---|---|
| `ACCESS_DENIED` | Windows only: another program is currently holding the clipboard. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

```fm
GFM ( "Clipboard.GetText" )
```

If the user has previously copied `erika@muster.example`, the result is `erika@muster.example`.

#### Notes

On Windows, gFM Core tries to open the clipboard for about 200 milliseconds before it reports `ACCESS_DENIED`.

#### Replaces

MBS `Clipboard.GetText`.

## Contacts module

Read, create, change and delete macOS contacts, plus contact groups and accounts. gFM Core works with the Mac's contacts store (Contacts). This includes all accounts set up in the Contacts app, such as iCloud, Exchange, CardDAV or “On My Mac”. macOS itself handles synchronization with the server.

The module is available only on macOS and only in FileMaker Pro, not on FileMaker Server.

**Contacts as JSON:** A contact is a JSON object, a list of contacts is a JSON array. You read the values with `JSONGetElement` and assemble new contacts with `JSONSetElement`. When you change a contact, `Contacts.Save` applies only the keys you specify.

**Access and privacy:** macOS protects the contacts. Before a program may read them, the user must give consent. Because the plug-in runs in FileMaker Pro, macOS asks on behalf of FileMaker Pro, and the permission applies to FileMaker Pro. Proceed as follows:

1. `GFM ( "Contacts.Access" )` returns the current status without asking.
2. If it is `notDetermined`, `GFM ( "Contacts.Access" ; 1 )` has macOS ask once. The function returns immediately with `wait`; the macOS dialog appears alongside.
3. Then query again until the result is no longer `wait`. With `fullAccess`, you can use all functions.

gFM Core has macOS ask only while the status is `notDetermined`. If the user has declined, they must change the permission themselves under System Settings › Privacy & Security › Contacts for FileMaker Pro.

Without access, the functions report `PIM_ACCESS_DENIED`; `detail.status` gives the status, `detail.hint` the way to grant permission.

**Notes:** gFM Core neither reads nor writes the notes of a contact. macOS releases them only with a special entitlement that FileMaker Pro does not have.

**Line breaks:** In name fields, company, department, job title and street, gFM Core converts the FileMaker paragraph mark (¶) into a line feed (LF) when saving. A multi-line street comes back with LF; for a FileMaker field, replace it with `Substitute ( street ; Char ( 10 ) ; ¶ )`.

If macOS raises an internal exception during a call, the function reports `INTERNAL_ERROR` with the macOS description.

Structure of a contact:

| Key | Content |
|---|---|
| `id` | ID of the contact |
| `type` | `person` or `organization` (company) |
| `fullName` | full name, as shown in the Contacts app |
| `namePrefix`, `givenName`, `middleName`, `familyName`, `nameSuffix`, `nickname` | prefix or title, first name, middle name, last name, name suffix, nickname |
| `organization`, `department`, `jobTitle` | company, department, job title |
| `birthday` | birthday as `YYYY-MM-DD`; without a year as `--MM-DD` |
| `emails`, `phones`, `urls` | arrays with `type`, `label` and `value` (email address, phone number, web address) |
| `addresses` | array of postal addresses with `type`, `label`, `street`, `postalCode`, `city`, `state` (state or province), `country`, `isoCountryCode` and `formatted` (the complete address in the country's format) |

`type` denotes the kind of entry: `home`, `work`, `other`, `school`, `mobile`, `iphone`, `main`, `homeFax`, `workFax`, `otherFax`, `pager`, `icloud` or `homepage`. For a custom label, `type` contains that label. `label` is the label in the system language, e.g. “Work”. There is no “primary” entry; as in the Contacts app, the first one counts.

### Contacts.Access

```fm
Contacts.Access { ( request ) }
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0–1

Returns whether FileMaker Pro may access the contacts and, on request, has macOS ask once.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `request` (optional) | 1/0 | 1: macOS asks the user if they have not yet decided. Default: 0 (only return the status) |

#### Return value

The status as text:

| Value | Meaning |
|---|---|
| `fullAccess` | access allowed; all functions are possible |
| `limited` | access to selected contacts; gFM Core treats it like `fullAccess` |
| `denied` | denied; can only be changed in System Settings |
| `restricted` | restricted, for example by device management; the user cannot change it |
| `notDetermined` | not yet asked |
| `wait` | macOS is currently asking; query again after the decision |
| `unknown` | a status that gFM Core does not know |

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Contacts.Access" ; 1 )
```

#### Notes

The dialog appears only while the status is `notDetermined`. In a script, keep querying in a loop with a short pause until the result is no longer `wait`.

### Contacts.Containers

```fm
Contacts.Containers
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0

Returns the accounts in which contacts are stored (e.g. iCloud, Exchange, “On My Mac”). You need the ID or the name to create new contacts or groups in a specific account.

#### Parameters

None

#### Return value

A JSON array. Each account:

| Key | Content |
|---|---|
| `id` | ID of the account |
| `name` | name, e.g. `iCloud` |
| `type` | `local`, `cardDAV`, `exchange` or `unassigned` |
| `default` | `true` for the default account for new contacts |

#### Errors

| Code | When |
|---|---|
| `PIM_ACCESS_DENIED` | no access to the contacts |

#### Example

```fm
GFM ( "Contacts.Containers" )
```

### Contacts.CreateGroup

```fm
Contacts.CreateGroup ( name { ; options } )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1–2

Creates a contact group, for example to group contacts from FileMaker.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | name of the group |
| `options` (optional) | JSON | `container`: account as ID or name, see `Contacts.Containers`. Default: empty (default account) |

#### Return value

The new group as a JSON object with `id` and `name`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `name` is empty. |
| `INVALID_PARAMETER` | `options` is not a JSON object. |
| `PIM_ACCESS_DENIED` | no access to the contacts |
| `PIM_NOT_FOUND` | The account in `container` does not exist. |
| `PIM_SAVE_FAILED` | macOS refuses to create the group (e.g. because the account does not support groups). |

#### Example

```fm
JSONGetElement ( GFM ( "Contacts.CreateGroup" ; "Customers" ; "{\"container\":\"iCloud\"}" ) ; "id" )
```

### Contacts.Delete

```fm
Contacts.Delete ( id )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1

Deletes a contact.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `id` | Text | ID of the contact |

#### Return value

Empty text when the contact has been deleted.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `id` is empty. |
| `PIM_ACCESS_DENIED` | no access to the contacts |
| `PIM_NOT_FOUND` | The contact does not exist (anymore). |
| `PIM_SAVE_FAILED` | macOS refuses the deletion. |

#### Example

```fm
GFM ( "Contacts.Delete" ; $contactId )
```

#### Notes

The deletion cannot be undone. macOS synchronizes it with the account's server; with iCloud or Exchange, the contact is then gone on all devices.

### Contacts.DeleteGroup

```fm
Contacts.DeleteGroup ( id )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1

Deletes a contact group. The contacts in it are kept. To prevent mix-ups, the function accepts only the ID, not the name.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `id` | Text | ID of the group (from `Contacts.Groups` or `Contacts.CreateGroup`) |

#### Return value

Empty text when the group has been deleted.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `id` is empty. |
| `PIM_ACCESS_DENIED` | no access to the contacts |
| `PIM_NOT_FOUND` | There is no group with this ID. |
| `PIM_SAVE_FAILED` | macOS refuses the deletion. |

#### Example

```fm
GFM ( "Contacts.DeleteGroup" ; $groupId )
```

### Contacts.Get

```fm
Contacts.Get ( id )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1

Returns a contact with all its details.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `id` | Text | ID of the contact |

#### Return value

The contact as a JSON object (for the structure, see the module introduction).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `id` is empty. |
| `PIM_ACCESS_DENIED` | no access to the contacts |
| `PIM_NOT_FOUND` | The contact does not exist (anymore). |

#### Example

First email address and postal address of a contact:

```fm
Let ( c = GFM ( "Contacts.Get" ; $contactId ) ;
  JSONGetElement ( c ; "emails[0].value" ) & ¶ & JSONGetElement ( c ; "addresses[0].formatted" )
)
```

#### Replaces

MBS `Addressbook.record.valueForProperty` for name, company, department, job title and birthday, as well as `Addressbook.multivalue.count`, `Addressbook.multivalue.PrimaryIdentifier`, `Addressbook.multivalue.valueForIdentifier` and `Addressbook.formattedAddress`: instead of one function per value, you read the keys with `JSONGetElement`, and multiple values from the arrays `emails`, `phones`, `addresses` and `urls`.

### Contacts.Groups

```fm
Contacts.Groups
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0

Returns all contact groups.

#### Parameters

None

#### Return value

A JSON array; each group with `id` and `name`.

#### Errors

| Code | When |
|---|---|
| `PIM_ACCESS_DENIED` | no access to the contacts |

#### Example

```fm
GFM ( "Contacts.Groups" )
```

### Contacts.List

```fm
Contacts.List { ( options ) }
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 0–1

Returns contacts as a JSON array: all contacts that match a name, the members of a group, or specific contacts by their ID. The order corresponds to the sort order in the settings of the Contacts app.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `options` (optional) | JSON | selection and scope, see below. Default: empty (all contacts) |

Options:

| Key | Meaning |
|---|---|
| `query` | contacts whose name matches the search text |
| `group` | members of a group (ID or name) |
| `ids` | array with the IDs of specific contacts |
| `limit` | at most this many contacts; default: all |
| `offset` | skip this many contacts at the beginning; default 0 |

Of `query`, `group` and `ids`, only one applies, in this order of precedence.

#### Return value

A JSON array of the contacts (for the structure, see the module introduction).

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `options` is not a JSON object. |
| `PIM_ACCESS_DENIED` | no access to the contacts |
| `PIM_NOT_FOUND` | The group in `group` does not exist. |
| `PIM_FETCH_FAILED` | macOS cannot read the contacts. |

#### Example

Up to ten contacts with the name “Mustermann”:

```fm
GFM ( "Contacts.List" ; "{\"query\":\"Mustermann\",\"limit\":10}" )
```

Read all contacts in pages of 100, here the third page:

```fm
GFM ( "Contacts.List" ; JSONSetElement ( "{}" ; [ "limit" ; 100 ; JSONNumber ] ; [ "offset" ; 200 ; JSONNumber ] ) )
```

#### Notes

With many contacts, it is better to read in pages with `limit` and `offset` than to read everything at once.

#### Replaces

MBS `Addressbook.people`. gFM Core returns the contacts themselves instead of a list of IDs.

### Contacts.Save

```fm
Contacts.Save ( contact { ; options } )
```

Platforms: macOS · FileMaker Server: no · Status: stable · Parameters: 1–2

Creates a contact or changes an existing one. Without `id`, a new contact is created; with `id`, gFM Core changes only the keys specified.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `contact` | JSON | the contact; for the keys, see below |
| `options` (optional) | JSON | only for new contacts: `container` (account as ID or name; default: default account) and `group` (group, as ID or name, to which the contact is added). Default: empty |

Keys of `contact`:

| Key | Meaning |
|---|---|
| `id` | ID of an existing contact; empty or missing: new contact |
| `type` | `organization` for a company, otherwise a person |
| `namePrefix`, `givenName`, `middleName`, `familyName`, `nameSuffix`, `nickname` | name parts |
| `organization`, `department`, `jobTitle` | company, department, job title |
| `birthday` | birthday as a date with a year, e.g. `1964-08-12` or `12.08.1964`; empty removes it |
| `emails`, `phones`, `urls` | array of entries: each a text or an object with `type` and `value`, e.g. `{"type":"work","value":"erika@muster.example"}` |
| `addresses` | array of postal addresses, each with `type`, `street`, `postalCode`, `city`, `state`, `country`, `isoCountryCode` (e.g. `de`) |

When you change a contact, the arrays replace all existing entries of that kind; `[]` removes them. For `type`, the values from the module introduction apply, not case-sensitive; any other text becomes a custom label.

#### Return value

The saved contact as a JSON object (for the structure, see the module introduction); for a new contact, with its new `id`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `contact` is empty. |
| `INVALID_PARAMETER` | `contact` or `options` is not a JSON object, or `birthday` is not a readable date. |
| `PIM_ACCESS_DENIED` | no access to the contacts |
| `PIM_NOT_FOUND` | The contact in `id`, the account in `container` or the group in `group` does not exist. |
| `PIM_SAVE_FAILED` | macOS refuses to save. |

#### Example

Create a new contact in the “Customers” group and remember its ID:

```fm
Let ( contact = GFM ( "Contacts.Save" ; JSONSetElement ( "{}" ;
    [ "givenName" ; "Erika" ; JSONString ] ;
    [ "familyName" ; "Mustermann" ; JSONString ] ;
    [ "organization" ; "Muster GmbH" ; JSONString ] ;
    [ "emails" ; "[{\"type\":\"work\",\"value\":\"erika@muster.example\"}]" ; JSONArray ] ;
    [ "addresses" ; "[{\"type\":\"work\",\"street\":\"Musterstraße 1\",\"postalCode\":\"12345\",\"city\":\"Musterstadt\",\"isoCountryCode\":\"de\"}]" ; JSONArray ]
  ) ; "{\"group\":\"Customers\"}" ) ;
  JSONGetElement ( contact ; "id" )
)
```

Change only the job title of an existing contact:

```fm
GFM ( "Contacts.Save" ; JSONSetElement ( "{}" ; [ "id" ; $contactId ; JSONString ] ; [ "jobTitle" ; "Managing Director" ; JSONString ] ) )
```

#### Notes

gFM Core returns birthdays without a year as `--MM-DD`. `birthday` can only be saved with a year.

## Core module

Basic functions of gFM Core: query the version and structure of the plug-in, check whether a function is available, read the last error, write to the log, read and change settings, and start scripts with a delay.

All functions run through the single FileMaker function `GFM`. The first parameter is the function name (not case-sensitive), followed by the parameters of the function:

```fm
GFM ( "Core.Version" )
```

If a call fails, it returns a JSON object `{"gfmError":{…}}` with a fixed `code` instead of the result (see chapter “Error codes”). FileMaker itself does not report an error in this case; so check the result or `Core.LastError`.

gFM Core requires FileMaker 19 or later and runs on macOS and Windows, and on FileMaker Server also on Linux. Which function is available where is stated in the summary of each function and in `Core.Functions`.

### Core.CancelScheduledScript

```fm
Core.CancelScheduledScript ( number )
```

Platforms: macOS, Windows, Linux · FileMaker Server: no · Status: stable · Parameters: 1

Removes a script call scheduled with `Core.ScheduleScript`, as long as it has not yet started.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `number` | Number | the number returned by `Core.ScheduleScript` |

#### Return value

1 if the call was still pending and has now been removed. 0 if the number does not exist or the script has already started.

#### Errors

No errors of its own. An unknown number results in 0.

#### Example

Cancel a scheduled call whose number is stored in a variable:

```fm
GFM ( "Core.CancelScheduledScript" ; $$fetchCallNumber )
```

The result is 1 as long as the script has not yet run, otherwise 0.

### Core.Functions

```fm
Core.Functions
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns all functions that gFM Core knows on this computer, with signature and short description. Useful for your own overviews and checks.

#### Parameters

None

#### Return value

A JSON array, sorted alphabetically by function name. Each element is an object:

| Key | Content |
|---|---|
| `name` | function name, e.g. `IBAN.Check` |
| `signature` | call form with parameter names; optional parameters are in `{ }` |
| `description` | short description (in German) |
| `minArgs`, `maxArgs` | smallest and largest number of parameters, not counting the function name; `maxArgs` -1 means any number |
| `platforms` | platforms as text, separated by commas: `mac`, `win`, `linux` |
| `server` | `true` if the function also runs without a user interface (FileMaker Server, server schedule) |

#### Errors

No errors of its own.

#### Example

Number of functions:

```fm
ValueCount ( JSONListKeys ( GFM ( "Core.Functions" ) ; "" ) )
```

Result (pattern): `^\d+$`

#### Notes

The list contains only functions that exist in the edition for this operating system. On Linux, for example, the dialogs and the printer functions are missing.

### Core.Has

```fm
Core.Has ( function )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Checks whether a function exists. This lets a script determine before a call whether the loaded version of gFM Core already knows the function.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `function` | Text | function name such as `PDF.EInvoice`; not case-sensitive |

#### Return value

1 if the function exists, otherwise 0.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `function` is empty. |

#### Example

```fm
GFM ( "Core.Has" ; "SQL.Execute" ) & "|" & GFM ( "Core.Has" ; "sql.execute" ) & "|" & GFM ( "Core.Has" ; "Foo.Bar" )
```

Result: `1|1|0`

#### Notes

If gFM Core is not loaded at all, FileMaker does not know the function `GFM`, and the calculation returns “?”. So check for `= 1`; then the result is unambiguous in both cases.

1 only means that the function exists. Whether it also runs without a user interface is stated in `Core.Functions` (key `server`).

### Core.Info

```fm
Core.Info
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns information about the loaded plug-in: version, platform, FileMaker interface, modules, bundled programs and code signature. For support requests and installation checks.

#### Parameters

None

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `name` | always `gFM Core` |
| `version` | version number, as for `Core.Version` |
| `build` | build time (UTC, ISO 8601); empty if none was specified at build time |
| `platform` | `macOS`, `Windows` or `Linux` |
| `arch` | architecture of the plug-in: `arm64` or `x86_64` |
| `extnVersion` | version of the plug-in interface reported by FileMaker |
| `application` | ID number of the FileMaker application according to the plug-in interface; `System.Info` returns the name |
| `appVersion` | version text of the FileMaker application |
| `functions` | number of functions |
| `modules` | module names (part before the dot), in alphabetical order |
| `bundle` | folder of the plug-in (macOS: the `gFM Core.fmplugin` bundle); empty if unknown |
| `engines` | bundled helper programs for Mail and MySQL: one object each with `name`, `present` (available) and, if present, `size` in bytes |
| `signature` | code signature, see below |

On macOS, `signature.status` is `developerId` (valid, with an Apple Developer ID certificate), `signed` (valid, other certificate), `adhoc`, `unsigned`, `invalid` or `unknown`; in addition, `valid`, `notarized` (only if the notarization ticket is stapled), `identifier` and `teamId`. On Windows, the status is `signed`, `untrusted` (valid, but the certificate chain does not end at a trusted authority), `unsigned` or `invalid` (the worst value across the plug-in and helper programs), plus `valid`, `signer` and `files` for each file. On Linux, it is `unsupported`. The check is performed without network access.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Core.Info" )
```

Result (pattern): `^\{"name":"gFM Core","version":`

Read only the signature status:

```fm
JSONGetElement ( GFM ( "Core.Info" ) ; "signature.status" )
```

For an edition signed with Developer ID on macOS, the result is `developerId`.

### Core.LastError

```fm
Core.LastError
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns the error of the last failed `GFM` call. Useful when the result has already been written to a field or when a function returns a container.

#### Parameters

None

#### Return value

The error JSON `{"gfmError":{…}}` of the last call if that call failed; otherwise empty.

#### Errors

No errors of its own.

#### Example

```fm
Let ( [ a = GFM ( "Foo.Bar" ) ; b = GFM ( "Core.LastError" ) ] ; a & " || " & b )
```

Result (pattern): `^\{"gfmError":\{"code":"UNKNOWN_FUNCTION".* \|\| \{"gfmError":\{"code":"UNKNOWN_FUNCTION"`

Every successful call clears the stored error:

```fm
Let ( [ a = GFM ( "Foo.Bar" ) ; b = GFM ( "Core.Version" ) ] ; "[" & GFM ( "Core.LastError" ) & "]" )
```

Result: `[]`

Error code after a call that returns a container:

```fm
Let ( [
  image = GFM ( "Clipboard.GetImage" ) ;
  error = GFM ( "Core.LastError" )
] ;
  If ( IsEmpty ( error ) ; "ok" ; JSONGetElement ( error ; "gfmError.code" ) )
)
```

If there is no image on the clipboard, the result is `CLIPBOARD_NO_IMAGE`.

#### Notes

Every `GFM` call except `Core.LastError` itself clears the stored error at the start. So query `Core.LastError` immediately after the call in question.

The error applies per FileMaker session: on FileMaker Server, each session sees only its own errors.

#### Replaces

MBS `IsError` after a call: `not IsEmpty ( GFM ( "Core.LastError" ) )`.

### Core.Log

```fm
Core.Log ( level ; text )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Writes a line to the gFM Core log. For your own progress messages, for example from server schedules.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `level` | Text | `debug`, `info`, `warn` or `error`; not case-sensitive |
| `text` | Text | the entry; line breaks become spaces |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `level` is not one of the four values (or is empty). |
| `IO_ERROR` | The log file cannot be created or written to. |

#### Example

```fm
IsEmpty ( GFM ( "Core.Log" ; "info" ; "Invoice export started – 12 receipts, 1.234,50 €" ) )
```

Result: `1`

An unknown level:

```fm
GFM ( "Core.Log" ; "loud" ; "x" )
```

Result (pattern): `"code":"INVALID_PARAMETER"`

#### Notes

Each line begins with the time in UTC and the level, e.g. `2026-12-11T08:15:02Z info Invoice export started`. The file is named `gfm-core.log` and is located

- on macOS in `~/Library/Logs/gFM Core`,
- on Windows in `%LOCALAPPDATA%\gFM Core\Logs`,
- on Linux in `~/.local/state/gfm-core`,

in each case in the home folder of the account under which FileMaker runs (`Core.Settings` returns it in the key `logFolder`). gFM Core also writes its own messages there, for example when a scheduled script could not start. Do not write passwords or personal data into it.

The `logLevel` setting determines which levels go into the log (default: all). An entry with a hidden level is discarded without an error. When the file reaches the set size (`logMaxMB`, default 10 MB), gFM Core renames it to `gfm-core.1.log` and starts a new one; an older `gfm-core.1.log` is deleted in the process. You change both settings in the gFM Core dialog (manual, chapter “Installation”) or with `Core.SetSetting`.

### Core.ScheduleScript

```fm
Core.ScheduleScript ( file ; script { ; parameter ; delayMs } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: no · Status: stable · Parameters: 2–4

Starts a FileMaker script later: as soon as FileMaker is no longer running a script and the delay has elapsed. This lets you trigger work after the current script or repeat it at intervals.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | name of the FileMaker file that contains the script (as returned by `Get ( FileName )`); empty: the current file |
| `script` | Text | name of the script |
| `parameter` (optional) | Text | script parameter. Default: empty |
| `delayMs` (optional) | Number | earliest start in milliseconds from now. Default: 0 |

#### Return value

A number for the scheduled call, which `Core.CancelScheduledScript` can use to cancel it.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `script` is empty. |
| `INVALID_PARAMETER` | `delayMs` is negative. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

Start a script of the current file in one minute:

```fm
GFM ( "Core.ScheduleScript" ; "" ; "Create report" ; "monthly" ; 60000 )
```

The result is the number of the scheduled call, e.g. 1.

#### Notes

The script starts no earlier than after the delay, and only when FileMaker is free: if a script is currently running, the call waits until it ends. At most one scheduled script starts each time FileMaker is idle; several due calls run one after the other.

The calling script does not find out whether the script actually starts. If the file is not open, the script is missing or FileMaker refuses to start it, gFM Core writes a warning with the FileMaker error number to the log (see `Core.Log`).

**Extended privilege `fmplugin`:** If the target file contains the extended privilege `fmplugin`, the privilege set of the signed-in account must have it (or `fmpluginGFMC`). Otherwise FileMaker refuses the start with error 825.

For recurring tasks, the script reschedules itself at the end. Scheduled calls apply only while FileMaker is running; they are discarded when the session ends.

#### Replaces

MBS `Schedule.*` (as a replacement for timer scripts) and MBS `FM.RunScript ( file ; script ; parameter )`.

### Core.SetSetting

```fm
Core.SetSetting ( name ; value )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Changes a gFM Core setting – the same values as on the “Settings” tab of the gFM Core dialog (see manual, chapter “Installation”). Intended for FileMaker Server, where the dialog does not exist, and for scripts.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | text | name of the setting (see below); case-insensitive |
| `value` | text or number | the new value |

| Setting | Values | Default |
|---|---|---|
| `language` | `auto` or `de`, `en`, `fr`, `es`, `it`, `nl`, `pt`, `pl`, `cs`, `tr`: language of the gFM Core windows | `auto` |
| `logLevel` | `off`, `error`, `warn`, `info` or `debug`: which entries go into the log | `debug` |
| `logMaxMB` | 1 to 1000: size of the log in MB at which a new file starts | 10 |
| `progressDelayMs` | 0 to 60000: milliseconds before the progress dialog appears | 500 |
| `trace` | `1` or `0`: record diagnostics (also `true`/`false`, `on`/`off`) | 0 |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `name` is empty. |
| `INVALID_PARAMETER` | The setting does not exist, or the value is invalid (out of range, unknown language or level). The previous setting remains. |
| `IO_ERROR` | `settings.json` cannot be written. The previous setting remains. |

#### Example

Log only warnings and errors on the server:

```fm
GFM ( "Core.SetSetting" ; "logLevel" ; "warn" )
```

Change a setting temporarily and then write the old value back:

```fm
Let ( [
  ~previous = JSONGetElement ( GFM ( "Core.Settings" ) ; "progressDelayMs" ) ;
  ~a = GFM ( "Core.SetSetting" ; "progressDelayMs" ; 1000 ) ;
  ~current = JSONGetElement ( GFM ( "Core.Settings" ) ; "progressDelayMs" ) ;
  ~b = GFM ( "Core.SetSetting" ; "progressDelayMs" ; ~previous )
] ;
  ~current
)
```

Result: `1000`

A value out of range:

```fm
GFM ( "Core.SetSetting" ; "logMaxMB" ; 5000 )
```

Result (pattern): `"code":"INVALID_PARAMETER"`

#### Notes

The settings apply to the user account under which FileMaker runs and to all files – on FileMaker Server, therefore, to the account of the server service. gFM Core saves them in `settings.json` in the settings folder (see `Core.Settings`, key `file`). `trace` is not saved: diagnostics run until FileMaker quits or until `trace` is `0` again. Every change is written to the log at level `info`.

The settings do not change the results of any function. They only determine the language of the windows, what goes into the log and when the progress dialog appears. `logLevel` also affects `Core.Log`: an entry with a hidden level is discarded without an error.

`progressDelayMs` is the default for `Progress.Start`; the option `delayMs` of a call takes precedence.

### Core.Settings

```fm
Core.Settings
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns the gFM Core settings for the signed-in user, the language actually in use, and the folders for settings and log.

#### Parameters

None

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `language` | configured language: `auto` or a language code |
| `logLevel` | `off`, `error`, `warn`, `info` or `debug` |
| `logMaxMB` | size of the log in MB at which a new file starts |
| `progressDelayMs` | delay of the progress dialog in milliseconds |
| `trace` | `true` while diagnostics are running |
| `uiLanguage` | language in which gFM Core actually shows its windows |
| `filemakerLanguage` | language of the FileMaker interface as a language code; empty if unknown |
| `systemLanguage` | language of the operating system as a language code; empty if unknown |
| `file` | full path of the file `settings.json` (it does not exist until something has been changed) |
| `logFolder` | folder of the log `gfm-core.log` |
| `configFolder` | gFM Core settings folder |

The paths are native operating system paths; `File.Read` and the other `File` functions understand them directly.

#### Errors

No errors of its own.

#### Example

```fm
JSONGetElement ( GFM ( "Core.Settings" ) ; "logLevel" )
```

Result (pattern): `^(off|error|warn|info|debug)$`

Without changed settings, the result is `debug`.

The language of the gFM Core windows:

```fm
JSONGetElement ( GFM ( "Core.Settings" ) ; "uiLanguage" )
```

Result (pattern): `^(de|en|fr|es|it|nl|pt|pl|cs|tr)$`

#### Notes

With `language` = `auto`, gFM Core follows the language of FileMaker. If FileMaker runs in English and the operating system is set to Polish, Czech or Turkish, the language of the operating system applies, because FileMaker does not exist in these languages. If neither language is available, gFM Core shows its windows in English.

gFM Core reads `settings.json` once each time FileMaker starts. Therefore change the values in the dialog or with `Core.SetSetting`, not in the file.

### Core.Version

```fm
Core.Version
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns the version number of the loaded plug-in.

#### Parameters

None

#### Return value

The version as text in the form `major.minor.patch`, e.g. `1.0.0`.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Core.Version" )
```

Result (pattern): `^\d+\.\d+\.\d+$`

#### Notes

To check whether a particular function is available, `Core.Has` is more reliable than comparing the version number.

## Date module

Statutory public holidays and working days for Germany (nationwide and per federal state), Austria and Switzerland, for example for payment and reminder deadlines, delivery dates or calendars. Everything is calculated locally, without network access, for the years 1900 to 2200.

**Date as a parameter.** A date can be passed as a FileMaker date, as a timestamp (only the date part counts) or as text in the form `2026-12-10`, `10.12.2026` or `12/10/2026`.

**Region.** `DE` (default): nationwide public holidays. `DE-BW`, `DE-BY`, `DE-BE`, `DE-BB`, `DE-HB`, `DE-HH`, `DE-HE`, `DE-MV`, `DE-NI`, `DE-NW`, `DE-RP`, `DE-SL`, `DE-SN`, `DE-ST`, `DE-SH`, `DE-TH`: additionally the public holidays of the federal state (codes according to ISO 3166-2). `AT`: Austria. `CH`: Switzerland. Case does not matter.

**Working days.** You specify the days of the week that are worked as digits: 1 = Monday to 7 = Sunday. The default is `12345` (Monday to Friday); with Saturday, `123456`. A public holiday is never a working day.

**Included public holidays:**

- **Germany, nationwide:** New Year's Day, Good Friday, Easter Monday, Labor Day, Ascension Day, Whit Monday, German Unity Day, Christmas Day and the second day of Christmas; in 2017 also Reformation Day.
- **Federal states:** Epiphany (BW, BY, ST), International Women's Day (BE from 2019, MV from 2023), Easter Sunday and Whit Sunday (BB), Liberation Day (BE 2020 and 2025), Corpus Christi (BW, BY, HE, NW, RP, SL), Assumption Day (SL), World Children's Day (TH from 2019), Reformation Day (BB, MV, SN, ST, TH; HB, HH, NI, SH from 2018), All Saints' Day (BW, BY, NW, RP, SL), Day of Repentance and Prayer (SN).
- **Austria:** New Year's Day, Epiphany, Easter Monday, State Holiday, Ascension Day, Whit Monday, Corpus Christi, Assumption Day, National Day, All Saints' Day, Immaculate Conception, Christmas Day, St. Stephen's Day.
- **Switzerland:** New Year's Day, Good Friday, Easter Monday, Ascension Day, Whit Monday, Swiss National Day, Christmas Day, St. Stephen's Day: the public holidays that apply in almost all cantons.

Public holidays that apply only in individual municipalities or cantons (e.g. Assumption Day in parts of Bavaria) are not included. The functions do not take company holidays or bridge days into account.

### Date.AddWorkdays

```fm
Date.AddWorkdays ( date ; days { ; region ; workdays } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–4

Counts a number of working days forward or backward from a date and returns the result as a date. Weekends and public holidays of the region are skipped.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `date` | Date | starting date; the day itself does not count |
| `days` | Number | number of working days: positive forward, negative backward, at most ±100000. With 0, the date itself if it is a working day, otherwise the next working day |
| `region` (optional) | Text | region of the public holidays; default `DE` |
| `workdays` (optional) | Text | days of the week as digits; default `12345` |

#### Return value

A FileMaker date.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `date` is not a readable date, `days` is outside ±100000, `region` or `workdays` is invalid, or the calculation goes beyond the years 1900 to 2200. |

#### Example

Three working days after Wednesday, December 23, 2026: the Christmas holidays and the weekend are skipped. `Day ( d + 1 )` shows that the result is a real date:

```fm
Let ( d = GFM ( "Date.AddWorkdays" ; Date ( 12 ; 23 ; 2026 ) ; 3 ) ; Year ( d ) & "-" & Month ( d ) & "-" & Day ( d ) & "|" & Day ( d + 1 ) )
```

Result: `2026-12-29|30`

Three working days back in Bavaria, across Epiphany and New Year's Day:

```fm
Let ( d = GFM ( "Date.AddWorkdays" ; Date ( 1 ; 7 ; 2026 ) ; -3 ; "DE-BY" ) ; Year ( d ) & "-" & Month ( d ) & "-" & Day ( d ) )
```

Result: `2025-12-31`

Payment term of 10 working days after the invoice date, with the public holidays in North Rhine-Westphalia:

```fm
GFM ( "Date.AddWorkdays" ; $invoiceDate ; 10 ; "DE-NW" )
```

### Date.HolidayName

```fm
Date.HolidayName ( date { ; region } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Returns the name of the public holiday on a date, or empty text if the day is not a public holiday.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `date` | Date | the day |
| `region` (optional) | Text | region of the public holidays; default `DE` |

#### Return value

The name of the public holiday, e.g. `Tag der Deutschen Einheit`, otherwise empty text.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `date` is not a readable date or is outside the years 1900 to 2200, or `region` is unknown. |

#### Example

```fm
GFM ( "Date.HolidayName" ; Date ( 10 ; 3 ; 2026 ) ) & "|" & GFM ( "Date.HolidayName" ; Date ( 10 ; 4 ; 2026 ) )
```

Result: `Tag der Deutschen Einheit|`

### Date.Holidays

```fm
Date.Holidays ( year { ; region } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Returns all public holidays of a year for a region as a JSON array, sorted by date.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `year` | Number | the year, 1900 to 2200 |
| `region` (optional) | Text | region of the public holidays; default `DE` |

#### Return value

A JSON array with one object per public holiday:

| Key | Content |
|---|---|
| `date` | date in the format `YYYY-MM-DD` |
| `name` | name of the public holiday |

For example `[{"date":"2026-01-01","name":"Neujahr"},{"date":"2026-04-03","name":"Karfreitag"}, …]`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `year` is outside 1900 to 2200 or is not a number, or `region` is unknown. |

#### Example

Corpus Christi is a public holiday in Bavaria:

```fm
GFM ( "Date.Holidays" ; 2026 ; "DE-BY" )
```

Result (pattern): `\{"date":"2026-06-04","name":"Fronleichnam"\}`

Nationwide, there are nine public holidays in 2026:

```fm
ValueCount ( JSONListKeys ( GFM ( "Date.Holidays" ; 2026 ) ; "" ) )
```

Result: `9`

### Date.IsWorkday

```fm
Date.IsWorkday ( date { ; region ; workdays } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Checks whether a day is a working day: a day of the week from `workdays` and not a public holiday of the region.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `date` | Date | the day |
| `region` (optional) | Text | region of the public holidays; default `DE` |
| `workdays` (optional) | Text | days of the week as digits; default `12345` |

#### Return value

1 or 0.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `date` is not a readable date or is outside the years 1900 to 2200, `region` is unknown, or `workdays` contains characters other than the digits 1 to 7. |

#### Example

December 25, 2026 is a public holiday, December 10, 2026 is a Thursday, and December 12, 2026 is a Saturday, which is a working day with `123456`:

```fm
GFM ( "Date.IsWorkday" ; Date ( 12 ; 25 ; 2026 ) ) & GFM ( "Date.IsWorkday" ; "2026-12-10" ) & GFM ( "Date.IsWorkday" ; Date ( 12 ; 12 ; 2026 ) ; "DE" ; "123456" )
```

Result: `011`

A text that is not a date results in an error:

```fm
GFM ( "Date.IsWorkday" ; "not a date" )
```

Result (pattern): `"code":"INVALID_PARAMETER"`

### Date.Workdays

```fm
Date.Workdays ( from ; to { ; region ; workdays } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–4

Counts the working days in a period; the first and the last day are included.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `from` | Date | first day of the period |
| `to` | Date | last day of the period |
| `region` (optional) | Text | region of the public holidays; default `DE` |
| `workdays` (optional) | Text | days of the week as digits; default `12345` |

#### Return value

The count as a number. If `to` is before `from`, the count is negative.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `from` or `to` is not a readable date, the period is longer than 200 years or goes beyond the years 1900 to 2200, or `region` or `workdays` is invalid. |

#### Example

Working days in December 2026, nationwide:

```fm
GFM ( "Date.Workdays" ; Date ( 12 ; 1 ; 2026 ) ; Date ( 12 ; 31 ; 2026 ) )
```

Result: `22`

## Dialog module

The operating system's standard dialogs for opening and saving files and for selecting a folder. The dialogs are modal: the script waits until the user has made a choice or canceled, and then continues with the path.

They are available on macOS and Windows in FileMaker Pro. On FileMaker Server and in server schedules, they report `NOT_SUPPORTED_ON_SERVER`.

Common terms:

- **Canceling** results in empty text, not an error.
- **Start folder** is a native path or a FileMaker path (`filemac:/…`, `filewin:/…`). Empty leaves the choice to the system (usually the most recently used folder). Windows ignores a start folder that does not exist; the system's choice then applies as well.
- **File types** are file extensions, separated by spaces, semicolons, commas, `|`, tabs or line breaks: `pdf xml`, `*.pdf;*.xml` and `.pdf, .xml` mean the same. Empty: all files.
- **Format** of the result: `native` (default) returns the operating system path, `filemaker` a FileMaker path for script steps such as “Insert File”, “Export Records” or “Save Records as PDF”. The exact notation (`file:/…`, `filemac:/…`, `filewin:/…`) is determined by FileMaker. Omit the parameter if you want the default: empty text results in `INVALID_PARAMETER`.

### Dialog.OpenFile

```fm
Dialog.OpenFile { ( title ; startFolder ; fileTypes ; multiple ; format ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–5

Lets the user select one or more existing files.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `title` (optional) | Text | title or prompt text of the dialog. Default: system text |
| `startFolder` (optional) | Path | folder that the dialog shows first |
| `fileTypes` (optional) | Text | allowed extensions, e.g. `pdf xml`. Default: all files |
| `multiple` (optional) | 1/0 | 1: multiple files can be selected. Default: 0 |
| `format` (optional) | Text | `native` (default) or `filemaker` |

#### Return value

The path of the selected file. With `multiple` = 1, the paths, one per line (separated by ¶). Cancel: empty.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `format` is neither `native` nor `filemaker`. |
| `PATH_INVALID` | `startFolder` is a FileMaker path that cannot be converted, or a result cannot be converted to a FileMaker path. |
| `INTERNAL_ERROR` | Windows only: the dialog cannot be displayed or the selection cannot be read; `detail.system` gives the reason. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

Select an invoice as PDF or XML, with the result as a FileMaker path:

```fm
GFM ( "Dialog.OpenFile" ; "Select invoice" ; GFM ( "System.Folder" ; "downloads" ) ; "pdf xml" ; 0 ; "filemaker" )
```

The result is the FileMaker path of the file, on macOS e.g. `file:/Macintosh HD/Users/erika/Downloads/Rechnung 4711.pdf`; empty after canceling.

Select and count several images:

```fm
ValueCount ( GFM ( "Dialog.OpenFile" ; "Select images" ; "" ; "jpg png heic" ; 1 ) )
```

#### Notes

On macOS, aliases are resolved to the original file, and the paths come in composed Unicode form (NFC), the way FileMaker compares text.

#### Replaces

BaseElements `BE_FileSelectDialog ( title )` and the MBS sequence `FileDialog.Reset`, `FileDialog.SetWindowTitle`, `FileDialog.SetInitialDirectory`, `FileDialog.SetFilter`, `FileDialog.OpenFileDialog`, `FileDialog.GetPath`; here a single call.

### Dialog.SaveFile

```fm
Dialog.SaveFile { ( title ; fileName ; startFolder ; fileTypes ; format ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–5

Lets the user choose the folder and name for a new file. The function does not create the file; it only returns the path, which the script then uses for saving or exporting.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `title` (optional) | Text | title or prompt text of the dialog |
| `fileName` (optional) | Text | suggested file name |
| `startFolder` (optional) | Path | folder that the dialog shows first |
| `fileTypes` (optional) | Text | allowed extensions, e.g. `csv`. Default: all |
| `format` (optional) | Text | `native` (default) or `filemaker` |

#### Return value

The selected path; Cancel: empty.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `format` is neither `native` nor `filemaker`. |
| `PATH_INVALID` | `startFolder` or the result cannot be converted. |
| `INTERNAL_ERROR` | Windows only: the dialog cannot be displayed or the selection cannot be read. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

```fm
GFM ( "Dialog.SaveFile" ; "Save export" ; "Kunden.csv" ; GFM ( "System.Folder" ; "documents" ) ; "csv" ; "filemaker" )
```

The result is the FileMaker path of the new file, e.g. for “Export Records”; empty after canceling.

#### Notes

If the selected file already exists, the dialog itself asks whether to replace it. With `fileTypes`, the dialog adds a missing extension.

#### Replaces

BaseElements `BE_FileSaveDialog ( title ; fileName ; folder )`, with the same order of the first three parameters.

### Dialog.SelectFolder

```fm
Dialog.SelectFolder { ( title ; startFolder ; format ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–3

Lets the user select a folder; in the dialog, the user can also create a new one.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `title` (optional) | Text | title or prompt text of the dialog |
| `startFolder` (optional) | Path | folder that the dialog shows first |
| `format` (optional) | Text | `native` (default) or `filemaker` |

#### Return value

The path of the folder; Cancel: empty. Native paths have no trailing separator; FileMaker paths end with `/`, so you can append a file name directly.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `format` is neither `native` nor `filemaker`. |
| `PATH_INVALID` | `startFolder` or the result cannot be converted. |
| `INTERNAL_ERROR` | Windows only: the dialog cannot be displayed or the selection cannot be read. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

```fm
GFM ( "Dialog.SelectFolder" ; "Target folder for the receipts" ; GFM ( "System.Folder" ; "desktop" ) ; "filemaker" )
```

The result is the FileMaker path of the folder, on macOS e.g. `file:/Macintosh HD/Users/erika/Desktop/Belege/`; empty after canceling.

#### Replaces

MBS `FileDialog.SelectFolderDialog`.

## EInvoice module

Create, check, read and display electronic invoices according to the European standard EN 16931: XRechnung, ZUGFeRD/Factur-X, Peppol BIS Billing 3.0 and ebInterface. Everything runs locally in the plug-in on all platforms and on FileMaker Server, without a web service.

**One model for all formats:** All functions work with the same JSON model. You fill it once from your data (by hand, with `EInvoice.Template` as a template or with `EInvoice.Map`) and create any format from it. `EInvoice.Read` returns incoming invoices in the same model, whatever format they arrived in. In the model, amounts are JSON numbers or text with a decimal point (`"1234.50"`), dates are `YYYY-MM-DD`. Calculations use exact decimal numbers with commercial rounding.

**Terms:**

- **EN 16931:** European standard for the content of an e-invoice. Its data items are called business terms (`BT-1` invoice number, `BT-10` buyer reference …), groups of them `BG-…`. The validation rules are called `BR-…`, the calculation rules `BR-CO-…`.
- **CII / UBL:** the two XML syntaxes of the standard (UN/CEFACT Cross Industry Invoice and OASIS Universal Business Language).
- **XRechnung:** the German implementation of the standard with additional rules (`BR-DE-…`), in CII or UBL. The **Leitweg-ID** is the buyer reference (`buyerReference`) of public-sector clients, e.g. `04011000-1234512345-06`.
- **ZUGFeRD / Factur-X:** hybrid invoice – a PDF/A-3 with the CII XML as an attachment. The profiles MINIMUM, BASIC WL, BASIC, EN 16931 (formerly COMFORT) and EXTENDED differ in the scope of the information. gFM Core creates ZUGFeRD 2.6 / Factur-X 1.10 and reads all versions from ZUGFeRD 1.0 onward. The profile identifiers have been the same since ZUGFeRD 2.1; which version a file refers to is not stated in the file.
- **Peppol BIS Billing 3.0:** UBL format for transmission over the Peppol network.
- **ebInterface:** Austrian XML format.

**Parameter `invoice`:** depending on the function, the model as JSON text, the invoice XML as text, a container with an XML or PDF file, or a path to such a file (FileMaker path or native path). If the content begins with `{`, it is treated as a model. From a PDF, the embedded invoice XML is read.

**Typical workflow:**

- Outgoing: `EInvoice.Template` (template) or `EInvoice.Map` (model from the current record) → `EInvoice.Check` → `EInvoice.Create` (XML) or `EInvoice.PDF` (ZUGFeRD/Factur-X PDF).
- Incoming: `EInvoice.Detect` (is this an e-invoice?) → `EInvoice.Receive` (everything in one call) or `EInvoice.Read`, `EInvoice.View`, `EInvoice.Attachments`, `EInvoice.Attachment`.

**The most important keys of the model:**

| Key | Content |
|---|---|
| `number`, `typeCode`, `issueDate`, `dueDate`, `currency` | Invoice number (BT-1), invoice type (BT-3, e.g. 380 invoice, 381 credit note), invoice date, due date, currency |
| `buyerReference`, `orderReference` | Buyer reference or Leitweg-ID (BT-10), purchase order number (BT-13) |
| `seller`, `buyer` | Seller and buyer: `name`, `vatId`, `taxNumber`, `electronicAddress {id, scheme}`, `contact {name, phone, email}`, `address {street, postcode, city, country}` |
| `payment` | `meansCode` (58 SEPA credit transfer, 59 SEPA direct debit), `accounts [{iban, bic, name}]`, `remittanceInformation`, `discountTerms` |
| `paymentTerms`, `notes` | Payment terms as text, notes |
| `lines` | Invoice lines: `id`, `name`, `quantity`, `unit` (e.g. `H87` piece, `HUR` hour), `price`, `taxCategory` (e.g. `S` standard rate), `taxRate`, `net` |
| `allowances`, `charges` | Document-level allowances and charges |
| `taxes`, `totals` | Tax breakdown and totals; calculated when needed |
| `attachments` | Attachments (BG-24): `id`, `filename`, `mimeType`, `description`, `content` (Base64) |
| `format`, `syntax`, `specificationId` | Format, syntax and specification identifier (BT-24); set when reading |

`EInvoice.Explain` explains each key with its BT number; `EInvoice.Template` with the option `help` returns all keys of the template with their labels.

**Translating input:** For a model of your own, `EInvoice.Complete`, `EInvoice.Check`, `EInvoice.Create` and `EInvoice.View` translate whatever is unambiguous into the codes of the standard: units from plain text (“Stk.” → `H87`, “Std” → `HUR`), country names (“Deutschland” → `DE`), “€” → `EUR`, numbers with a dot as thousands separator or with a currency symbol, tax rates as fractions (0.19 → 19), dates (“10.12.2026” → `2026-12-10`), tax categories, and payment and invoice types from words. There are also shorthand forms: `defaults` (unit, tax rate and tax category for all lines), `smallBusiness` (small business: category `E` with exemption reason) and `payment.iban`, `payment.bic`, `payment.accountName` for the first account. `EInvoice.Check` reports every translation that changes more than the spelling as a note.

**ZUGFeRD 2.6 / Factur-X 1.10:** Since version 0.14.8, all ZUGFeRD profiles correspond to version 2.6, which applies from 4 January 2027 and is backward compatible. In the EXTENDED profile, two items are added to the lines: `priceVariants` for further prices of a line (each with `kind` = `gross` or `net`, `typeCode` = `AAK` for the new or `AAL` for the old price, `amount`, `baseQuantity`, `baseUnit`; at most two per kind) and `effectivePrice` for the effective net price. Negative unit prices are allowed in EXTENDED. When reading, prices including VAT are returned in `priceInclVat` and `grossPriceInclVat`; they are not written, because FeRD advises against it in Germany.

### EInvoice.Attachment

```fm
EInvoice.Attachment ( invoice ; attachment { ; output } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Returns an attachment of an incoming e-invoice as a container, Base64 or text, or its details as JSON.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | Container, path or text | the e-invoice as XML or PDF |
| `attachment` | Number or text | number of the attachment starting at 1 (like `index` in `EInvoice.Attachments`), its file name or its identifier (`id`) |
| `output` (optional) | Text | `container` (default), `base64`, `text` or `json` |

#### Return value

- `container`: a file container with the attachment; a PDF attachment as a PDF container. The file name is the attachment's file name without any path, otherwise its identifier, otherwise `anlage`.
- `base64`: the content as Base64 text.
- `text`: the content as text (UTF-8; UTF-16 with BOM is converted; other bytes are read as ISO-8859-1).
- `json`: `{"id", "filename", "mimeType", "description", "source", "size", "sha256"}` as with `EInvoice.Attachments`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `invoice` or `attachment` is empty. |
| `EINVOICE_ATTACHMENT_NOT_FOUND` | There is no attachment with this number, file name or identifier; `detail.count` gives the number of attachments. |
| `INVALID_PARAMETER` | `output` is none of the values listed, or the container does not contain a file. |
| `EINVOICE_PARSE_ERROR` | The file is neither XML nor PDF, or the XML cannot be read. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a known e-invoice. |
| `EINVOICE_UNSUPPORTED_FORMAT` | The PDF does not contain an e-invoice. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

For PDF files, the errors from reading the PDF also apply, e.g. `PDF_PARSE_ERROR` or `PDF_ENCRYPTED`.

#### Example

Put the first attachment of an incoming invoice into a container field:

```fm
GFM ( "EInvoice.Attachment" ; $incoming ; 1 )
```

An invoice without attachments:

```fm
JSONGetElement ( GFM ( "EInvoice.Attachment" ; GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "xrechnung-cii" ) ; "xrechnung-cii" ) ; 99 ) ; "gfmError.code" )
```

Result: `EINVOICE_ATTACHMENT_NOT_FOUND`

#### Notes

A number is first read as an attachment number. If it is outside the number of attachments, the function looks for a file name or identifier with the same value. The invoice XML itself is not an attachment; `PDF.InvoiceXML` returns it.

### EInvoice.Attachments

```fm
EInvoice.Attachments ( invoice )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Lists the attachments of an incoming e-invoice: files in the XML (BG-24) and other files in the PDF.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | Container, path or text | the e-invoice as XML or PDF |

#### Return value

A JSON array with one object per attachment; without attachments, an empty array. First the attachments from the XML, then the other files of the PDF. The invoice XML itself is not in the list, nor are attachments in the XML that only refer to an external address or whose content is not valid Base64.

| Key | Content |
|---|---|
| `index` | Number starting at 1 (for `EInvoice.Attachment`) |
| `id` | Identifier of the attachment from the XML; files of the PDF: `pdf-1`, `pdf-2` … |
| `filename`, `mimeType`, `description` | File name, file type and description |
| `source` | `invoice` (attachment in the XML) or `pdf` (other file in the PDF) |
| `size` | Size in bytes |
| `sha256` | SHA-256 checksum of the content (hexadecimal) |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `invoice` is empty. |
| `INVALID_PARAMETER` | The container does not contain a file. |
| `EINVOICE_PARSE_ERROR` | The file is neither XML nor PDF, or the XML cannot be read. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a known e-invoice. |
| `EINVOICE_UNSUPPORTED_FORMAT` | The PDF does not contain an e-invoice. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

#### Example

Number of attachments:

```fm
ValueCount ( JSONListKeys ( GFM ( "EInvoice.Attachments" ; $incoming ) ; "" ) )
```

#### Notes

With `sha256`, you can detect attachments that were received twice.

### EInvoice.Check

```fm
EInvoice.Check ( invoice { ; format ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Checks an invoice for mandatory information, calculation rules, code lists and the rules of the selected format. The result is a list of findings with hints on what to do.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | JSON, container, path or text | the model or an e-invoice as XML or PDF |
| `format` (optional) | Text | Format whose rules are applied (see `EInvoice.Formats`). Empty: the format from the model (`format`), otherwise only the general rules of EN 16931 |
| `options` (optional) | JSON | `normalize`: translate the input before checking (default: `true` for a model, `false` for XML and PDF). `schema`: also validate against the XML schema; `true`, `false` or a schema name such as `cii`, `ubl`, `ebinterface` (default: on for XML and PDF, off for a model) |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `valid` | `true` if there is no finding with severity `error` |
| `errors`, `warnings`, `infos` | Number of findings per severity |
| `schema`, `schemaValid` | only after a schema validation: the schema used and the result |
| `findings` | Findings: `rule` (e.g. `BR-DE-15`), `severity` (`error`, `warning`, `info`), `path` (key in the model), `message`, `hint` (what to do), `bt` and `label` (business term), and for models from `EInvoice.Map` also `field` (the FileMaker field or expression the value comes from) |

**What is checked:** mandatory information (`BR-…`), calculation rules (`BR-CO-…`), rules of the tax categories, code lists (invoice type, currency, country, unit), IBAN and Leitweg-ID check digits, date format. Depending on the format, the XRechnung rules (`BR-DE-…`), the Peppol rules (`PEPPOL-…`, and also `DE-R-…` if seller and buyer are in Germany) or the limits of the ZUGFeRD profiles (`GFM-FX-…`) are added. In EXTENDED, BR-27 and BR-28 (no negative prices) do not apply. `GFM-FX-EXTENDED` warns if `priceVariants` or `effectivePrice` appear in another format, `GFM-FX-PRICETYPE` checks the information in `priceVariants`, and `GFM-FX-INCLVAT` points out that prices including VAT are not written. Schema errors appear as findings with the rule `XSD` at the top of the list. Adjustments to ZUGFeRD 2.6 also appear in the list with the rule `XSD`, but as findings of severity `info` (see `XML.Validate`).

#### Errors

| Code | When |
|---|---|
| `EINVOICE_UNSUPPORTED_FORMAT` | `format` is unknown, or a PDF does not contain an e-invoice. |
| `INVALID_PARAMETER` | `invoice` or `options` is not valid JSON, or the container does not contain a file. |
| `MISSING_PARAMETER` | `invoice` is empty. |
| `EINVOICE_PARSE_ERROR` | The XML cannot be read. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a known e-invoice. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

Defects of the invoice itself are not errors: they appear as findings in the result.

#### Example

The template passes the check for XRechnung:

```fm
JSONGetElement ( GFM ( "EInvoice.Check" ; GFM ( "EInvoice.Template" ; "xrechnung-cii" ) ; "xrechnung-cii" ) ; "errors" )
```

Result: `0`

Without a Leitweg-ID, the check reports rule BR-DE-15:

```fm
GFM ( "EInvoice.Check" ; JSONDeleteElement ( GFM ( "EInvoice.Template" ; "xrechnung-cii" ) ; "buyerReference" ) ; "xrechnung-cii" )
```

Result (pattern): `"valid":false.*"rule":"BR-DE-15"`

#### Notes

**Preliminary check:** `EInvoice.Check` is a quick check within the plug-in. It does not replace validation with the official validation tool of a format, such as the KoSIT validator for XRechnung.

**Incoming invoices** are checked without translation, that is, exactly as they were sent. To check a ZUGFeRD 1.0 invoice against the general rules of EN 16931, use `format` = `cii`.

**Explaining findings:** `EInvoice.Explain` returns the title and hint for each rule.

### EInvoice.Complete

```fm
EInvoice.Complete ( invoice )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Calculates a model: line amounts, tax breakdown and totals according to the calculation rules of EN 16931. Missing values are added; existing values are kept.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | JSON, container, path or text | the model or an e-invoice as XML or PDF |

#### Return value

The model with translated input (see the module introduction) and calculated values:

- `lines[].net`: quantity × price ÷ price base quantity − allowances + charges of the line, rounded to two decimal places.
- `taxes`: for each tax category and rate, the taxable amount and the tax, commercially rounded to two decimal places.
- `totals`: `lineNet`, `allowances`, `charges`, `net`, `tax`, `gross` (= `net` + `tax`) and `payable` (= `gross` − prepayment + rounding).
- If the invoice type or currency is missing, `typeCode` = `380` and `currency` = `EUR` are set.

In the result, shorthand forms such as `defaults` or `payment.iban` are replaced by the full keys.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `invoice` is not valid JSON, or the container does not contain a file. |
| `MISSING_PARAMETER` | `invoice` is empty. |
| `EINVOICE_PARSE_ERROR` | The XML cannot be read. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a known e-invoice. |
| `EINVOICE_UNSUPPORTED_FORMAT` | A PDF does not contain an e-invoice. |

#### Example

```fm
JSONGetElement ( GFM ( "EInvoice.Complete" ; GFM ( "EInvoice.Template" ) ) ; "totals" )
```

The template has one line with 3 hours at EUR 95.50 and 19% VAT. The result contains `net` 286.50, `tax` 54.44 and `payable` 340.94.

#### Notes

Totals that are passed in are not overwritten. If they differ from the calculated values, `EInvoice.Check` reports the violated rule (e.g. `BR-CO-15`). `EInvoice.Create`, `EInvoice.PDF` and `EInvoice.Check` do their own calculations; you only need `EInvoice.Complete` if you want to see or store the values beforehand.

### EInvoice.Create

```fm
EInvoice.Create ( invoice ; format { ; options ; target } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–4

Creates the invoice XML from the model in the desired format: XRechnung (CII or UBL), ZUGFeRD/Factur-X, Peppol BIS Billing 3.0, EN 16931 (CII or UBL) or ebInterface.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | JSON, container, path or text | the model; also an e-invoice as XML or PDF, which is then converted into the target format |
| `format` | Text | Target format, see `EInvoice.Formats` |
| `options` (optional) | JSON | `checks`: check before writing (default `true`). `pretty`: indented XML (default `true`). `specificationId`: your own specification identifier (BT-24) instead of the format's |
| `target` (optional) | Text or path | empty: XML as text. A file name (e.g. `xrechnung.xml`): file container with this name. A path (contains `/` or `\` or is a FileMaker path): write the XML to this file |

#### Return value

The XML (UTF-8) as text, as a file container or – with a path as `target` – the path after the file has been written. Before writing, the input is translated and missing amounts are calculated (like `EInvoice.Complete`). With UBL, a credit note (invoice type 381, 396, 81, 83 or 532) is written as `CreditNote`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `invoice` or `format` is empty. |
| `EINVOICE_UNSUPPORTED_FORMAT` | `format` is unknown. |
| `EINVOICE_INVALID` | The check before writing finds errors; `detail.problems` lists them (path and rule). Only with `checks` = `true`. |
| `INVALID_PARAMETER` | `invoice` or `options` is not valid JSON, or the container does not contain a file. |
| `PATH_INVALID` | A FileMaker path in `target` cannot be converted. |
| `ACCESS_DENIED` | The target file cannot be created. |
| `IO_ERROR` | An error occurs while writing the file. |

If `invoice` is an XML or PDF, the errors of `EInvoice.Read` also apply.

#### Example

```fm
GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "xrechnung-cii" ) ; "xrechnung-cii" )
```

Result (pattern): `^<\?xml version="1\.0" encoding="UTF-8"\?>`

As a container with a file name, read back right away for verification:

```fm
Let ( c = GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "zugferd-en16931" ) ; "zugferd-en16931" ; "" ; "factur-x.xml" ) ; GetAsText ( c ) & "|" & JSONGetElement ( GFM ( "EInvoice.Read" ; c ) ; "number" ) )
```

Result: `factur-x.xml|RE-2026-0001`

An XRechnung without a Leitweg-ID is not written:

```fm
JSONGetElement ( GFM ( "EInvoice.Create" ; JSONDeleteElement ( GFM ( "EInvoice.Template" ; "xrechnung-ubl" ) ; "buyerReference" ) ; "xrechnung-ubl" ) ; "gfmError.code" )
```

Result: `EINVOICE_INVALID`

#### Notes

With `checks` = `false`, an incomplete invoice is written as well. In that case, check it beforehand with `EInvoice.Check`. Anything a profile cannot hold is dropped when writing; ZUGFeRD MINIMUM, for example, contains no lines. `EInvoice.Check` with the format reports some of these cases as findings (`GFM-FX-…`), for example `priceVariants` outside EXTENDED (`GFM-FX-EXTENDED`).

#### Replaces

Building the invoice XML from text blocks in FileMaker scripts.

### EInvoice.Detect

```fm
EInvoice.Detect ( file )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Detects whether a file is an e-invoice, and in which format. For other files, the function does not report an error but `isInvoice` = `false` – suitable for the inbox and mail attachments.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Container, path or text | the file to check |

#### Return value

A JSON object. For an e-invoice:

| Key | Content |
|---|---|
| `isInvoice` | `true` |
| `container` | `pdf` or `xml` |
| `format` | Format as with `EInvoice.Read`, e.g. `xrechnung-cii`, `zugferd-en16931`, `zugferd1` |
| `profile` | readable name, e.g. `ZUGFeRD/Factur-X EN 16931 (COMFORT)` or `XRechnung (UBL)` |
| `syntax`, `specificationId` | Syntax and specification identifier (BT-24) |
| `number`, `issueDate`, `seller`, `currency` | Invoice number, invoice date, name of the seller, currency |
| `payable` | Amount payable as text, as stated in the invoice |
| `attachments` | Number of attachments |
| `invoiceFilename` | for a PDF: file name of the embedded XML |

For other files: `isInvoice` = `false`, `container` (`pdf`, `xml` or `other`), `reason` (explanation) and `code` (the error code that `EInvoice.Read` would report).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `file` is empty. |
| `INVALID_PARAMETER` | The container does not contain a file. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

#### Example

```fm
JSONGetElement ( GFM ( "EInvoice.Detect" ; GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "xrechnung-ubl" ) ; "xrechnung-ubl" ) ) ; "format" )
```

Result: `xrechnung-ubl`

```fm
JSONGetElement ( GFM ( "EInvoice.Detect" ; "Hello" ) ; "container" )
```

Result: `other`

### EInvoice.Explain

```fm
EInvoice.Explain ( { rule } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0–1

Explains a validation rule, a key of the model or a BT number – with a title and a hint on what to do.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `rule` (optional) | Text | a rule (e.g. `BR-DE-15`, `BR-CO-15`, `DE-R-002`), a key of the model (e.g. `lines[0].unit`, `seller.address.country`) or a BT or BG number (e.g. `BT-84`). Not case-sensitive. Empty: all rules and keys |

#### Return value

- Rule: `{"rule", "source", "title", "hint"}`; `source` names the set of rules, e.g. `XRechnung`.
- Key: `{"path", "bt", "label"}`, e.g. `BT-130` and the label.
- BT or BG number: an array of all keys with this number.
- empty: `{"rules": […], "keys": […]}`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | The rule or key is unknown; `detail.value` gives the input. |

#### Example

```fm
Let ( r = GFM ( "EInvoice.Explain" ; "br-de-15" ) ; JSONGetElement ( r ; "rule" ) & "|" & JSONGetElement ( r ; "source" ) )
```

Result: `BR-DE-15|XRechnung`

```fm
JSONGetElement ( GFM ( "EInvoice.Explain" ; "lines[3].unit" ) ; "bt" )
```

Result: `BT-130`

#### Notes

The texts are the same as in the findings of `EInvoice.Check`. With the empty query, you can build your own help or value list.

### EInvoice.Formats

```fm
EInvoice.Formats
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Lists the formats that `EInvoice.Create` can create.

#### Parameters

None

#### Return value

The format names as a list, one name per line (¶):

| Format | Content |
|---|---|
| `xrechnung-cii`, `xrechnung-ubl` | XRechnung in CII or UBL syntax |
| `peppol` | Peppol BIS Billing 3.0 (UBL) |
| `ubl`, `cii` | EN 16931 without national extension |
| `zugferd-minimum`, `zugferd-basic-wl`, `zugferd-basic`, `zugferd-en16931`, `zugferd-extended` | ZUGFeRD 2.x / Factur-X (up to ZUGFeRD 2.6 / Factur-X 1.10) in the profiles MINIMUM, BASIC WL, BASIC, EN 16931 and EXTENDED |
| `zugferd-xrechnung` | XRechnung in CII, like `xrechnung-cii` |
| `ebinterface` | ebInterface 6.1 |

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "EInvoice.Formats" )
```

Result (pattern): `(?s)xrechnung-cii.*zugferd-en16931`

#### Notes

Wherever a `format` is required, these spellings are also valid: `xrechnung` (= `xrechnung-cii`), `factur-x-…` instead of `zugferd-…`, `zugferd`, `zugferd-comfort` and `zugferd-en-16931` (= `zugferd-en16931`), `zugferd-basicwl`, `peppol-bis`, `peppol-bis3`, `ebinterface-6.1`. Case does not matter; `_` and spaces count as `-`.

### EInvoice.Map

```fm
EInvoice.Map ( mapping { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Builds the invoice model from the current record: from fields, calculations, fixed values and SQL queries described by a mapping (JSON). You set up the mapping once; after that, one call returns the model for any invoice.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `mapping` | JSON | the mapping, see below |
| `options` (optional) | JSON | `sources`: also return the origin of each value under `_sources` (default `true`). `keepEmpty`: keep empty values as `""` instead of omitting them (default `false`) |

**Structure of the mapping:**

| Key | Content |
|---|---|
| `format` | Format that is copied into the model (optional) |
| `fixed` | fixed values per model path, e.g. company data and codes |
| `fields` | model path → FileMaker expression: a field, a calculation or a custom function, evaluated in the context of the current record. Text constants in quotation marks (`"\"RE-9\""`) |
| `lists` | lists via SQL, e.g. the invoice lines: for each list `sql`, `params` (expressions for the `?` placeholders), `columns` (model path for each column; `""` = column only for the query, `"."` = the entry itself), `fixed` (fixed values for each entry) and `file` (another file) |

Write model paths with dots and indexes, e.g. `buyer.address.city` or `payment.accounts[0].iban`. `fields` and `fixed` may also be nested, the way `JSONSetElement` creates them.

#### Return value

The model as JSON. The evaluation order is `fixed`, `lists`, `fields`; a field can therefore complete a list entry. Values are taken over regardless of the file's locale: dates and timestamps as `YYYY-MM-DD`, numbers with a decimal point, containers as Base64 (under `….content` with `filename` and `mimeType`). Empty values are left out so that `EInvoice.Check` reports them as missing.

Under `_sources`, each model path lists the expression or SQL column the value came from. `EInvoice.Check` outputs it as `field` with every finding.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `mapping` is empty. |
| `EINVOICE_MAPPING` | A field is missing, a calculation contains an error, an SQL query fails or returns a different number of columns than `columns`, or a list lacks `sql` or `columns`. All problems are listed in `detail.problems` with `path`, `expression` and `message`. |
| `INVALID_PARAMETER` | `mapping` or `options` is not valid JSON, the mapping has an unknown key, `fixed`, `fields` or `lists` is not a JSON object, or a model path is invalid. |

#### Example

```fm
Let ( [ z = JSONSetElement ( "{}" ; [ "fields.number" ; "\"RE-9\"" ; JSONString ] ; [ "fields.issueDate" ; "Date ( 12 ; 10 ; 2026 )" ; JSONString ] ) ; m = GFM ( "EInvoice.Map" ; z ) ] ; JSONGetElement ( m ; "number" ) & "|" & JSONGetElement ( m ; "issueDate" ) & "|" & JSONGetElement ( m ; "_sources.issueDate" ) )
```

Result: `RE-9|2026-12-10|Date ( 12 ; 10 ; 2026 )`

A field that does not exist:

```fm
JSONGetElement ( GFM ( "EInvoice.Map" ; "{\"fields\":{\"number\":\"Gibts::Nicht\"}}" ) ; "gfmError.code" )
```

Result: `EINVOICE_MAPPING`

#### Notes

**Getting started:** `EInvoice.Template ( format ; "{\"mapping\":true}" )` returns a skeleton mapping with all keys of the template as text constants and an SQL template for the invoice lines. Replace the constants step by step with your fields, and adapt the table and field names in the SQL query to your solution.

**Context:** Fields and calculations are evaluated as in any calculation, in the context of the current record. Therefore, call the function on the layout and record of the invoice.

### EInvoice.PDF

```fm
EInvoice.PDF ( pdf ; invoice { ; format ; options ; resultName } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–5

Creates a ZUGFeRD/Factur-X or XRechnung PDF in one step: the PDF of the invoice and the model (or a finished CII XML) are turned into a PDF/A-3b with the invoice XML embedded.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | the PDF of the invoice, e.g. from “Save Records as PDF” |
| `invoice` | JSON, container, path or text | the model or a finished invoice XML in CII syntax |
| `format` (optional) | Text | for a model: the format of the XML, CII formats only (`zugferd-…`, `xrechnung-cii`, `zugferd-xrechnung`, `cii`). Default: `zugferd-en16931`. For a finished XML: sets the profile (`…minimum`, `…basic-wl`, `…basic`, `…extended`, `…xrechnung`); otherwise the profile from the XML applies |
| `options` (optional) | JSON | as with `EInvoice.Create` (`checks`, `pretty`, `specificationId`), plus `language`: language of the PDF, e.g. `de-DE` |
| `resultName` (optional) | Text | File name of the result. Default: the file name of the PDF, otherwise `rechnung.pdf` |

#### Return value

A container (PDF) with the PDF/A-3b. The XML is embedded as `factur-x.xml`, or as `xrechnung.xml` for XRechnung. `PDF.EInvoice` describes what changes in the PDF.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `pdf` or `invoice` is empty. |
| `PDF_NOT_A_PDF` | `pdf` is not a PDF. |
| `EINVOICE_UNSUPPORTED_FORMAT` | `format` is unknown or not a CII format (UBL, Peppol and ebInterface are not embedded). |
| `EINVOICE_INVALID` | The check before writing finds errors; `detail.problems` lists them. |
| `EINVOICE_UNKNOWN_PROFILE` | The finished XML is not a CII invoice, or its profile is unknown. |
| `XML_PARSE_ERROR` | The finished XML is not well-formed. |
| `PDF_FONTS_NOT_EMBEDDED` | Fonts of the PDF are not embedded; `detail.fonts` lists them. |
| `PDF_PDFA_NOT_POSSIBLE` | The PDF contains something that PDF/A prohibits and that cannot be fixed without redrawing; `detail.problems` lists it (since 0.15.1, see `PDF.CheckPDFA`). |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted. |
| `INVALID_PARAMETER` | `invoice` or `options` is not valid JSON, a container does not contain a file, or the profile forced via `format` does not match the ZUGFeRD version of the XML. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

#### Example

```fm
GFM ( "EInvoice.PDF" ; $printout ; $invoice ; "zugferd-en16931" ; "{\"language\":\"de-DE\"}" ; "RE-2026-0001.pdf" )
```

The result is a container `RE-2026-0001.pdf`. `EInvoice.Read` reads the model back from it; `PDF.Info` reports the value `3B` under `pdfa`.

#### Notes

With `format` = `xrechnung-cii`, an XRechnung in CII syntax is embedded as `xrechnung.xml`; `EInvoice.Create` creates the plain XML without a PDF. To supply your own color profile (ICC) for the PDF/A, use `PDF.EInvoice`: create the XML with `EInvoice.Create` and embed it with `PDF.EInvoice`.

#### Replaces

Together with `PDF.EInvoice`, the DynaPDF sequence for embedding the invoice in the PDF (`DynaPDF.New` to `DynaPDF.Release`).

### EInvoice.Read

```fm
EInvoice.Read ( invoice )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Reads an e-invoice – XML or PDF, in any format – and returns it as a model (JSON).

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | Container, path or text | the XML as text, or an XML or PDF file as a container or path |

#### Return value

The model as JSON, plus:

| Key | Content |
|---|---|
| `format` | detected format, e.g. `xrechnung-cii`, `xrechnung-ubl`, `peppol`, `zugferd-basic`, `zugferd-en16931`, `cii`, `ubl`, `ebinterface`; ZUGFeRD 1.0: `zugferd1` |
| `syntax` | `CII`, `CII-D14` (ZUGFeRD 1.0), `UBL-Invoice`, `UBL-CreditNote` or `ebInterface` |
| `specificationId`, `businessProcess` | Specification identifier (BT-24) and business process (BT-23) from the XML |

The function reads XRechnung (CII and UBL), ZUGFeRD 2.0 to 2.6 and Factur-X up to 1.10 in all profiles, ZUGFeRD 1.0, Peppol BIS Billing 3.0, UBL and CII invoices according to EN 16931, and ebInterface. From a PDF, the function reads the embedded invoice XML. Sub-lines are under `lines[].subLines`, attachments under `attachments` (content as Base64). If a line in EXTENDED has several prices, the one without a price type applies; the others are under `lines[].priceVariants`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `invoice` is empty. |
| `EINVOICE_PARSE_ERROR` | The XML is not well-formed. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a known e-invoice; `detail.root` and `detail.namespace` name the root element. |
| `EINVOICE_UNSUPPORTED_FORMAT` | The PDF does not contain an e-invoice. |
| `INVALID_PARAMETER` | The container does not contain a file. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

For PDF files, the errors from reading the PDF also apply, e.g. `PDF_PARSE_ERROR` or `PDF_ENCRYPTED`.

#### Example

Round trip: write the template as XRechnung UBL and read it back:

```fm
Let ( m = GFM ( "EInvoice.Read" ; GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "xrechnung-ubl" ) ; "xrechnung-ubl" ) ) ; JSONGetElement ( m ; "number" ) & "|" & JSONGetElement ( m ; "format" ) )
```

Result: `RE-2026-0001|xrechnung-ubl`

Amount payable of an incoming ZUGFeRD PDF:

```fm
JSONGetElement ( GFM ( "EInvoice.Read" ; $incoming ) ; "totals.payable" )
```

#### Notes

The values in the model are exactly as they appear in the invoice; nothing is calculated when reading. `EInvoice.Complete` adds missing totals. For the inbox, `EInvoice.Receive` is more convenient: it returns the model, summary, check and view in one call.

#### Replaces

Reading individual values with BaseElements `BE_XPath`, with separate paths for each format; here a single call covers all formats.

### EInvoice.Receive

```fm
EInvoice.Receive ( invoice { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Processes an incoming e-invoice in one call: model, summary for copying into fields, check, attachments, checksums, duplicate key and HTML view.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | Container, path or text | the e-invoice as XML or PDF |
| `options` (optional) | JSON | `view`: include the HTML view (default `true`). `content`: keep the content of the attachments in the model (default `false`). `xml`: include the invoice XML (default `false`). `language`: language of the view (`de` or `en`). `schema`: schema validation (default `true`) |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `format`, `profile`, `syntax`, `specificationId` | Format, readable profile name, syntax and specification identifier as with `EInvoice.Detect` |
| `container` | `pdf` or `xml` |
| `sha256`, `xmlSha256` | SHA-256 checksum of the file or of the invoice XML |
| `duplicateKey` | Duplicate key: seller (VAT ID, otherwise tax number, otherwise name; in upper case without spaces, `.`, `/`, `-`), invoice number and invoice date, separated by vertical bars (see example) |
| `summary` | Summary as texts: `number`, `typeCode`, `issueDate`, `dueDate`, `seller`, `sellerVatId`, `sellerTaxNumber`, `buyer`, `buyerReference`, `orderReference`, `currency`, `net`, `tax`, `gross`, `payable`, `paymentMeans`, `iban`, `remittanceInformation`; missing totals calculated |
| `check` | Check like `EInvoice.Check` without translating the input, with schema validation and the checked `format` |
| `attachments` | Attachments like `EInvoice.Attachments` |
| `invoice` | the model like `EInvoice.Read`, without the content of the attachments |
| `invoiceFilename` | for a PDF: file name of the embedded XML |
| `xml` | only with the option `xml`: the invoice XML |
| `html` | the view like `EInvoice.View` with validation findings |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `invoice` is empty. |
| `EINVOICE_PARSE_ERROR` | The file is neither XML nor PDF, or the XML cannot be read. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a known e-invoice. |
| `EINVOICE_UNSUPPORTED_FORMAT` | The PDF does not contain an e-invoice. |
| `INVALID_PARAMETER` | `options` is not valid JSON, or the container does not contain a file. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

For PDF files, the errors from reading the PDF also apply, e.g. `PDF_PARSE_ERROR` or `PDF_ENCRYPTED`.

#### Example

```fm
Let ( e = GFM ( "EInvoice.Receive" ; GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "xrechnung-cii" ) ; "xrechnung-cii" ) ) ; JSONGetElement ( e ; "check.schema" ) & "|" & JSONGetElement ( e ; "duplicateKey" ) )
```

Result: `cii|DE123456789|RE-2026-0001|2026-12-10`

In a script, you take over the values with `JSONGetElement ( $e ; "summary.payable" )` etc. and show the invoice in the web viewer with `"data:text/html," & JSONGetElement ( $e ; "html" )`.

#### Notes

**Duplicates:** `duplicateKey` does not depend on the format. The same invoice as PDF and as XML produces the same key; `sha256`, by contrast, only detects the same file.

**ZUGFeRD 1.0:** There are no separate validation rules for this older format. `EInvoice.Read` reads invoices in this format.

**ZUGFeRD 2.6:** The built-in schema (CII D16B) is older than ZUGFeRD 2.6. Anything that 2.6 allows and D16B does not recognize, such as a missing `ApplicableHeaderTradeDelivery`, gFM Core adjusts before the schema check. Each adjustment appears in `check.findings` as a finding of severity `info` with the rule `XSD`; it does not change `check.valid`.

### EInvoice.SwissQR

```fm
EInvoice.SwissQR ( invoice { ; options ; pdf } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Turns the invoice model (or an e-invoice that has been read) into a Swiss QR bill: the data for `SwissQR.Bill` and `Barcode.SwissQR`, or directly the payment part as PDF, SVG, texts or PNG.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | JSON, container, path or text | the model or an e-invoice as XML or PDF |
| `options` (optional) | JSON | see below |
| `pdf` (optional) | Container or path | only with `output` = `pdf`: the payment part is appended to this PDF |

**Options:**

| Key | Meaning |
|---|---|
| `iban` | Account of the creditor; default: the first account from Switzerland or Liechtenstein in `payment.accounts` |
| `reference` | Reference; default: the remittance information if it is a QR or RF reference. With a QR-IBAN, a QR reference is otherwise formed from the digits of the invoice number |
| `referenceBase` | Digits for the QR reference instead of the invoice number |
| `rf` | `true`: form an RF reference from the invoice number if there is no other reference |
| `message` | Message; default: the remittance information if it is not a reference; otherwise, if there is no reference either, “Invoice <number>” in the language set in `language` |
| `language` | Language for the message and the payment part: `de` (default), `fr`, `it`, `rm`, `en` |
| `debtor`, `amount`, `billInformation` | `false` omits the debtor, the amount or the billing information |
| `alternativeSchemes` | alternative schemes, as with `Barcode.SwissQR` |
| `normalize` | translate the input (default `true`) |
| `output` | empty: the data as JSON. `pdf`, `svg`, `json` (texts for your own layout), `payload` (content of the code) or `png`: as with `SwissQR.Bill`; its other options (e.g. `format`, `separator`, `filename`) apply as well |

#### Return value

Without `output`, the data of the QR bill as JSON, in the same form as for `Barcode.SwissQR` and `SwissQR.Bill`: the creditor is the seller (the name of the account holder, if given), the debtor is the buyer, the amount is the amount payable. House numbers are separated from the street. The billing information (syntax S1) is built from the number, date, UID (`CHE-…`), VAT rates, order or buyer reference, delivery date or period and payment terms; whatever does not fit into 140 characters is dropped from the end. What was derived is listed under `_notes`.

With `output`, the result as with `SwissQR.Bill`, e.g. a PDF container with the payment part.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | The invoice is a credit note (invoice type 381, 261 or 396), the currency is not CHF or EUR, there is no account from CH/LI, the amount payable is 0 or negative, a QR-IBAN requires a reference but the invoice number contains no digits, `invoice` or `options` is not valid JSON, or `output` is unknown. |
| `SEPA_INVALID` | With `output`: the data violates the rules of the QR bill; `detail.problems` lists them. |
| `MISSING_PARAMETER` | `invoice` is empty. |
| `PDF_NOT_A_PDF` | `pdf` is not a PDF. |

If `invoice` is an XML or PDF, the errors of `EInvoice.Read` also apply.

#### Example

Payment part as PDF for an invoice in CHF with a QR-IBAN:

```fm
GFM ( "EInvoice.SwissQR" ; $invoice ; "{\"iban\":\"CH4431999123000889012\",\"output\":\"pdf\"}" )
```

The result is a PDF container with the payment part and receipt; the QR reference is formed from the digits of the invoice number.

#### Notes

Check the data with `SwissQR.Check` before printing. Since version 2.4 of the Swiss Implementation Guidelines, QR-IBAN and QR reference are intended for CHF only; for invoices in EUR, use a regular IBAN.

### EInvoice.Template

```fm
EInvoice.Template ( { format ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0–2

Returns a complete model with sample values. With a format, the template passes `EInvoice.Check` for that format; it thus shows which information the format requires.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `format` (optional) | Text | Format, see `EInvoice.Formats`. Empty: a general model without `format` and without format-specific information |
| `options` (optional) | JSON | `optional`: include optional information as well (order number, delivery, cash discount …). `values`: `empty` clears all values; codes such as unit, currency and country remain. `help`: under `_help`, the BT number and label for each key. `mapping`: a skeleton for `EInvoice.Map` instead of the model |

#### Return value

The model as JSON with the sample values: invoice `RE-2026-0001` dated 2026-12-10 from Muster GmbH to Beispiel AG, one line “Beratung” (consulting) for 3 hours at EUR 95.50 with 19% VAT, payment by SEPA credit transfer to the IBAN `DE89370400440532013000`. Depending on the format, mandatory information is added, for XRechnung e.g. the Leitweg-ID `04011000-1234512345-06`, electronic addresses and a contact for the seller.

With `mapping` = `true`: a mapping with `format`, `fields` (every key of the template with the sample value as a FileMaker text constant), `lists.lines` (SQL template for the invoice lines with placeholders for the table and fields) and `_help`.

#### Errors

| Code | When |
|---|---|
| `EINVOICE_UNSUPPORTED_FORMAT` | `format` is unknown. |
| `INVALID_PARAMETER` | `options` is not valid JSON. |

#### Example

```fm
JSONGetElement ( GFM ( "EInvoice.Template" ; "peppol" ) ; "number" ) & "|" & JSONGetElement ( GFM ( "EInvoice.Template" ; "xrechnung-cii" ; "{\"mapping\":true}" ) ; "lists.lines.params[0]" )
```

Result: `RE-2026-0001|Rechnungen::ID`

Label of a key:

```fm
JSONGetElement ( GFM ( "EInvoice.Template" ; "xrechnung" ; "{\"values\":\"empty\",\"help\":true}" ) ; "_help.number" )
```

Result: `BT-1 Rechnungsnummer`

#### Notes

The template is useful for trying things out: you can call `EInvoice.Create`, `EInvoice.PDF` and `EInvoice.View` with it without any data of your own. The sample values are fictitious.

### EInvoice.View

```fm
EInvoice.View ( invoice { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Creates a readable HTML view of an e-invoice for the web viewer and for printing – for example for a pure XML invoice without a PDF.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `invoice` | JSON, container, path or text | the model or an e-invoice as XML or PDF |
| `options` (optional) | JSON | `language`: `de` (default) or `en`. `title`: page title (default: invoice type and number). `check`: show validation findings at the top of the page (default `false`). `format`: format for this check. `normalize`: translate the input (default `true` for a model, `false` for XML and PDF). `images`: show image attachments (PNG, JPEG, GIF) as previews (default `true`) |

#### Return value

A self-contained HTML page as text with seller and buyer, invoice details, invoice lines (sub-lines indented), totals, payment details and attachments. The page contains no scripts and loads nothing from outside; a Content-Security-Policy forbids everything except embedded styles and images.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `invoice` is empty. |
| `INVALID_PARAMETER` | `invoice` or `options` is not valid JSON, or the container does not contain a file. |
| `EINVOICE_PARSE_ERROR` | The XML cannot be read. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a known e-invoice. |
| `EINVOICE_UNSUPPORTED_FORMAT` | A PDF does not contain an e-invoice. |
| `FILE_NOT_FOUND` | A FileMaker path does not point to a file. |

#### Example

```fm
GFM ( "EInvoice.View" ; GFM ( "EInvoice.Template" ; "xrechnung-cii" ) )
```

Result (pattern): `(?s)^<!DOCTYPE html>.*Content-Security-Policy.*RE-2026-0001`

Show in the web viewer, with validation findings:

```fm
"data:text/html," & GFM ( "EInvoice.View" ; $incoming ; "{\"check\":true}" )
```

#### Notes

The function shows incoming invoices (XML, PDF) exactly as they were sent; missing totals are calculated for display. `EInvoice.Receive` returns the same view with validation findings under `html`.

## File module

Check, create, list, read, write, rename and delete files and folders from within a calculation. The functions are meant for places where no script step fits – for example in `Let`, in a condition or in a calculation that is supposed to return a value. They run in FileMaker Pro and on FileMaker Server. On the server, all paths refer to the server machine, and the permissions under which FileMaker Server runs apply.

**Paths.** Every path parameter understands two notations:

- **Native paths** of the operating system, e.g. `/Users/erika/Documents/Rechnung 1.pdf` (macOS, Linux) or `C:\Daten\Rechnung 1.pdf` (Windows). They are used unchanged.
- **FileMaker paths** with a prefix, e.g. `filemac:/Macintosh HD/Users/erika/Documents/Rechnung 1.pdf` or `filewin:/C:/Daten/Rechnung 1.pdf` (also `file:`, `filelinux:`, `image:` and `movie:`), as well as the paths without a prefix returned by `Get ( DesktopPath )`, `Get ( DocumentsPath )` or `Get ( TemporaryPath )`. gFM Core converts them into native paths with the FileMaker function `ConvertFromFileMakerPath`. On the Mac, a path without a prefix counts as a FileMaker path if it begins with the name of a volume (`/Macintosh HD/…`); on Windows, if it begins with a drive (`/C:/…`).

Always specify complete paths. A relative path refers to the working directory of the FileMaker process, not to the folder of the file.

**Return value and errors.** Functions that only perform an action (create, delete, rename, write, set permissions) return empty text on success. If a call fails, an error JSON appears instead of the result (see “Error codes”). In it, `detail.path` names the affected path; for operating system errors, the system's message is in `detail.system`.

**File names with accented characters.** macOS often returns names in decomposed Unicode form (NFD). `File.List` returns them in composed form (NFC), the way FileMaker compares text. On Windows and Linux, names stay byte for byte as they are in the file system.

### File.CreateFolder

```fm
File.CreateFolder ( path { ; recursive } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Creates a folder. By default, missing parent folders are created as well. If the folder already exists, that is not an error.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | the folder to create |
| `recursive` (optional) | 1/0 | 1 (default): also create missing intermediate folders; 0: create only the last folder – the parent folder must then already exist |

#### Return value

Empty text, even if the folder already existed.

#### Errors

| Code | When |
|---|---|
| `NOT_A_DIRECTORY` | There is a file at the path (or at part of it). |
| `FILE_NOT_FOUND` | With `recursive` = 0: the parent folder is missing. |
| `ACCESS_DENIED` | Writing to the parent folder is not permitted. |
| `IO_ERROR` | Other file system error; `detail.system` names it. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Create an export folder for each year and month:

```fm
GFM ( "File.CreateFolder" ; Get ( DocumentsPath ) & "Export/2026/12" )
```

The folders `Export`, `2026` and `12` are created in the Documents folder if they do not exist yet. The result is empty.

#### Replaces

MBS `Files.CreateDirectory` and BaseElements `BE_FolderCreate`.

### File.Delete

```fm
File.Delete ( path { ; recursive } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Deletes a file, a symbolic link or an empty folder. With `recursive` = 1, the function also deletes a folder including its contents.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | file, link or folder; a trailing slash is ignored |
| `recursive` (optional) | 1/0 | 0 (default): delete a folder only if it is empty; 1: delete a folder with all its contents |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `FILE_NOT_FOUND` | There is nothing at the path. |
| `FOLDER_NOT_EMPTY` | The folder is not empty and `recursive` is 0. |
| `ACCESS_DENIED` | The operating system refuses the deletion – or the folder is blocked for recursive deletion (see “Notes”). |
| `IO_ERROR` | Other file system error. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Delete a temporary file:

```fm
GFM ( "File.Delete" ; Get ( TemporaryPath ) & "entwurf.pdf" )
```

Delete a working folder with its contents:

```fm
GFM ( "File.Delete" ; Get ( TemporaryPath ) & "Arbeitsordner" ; 1 )
```

#### Notes

**Permanent:** The function deletes immediately, without using the trash.

**Links:** A symbolic link itself is deleted. Its target remains untouched, even with `recursive` = 1.

**Protection for recursive deletion:** With `recursive` = 1, the function rejects paths with fewer than two levels, i.e. drive roots and folders such as `/Users` or `C:\Daten`, as well as the user folder itself (`HOME` or `USERPROFILE`). This does not replace your own checks. Assemble paths for recursive deletion carefully: if one part is empty, the path can easily point to a parent folder.

#### Replaces

MBS `Files.Delete` and BaseElements `BE_FileDelete`. MBS deletes folders including their contents; here, that corresponds to `recursive` = 1.

### File.Exists

```fm
File.Exists ( path { ; type } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Checks whether there is a file or folder at a path.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | the path to check |
| `type` (optional) | Text | `any` (default): file or folder; `file`: only a file counts; `folder`: only a folder counts |

#### Return value

1 if the entry exists with the requested type, otherwise 0.

Symbolic links are followed: a link to a file counts as a file, a broken link as not existing. If access to a parent folder is denied, the result is also 0.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `type` is not `any`, `file` or `folder`. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

```fm
If ( GFM ( "File.Exists" ; $path ; "file" ) = 1 ; "exists" ; "missing" )
```

`Get ( FilePath )` is a FileMaker path with a prefix and can be passed directly. For a locally opened file, the result is 1:

```fm
GFM ( "File.Exists" ; Get ( FilePath ) ; "file" )
```

#### Notes

In conditions, compare the result with `= 1`. An error JSON contains digits and would otherwise count as true.

#### Replaces

MBS `Files.FileExists` and `Files.DirectoryExists` (here with `type` = `folder`), BaseElements `BE_FileExists`.

### File.List

```fm
File.List ( folder { ; format ; hidden ; type } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–4

Lists the contents of a folder as JSON or as a list of names. Subfolders are not searched.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `folder` | Path | the folder |
| `format` (optional) | Text | `json` (default): JSON array with name, type and size; `lines`: only the names, one per line |
| `hidden` (optional) | 1/0 | 1: also entries whose name begins with a dot; default 0 |
| `type` (optional) | Text | `all` (default): everything; `file`: files only; `folder`: folders only |

#### Return value

With `format` = `json`, a JSON array with one object per entry:

| Key | Content |
|---|---|
| `name` | Name of the entry without path |
| `type` | `file`, `folder` or `other` (e.g. a broken link) |
| `size` | Size in bytes; 0 for folders |

A folder with two files and one subfolder, for example, results in:

```json
[{"name":"Grüße.txt","type":"file","size":0},{"name":"Rechnung 1.pdf","type":"file","size":3},{"name":"Unterordner","type":"folder","size":0}]
```

With `format` = `lines`, the names separated by ¶. An empty folder results in `[]` or empty text, respectively.

The entries are sorted by the character codes of their names: upper case before lower case, letters with umlauts after z.

#### Errors

| Code | When |
|---|---|
| `FILE_NOT_FOUND` | The folder does not exist. |
| `NOT_A_DIRECTORY` | The path points to a file. |
| `ACCESS_DENIED` | Reading the folder is not permitted. |
| `INVALID_PARAMETER` | `format` or `type` has an unknown value. |
| `IO_ERROR` | Other file system error. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Only the file names of a folder, one per line:

```fm
GFM ( "File.List" ; Get ( DocumentsPath ) & "Export" ; "lines" ; 0 ; "file" )
```

Get the name of the first entry from the JSON:

```fm
JSONGetElement ( GFM ( "File.List" ; $folder ) ; "[0].name" )
```

#### Notes

Only a name that begins with a dot counts as hidden. The Windows file attribute “Hidden” is not evaluated.

#### Replaces

MBS `Files.List`: filter 1 corresponds to `type` = `file`, filter 2 to `type` = `folder`. gFM Core sorts by name and omits hidden entries unless `hidden` is 1.

### File.Read

```fm
File.Read ( path { ; format ; filename } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Reads a file as text, as Base64 or hex, or as a container. Files up to 1 GB are read.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | the file |
| `format` (optional) | Text | `text` (default): content as UTF-8 text; `base64`: content Base64-encoded; `hex`: content as hex text in lower case; `container`: the file as a container |
| `filename` (optional) | Text | only with `container`: name of the file in the container; the default is the file name from `path` |

#### Return value

With `text`, `base64` and `hex`, a text; with `container`, a container with the file.

With `text`, invalid UTF-8 sequences are replaced by the replacement character U+FFFD. Line endings stay as they are in the file; a byte order mark at the beginning is retained. The container holds the file unchanged as a file, even for images.

#### Errors

| Code | When |
|---|---|
| `FILE_NOT_FOUND` | The file does not exist. |
| `INVALID_PARAMETER` | The path points to a folder, the file is larger than 1 GB, or `format` is unknown. |
| `ACCESS_DENIED` | Reading the file is not permitted. |
| `IO_ERROR` | Read error. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Read a text file:

```fm
GFM ( "File.Read" ; Get ( DocumentsPath ) & "vorlage.txt" )
```

Get a PDF as a container with a file name of your choice, e.g. for a container field:

```fm
GFM ( "File.Read" ; "/Users/erika/Documents/Rechnung 1.pdf" ; "container" ; "RE-2026-0001.pdf" )
```

#### Notes

For files in other character sets (e.g. Windows-1252), read the file with `container` and convert it with the FileMaker function `TextDecode`.

#### Replaces

MBS `Files.ReadFile` (with `container`) and MBS `Container.ReadFile`.

### File.Rename

```fm
File.Rename ( path ; newName )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Gives a file or folder a new name in the same folder. The function is not intended for moving items to another folder.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | file or folder |
| `newName` | Text | the new name, e.g. `Rechnung 1 alt.pdf`; a complete path also works if it points to the same folder |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `FILE_NOT_FOUND` | There is nothing at `path`. |
| `FILE_EXISTS` | An entry already exists under the new name; it is not replaced. |
| `INVALID_PARAMETER` | `newName` is `.` or `..`, or a path into another folder. |
| `ACCESS_DENIED` | The operating system refuses the renaming. |
| `IO_ERROR` | Other file system error. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

```fm
GFM ( "File.Rename" ; Get ( TemporaryPath ) & "export.csv" ; "export-2026-12.csv" )
```

#### Notes

Changing only upper and lower case (`rechnung.pdf` → `Rechnung.pdf`) also works on file systems that do not distinguish between them. A symbolic link itself is renamed, not its target.

#### Replaces

MBS `Files.RenameFile`.

### File.SetPermissions

```fm
File.SetPermissions ( path ; mode )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Sets the Unix access permissions of a file or folder, like `chmod` with an octal number.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | file or folder |
| `mode` | Text | permissions as an octal number with at most four digits from 0 to 7, e.g. `600`, `755` or `0644` |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `mode` is not an octal number, has more than four digits or sets special permissions (setuid, setgid, sticky – i.e. more than `777`). |
| `FILE_NOT_FOUND` | The path does not exist. |
| `ACCESS_DENIED` | The operating system refuses the change, e.g. because the file belongs to another user. |
| `IO_ERROR` | Other file system error. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Make a file readable and writable only for your own user:

```fm
GFM ( "File.SetPermissions" ; Get ( DocumentsPath ) & "zugang.json" ; "600" )
```

#### Notes

The function is available only on macOS and Linux; Windows has no Unix permissions. It is best to specify `mode` as text in quotation marks. For a symbolic link, the permissions of its target change.

#### Replaces

MBS `Files.SetPosixPermissions`.

### File.Size

```fm
File.Size ( path )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Returns the size of a file in bytes.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | the file; a symbolic link is followed |

#### Return value

The size as a number.

#### Errors

| Code | When |
|---|---|
| `FILE_NOT_FOUND` | The file does not exist. |
| `INVALID_PARAMETER` | The path does not point to a file but, for example, to a folder. |
| `IO_ERROR` | The size cannot be read; `detail.system` gives the reason. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

```fm
GFM ( "File.Size" ; Get ( DocumentsPath ) & "Rechnung 1.pdf" )
```

#### Replaces

MBS `Files.FileSize`.

### File.Write

```fm
File.Write ( path ; data { ; encoding } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Writes the content of a container or a text to a file. An existing file is replaced; the function does not create folders.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | the target file |
| `data` | Container or text | Container: the file in it is written unchanged (for images, the original data, e.g. PNG or JPEG). Text: converted into bytes according to `encoding` |
| `encoding` (optional) | Text | for text only: `utf8` (default): UTF-8 without byte order mark; `base64`: the text is Base64, the decoded bytes are written; `hex`: the text is hex; spaces and line breaks in it are skipped |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | The container is empty or contains no file data, `encoding` is unknown, the Base64 or hex is invalid, or the path points to a folder. |
| `FILE_NOT_FOUND` | The target folder is missing. |
| `ACCESS_DENIED` | Writing the file is not permitted. |
| `IO_ERROR` | Write error, e.g. because the disk is full. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Save a text as a UTF-8 file:

```fm
GFM ( "File.Write" ; Get ( TemporaryPath ) & "gruss.txt" ; "Greetings from FileMaker" )
```

Save the content of a container (here in the variable `$pdf`) as a file:

```fm
GFM ( "File.Write" ; Get ( DocumentsPath ) & "Rechnung 1.pdf" ; $pdf )
```

#### Notes

**Line endings:** In FileMaker text, the paragraph end (¶) is character 13 (CR), and with `utf8` that is also what ends up in the file. For line endings with LF, replace it beforehand: `Substitute ( text ; ¶ ; Char ( 10 ) )`.

**Other character sets:** Use the FileMaker function `TextEncode` to create a container, e.g. `TextEncode ( text ; "windows-1252" ; 4 )` for Windows-1252 with CR LF, and pass it as `data`.

#### Replaces

MBS `Files.WriteFile`. The order of the parameters is swapped: in gFM Core, the path comes first.

## Hash module

Checksums of files. `Hash.File` calculates the SHA-256 of a file directly on disk without loading it into FileMaker – even for large files. This lets you check whether a file is unchanged, for example after a download or before starting a program (see `Process.Start`, option `sha256`).

Paths can be native paths or FileMaker paths, as described in the File module.

### Hash.File

```fm
Hash.File ( path { ; algorithm } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Calculates the SHA-256 checksum of a file.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `path` | Path | the file |
| `algorithm` (optional) | Text | `SHA256` (default; `SHA-256` and lower case also work). There are no other algorithms. |

#### Return value

The checksum as hex text with 64 characters in lower case. For a file with the content `abc`, it is `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad`.

#### Errors

| Code | When |
|---|---|
| `HASH_UNSUPPORTED` | `algorithm` is not SHA256. |
| `FILE_NOT_FOUND` | There is no file at the path (also if it points to a folder). |
| `ACCESS_DENIED` | Reading the file is not permitted. |
| `IO_ERROR` | Read error. |
| `PATH_INVALID` | The FileMaker path cannot be converted. |

#### Example

Check whether a file has the expected checksum:

```fm
GFM ( "Hash.File" ; Get ( DocumentsPath ) & "update.zip" ) = $expected
```

#### Notes

For containers and text that are already in FileMaker, you do not need the plug-in: `HexEncode ( CryptDigest ( value ; "SHA256" ) )` also calculates SHA-256, but returns the hex digits in upper case. For a comparison with `Exact`, convert both sides to lower case with `Lower`.

#### Replaces

MBS `Hash.DigestFile ( "SHA256" ; path ; "Hex" )`. gFM Core returns the hex digits in lower case.

## IBAN module

Check IBANs, convert them to paper or electronic format, and create them from bank code and account number. The length and structure for each country are checked against the SWIFT IBAN Registry, and the check digits according to ISO 13616 (modulo 97). Everything runs locally, without network access.

For German IBANs, `IBAN.Check` also returns the name, city and BIC of the bank if the Deutsche Bundesbank's bank code file is in the gFM Core settings folder (see “Bank code file” below). `Payment.Validate` checks BIC, creditor identifier and other identifiers.

### IBAN.Check

```fm
IBAN.Check ( iban { ; output } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Checks an IBAN and returns – depending on `output` – all details as JSON, only 1/0, or the IBAN in a particular format.

Spaces, hyphens, a leading “IBAN” and lower case are allowed: `iban de89-3704 0044 0532 0130 00` is recognized just like `DE89370400440532013000`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `iban` | Text | the IBAN to check |
| `output` (optional) | Text | `json` (default): all details as JSON; `valid`: 1 or 0; `formatted`: paper format in groups of four; `electronic`: without spaces. The German words `gültig`, `papier` and `elektronisch` also work. |

#### Return value

With `output` = `json`, a JSON object:

| Key | Content |
|---|---|
| `valid` | `true` if the IBAN is valid |
| `error` | empty or the reason: `EMPTY` (empty), `CHARACTERS` (invalid characters), `COUNTRY_UNKNOWN` (country without IBAN), `LENGTH` (wrong length), `FORMAT` (structure does not match the country), `CHECKSUM` (wrong check digits) |
| `iban` | electronic format |
| `formatted` | paper format in groups of four |
| `country`, `checkDigits`, `bban` | country code, check digits, national part |
| `bankCode`, `branchCode`, `account` | bank code, branch number and account, as far as known for the country |
| `expectedLength` | length according to the registry; 0 if the country is unknown |
| `sepa` | `true` if the country belongs to the SEPA area |
| `bank` | only for valid German IBANs with the bank code file: `name`, `shortName`, `postcode`, `city`, `bic`, `deleted` (bank code deleted) and `successor` (successor bank code) |

With `valid`, the number 1 or 0. With `formatted` or `electronic`, the IBAN as text; for an invalid IBAN, the result is empty.

An invalid IBAN is **not an error** in terms of the error codes: the function reports it via `valid` and `error`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `output` is none of the values listed. |

#### Example

Standardize the format, for example when saving a bank account:

```fm
GFM ( "IBAN.Check" ; "de89370400440532013000" ; "formatted" )
```

Result: `DE89 3704 0044 0532 0130 00`

Only check, and show the reason in case of an error:

```fm
GFM ( "IBAN.Check" ; "DE89370400440532013001" ; "valid" ) & "|" & JSONGetElement ( GFM ( "IBAN.Check" ; "DE89370400440532013001" ) ; "error" )
```

Result: `0|CHECKSUM`

Bank for the IBAN (only with the bank code file):

```fm
JSONGetElement ( GFM ( "IBAN.Check" ; "DE89370400440532013000" ) ; "bank.bic" )
```

Result: `COBADEFFXXX`

#### Notes

**Bank code file:** The Bundesbank publishes the file quarterly. Download the text version (fixed record format) and place it as `bankleitzahlen.txt` (or `blz.txt`) in the gFM Core settings folder (macOS: `~/Library/Application Support/gFM Core`, Windows: `%LOCALAPPDATA%\gFM Core`, Linux: `~/.config/gfm-core`). gFM Core reads the file on the first call and again whenever it changes. Without the file, the check works the same way; only the `bank` part is missing.

**Deleted bank codes:** If `bank.deleted` equals 1, the bank code no longer exists; `bank.successor` gives its successor. For direct debits, you should then ask the customer for the new IBAN.

### IBAN.Create

```fm
IBAN.Create ( country ; bankCode ; account )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 3

Creates an IBAN from country, bank code and account number, and checks the result.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `country` | Text | country code according to ISO 3166, e.g. `DE` |
| `bankCode` | Text | bank code or bank identifier; spaces and separators are removed |
| `account` | Text | account number |

For Germany (bank code 8 digits, account 10 digits), Austria (5 and 11) and Switzerland and Liechtenstein (5 and 12), the bank code and account are padded with leading zeros. For other countries, both are joined unchanged; in that case, specify them in full length.

#### Return value

The IBAN in electronic format (without spaces). For the paper format, pass the result to `IBAN.Check` with `formatted`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `country` or `account` is missing. |
| `INVALID_PARAMETER` | The details do not produce a valid IBAN (unknown country, wrong length, invalid structure); `detail.error` gives the reason as with `IBAN.Check`. |

#### Example

```fm
GFM ( "IBAN.Create" ; "DE" ; "37040044" ; "532013000" )
```

Result: `DE89370400440532013000`

#### Notes

A mathematically correct IBAN does not prove that the account exists. Some German banks create IBANs according to their own rules (for example for sub-accounts); for payments, therefore, use the IBAN provided by the account holder.

## Image module

Edit images in containers: query size and resolution, scale, rotate, overlay, convert to PNG or JPEG, and save as a file.

The functions are stateless: container in, container out. There are no image numbers, nothing to open and nothing to release. Images are read with the operating system's imaging libraries (macOS: ImageIO, Windows: Windows Imaging Component); the functions are therefore available only on macOS and Windows, including on FileMaker Server.

**Parameter `image`:** a container with an image. A container can hold several representations (data streams). gFM Core takes the main representation, otherwise the first one present in the order PNG, TIFF, HEIC, BMP, GIF, JPEG, embedded file, PDF. Any format the operating system can open is readable.

**Result:** Edited images are returned as PNG containers, with transparency and with the resolution (dpi) of the source image. The file name is that of the source image with the extension `.png`, or `image.png` if there is no name; every function has an optional parameter `filename` for this. Images may be at most 32,767 pixels wide and high.

The FileMaker functions `GetWidth` and `GetHeight` also return the width and height of a container.

### Image.Composite

```fm
Image.Composite ( image ; overlay { ; gravity ; operator ; filename } )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 2–5

Places one image over another, e.g. a logo or a stamp on a photo. Transparent areas of the upper image let the lower one show through.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container | the lower image; it determines the size of the result |
| `overlay` | Container | the upper image |
| `gravity` (optional) | Number or text | Position of the upper image: 1 or `NorthWest` (top left, default), 2 `North`, 3 `NorthEast`, 4 `West`, 5 `Center`, 6 `East`, 7 `SouthWest`, 8 `South`, 9 `SouthEast`. Names also work with the suffix `Gravity` (e.g. `CenterGravity`) and are not case-sensitive. 0 (`Forget`) and 10 (`Static`) mean top left. |
| `operator` (optional) | Number or text | Composite mode; only 1 or `Over` (default) |
| `filename` (optional) | Text | File name of the result. Default: name of `image` with the extension `.png` |

#### Return value

An image container (PNG) in the size of `image`, with its resolution. Any part of the upper image that extends beyond the edge is cut off.

#### Errors

| Code | When |
|---|---|
| `IMAGE_NOT_AN_IMAGE` | `image` or `overlay` is not a container, is empty or does not contain an image. |
| `IMAGE_DECODE_ERROR` | An image cannot be read. |
| `IMAGE_TOO_LARGE` | An image is wider or higher than 32,767 pixels. |
| `INVALID_PARAMETER` | `gravity` is unknown or not between 0 and 10, or `operator` is not `Over`. |

#### Example

Place a logo at the bottom right of a photo:

```fm
GFM ( "Image.Composite" ; $photo ; $logo ; "SouthEast" ; "" ; "foto-mit-logo.png" )
```

The result is a PNG container `foto-mit-logo.png` in the size of the photo.

#### Replaces

MBS `GMImage.Composite` with the operator Over. MBS returned an image number or “OK”; gFM Core returns the finished image as a container.

### Image.Convert

```fm
Image.Convert ( image ; format { ; filename ; quality } )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 2–4

Converts an image to PNG or JPEG.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container | the image |
| `format` | Text | `png` or `jpeg` (also `jpg`); not case-sensitive |
| `filename` (optional) | Text | File name of the result. Default: name of the image with the extension `.png` or `.jpg` |
| `quality` (optional) | Number | JPEG quality 0 to 100. Default: 90. No effect for PNG |

#### Return value

An image container in the requested format. If the main representation of the image is already in this format, its bytes remain unchanged; only the file name may change. For JPEG, transparent areas are placed on white.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `format` is empty. |
| `INVALID_PARAMETER` | `format` is not `png` or `jpeg`. |
| `IMAGE_NOT_AN_IMAGE` | `image` is not a container, is empty or does not contain an image. |
| `IMAGE_DECODE_ERROR` | The image cannot be read. |
| `IMAGE_ENCODE_ERROR` | The image cannot be written in the target format. |
| `IMAGE_TOO_LARGE` | The image is wider or higher than 32,767 pixels. |

#### Example

A photo as JPEG with quality 80 for sending:

```fm
GFM ( "Image.Convert" ; $photo ; "jpeg" ; "" ; 80 )
```

The result is a JPEG container with the name of the photo and the extension `.jpg`.

#### Replaces

MBS `GMImage.WriteToPNGContainer` (with `format` = `png`). `GMImage.NewFromContainer`, `GMImage.SetType` and `GMImage.Destroy` are no longer needed.

### Image.Info

```fm
Image.Info ( image )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 1

Returns the width, height, resolution and representations of an image container as JSON.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container | the image |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `width`, `height` | Width and height in pixels |
| `dpiX`, `dpiY` | Resolution in dpi, rounded; 72 if the image does not specify one |
| `alpha` | `true` if the image has transparent or semi-transparent pixels |
| `stream` | Type of the representation that was read, e.g. `PNGf`, `JPEG`, `TIFF`, `FILE` |
| `filename` | File name in the container |
| `streams` | all representations in the container (array of the four-character types) |

#### Errors

| Code | When |
|---|---|
| `IMAGE_NOT_AN_IMAGE` | `image` is not a container, is empty or does not contain an image. |
| `IMAGE_DECODE_ERROR` | The image cannot be read. |
| `IMAGE_TOO_LARGE` | The image is wider or higher than 32,767 pixels. |

#### Example

Check the resolution of a scan:

```fm
JSONGetElement ( GFM ( "Image.Info" ; $scan ) ; "dpiX" )
```

#### Notes

The four-character types in `stream` and `streams` are the identifiers FileMaker uses for the representations of a container. They also serve as `format` in `Image.Save`.

### Image.Rotate

```fm
Image.Rotate ( image ; degrees { ; filename } )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 2–3

Rotates an image clockwise by a multiple of 90 degrees.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container | the image |
| `degrees` | Number | Angle of rotation: 90, 180, 270 or another multiple of 90. Positive is clockwise, negative counterclockwise (-90 equals 270). 0 and 360 leave the image unchanged. |
| `filename` (optional) | Text | File name of the result. Default: name of the image with the extension `.png` |

#### Return value

An image container (PNG) with the resolution of the source image. At 90 and 270 degrees, width and height are swapped.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `degrees` is not a multiple of 90. |
| `IMAGE_NOT_AN_IMAGE` | `image` is not a container, is empty or does not contain an image. |
| `IMAGE_DECODE_ERROR` | The image cannot be read. |
| `IMAGE_TOO_LARGE` | The image is wider or higher than 32,767 pixels. |

#### Example

Straighten a document that was photographed sideways:

```fm
GFM ( "Image.Rotate" ; $photo ; -90 )
```

#### Replaces

MBS `GMImage.Rotate`. MBS returned an image number or “OK”; gFM Core returns the rotated image as a container.

### Image.Save

```fm
Image.Save ( image ; path { ; format ; quality } )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 2–4

Writes the image of a container to a file, converted to PNG or JPEG if desired.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container | the image |
| `path` | Path | target file as a FileMaker path or native path; an existing file is overwritten |
| `format` (optional) | Text | `png` or `jpeg` (also `jpg`, `PNGf`, `JPEG`): write this representation, converted if necessary. Another four-character type such as `TIFF`, `GIFf`, `PDF ` or `FILE`: write exactly this representation unchanged. Empty: format according to the file extension (`.png`, `.jpg`, `.jpeg`); for other extensions, the image unchanged |
| `quality` (optional) | Number | JPEG quality 0 to 100 when converting. Default: 90 |

#### Return value

Empty on success.

If the requested representation is present in the container, the function writes its bytes unchanged. If it is missing, the function converts the image for `png` and `jpeg`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `path` is empty. |
| `INVALID_PARAMETER` | The container does not contain the requested representation, and it cannot be converted (anything except PNG and JPEG). |
| `PATH_INVALID` | A FileMaker path cannot be converted into a system path. |
| `IO_ERROR` | The file cannot be created or written, e.g. because the folder is missing or there is no write permission. `detail.path` gives the path. |
| `IMAGE_NOT_AN_IMAGE` | `image` is not a container or is empty, or a conversion is needed and the container does not contain an image. |
| `IMAGE_DECODE_ERROR` | The image cannot be read for conversion. |
| `IMAGE_ENCODE_ERROR` | The image cannot be written in the target format. |

#### Example

```fm
GFM ( "Image.Save" ; $photo ; Get ( TemporaryPath ) & "foto.jpg" )
```

The extension `.jpg` determines the format: if the photo is available as JPEG, it is written unchanged; otherwise it is converted with quality 90.

#### Replaces

MBS `Container.Export` with `GFM ( "Image.Save" ; image ; path ; format )`. An existing representation is written byte for byte. If it is missing, gFM Core converts for PNG and JPEG; in this case, MBS wrote nothing.

### Image.Scale

```fm
Image.Scale ( image ; geometry { ; filename } )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 2–3

Changes the size of an image. The size is specified as a geometry as in GraphicsMagick, e.g. `50%` or `120x80`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container | the image |
| `geometry` | Text | target size, see table |
| `filename` (optional) | Text | File name of the result. Default: name of the image with the extension `.png` |

**Geometry:**

| Specification | Effect (example with an image of 200 × 100 pixels) |
|---|---|
| `50%` | both sides as a percentage: 100 × 50. Decimal comma allowed (`33,3%`); width and height separately with `50%x25%`: 100 × 25 |
| `120` or `120x` | width, height in proportion: 120 × 60 |
| `x50` | height, width in proportion: 100 × 50 |
| `120x80` | largest size that fits into 120 × 80, aspect ratio preserved: 120 × 60 |
| `120x80!` | exactly this size, aspect ratio changes: 120 × 80 |
| `120x80^` | smallest size that completely covers 120 × 80: 160 × 80 |
| `400x400>` | only shrink if the image is larger: stays 200 × 100 |
| `100x100>` | only shrink: 100 × 50 |
| `400x400<` | only enlarge if the image is smaller: 400 × 200 |

Spaces are ignored; the result is at least 1 × 1 pixel.

#### Return value

An image container (PNG) in the new size, with the resolution (dpi) of the source image. When shrinking, each target pixel is averaged from the area of the source pixels.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `geometry` is empty. |
| `INVALID_PARAMETER` | `geometry` cannot be read, contains neither width nor height, or uses the unsupported area specification `@`. `detail.geometry` gives the specification. |
| `IMAGE_TOO_LARGE` | The target size would be wider or higher than 32,767 pixels. |
| `IMAGE_NOT_AN_IMAGE` | `image` is not a container, is empty or does not contain an image. |
| `IMAGE_DECODE_ERROR` | The image cannot be read. |

#### Example

Thumbnail with a maximum edge length of 300 pixels; smaller images remain unchanged:

```fm
GFM ( "Image.Scale" ; $photo ; "300x300>" ; "vorschau.png" )
```

#### Replaces

MBS `GMImage.Scale` with the same geometry. MBS returned an image number or “OK”; gFM Core returns the scaled image as a container.

## License module

Licenses for your own FileMaker solutions through the Schall-AI-Lizenzserver (Lizenzserver 2). A solution activates itself with a license key, receives signed proofs from the server, and checks them at every start **without a network connection**. Only the regular renewal needs a connection.

gFM Core itself remains free and needs no license. The module is for developers who distribute their own solution through a license server.

**Flow in a solution:**

1. On opening: `License.Configure` with the integration package from the license server, then `License.Verify` with the saved license store.
2. If there is no license, the solution offers `License.Activate` (the user enters the license key).
3. Once a day, `License.Validate`: the server renews the proofs, and the solution saves the new license store.
4. Depending on the result, the solution works fully, read-only, or not at all.

**Selling from within the solution:** `License.AvailablePlans` shows plans and offers, `License.CheckoutURL` opens the purchase in the browser, and `License.CheckoutStatus` collects the paid license and activates it. `License.StartTrial` fetches a trial license, and `License.UpgradeURL` and `License.PortalURL` lead to the upgrade and the license portal. Nobody has to type in a license key.

The finished scripts for this are included as building blocks (`gfm.License.Starten`, `gfm.License.Karte`, and others; see the manual “Licensing Your Own Solutions”). On FileMaker Go and without the plugin, the custom function `gfmLicense_Verify` checks the same proofs with `CryptVerifySignature`.

The building block `gfm.License.Kaufseite` shows the license server's price table in a web viewer, with purchase, monthly and annual rental, in the language of gFM Core. “Buy now” opens the payment page in the browser; afterwards the solution activates itself. You maintain prices and texts only in the server's catalog.

**Server mode:** On FileMaker Server one activation covers the whole hosted solution. The building blocks then run activation, renewal, release and purchase via “Perform Script on Server”; the token and the purchase intent are kept in the server's file store. At startup a client also asks for the state via “Perform Script on Server”, because the proofs are valid only for the server's computer; without the plug-in or without an answer from the server it checks offline with `gfmLicense_Verify`. The license store then belongs in a field of a settings record, not in a global field.

**Terms:**

| Term | Meaning |
|---|---|
| Integration package | JSON from the license server (`format` `gfm-license-integration`): issuer, product, and the public verification keys. It contains no secrets and can be kept in the solution. |
| License store (`store`) | JSON text that the solution keeps in a field: installation, activation, and the signed proofs. It contains **no** token and cannot be used to activate on another computer. |
| Lease | A time-limited proof for operation. It is valid for a few days without a network connection (`offlineDays`) and is renewed daily. |
| Version proof | A permanent proof of the version up to which a purchase license is valid. It remains valid even without the server. |
| Token | This installation’s access to the server. It is kept only in the computer’s secure storage (Keychain, Windows Credential Manager, or a protected file) and never passes through FileMaker. |

A missing, expired, or released license state is **not an error**: `License.Verify` then returns `access` `none` with a reason. Errors (`LICENSE_…`) occur only through incorrect use or malfunctions.

The connection to the server runs through the license engine (`gfm-license-engine`) using the system’s certificates. It talks only to the issuer named in the integration package and only under `/v1/filemaker/` and `/v1/public/` (catalog).

### License.Configure

```fm
License.Configure ( json )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Sets the integration package and the solution for this FileMaker session. All other commands except `License.State` and `License.Diagnose` require this call first.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `json` | JSON | `package`: the integration package. `solution`: `{name, version, releaseSeq}` of the running solution; `releaseSeq` is the sequential number of the version against which the version proof is compared. `mode` (optional): `single` (default on the client), `server` (default on FileMaker Server), or `development`. `store` (optional): `auto` (default), `keychain` or `credential` (both: the system’s secure storage, that is, Keychain on macOS and Credential Manager on Windows), or `file`. `test` (optional, only with test keys): `clock` (RFC 3339 or Unix seconds), `hostId`, `storeDir`. `files` (optional, since 0.18.0): further files of the same solution, file names without a path (at most 100; `.fmp12` and upper/lower case do not matter). |

#### Return value

JSON `{product, productName, issuer, environment, mode, store, hostHash, keys, files, solutions, test}`. `store` names the secure storage: `keychain` (macOS), `credential` (Windows), or `file` (FileMaker Server, Linux, and anywhere on request). `keys` is the number of verification keys. `files` are the files that belong to this solution (the calling file and the `files` option), `solutions` is the number of solutions configured in this FileMaker session.

**Several solutions in one FileMaker (since 0.18.0):** Each solution calls `License.Configure` with its own integration package. The other commands find the solution through the file from which they are called. If only one solution is configured, it applies to all files. A further call for the same solution replaces its settings and leaves other solutions untouched.

#### Errors

| Code | When |
|---|---|
| `LICENSE_CONFIG_INVALID` | No integration package, verification key unreadable or under 3072 bits, or `mode`, `releaseSeq`, or `test` invalid (`detail.field`). |
| `LICENSE_SECRET_STORE` | The requested secure storage is not available on this computer. |
| `LICENSE_HOST_ID` | The computer’s identifier cannot be read. |
| `MISSING_PARAMETER` | `json` is empty. |

#### Example

```fm
GFM ( "License.Configure" ; JSONSetElement ( "{}" ;
    [ "package" ; License::Package ; JSONObject ] ;
    [ "solution.name" ; "My Solution" ; JSONString ] ;
    [ "solution.version" ; "2.1.0" ; JSONString ] ;
    [ "solution.releaseSeq" ; 210 ; JSONNumber ] ) )
```

#### Notes

Always set version numbers as `JSONString`: `JSONSetElement` with `JSONRaw` turns `1.2.0` into the number 1.2.

`test` takes effect only if all verification keys in the package begin with `test-`. With a real package, `License.Configure` rejects it; the clock and the computer therefore cannot be altered in a shipped solution.

The setting applies to the FileMaker session. Each client and each server session calls `License.Configure` itself.

### License.Activate

```fm
License.Activate ( key { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Activates this installation with a license key at the license server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `key` | Text | the customer’s license key |
| `options` (optional) | JSON | `installationId`: the previous installation (from the license store), so that a retry does not occupy a second seat. `newInstallation`: `true` if another installation is deliberately to be created, for example for a copy of the file. `hostLabel`: name of the computer for the customer and the vendor (stored encrypted). `locale`: language for messages from the server. |

#### Return value

JSON `{state, store}`. `state` is the result as in `License.Verify`; `store` is the new license store, which the solution saves in its field.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `LICENSE_SERVER` | The server rejects the request, for example `detail.code` `activation.limit_reached` (all seats in use), `activation.installation_in_use` (this installation is already running on another computer), or `entitlement.unavailable`. |
| `LICENSE_NETWORK` | No connection or timeout. The retry sends the same operation; no duplicate activation is created. |
| `LICENSE_RESPONSE_INVALID` | The response is not from the expected server (signature, binding). |
| `LICENSE_SECRET_STORE` | The token cannot be stored securely. |
| `LICENSE_ENGINE` | The license engine is missing or does not respond. |

#### Example

```fm
Let ( [
    ~r = GFM ( "License.Activate" ; $key ; JSONSetElement ( "{}" ; "hostLabel" ; Get ( SystemPlatform ) ; JSONString ) )
] ;
    If ( JSONGetElement ( ~r ; "error" ) = 1 ; ~r ; JSONGetElement ( ~r ; "store" ) )
)
```

#### Notes

If a file is copied and the copy is activated on a second computer, the server reports `activation.installation_in_use` and leaves the existing installation untouched. The solution then asks whether another installation should be created (`newInstallation`).

### License.Validate

```fm
License.Validate ( store )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Renews the proofs at the license server: a new lease, the current version proof, and a revocation if applicable.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `store` | JSON | the saved license store |

#### Return value

JSON `{state, store}`. The solution saves the new `store`. If the vendor has released the installation, it contains the revocation, and `state.access` is `none`.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `LICENSE_STORE_INVALID` | `store` is not a license store of this product. |
| `LICENSE_NOT_ACTIVATED` | There is no token for the installation on this computer, for example with a copied file. The solution offers activation. |
| `LICENSE_SERVER` | The server rejects the request (`detail.code`), for example `activation.host_mismatch`. |
| `LICENSE_NETWORK` | No connection. The solution keeps working with the existing lease for as long as it is valid. |
| `LICENSE_RESPONSE_INVALID` | The response does not match the request. |

#### Example

```fm
Let ( ~r = GFM ( "License.Validate" ; License::Store ) ;
    If ( JSONGetElement ( ~r ; "error" ) = 1 ; License::Store ; JSONGetElement ( ~r ; "store" ) ) )
```

#### Notes

The building block `gfm.License.Starten` renews only if the lease is older than one day (`erneuernNachStunden`). A network error is then no cause for concern: the lease is valid for several days without a connection.

### License.Deactivate

```fm
License.Deactivate ( store )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Releases this installation at the license server. The seat becomes free, for example for a new computer.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `store` | JSON | the saved license store |

#### Return value

JSON `{state, store}`. `state.access` is `none` with the reason `customer_deactivated`; `store` contains the revocation. The installation’s token and keys are deleted from the computer.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `LICENSE_STORE_INVALID` | `store` is not a license store of this product. |
| `LICENSE_NOT_ACTIVATED` | There is no token for the installation on this computer. |
| `LICENSE_SERVER` | The server rejects the request (`detail.code`). |
| `LICENSE_NETWORK` | No connection. The operation stays open for up to 24 hours and is repeated identically on the next call. |

#### Example

```fm
JSONGetElement ( GFM ( "License.Deactivate" ; License::Store ) ; "state.reason" )
```

### License.Verify

```fm
License.Verify ( store )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Checks the license store **offline**: signatures, computer, deadlines, version, and revocation.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `store` | JSON | the saved license store |

#### Return value

JSON with:

| Key | Meaning |
|---|---|
| `access` | `full`, `read_only`, or `none` |
| `run`, `write`, `updates`, `support` | `true`/`false` |
| `reason` | Reason, for example `trial`, `grace`, `offline`, `lease_expired`, `expired`, `trial_ended`, `version_not_covered`, `customer_deactivated`, `admin_deactivated`, `entitlement_unavailable`, `proof_invalid`, `not_activated`; empty for a full license with nothing special to report |
| `accessUntil`, `updatesUntil`, `leaseUntil` | Deadlines (RFC 3339, UTC) or empty |
| `offlineDays` | Days for which a lease is valid without a connection |
| `maxReleaseSeq` | Highest version covered by the version proof |
| `model`, `plan`, `edition`, `seats`, `features`, `licensee` | License model (`purchase`, `maintenance`, `subscription`, `trial`, `free`), plan, and attributes |
| `addons` | Valid add-on modules |
| `warnings` | For example `clock_behind`, `lease_expired`, or `proof_invalid:…` |
| `stateSeq` | State sequence of the server |

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `LICENSE_STORE_INVALID` | `store` is not valid JSON or belongs to a different product or issuer. |
| `MISSING_PARAMETER` | `store` is empty. Without a license store, the solution is not activated; the building block `gfm.License.Starten` then reports `access` `none` with the reason `not_activated`. |

#### Example

```fm
Let ( ~s = GFM ( "License.Verify" ; License::Store ) ;
    JSONGetElement ( ~s ; "access" ) & " " & JSONGetElement ( ~s ; "reason" ) )
```

#### Notes

A purchase license keeps working without the server: once the lease has expired, the version proof applies (`reason` `offline`). A rental, once it expires, becomes read-only or locked, depending on the plan.

The computer’s clock is checked against the highest server time seen so far. Anyone who sets it back receives `clock_behind`.

### License.State

```fm
License.State
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0

The last state of this session from `Verify`, `Activate`, `Validate`, or `Deactivate`.

#### Return value

JSON as for `License.Verify`, or empty as long as nothing has been checked in this session.

#### Example

```fm
IsEmpty ( GFM ( "License.State" ) )
```

#### Notes

For permissions in formulas (record-level access, hiding objects), `License.Allowed` is more convenient.

### License.Allowed

```fm
License.Allowed ( permission )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Checks a permission against the last state of this session.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `permission` | Text | `run`, `write`, `updates`, `support`, or the key of an add-on module |

#### Return value

1 if the permission applies, otherwise 0. Without a state in this session, always 0.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `permission` is empty. |

#### Example

```fm
GFM ( "License.Allowed" ; "write" )
```

#### Notes

For the “read-only” pattern: the script trigger `OnRecordCommit`, or the building block `gfm.License.Schreibschutz`, discards changes if `write` is 0. In an account’s record-level access, the same formula can be used as the condition for “Edit”.

### License.Feature

```fm
License.Feature ( name )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Reads an attribute of the plan from the last state of this session.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | an attribute from `features` or one of the keys `seats`, `edition`, `model`, `plan`, `licensee`, `accessUntil`, `updatesUntil`, `leaseUntil`, `maxReleaseSeq`, `offlineDays`, `access`, `reason` |

#### Return value

The value as text or number (Boolean values as 1/0, lists as JSON); empty if the attribute does not exist.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `name` is empty. |

#### Example

```fm
GFM ( "License.Feature" ; "seats" )
```

### License.HostHash

```fm
License.HostHash
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0

The identifier of this computer for this product.

#### Return value

64 hex characters: SHA-256 of the issuer, the product, and the system’s machine identifier. The machine identifier itself never leaves the computer, and different vendors receive different values for the same computer.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |

#### Example

```fm
Left ( GFM ( "License.HostHash" ) ; 12 )
```

### License.Forget

```fm
License.Forget ( installationId )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1

Deletes the token and pending operations of an installation **only on this computer**, without asking the server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `installationId` | Text | the installation (UUID) from the license store |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `INVALID_PARAMETER` | `installationId` is not a UUID. |
| `LICENSE_SECRET_STORE` | The secure storage cannot be reached. |

#### Example

```fm
GFM ( "License.Forget" ; JSONGetElement ( License::Store ; "installationId" ) )
```

#### Notes

The seat on the server remains in use. To release it, use `License.Deactivate`, or the vendor releases the installation in their administration.

### License.AvailablePlans

```fm
License.AvailablePlans ( { options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0–1

Plans and add-on modules from the license server’s signed catalog, for example for a price table in the solution. With a license store, the offers for this license are added: upgrade, renewal, modules, additional users.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `options` | JSON, optional | `locale` (two letters, e.g. `en`), `catalog` (the catalog delivered last), `refresh` (1 = fetch again despite `catalog`), `store` (license store for the offers) |

#### Return value

JSON `{product {key, name, summary}, plans, addons, offers, offersProblem, locale, catalogSeq, fromCache, catalog}`.

- `plans` and `addons` come unchanged from the catalog: `plan_key`, name, model, price, term, users, modules.
- `offers` is empty without `store`. If the offers could not be loaded, `offersProblem` gives the reason; plans and modules are still returned.
- `catalog` is the signed catalog. The solution can save it in a field and pass it as `catalog` next time. It then shows the plans even without a network (`fromCache` = 1).

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `LICENSE_CATALOG_INVALID` | No valid catalog: server not reachable and no `catalog` passed, signature wrong, or catalog expired (`detail.reason`). |

#### Example

```fm
Let ( ~p = GFM ( "License.AvailablePlans" ; JSONSetElement ( "{}" ;
        [ "locale" ; "en" ; JSONString ] ; [ "catalog" ; License::Catalog ; JSONString ] ) ) ;
    JSONListValues ( ~p ; "plans" ) )
```

#### Notes

The catalog is valid for 30 days. A manipulated or foreign catalog is never used, not even as a fallback. The language is sent to the server as `Accept-Language`; texts without a translation arrive in the product’s default language.

### License.CheckoutURL

```fm
License.CheckoutURL ( plan { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Purchase address for a plan. The solution opens it in the browser (`Open URL`); after payment, `License.CheckoutStatus` collects the license and activates this installation, without anyone typing in a license key.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `plan` | Text | `plan_key` from `License.AvailablePlans` |
| `options` | JSON, optional | `seats` (users), `addons` (array of module keys), `coupon`, `language`, `email` (prefilled value), `provider` (`stripe` or `digistore24`), `store` (previous license store, for example from a trial license) or `installationId` |

#### Return value

JSON `{url, purchaseId, installationId}`. The purchase intent (`purchaseId` and a secret) is kept in this computer’s secure storage. The address contains only a hash of the secret.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `INVALID_PARAMETER` | `plan` or `installationId` is invalid (`detail.field`). |
| `LICENSE_STORE_INVALID` | `store` is not a license store of this product. |
| `LICENSE_SECRET_STORE` | The secure storage is not reachable. |

#### Example

```fm
Let ( ~k = GFM ( "License.CheckoutURL" ; "purchase" ; JSONSetElement ( "{}" ; "language" ; "en" ; JSONString ) ) ;
    JSONGetElement ( ~k ; "url" ) )
```

#### Notes

Whether plan, number of users, modules and coupon fit together is checked by the server when the address is opened; it may show the buyer a notice. At most ten purchase intents stay open per computer; the oldest one drops out. With the `store` of a trial license, the same installation continues to be used after the purchase.

### License.CheckoutStatus

```fm
License.CheckoutStatus ( purchaseId { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Queries the state of a purchase started by `License.CheckoutURL`. If it has been paid, the command activates this installation and returns the license store.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `purchaseId` | Text | from `License.CheckoutURL` |
| `options` | JSON, optional | `hostLabel`, `locale` (as for `License.Activate`) |

#### Return value

JSON `{status, purchaseId, …}`. `status` is:

| Status | Meaning |
|---|---|
| `not_started` | The purchase address has not been opened yet. |
| `open` | The buyer is on the payment page (`expiresAt`). |
| `processing` | The payment has arrived and the license is being created. Ask again shortly. |
| `paid` | Paid, but the license belongs to a different installation. |
| `expired`, `failed` | Purchase expired or canceled; the purchase intent has been deleted on this computer. |
| `claimed` | Paid and activated: additionally `planKey`, `state` and `store`. The solution saves the `store`. |

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `LICENSE_PURCHASE_UNKNOWN` | This purchase intent is not (or no longer) open on this computer, for example because it has already been collected. |
| `LICENSE_NETWORK` | No connection. Ask again later; the purchase is not lost. |
| `LICENSE_SERVER`, `LICENSE_RESPONSE_INVALID` | as for `License.Activate` |

#### Example

```fm
Let ( ~s = GFM ( "License.CheckoutStatus" ; $$GFM_LICENSE_KAUF ) ;
    If ( JSONGetElement ( ~s ; "status" ) = "claimed" ; JSONGetElement ( ~s ; "store" ) ; "" ) )
```

#### Notes

The building block `gfm.License.Kaufen` asks every three seconds with `warten` and saves the license store itself. If the buyer closes the solution before paying, the license window collects the purchase the next time it opens, through “Check purchase”.

A purchase intent is valid only on the computer that created it. In server mode the building block `gfm.License.Kaufen` therefore calls `License.CheckoutURL` and `License.CheckoutStatus` on FileMaker Server via “Perform Script on Server” and only opens the browser on the client.

### License.UpgradeURL

```fm
License.UpgradeURL ( store ; targetPlan { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 2–3

Signed address for a change to your own license: upgrade, plan change, renewal, add-on module, or additional users. The server uses it to recognize the license without the customer signing in.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `store` | JSON | the saved license store |
| `targetPlan` | Text | `plan_key` of the target; for modules, the plan of the module |
| `options` | JSON, optional | `kind` (`upgrade`, `change`, `renew`, `addon`, `seats`; default `upgrade`), `seats`, `language` |

#### Return value

JSON `{url, kind, expiresAt}`. The address is valid for 15 minutes and can be used only once.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `INVALID_PARAMETER` | `targetPlan` or `kind` is invalid (`detail.field`). |
| `LICENSE_STORE_INVALID` | `store` is not a license store of this product. |
| `LICENSE_NOT_ACTIVATED` | The license is not activated on this computer. |

#### Example

```fm
JSONGetElement ( GFM ( "License.UpgradeURL" ; License::Store ; "purchase-pro" ) ; "url" )
```

#### Notes

Which changes are possible is returned by `License.AvailablePlans` with `store` under `offers`. After payment, the activation remains the same; the solution picks up the new state with `License.Validate`. The customer confirms plan changes and users of a rental on a page of the server; the change runs through the payment provider.

### License.PortalURL

```fm
License.PortalURL ( store { ; area } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 1–2

Signed address of the license portal for this license: status, downloads, upgrade offers, and releasing the installation, without signing in.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `store` | JSON | the saved license store |
| `area` | Text, optional | `status` (default), `upgrade`, `downloads` or `installation` |

#### Return value

JSON `{url, expiresAt}`. The address is valid for 15 minutes and can be used only once; after that, the server answers with 410.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `INVALID_PARAMETER` | `area` is invalid. |
| `LICENSE_STORE_INVALID` | `store` is not a license store of this product. |
| `LICENSE_NOT_ACTIVATED` | The license is not activated on this computer. |

#### Example

```fm
Open URL [ JSONGetElement ( GFM ( "License.PortalURL" ; License::Store ; "downloads" ) ; "url" ) ; With dialog: Off ]
```

#### Notes

The session in the portal is limited to this one license. For invoices and all of a customer’s licenses, a link leads to the normal sign-in to the customer account.

### License.StartTrial

```fm
License.StartTrial ( { options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0–1

Fetches a trial license or free license directly from the solution and activates this installation, without a license key.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `options` | JSON, optional | `plan` (trial or free plan; default: the product’s trial plan), `email`, `installationId`, `newInstallation` (1 = new installation), `hostLabel`, `locale` |

#### Return value

JSON `{state, store, trial}`. `trial` contains `plan_key` and `license_model` (`trial` or `free`); the end of the trial period is in `state.accessUntil`. The solution saves the `store`.

#### Errors

| Code | When |
|---|---|
| `LICENSE_NOT_CONFIGURED` | `License.Configure` is missing. |
| `LICENSE_SERVER` | `detail.code` `trial.already_used` (this computer or this email address has already had a trial), `trial.unavailable` (no trial for this plan) or `trial.email_required`. |
| `LICENSE_NETWORK`, `LICENSE_RESPONSE_INVALID` | as for `License.Activate` |

#### Example

```fm
Let ( ~t = GFM ( "License.StartTrial" ; JSONSetElement ( "{}" ; "email" ; Customers::Email ; JSONString ) ) ;
    JSONGetElement ( ~t ; "store" ) )
```

#### Notes

There is one trial per product for each computer and each email address. If the same installation calls `License.StartTrial` again, for example after reinstalling the solution, the same trial license is returned. For prospects without the solution, the same trial license is also available through the server’s `/test/<product>` page, with confirmation by email.

### License.Diagnose

```fm
License.Diagnose
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: stable · Parameters: 0

Information for support, without secrets.

#### Return value

JSON with `plugin`, `platform`, `configured`, `engine`, and, after `License.Configure`, additionally `product`, `issuer`, `environment`, `solution`, `mode`, `store`, `keys` (identifiers of the verification keys), `test`, `now`, `lastStateAt`, `lastNetworkAt`, `lastServerTime`, and `lastProblem` (code of the last error).

#### Example

```fm
JSONGetElement ( GFM ( "License.Diagnose" ) ; "configured" )
```

#### Notes

No license key, token, or proof appears in the diagnosis. It can be sent to support without risk.

## LicenseAdmin module

Administration of your own license server from FileMaker (Schall license server version 2 or later, self-hosted or in the cloud): create, renew and block licenses, read payments and revenue, report invoice transactions. The gFM License Manager builds on this. Your own solutions, such as an ERP system (software for invoices, customers and payments, like gFM-Business), can use the commands in the same way.

The commands run only at a workstation, that is, in FileMaker Pro on macOS or Windows. On FileMaker Server, on Linux and in FileMaker Go, they report `LICENSEADMIN_UNSUPPORTED`.

**Security:**

- When pairing, gFM Core creates a separate key for this computer, in the Keychain (macOS) or in the Windows credential store. The private key cannot be exported and never leaves the computer.
- Every request is signed with this key. There is no access token that could be stored in FileMaker, in a file or in a field.
- The payment providers’ secret keys stay on the server. No command returns them.
- A device that has not been used for 90 days expires. It can be revoked with `LicenseAdmin.Unpair`, from another paired device or on the server.
- Critical operations (permanently revoking a license, creating a voucher, pairing another device, console link) additionally require a current code from the admin’s authenticator app.

**Procedure:**

1. Once per computer: `LicenseAdmin.Pair` with the console credentials or with a pairing code.
2. After that, every request with `LicenseAdmin.Call`, such as `GET /licenses` or `POST /licenses`.
3. To synchronize with your own database: call `GET /changes?since=…` regularly.

The endpoints are described by the contract `API-CONTRACT-MANAGE-v1` of the license server.

### LicenseAdmin.Pair

```fm
LicenseAdmin.Pair ( connection ; serverURL ; access { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: experimental · Parameters: 3–4

Pairs this computer with a license server and stores the connection under a name.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection, 1–64 characters: letters, digits, period, underscore, hyphen and space |
| `serverURL` | Text | Address of the license server, e.g., `https://licenses.example.com`. `https` only; plain text only to `http://127.0.0.1` (local test server). |
| `access` | JSON | `{username, password, totp}` with the console credentials and the code from the authenticator app, or `{code}` with a pairing code. The code is generated by `php artisan license:manage-device pair` on the server or by `POST /pairing-code` from a device that is already paired. |
| `options` (optional) | JSON | `name`: name of the device in the device list, default “gFM Core (mac)” or “gFM Core (win)”. `replace`: `true` replaces an existing connection with this name. |

#### Return value

JSON `{name, server, environment, deviceId, deviceName, pairedAt, lastUsedAt, clockOffset}`. `environment` is `production` or `sandbox`. `clockOffset` is the deviation of this computer’s clock from the server time in seconds; gFM Core compensates for it on every request.

The password and code are sent only for pairing and are not stored anywhere. After that, the script should clear a field that contained the password.

#### Errors

| Code | When |
|---|---|
| `LICENSEADMIN_INVALID` | Name, address or access invalid (`detail.field`). |
| `LICENSEADMIN_EXISTS` | The connection already exists, and `replace` is missing. |
| `LICENSEADMIN_REFUSED` | Credentials, code from the app or pairing code wrong, expired or too many attempts (`detail.code`). |
| `LICENSEADMIN_KEY` | The key cannot be created. |
| `LICENSEADMIN_NETWORK` | Server not reachable. |
| `LICENSEADMIN_UNSUPPORTED` | Not a workstation on macOS or Windows. |

#### Example

```fm
GFM ( "LicenseAdmin.Pair" ; "Own server" ; "https://licenses.example.com" ;
  JSONSetElement ( "{}" ; [ "username" ; $user ; JSONString ] ; [ "password" ; $password ; JSONString ] ;
    [ "totp" ; $code ; JSONString ] ) )
```

### LicenseAdmin.Call

```fm
LicenseAdmin.Call ( connection ; method ; path { ; json { ; options } } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: experimental · Parameters: 3–5

Sends a signed request to the management API of the license server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of a paired connection |
| `method` | Text | `GET` or `POST` |
| `path` | Text | Endpoint without `/v1/manage`, e.g., `/licenses` or `licenses/42/renew`; query parameters may be part of the path (`/changes?since=10`). |
| `json` (optional) | JSON | `POST` only: the content of the request. Empty means `{}`. |
| `options` (optional) | JSON | `query`: query parameters as an object, e.g., `{"q":"Müller","limit":20}`; gFM Core encodes them. `totp`: code from the authenticator app for critical operations. `idempotencyKey`: your own key for a retry. |

#### Return value

JSON with:

| Key | Meaning |
|---|---|
| `status` | HTTP status of the response |
| `ok` | `true` for status 200–299 |
| `data` | result from the server, if `ok` |
| `error` | `{code, message, details}` from the server, if not `ok`, e.g., `request.invalid` with `details.field` |
| `requestId` | identifier of the request in the server’s log |
| `replayed` | `true` if the server recognized a `POST` request that had already been executed and returned the earlier response |
| `idempotencyKey` | `POST` only: the key that was used |

A rejection by the server is not an error of the function: the script checks `ok` and `error.code`.

Every `POST` request carries an idempotency key. If the connection drops, the script repeats the request with the same `idempotencyKey`. The server then executes it at most once, so a license is not created twice.

#### Errors

| Code | When |
|---|---|
| `LICENSEADMIN_NOT_PAIRED` | No connection with this name. |
| `LICENSEADMIN_INVALID` | Method, path, `json` or `query` invalid, for example `..` in the path or the same parameter in the path and in `query`. |
| `LICENSEADMIN_KEY` | The key of this connection is missing from the key store. Pair the connection again. |
| `LICENSEADMIN_NETWORK` | Server not reachable, or timeout. |
| `LICENSEADMIN_RESPONSE` | The response is not JSON. |

#### Example

```fm
GFM ( "LicenseAdmin.Call" ; "Own server" ; "POST" ; "/licenses" ;
  JSONSetElement ( "{}" ; [ "product_key" ; "gfm-business" ; JSONString ] ; [ "plan_key" ; "kauf" ; JSONString ] ;
    [ "email" ; Customers::Email ; JSONString ] ; [ "locale" ; "fr" ; JSONString ] ) )
```

### LicenseAdmin.Status

```fm
LicenseAdmin.Status ( { connection } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: experimental · Parameters: 0–1

Shows the connections on this computer without asking the server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` (optional) | Text | only this connection |

#### Return value

Without a parameter: JSON `{supported, connections}`. `supported` is `true` if this computer can use connections. `connections` is a list as for `LicenseAdmin.Pair`.

With a parameter: the one connection as for `LicenseAdmin.Pair`, plus `keyPresent`: whether the key is in the key store.

#### Errors

| Code | When |
|---|---|
| `LICENSEADMIN_NOT_PAIRED` | No connection with this name. |
| `LICENSEADMIN_STORE` | The connection file is damaged. |

#### Example

```fm
JSONListValues ( GFM ( "LicenseAdmin.Status" ) ; "connections" )
```

### LicenseAdmin.Unpair

```fm
LicenseAdmin.Unpair ( connection )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: experimental · Parameters: 1

Unregisters this computer from the server and deletes the key and the connection.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection |

#### Return value

JSON `{connection, server, removed}`. `server` says what the server reported: `revoked` (unregistered), `already_inactive` (already revoked or expired), `unreachable` (not reachable), `key_missing` (key was missing) or `refused:<code>`. The key and the connection are deleted in every case. If the server is not reachable, the device expires there after 90 days or can be revoked from another device.

#### Errors

| Code | When |
|---|---|
| `LICENSEADMIN_NOT_PAIRED` | No connection with this name. |
| `LICENSEADMIN_UNSUPPORTED` | Not a workstation on macOS or Windows. |

#### Example

```fm
JSONGetElement ( GFM ( "LicenseAdmin.Unpair" ; "Own server" ) ; "server" )
```

### LicenseAdmin.ConsoleURL

```fm
LicenseAdmin.ConsoleURL ( connection ; totp )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.18.0 · Status: experimental · Parameters: 2

Returns a link that opens the license server’s web console without signing in again.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text | Name of the connection |
| `totp` | Text | current code from the authenticator app |

#### Return value

The address as text. It is valid once and for 120 seconds; the script opens it immediately, for example with “Open URL”.

#### Errors

| Code | When |
|---|---|
| `LICENSEADMIN_REFUSED` | Code from the app wrong or already used (`detail.code`). |
| `LICENSEADMIN_INACTIVE` | The device is revoked or expired. |
| `LICENSEADMIN_NOT_PAIRED` | No connection with this name. |
| `LICENSEADMIN_NETWORK` | Server not reachable. |

#### Example

```fm
GFM ( "LicenseAdmin.ConsoleURL" ; "Own server" ; $code )
```

## Mail module

Send e-mails (SMTP), fetch them and manage them on the server (IMAP, POP3), build and read messages in MIME format, and check addresses.

**Platforms:** macOS, Windows and Linux, also on FileMaker Server (except `Mail.RequestAsync`).

**Mail Engine:** The work is done by a separate program, the Mail Engine. It is part of the plug-in: on macOS it is located in the plug-in bundle; on Windows and Linux it is contained in the plug-in file and is unpacked into the gFM Core settings folder on first use (Windows: `%LOCALAPPDATA%\gFM Core\engines\<Version>\gfm-mail-engine.exe`). It starts with the first call of a `Mail` function; one process serves all calls, up to 8 at the same time. This way, networking, TLS and the parsing of messages from outside run outside FileMaker. TLS and the verification of server certificates are handled by the operating system (macOS: Security framework, Windows: SChannel, Linux: OpenSSL). If the engine crashes, the next call restarts it. `Mail.Engine` shows its status, `Mail.EngineStop` stops it.

The functions wait for the result, by default up to 5 minutes (30 seconds for the address check). FileMaker is busy during that time. For long fetches, use `Mail.RequestAsync`.

**Account (`account`):** The server functions receive the account as a JSON object.

| Key | Meaning |
|---|---|
| `host` | Name or address of the server (required) |
| `port` | Port. If not specified, depending on protocol and security: SMTP 465 (`tls`), 587 (`starttls`) or 25 (`none`); IMAP 993 (`tls`) or 143; POP3 995 (`tls`) or 110 |
| `security` | `tls` (encrypted from the start), `starttls` (switch to TLS after connecting) or `none` (unencrypted). If not specified: `tls` for ports 465, 993 and 995; otherwise `starttls` for SMTP and `tls` for IMAP and POP3 |
| `user`, `password` | Login. For SMTP without `user`, gFM Core does not log in |
| `auth` | Authentication method: `auto` (default), `plain`, `login`, `xoauth2`, `oauthbearer` or `none` (SMTP without login) |
| `accessToken` | OAuth2 access token instead of a password; required for `xoauth2` and `oauthbearer` |
| `timeoutMs` | Time limit for establishing the connection and for each server response, 1000–600000, default 30000 |
| `insecureTls` | 1 = do not verify the certificate. Only allowed for servers on localhost (test servers), otherwise `MAIL_POLICY` |

```fm
JSONSetElement ( "{}" ;
  [ "host" ; "imap.example.com" ; JSONString ] ;
  [ "security" ; "tls" ; JSONString ] ;
  [ "user" ; "erika@muster.example" ; JSONString ] ;
  [ "password" ; $password ; JSONString ]
)
```

With `auto`, gFM Core logs in with PLAIN or LOGIN for SMTP, with LOGIN for IMAP and with USER/PASS for POP3; if `accessToken` is set, it uses XOAUTH2. For OAuth2 there are two methods, both for SMTP, IMAP and POP3: `xoauth2` (XOAUTH2, e.g. Google and Microsoft) and `oauthbearer` (OAUTHBEARER according to RFC 7628). If the server rejects the token, the result is `MAIL_AUTH`. CRAM-MD5, NTLM and APOP are not supported. gFM Core does not obtain or renew access tokens; pass a valid token.

**Message (`message`):** `Mail.Send`, `Mail.Build` and `Mail.Append` take the message as a JSON object.

| Key | Meaning |
|---|---|
| `from` | Sender (required): `"Erika Muster <erika@muster.example>"` or `{"name": …, "address": …}` |
| `to`, `cc`, `bcc` | Recipients: text, several separated by commas, semicolons or line breaks (a name containing a comma goes in quotation marks), a list, or an object `{"name", "address"}`. At least one recipient is required |
| `replyTo` | Reply address(es), same notation as `to` |
| `subject` | Subject |
| `text` | Text part |
| `html` | HTML part. Together with `text`, this creates a message with both versions (multipart/alternative) |
| `attachments` | List of attachments, one object per attachment: `filename`, the content as `base64`, `path` (native, absolute path) or `text`, plus optionally `contentType` (otherwise based on the file extension), `contentId` and `inline` |
| `inReplyTo`, `references` | Message IDs for replies |
| `date` | Date of the message according to RFC 3339 (`2026-12-11T09:30:00+01:00`) or RFC 2822; default: now |
| `messageId` | your own Message-ID; default: newly generated with the sender's domain |
| `priority` | `high` or `hoch`, `low` or `niedrig`, otherwise normal (headers X-Priority and Importance) |
| `readReceiptTo` | Address for a read receipt |
| `headers` | your own headers as an object `{"X-Name": "Value"}`. Headers that the message sets itself (From, To, Cc, Bcc, Subject, Date, Message-ID, Reply-To, Sender, Content-Type, Content-Transfer-Encoding, MIME-Version) are not allowed |
| `keepBcc` | 1 = keep the Bcc header in the message (for drafts and filing); default 0 |

Line endings in text and HTML are converted to CRLF, so ¶ from FileMaker works unchanged. An attachment with `contentId` is embedded in the HTML version; in the HTML, refer to it with `cid:` (`<img src="cid:logo">`).

**Policy `mail-policy.json`:** To prevent a development or test copy from reaching real recipients, the engine checks a policy before every connection. The policy is stored as `mail-policy.json` in the gFM Core settings folder (macOS: `~/Library/Application Support/gFM Core`, Windows: `%LOCALAPPDATA%\gFM Core`, Linux: `~/.config/gfm-core` or `$XDG_CONFIG_HOME/gfm-core`) of the user account under which FileMaker or FileMaker Server runs.

- **If the file is missing or invalid, test mode applies:** connections only to `localhost`, `127.0.0.1` and `::1`; sending only to test and example domains (`*@test.local`, `*@localhost`, `*@example.com`, `*@example.org`, `*@example.net`, `*@*.test`, `*@*.invalid`).
- For live operation: `{"mode": "production"}`. Then all servers and recipients are allowed, unless the file restricts them with `allowHosts` or `allowRecipients`.
- `allowHosts` and `allowRecipients` are lists with the wildcards `*` and `?`; they are not case-sensitive. In test mode, they replace the defaults.
- Blocked servers or recipients result in `MAIL_POLICY` before a connection is established. When sending, the engine checks all recipients, including Cc and Bcc.
- The engine reads the file only at startup. After a change, stop it with `Mail.EngineStop`.

```json
{"mode": "production", "allowHosts": ["smtp.example.com", "imap.example.com"]}
```

**IMAP folders and UIDs:** Pass folder names in their normal spelling, including umlauts (`"Entwürfe"`); the engine takes care of the conversion for IMAP. Subfolders are separated by the character that `Mail.Folders` reports as `delimiter`. An empty folder means `INBOX`. You address messages by their UID, as returned by `Mail.List`. UIDs remain valid as long as the folder's `uidValidity` does not change. Specify several UIDs as text (separated by commas, spaces or ¶) or as a JSON array.

**Connections:** An IMAP connection remains open for 60 seconds after the call and is reused by the next call with the same account (at most 4 per account). A separate “connect” step is therefore not necessary. With POP3, each call opens its own session.

**Security:** Passwords, tokens and contents never appear in the log; the engine only records the operation, duration and error code there. Do not store passwords in plain-text fields. Pass them, for example, from a variable that you fill only immediately before the call. Use `security` = `none` with a login only in protected networks: otherwise the password would travel over the network unencrypted.

**Connection errors:** All functions that contact a server can also return these errors:

| Code | When |
|---|---|
| `MAIL_POLICY` | The policy blocks the server (or, when sending, a recipient), or `insecureTls` is used for a server outside localhost. |
| `MAIL_CONNECT` | Server not reachable, name cannot be resolved, or connection closed by the server. |
| `MAIL_TLS` | TLS negotiation or certificate verification failed, or the server does not offer STARTTLS. |
| `MAIL_AUTH` | Login rejected. |
| `MAIL_PROTOCOL` | Unexpected response or error message from the server. |
| `MAIL_TIMEOUT` | The server does not respond within `timeoutMs`, or gFM Core does not receive a response from the engine within the waiting time. |
| `MAIL_IO` | Input or output error on the network or when reading and writing files. |
| `MAIL_ENGINE` | The Mail Engine is missing, does not start or has crashed. |

**Folder errors (IMAP):** If the server rejects a folder, `detail` names the folder (`folder`) and the reason (`reason`):

| `reason` | Code | Meaning |
|---|---|---|
| `missing` | `MAIL_NOT_FOUND` | The folder is missing (the server reports e.g. `[NONEXISTENT]`, `[TRYCREATE]` or “does not exist”). |
| `exists` | `MAIL_PROTOCOL` | The folder or the new name already exists. |
| `refused` | `MAIL_PROTOCOL` | The server refuses for another reason, e.g. missing permissions (`[NOPERM]`), existing subfolders, or without giving details. |

When opening a folder, querying its status, filing a message and for the copy or move target (`Mail.Fetch`, `Mail.List`, `Mail.Status`, `Mail.Append`, `Mail.Copy`, `Mail.Move` …), a refusal without details counts as a missing folder (`missing`). When creating, deleting and renaming, it counts as `refused`, because these operations can also fail due to permissions, subfolders or an existing name.

### Mail.Append

```fm
Mail.Append ( account ; folder ; message { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 3–4

Stores a message in an IMAP folder, for example a sent message in the folder for sent messages, or a draft.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | target folder, e.g. `Sent` |
| `message` | JSON, container, path or text | JSON object as with `Mail.Send` (the message is built anew) or a finished message in EML format: as a container, as a path to an EML file (native or FileMaker path) or as text |
| `options` (optional) | JSON | `flags`: flags, one per line or as a JSON array (as with `Mail.SetFlags`, e.g. `seen` or `draft`). `date`: date of receipt on the server according to RFC 3339 or RFC 2822; if not specified, the server sets it |

#### Return value

JSON:

| Key | Content |
|---|---|
| `folder` | target folder |
| `uid` | UID of the new message; `null` if the server does not support the IMAP extension UIDPLUS |
| `uidValidity` | `uidValidity` of the folder, if the server reports it |
| `size` | Size of the message in bytes |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account`, `folder` or `message` is empty. |
| `INVALID_PARAMETER` | `account`, the JSON message or `options` is not a JSON object, or the container does not contain a file. |
| `MAIL_INVALID_REQUEST` | Account incomplete, message or flag invalid, `date` cannot be read. |
| `MAIL_NOT_FOUND` | The server refuses to store the message, usually because the folder is missing. Or the EML file or an attachment file is missing. |

Plus the connection errors (see the module introduction).

#### Example

Send a message and store exactly this message under “Sent”:

```fm
Let ( [
  ~sent = GFM ( "Mail.Send" ; $smtpAccount ; $message ; JSONSetElement ( "{}" ; "returnRaw" ; 1 ; JSONNumber ) ) ;
  ~eml = Base64Decode ( JSONGetElement ( ~sent ; "raw" ) ; "gesendet.eml" )
] ;
  GFM ( "Mail.Append" ; $imapAccount ; "Sent" ; ~eml ; JSONSetElement ( "{}" ; "flags" ; "seen" ; JSONString ) )
)
```

Returns JSON with the UID of the stored message. In practice, first check whether `Mail.Send` returned an error.

#### Notes

The name of the folder for sent messages differs from server to server (`Sent`, `Gesendet`, `INBOX.Sent` …). `Mail.Folders` tells you which one it is: it has `specialUse` = `sent`.

If you pass the message as JSON, the engine builds it anew, with a new Message-ID and a new date. If the stored message is to be identical to the sent one, use `returnRaw` of `Mail.Send` as in the example. Bcc recipients are included in the stored message only with `keepBcc`.

#### Replaces

Mailit: uploading messages to the IMAP server.

### Mail.Build

```fm
Mail.Build ( message { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Builds a finished message in EML format (MIME) from JSON without sending it. You can save the result, attach it, send it later or store it in an IMAP folder.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `message` | JSON | the message (see the module introduction) |
| `options` (optional) | JSON | `path`: native, absolute path. The engine then writes the message to this file instead of returning it as Base64 |

#### Return value

JSON:

| Key | Content |
|---|---|
| `messageId` | Message-ID with angle brackets |
| `size` | Size in bytes |
| `recipients` | all recipient addresses, including Bcc |
| `raw` | the message as Base64 (without `path`) |
| `path` | the path of the written file (with `path`) |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `message` is empty. |
| `INVALID_PARAMETER` | `message` or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Sender or recipient missing, an address is invalid, a header is not allowed, `date` cannot be read, an attachment has no content or invalid Base64, a path is not absolute. |
| `MAIL_NOT_FOUND` | An attachment file is missing. |
| `MAIL_IO` | A file cannot be read or written. |
| `MAIL_ENGINE` | The Mail Engine is missing, does not start or has crashed. |

#### Example

The message as an EML file for a container field:

```fm
Base64Decode ( JSONGetElement ( GFM ( "Mail.Build" ; $message ) ; "raw" ) ; "Nachricht.eml" )
```

Returns a container with the file “Nachricht.eml”, which any e-mail program can open.

#### Notes

The Bcc recipients are not in the message, only in `recipients` (except with `keepBcc`). When a built message is sent as EML, `Mail.Send` reads the recipients from the headers; in that case, pass Bcc recipients with `envelope` (see `Mail.Send`).

`Mail.Build` only builds and does not connect to any server; the policy only applies when sending.

#### Replaces

Mailit: composing a message (fields, contacts, text, HTML, attachments, Content-ID).

### Mail.Close

```fm
Mail.Close { ( account ) }
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0–1

Immediately closes IMAP connections that are being kept open, instead of after 60 seconds.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` (optional) | JSON | only the connections of this account; empty or omitted: all |

#### Return value

JSON `{"closed": n}` with the number of closed connections. If the Mail Engine is not running, the result is `{"closed":0}`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | `account` is incomplete, e.g. without `host`. |
| `MAIL_ENGINE` | The Mail Engine has crashed. |

#### Example

```fm
GFM ( "Mail.Close" )
```

Returns, for example, `{"closed":1}`.

#### Notes

The call is rarely needed: unused connections close by themselves after 60 seconds. It is useful, for example, after a password change. With `account`, only connections with exactly these details are closed (server, port, security, user, password).

#### Replaces

Mailit: closing the IMAP connection.

### Mail.Copy

```fm
Mail.Copy ( account ; folder ; uids ; target )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 4

Copies messages to another IMAP folder. The originals remain in the source folder.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | source folder; empty = `INBOX` |
| `uids` | Text or JSON | UIDs of the messages, several separated by commas, spaces or ¶, or as a JSON array |
| `target` | Text | target folder |

#### Return value

JSON with `folder`, `target`, `uids` and `method` = `copy`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account`, `uids` or `target` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, a UID is not a valid number, a folder name contains control characters. |
| `MAIL_NOT_FOUND` | The source or target folder is missing, or the server rejects it without giving details (`detail.reason` = `missing`). |
| `MAIL_PROTOCOL` | The server rejects a folder and gives a reason, e.g. missing permissions (`detail.reason` = `refused`). |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "Mail.Copy" ; $account ; "INBOX" ; "1201,1205" ; "Archive" )
```

Returns JSON; messages 1201 and 1205 are then also in the folder “Archive” (with new UIDs).

#### Replaces

Mailit had no dedicated function for this.

### Mail.CreateFolder

```fm
Mail.CreateFolder ( account ; folder )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Creates an IMAP folder.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | name of the new folder; subfolders with the server's delimiter (`delimiter` from `Mail.Folders`) |

#### Return value

JSON with `folder` (name of the folder) and `target` = `null`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` or `folder` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, or folder name with control characters. |
| `MAIL_NOT_FOUND` | A parent folder is missing (`detail.reason` = `missing`). |
| `MAIL_PROTOCOL` | The folder already exists (`detail.reason` = `exists`), or the server refuses for another reason, e.g. permissions or an invalid name (`refused`); `message` contains its response. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "Mail.CreateFolder" ; $account ; "Invoices 2026" )
```

Returns `{"folder":"Invoices 2026","target":null}` if the server has created the folder.

### Mail.Delete

```fm
Mail.Delete ( account ; folder ; uids { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 3–4

Permanently deletes messages on the IMAP server. With `expunge` = 0, they are only marked for deletion.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | folder; empty = `INBOX` |
| `uids` | Text or JSON | UIDs of the messages, several separated by commas, spaces or ¶, or as a JSON array |
| `options` (optional) | JSON | `expunge`: 1 (default) = remove permanently; 0 = only set the flag `\Deleted` |

#### Return value

JSON with `folder`, `uids` and `expunge`. `expunge` indicates what was removed:

- `uid`: Only the specified messages were removed.
- `folder`: The server does not support the UIDPLUS extension. **All** messages in the folder that were marked for deletion were removed.
- `none`: The messages are only marked (`expunge` = 0).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` or `uids` is empty. |
| `INVALID_PARAMETER` | `account` or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, a UID is not a valid number. |
| `MAIL_NOT_FOUND` | The folder is missing. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "Mail.Delete" ; $account ; "INBOX" ; $uid )
```

Returns JSON; the message has been removed from the server.

#### Notes

Deleted messages do not end up in the trash. If a message should remain recoverable, move it to the trash folder with `Mail.Move` (`specialUse` = `trash` in `Mail.Folders`).

#### Replaces

Mailit: deleting messages on the IMAP server.

### Mail.DeleteFolder

```fm
Mail.DeleteFolder ( account ; folder )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Deletes an IMAP folder on the server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | the folder to delete |

#### Return value

JSON with `folder` and `target` = `null`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` or `folder` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | The folder is `INBOX` (protected), the account is incomplete, or the name contains control characters. |
| `MAIL_NOT_FOUND` | The folder is missing (`detail.reason` = `missing`). |
| `MAIL_PROTOCOL` | The server refuses the deletion, e.g. because of missing permissions or existing subfolders (`detail.reason` = `refused`); `message` contains its response. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "Mail.DeleteFolder" ; $account ; "Invoices 2026" )
```

Returns JSON if the server has deleted the folder.

#### Notes

The folder is permanently removed from the server, together with the messages in it. The function never deletes the inbox `INBOX`.

### Mail.Engine

```fm
Mail.Engine
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Shows the status of the Mail Engine: whether it is running, which version it is, and which policy applies. The call does not start the engine.

#### Parameters

None

#### Return value

JSON:

| Key | Content |
|---|---|
| `running` | `true` if the engine is running |
| `pid` | process ID, otherwise `null` |
| `path` | path of the program |
| `starts` | how often gFM Core has started the engine since the plug-in was loaded |
| `pendingAsync` | number of pending requests from `Mail.RequestAsync` |
| `hello` | only if it is running: `engine`, `version`, `protocol`, `pid`, `ops` (all operations) and `policy` with `mode` (`test` or `production`), `allowHosts`, `allowRecipients` and `source` (path of the policy or `default`) |

#### Errors

No errors of its own.

#### Example

```fm
JSONGetElement ( GFM ( "Mail.Engine" ) ; "hello.policy.mode" )
```

Returns `production` or `test` if the engine is running. A preceding call such as `Mail.IsValidAddress` starts it.

### Mail.EngineStop

```fm
Mail.EngineStop
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Stops the Mail Engine. The next call of a `Mail` function restarts it.

#### Parameters

None

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Mail.EngineStop" )
```

#### Notes

This is necessary after a change to `mail-policy.json`, because the engine reads the policy only at startup. Open IMAP connections are closed. Pending requests from `Mail.RequestAsync` receive an error response with `MAIL_ENGINE` in the callback.

### Mail.Fetch

```fm
Mail.Fetch ( account ; folder ; uids { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 3–4

Fetches messages from an IMAP folder and parses them like `Mail.Parse`. The messages remain unread unless you specify otherwise.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | folder; empty = `INBOX` |
| `uids` | Text or JSON | UIDs of the messages (at most 500), several separated by commas, spaces or ¶, or as a JSON array |
| `options` (optional) | JSON | see below |

Options:

| Key | Meaning |
|---|---|
| `markSeen` | 1 = mark the messages as read; default 0 |
| `parse` | 0 = do not parse the messages (only UID, flags, size, date and, if requested, raw data); default 1 |
| `attachments` | `meta` (default): details of the attachments; `base64`: with content; `save`: save in `saveDir`; `none`: no attachments |
| `saveDir` | native, absolute path of a folder; it is created if needed. If it is specified, the engine also saves each message as `<uid>.eml` |
| `saveEml` | 0 = do not save EML files despite `saveDir`; default 1 |
| `includeRaw` | 1 = the entire message as Base64 in `raw`; default 0 |
| `headers` | 0 = without the list of all headers; default 1 |

#### Return value

JSON:

| Key | Content |
|---|---|
| `folder` | the folder |
| `messages` | for each message, the details from `Mail.Parse`, plus `uid`, `flags`, `size`, `internalDate` (arrival on the server), `raw` (with `includeRaw`) and `emlPath` (with `saveDir`) |
| `missing` | UIDs that do not exist in the folder |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` or `uids` is empty. |
| `INVALID_PARAMETER` | `account` or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, a UID is invalid, more than 500 UIDs, `attachments` unknown, `save` without `saveDir`, `saveDir` not absolute. |
| `MAIL_NOT_FOUND` | The folder is missing. |
| `MAIL_PARSE` | A message cannot be read. |

Plus the connection errors (see the module introduction).

#### Example

Fetch a message and save its attachments in the temporary folder:

```fm
GFM ( "Mail.Fetch" ; $account ; "INBOX" ; $uid ; JSONSetElement ( "{}" ;
  [ "attachments" ; "save" ; JSONString ] ;
  [ "saveDir" ; ConvertFromFileMakerPath ( "file:" & Get ( TemporaryPath ) & "post" ; PosixPath ) ; JSONString ]
) )
```

Returns JSON; `messages[0].attachments[0].path` contains the path of the first saved attachment, `messages[0].emlPath` that of the message.

#### Notes

If a file already exists, the engine appends a number (“rechnung (2).pdf”). Characters that are not allowed in file names are replaced by `_`.

With `attachments` = `base64`, all attachments are included in the result. For large attachments, `save` is more economical.

#### Replaces

Mailit: fetching messages via IMAP (without marking them as read).

### Mail.Folders

```fm
Mail.Folders ( account { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Lists all IMAP folders of the account with their special role (Sent, Drafts, Trash …), with counters if desired.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `options` (optional) | JSON | `status`: 1 = also return the counters for each selectable folder; default 0 |

#### Return value

JSON `{"folders": […]}`, for each folder:

| Key | Content |
|---|---|
| `name` | Name of the folder (including umlauts) |
| `delimiter` | Delimiter for subfolders, e.g. `/` or `.` |
| `attributes` | Attributes from the server, e.g. `\Noselect`, `\Sent` |
| `specialUse` | Special role: `inbox`, `sent`, `drafts`, `trash`, `junk`, `archive`, `all`, `flagged` or empty |
| `selectable` | `false` for folders that can only contain subfolders |
| `status` | only with `status`: `exists`, `unseen`, `uidNext`, `uidValidity` (`recent` is not queried here and is 0) |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` is empty. |
| `INVALID_PARAMETER` | `account` or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "Mail.Folders" ; $account ; "{\"status\": 1}" )
```

Returns all folders with counters; you can recognize the folder for sent messages by `specialUse` = `sent`.

#### Notes

If the server cannot provide counters for a folder, `status` is missing for that folder; the function does not report an error in that case.

#### Replaces

Mailit: IMAP folder list.

### Mail.IsValidAddress

```fm
Mail.IsValidAddress ( address )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1 · Example results checked on: macOS

Checks the syntax of an e-mail address and returns 1 or 0. The rules are the same as for `Mail.ValidateAddress`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `address` | Text | the address, also in the form `Name <address>` |

#### Return value

1 if the address is written validly, otherwise 0. An empty address results in 0.

#### Errors

| Code | When |
|---|---|
| `MAIL_TIMEOUT` | The engine does not respond within 30 seconds. |
| `MAIL_ENGINE` | The Mail Engine is missing, does not start or has crashed. |

#### Example

```fm
GFM ( "Mail.IsValidAddress" ; "a.b+c@example.com" ) & "|" & GFM ( "Mail.IsValidAddress" ; "a@x" )
```

Result: `1|0`

#### Notes

Only the syntax is checked, without network access. The check does not tell you whether the domain or the mailbox exists. `Mail.ValidateAddress` gives the reason for a 0.

The function needs the Mail Engine; the policy plays no role.

#### Replaces

Mailit: address validation.

### Mail.List

```fm
Mail.List ( account { ; folder ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Lists the messages of an IMAP folder with header data and flags, newest first. Search criteria narrow down the list. The messages are not marked as read in the process.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` (optional) | Text | folder; empty or omitted = `INBOX` |
| `options` (optional) | JSON | search criteria and scope, see below; several criteria apply together (AND) |

Options:

| Key | Meaning |
|---|---|
| `limit` | at most this many messages, 1–5000, default 100 |
| `order` | `asc` = oldest first; default: newest first |
| `since`, `before` | Date as `YYYY-MM-DD`: from this day on or before this day |
| `uidFrom` | only messages from this UID on, e.g. “everything since the last fetch” |
| `unseen` | 1 = only unread, 0 = only read |
| `flagged` | 1 = only flagged, 0 = only unflagged |
| `from`, `to`, `subject`, `text` | Search term in sender, recipient, subject or the whole message (ASCII characters only) |
| `messageId` | Message with this Message-ID |
| `search` | your own expression for the IMAP SEARCH command |

#### Return value

JSON:

| Key | Content |
|---|---|
| `folder`, `uidValidity`, `exists` | Folder, its `uidValidity` and the total number of messages in it |
| `matched` | Number of messages that match the criteria |
| `count` | Number of messages returned (at most `limit`) |
| `messages` | for each message: `uid`, `messageId`, `subject`, `date`, `from`, `to`, `cc` (each a list of `name` and `address`), `inReplyTo`, `seen`, `flagged`, `answered`, `flags`, `size`, `internalDate` and `hasAttachments` |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` is empty. |
| `INVALID_PARAMETER` | `account` or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, date not in the format `YYYY-MM-DD`, search term with umlauts or a line break. |
| `MAIL_NOT_FOUND` | The folder is missing. |

Plus the connection errors (see the module introduction).

#### Example

The 20 newest unread messages:

```fm
GFM ( "Mail.List" ; $account ; "INBOX" ; JSONSetElement ( "{}" ; [ "unseen" ; 1 ; JSONNumber ] ; [ "limit" ; 20 ; JSONNumber ] ) )
```

Returns JSON; `messages[0].uid` is the UID of the newest message, which you pass to `Mail.Fetch`.

Everything since the last fetch, oldest first:

```fm
GFM ( "Mail.List" ; $account ; "INBOX" ; JSONSetElement ( "{}" ; [ "uidFrom" ; $lastUID + 1 ; JSONNumber ] ; [ "order" ; "asc" ; JSONString ] ) )
```

#### Notes

`hasAttachments` is an estimate based on the structure of the message (multipart/mixed); the attachments from `Mail.Fetch` are reliable.

Along with the last UID, also remember `uidValidity`. If it changes, the server has reassigned the UIDs, and you read the folder again.

#### Replaces

Mailit: fetching the inbox via IMAP, reading folder contents.

### Mail.Move

```fm
Mail.Move ( account ; folder ; uids ; target )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 4

Moves messages to another IMAP folder.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | source folder; empty = `INBOX` |
| `uids` | Text or JSON | UIDs of the messages, several separated by commas, spaces or ¶, or as a JSON array |
| `target` | Text | target folder |

#### Return value

JSON with `folder`, `target`, `uids` and `method`: `move` if the server can move directly, otherwise `copy+delete` (copy, then delete in the source folder).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account`, `uids` or `target` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, a UID is not a valid number, a folder name contains control characters. |
| `MAIL_NOT_FOUND` | The source or target folder is missing, or the server rejects it without giving details (`detail.reason` = `missing`). |
| `MAIL_PROTOCOL` | The server rejects a folder and gives a reason, e.g. missing permissions (`detail.reason` = `refused`). |

Plus the connection errors (see the module introduction).

#### Example

Move to the trash:

```fm
GFM ( "Mail.Move" ; $account ; "INBOX" ; $uid ; "Trash" )
```

Returns JSON; the message is then in the folder “Trash” and has a new UID there.

#### Notes

With `copy+delete` on a server without the UIDPLUS extension, the final deletion removes all messages of the source folder that were marked for deletion (as with `Mail.Delete`).

#### Replaces

Mailit had no dedicated function for this.

### Mail.Parse

```fm
Mail.Parse ( eml { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2 · Example results checked on: macOS

Reads a saved message (EML) and splits it into header data, text, HTML and attachments.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `eml` | Container, path or text | the message: as a container, as a path to an EML file (native or FileMaker path) or as the text of the message |
| `options` (optional) | JSON | `attachments`: `meta` (default), `base64`, `save` or `none` as with `Mail.Fetch`; `saveDir`: native, absolute folder for `save`; `headers`: 0 = without the list of all headers |

#### Return value

JSON:

| Key | Content |
|---|---|
| `messageId` | Message-ID without angle brackets |
| `subject` | Subject |
| `date` | Date according to RFC 3339, e.g. `2026-12-11T09:30:00+01:00` |
| `from`, `to`, `cc`, `bcc`, `replyTo` | each a list of `name` and `address` |
| `inReplyTo`, `references` | Lists of Message-IDs |
| `text` | Text version; if there is only HTML, derived from the HTML |
| `textFromHtml` | `true` if `text` comes from the HTML |
| `html` | HTML version or empty |
| `size` | Size in bytes |
| `headers` | all headers as a list of `name` and `value` |
| `hasAttachments` | `true` if the message has attachments |
| `attachments` | for each attachment `index`, `filename`, `contentType`, `size`, `contentId`, `inline` and, depending on the option, `base64` or `path` |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `eml` is empty. |
| `INVALID_PARAMETER` | `eml` is JSON instead of a message, the container does not contain a file, or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | `attachments` unknown, `save` without `saveDir`, `saveDir` not absolute. |
| `MAIL_NOT_FOUND` | The EML file is missing. |
| `MAIL_PARSE` | The message cannot be read. |
| `MAIL_IO` | The file cannot be read, or an attachment cannot be saved. |
| `MAIL_ENGINE` | The Mail Engine is missing, does not start or has crashed. |

#### Example

Build a message and read it back:

```fm
Let ( [
  ~message = JSONSetElement ( "{}" ;
    [ "from" ; "anna@test.local" ; JSONString ] ;
    [ "to" ; "bert@test.local" ; JSONString ] ;
    [ "subject" ; "Als EML-Container gesendet" ; JSONString ] ;
    [ "text" ; "Zeile 1¶Zeile 2 mit Ümlaut" ; JSONString ] ) ;
  ~eml = Base64Decode ( JSONGetElement ( GFM ( "Mail.Build" ; ~message ) ; "raw" ) ; "brief.eml" )
] ;
  JSONGetElement ( GFM ( "Mail.Parse" ; ~eml ) ; "subject" )
)
```

Result: `Als EML-Container gesendet`

#### Notes

Single-line text that looks like a path is treated as a path: starting with `/`, with a drive letter (`C:\…`, `C:/…`), as a network path (`\\Server\…`) or as a FileMaker path (`file:`, `filemac:` …). Other text is treated as the message itself.

An attachment that is itself a message is named `nachricht-1.eml` etc. if it has no name of its own; other attachments without a name are named `anhang-1` etc.

#### Replaces

Mailit: parsing a saved message (text, HTML, contacts, attachments).

### Mail.POP3Delete

```fm
Mail.POP3Delete ( account ; numbers { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Deletes messages on a POP3 server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | POP3 account (see the module introduction) |
| `numbers` | Text or JSON | message numbers from `Mail.POP3List`, several separated by commas, spaces or ¶, or as a JSON array; empty if you use `options.uids` |
| `options` (optional) | JSON | `uids`: unique identifiers (UIDL) instead of numbers, one per line or as a JSON array |

#### Return value

JSON with `deleted` (`num` and `uid` for each deleted message) and `missing` (numbers or UIDLs that do not exist).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` is empty. |
| `INVALID_PARAMETER` | `account` or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, neither numbers nor UIDLs specified, a number is invalid. |

Plus the connection errors (see the module introduction).

#### Example

Delete via the UIDL that was saved when fetching:

```fm
GFM ( "Mail.POP3Delete" ; $account ; "" ; JSONSetElement ( "{}" ; "uids" ; $uidl ; JSONString ) )
```

Returns JSON; `deleted` lists the deleted message.

#### Notes

The server only deletes when gFM Core logs out at the end of the call. If the call is aborted with an error before that, everything is kept.

Message numbers are only valid for one session and can shift afterwards. It is therefore better to delete via the UIDL.

#### Replaces

Mailit: deleting POP3 messages on the server.

### Mail.POP3Fetch

```fm
Mail.POP3Fetch ( account ; numbers { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Fetches messages from a POP3 server and parses them like `Mail.Parse`. The messages remain on the server.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | POP3 account (see the module introduction) |
| `numbers` | Text or JSON | message numbers from `Mail.POP3List`, several separated by commas, spaces or ¶, or as a JSON array; empty if you use `options.uids` |
| `options` (optional) | JSON | `uids` (UIDLs instead of numbers, one per line or as a JSON array) as well as `parse`, `attachments`, `saveDir`, `saveEml`, `includeRaw` and `headers` as with `Mail.Fetch` |

#### Return value

JSON with `messages` (for each message the details from `Mail.Parse`, plus `num`, `uid` (UIDL), `size`, `raw` with `includeRaw` and `emlPath` with `saveDir`) and `missing` (numbers or UIDLs that do not exist).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` is empty. |
| `INVALID_PARAMETER` | `account` or `options` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, neither numbers nor UIDLs specified, a number is invalid, `attachments` unknown, `saveDir` not absolute. |
| `MAIL_PARSE` | A message cannot be read. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "Mail.POP3Fetch" ; $account ; "1" )
```

Returns JSON with the first message of the mailbox in `messages[0]`.

#### Notes

The engine saves EML files with the UIDL as their name (`<uidl>.eml`), or as `pop3-<number>.eml` if there is no UIDL. A message may be at most 200 MB in size.

POP3 has no read flag. Keep track yourself of which messages have already been fetched, using the UIDL from `Mail.POP3List`.

#### Replaces

Mailit: fetching messages via POP3.

### Mail.POP3List

```fm
Mail.POP3List ( account )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Lists all messages of a POP3 mailbox with number, size and unique identifier (UIDL).

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | POP3 account (see the module introduction) |

#### Return value

JSON with `count` and `messages`, for each message `num` (number in this session), `size` (bytes) and `uid` (UIDL; empty if the server does not support UIDL).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete. |

Plus the connection errors (see the module introduction).

#### Example

```fm
JSONGetElement ( GFM ( "Mail.POP3List" ; $account ) ; "count" )
```

Returns the number of messages in the mailbox.

#### Replaces

Mailit: determining new POP3 messages.

### Mail.RenameFolder

```fm
Mail.RenameFolder ( account ; folder ; newName )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 3

Renames an IMAP folder or moves it within the folder hierarchy.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | current name |
| `newName` | Text | new name; subfolders with the server's delimiter |

#### Return value

JSON with `folder` (previous name) and `target` (new name).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account`, `folder` or `newName` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | The folder is `INBOX` (protected), the account is incomplete, or a name contains control characters. |
| `MAIL_NOT_FOUND` | The folder is missing (`detail.reason` = `missing`). |
| `MAIL_PROTOCOL` | The new name already exists (`detail.reason` = `exists`), or the server refuses for another reason (`refused`). `detail.target` gives the new name. |

Plus the connection errors (see the module introduction).

#### Example

```fm
GFM ( "Mail.RenameFolder" ; $account ; "Invoices 2026" ; "Invoices 2026 done" )
```

Returns `{"folder":"Invoices 2026","target":"Invoices 2026 done"}` if the server has renamed the folder.

### Mail.Request

```fm
Mail.Request ( request { ; timeoutMs } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Sends any request as JSON to the Mail Engine. This gives you direct access to all operations and keys of the engine.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `request` | JSON | object with `op` and the parameters of the operation |
| `timeoutMs` (optional) | Number | how long gFM Core waits for the response, default 300000 (5 minutes) |

Operations and the function they correspond to:

| `op` | Parameters | corresponds to |
|---|---|---|
| `smtp.send` | `account`, `message`, or `raw` (Base64) or `path`, `envelope`, `returnRaw` | `Mail.Send` |
| `mime.build` | `message`, `path` | `Mail.Build` |
| `mime.parse` | `raw` (Base64) or `path`, `attachments`, `saveDir`, `headers` | `Mail.Parse` |
| `address.validate` | `address` | `Mail.ValidateAddress` |
| `imap.folders` | `account`, `status` | `Mail.Folders` |
| `imap.status` | `account`, `folder` | `Mail.Status` |
| `imap.list` | `account`, `folder` and the options of `Mail.List` | `Mail.List` |
| `imap.fetch` | `account`, `folder`, `uids` (or `uid`) and the options of `Mail.Fetch` | `Mail.Fetch` |
| `imap.append` | `account`, `folder`, `message` or `raw`/`path`, `flags`, `date` | `Mail.Append` |
| `imap.flags` | `account`, `folder`, `uids`, `add`, `remove` | `Mail.SetFlags` |
| `imap.delete` | `account`, `folder`, `uids`, `expunge` | `Mail.Delete` |
| `imap.move`, `imap.copy` | `account`, `folder`, `uids`, `target` | `Mail.Move`, `Mail.Copy` |
| `imap.createFolder`, `imap.deleteFolder`, `imap.renameFolder` | `account`, `folder`, `target` (renaming only) | folder management |
| `imap.close` | optional `account` | `Mail.Close` |
| `pop3.list`, `pop3.fetch`, `pop3.delete` | `account`, `nums` or `uids` and the options of `Mail.POP3Fetch` | `Mail.POP3List`, `Mail.POP3Fetch`, `Mail.POP3Delete` |
| `ping`, `policy`, `hello` | – | `{"pong": true}`, the applicable policy or the details from `Mail.Engine` |

#### Return value

The result of the operation as JSON.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `request` is empty. |
| `INVALID_PARAMETER` | `request` is not a JSON object, or `op` is missing. |
| `MAIL_INVALID_REQUEST` | Unknown operation (`detail.ops` lists all of them), or parameters missing or incorrect. |
| `MAIL_TIMEOUT` | No response within `timeoutMs`. |
| `MAIL_ENGINE` | The Mail Engine is missing, does not start or has crashed. |

Plus all errors of the respective operation.

#### Example

```fm
GFM ( "Mail.Request" ; "{\"op\": \"policy\"}" )
```

Returns the applicable policy, e.g. with `mode` = `test`.

#### Notes

Paths and messages are not converted here: specify paths as native, absolute paths, and messages as Base64 in `raw`.

### Mail.RequestAsync

```fm
Mail.RequestAsync ( request ; file ; script )
```

Platforms: macOS, Windows, Linux · FileMaker Server: no · Status: stable · Parameters: 3

Sends a request like `Mail.Request` in the background. The function returns immediately; when the response arrives, gFM Core calls a script and passes the response to it as the script parameter. This keeps FileMaker usable while sending or during large fetches.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `request` | JSON | object with `op` and the parameters (see `Mail.Request`) |
| `file` | Text | file that contains the script; empty = current file |
| `script` | Text | name of the script that receives the response |

#### Return value

The ID of the request as text, e.g. `a7`.

The script receives the complete response of the engine as JSON as its parameter:

- Success: `{"id": "a7", "ok": true, "result": {…}}`
- Error: `{"id": "a7", "ok": false, "error": {"code": "MAIL_AUTH", "message": "…", "detail": {…}}}`

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `request` or `script` is empty. |
| `INVALID_PARAMETER` | `request` is not a JSON object, or `op` is missing. |
| `MAIL_ENGINE` | The Mail Engine is missing or does not start. |

Errors of the operation itself are not returned as the result but in the script parameter (`ok` = `false`).

#### Example

Send in the background:

```fm
GFM ( "Mail.RequestAsync" ; JSONSetElement ( "{}" ;
  [ "op" ; "smtp.send" ; JSONString ] ;
  [ "account" ; $smtpAccount ; JSONObject ] ;
  [ "message" ; $message ; JSONObject ]
) ; "" ; "Sending completed" )
```

Returns the request ID. The script “Sending completed” later checks `JSONGetElement ( Get ( ScriptParameter ) ; "ok" )`.

#### Notes

The script runs as soon as FileMaker is idle, i.e. when no other script is running. Use the `id` to match each response to its request.

If the file contains the extended privilege `fmplugin`, the privilege set of the logged-in account needs it so that gFM Core may call the script. Otherwise, FileMaker rejects the call with error 825.

The function is not available on FileMaker Server (`NOT_SUPPORTED_ON_SERVER`). Scripts run in the background there anyway; use the other functions.

#### Replaces

Mailit: sending and fetching in separate threads with a completion script.

### Mail.Send

```fm
Mail.Send ( account ; message { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Sends a message via SMTP. You pass the message as JSON or as a finished EML message.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | SMTP account (see the module introduction) |
| `message` | JSON, container, path or text | JSON object (see the module introduction) or a finished message in EML format: as a container, as a path to an EML file (native or FileMaker path) or as text |
| `options` (optional) | JSON | `returnRaw`: 1 = return the sent message as Base64 in `raw`. `envelope`: EML only, `{"from": …, "to": …}` for the envelope sender and recipients; without `envelope`, From, To, Cc and Bcc from the message apply |

#### Return value

JSON:

| Key | Content |
|---|---|
| `messageId` | Message-ID with angle brackets |
| `recipients` | all recipient addresses (including Bcc), with the domain in ASCII notation |
| `size` | Size of the message in bytes |
| `response` | last response from the server, e.g. `250 …` |
| `raw` | only with `returnRaw`: the sent message as Base64 |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` or `message` is empty. |
| `INVALID_PARAMETER` | `account`, the JSON message or `options` is not a JSON object, or the container does not contain a file. |
| `MAIL_INVALID_REQUEST` | Account incomplete, sender or recipient missing, an address is invalid, an attachment is faulty. |
| `MAIL_NOT_FOUND` | The EML file or an attachment file is missing. |
| `MAIL_PARSE` | The EML message cannot be read. |
| `MAIL_REJECTED` | The server permanently rejects recipients or the message; `detail.smtpStatus` gives the SMTP code. |

Plus the connection errors (see the module introduction). With `MAIL_POLICY`, `detail.blocked` lists the blocked recipients.

#### Example

Send a message with a PDF attachment from a container:

```fm
Let ( [
  ~account = JSONSetElement ( "{}" ;
    [ "host" ; "smtp.example.com" ; JSONString ] ;
    [ "security" ; "starttls" ; JSONString ] ;
    [ "user" ; "erika@muster.example" ; JSONString ] ;
    [ "password" ; $password ; JSONString ] ) ;
  ~message = JSONSetElement ( "{}" ;
    [ "from" ; "Erika Muster <erika@muster.example>" ; JSONString ] ;
    [ "to" ; "Max Beispiel <max@example.com>" ; JSONString ] ;
    [ "subject" ; "Your invoice R-2026-001" ; JSONString ] ;
    [ "text" ; "Hello,¶¶please find your invoice attached.¶¶Kind regards" ; JSONString ] ;
    [ "attachments[0].filename" ; "Rechnung R-2026-001.pdf" ; JSONString ] ;
    [ "attachments[0].base64" ; Base64Encode ( $pdf ) ; JSONString ] )
] ;
  GFM ( "Mail.Send" ; ~account ; ~message )
)
```

Returns JSON with `messageId` and the server's response. In test mode (without `mail-policy.json`), you get `MAIL_POLICY` instead, because `smtp.example.com` is not localhost.

#### Notes

The engine builds the message and checks all addresses before it connects. Only then does it check the server and recipients against the policy and establish the connection.

A JSON message must begin with `{`. Single-line text that looks like a path (starting with `/`, `C:\…`, `C:/…` or `\\Server\…`, or a FileMaker path) is treated as a path to an EML file; other text is treated as the message itself.

The engine converts international domains (e.g. with umlauts) to ASCII notation. For umlauts in the part before the @, the server must support SMTPUTF8.

#### Replaces

Mailit: composing a message and sending it via SMTP. MBS: SMTP sending via CURL with `SetOptionUseSSL` and `SetOptionMail…`.

### Mail.SetFlags

```fm
Mail.SetFlags ( account ; folder ; uids ; add { ; remove } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 4–5

Sets or removes flags on IMAP messages, e.g. read, flagged, answered, or custom keywords.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` | Text | folder; empty = `INBOX` |
| `uids` | Text or JSON | UIDs of the messages, several separated by commas, spaces or ¶, or as a JSON array |
| `add` | Text or JSON | flags to set; one per line or as a JSON array; empty if you only remove flags |
| `remove` (optional) | Text or JSON | flags to remove |

Write system flags as `\Seen`, `\Answered`, `\Flagged`, `\Deleted`, `\Draft`, in English without the backslash (`seen` …) or in German as `gelesen`, `beantwortet`, `markiert`, `gelöscht`, `entwurf`; case does not matter (`Gelöscht` also works). In a FileMaker calculation, the backslash is doubled: `"\\Deleted"`. Other words (e.g. `$Done`) are set by the function as custom keywords, provided the server allows them. Custom keywords consist only of ASCII characters, without spaces and without `( ) { % * " \ ]`; otherwise the result is `MAIL_INVALID_REQUEST`.

#### Return value

JSON with `folder` and `uids`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` or `uids` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete, a UID is invalid, a flag is invalid, or `add` and `remove` are both empty. |
| `MAIL_NOT_FOUND` | The folder is missing. |

Plus the connection errors (see the module introduction).

#### Example

Mark as read and done, and remove the flag “flagged”:

```fm
GFM ( "Mail.SetFlags" ; $account ; "INBOX" ; $uid ; "seen¶$Done" ; "flagged" )
```

Returns JSON with folder and UIDs.

#### Replaces

Mailit: setting IMAP flags.

### Mail.Status

```fm
Mail.Status ( account { ; folder } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Returns the counters of an IMAP folder without reading any messages: how many messages, how many unread, next UID.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `account` | JSON | IMAP account (see the module introduction) |
| `folder` (optional) | Text | folder; empty or omitted = `INBOX` |

#### Return value

JSON:

| Key | Content |
|---|---|
| `folder` | the folder |
| `exists` | Number of messages |
| `unseen` | Number of unread messages |
| `recent` | Number of newly arrived messages |
| `uidNext` | UID that the next new message receives |
| `uidValidity` | Identifier of the UID assignment; if it changes, old UIDs are invalid |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `account` is empty. |
| `INVALID_PARAMETER` | `account` is not a JSON object. |
| `MAIL_INVALID_REQUEST` | Account incomplete. |
| `MAIL_NOT_FOUND` | The folder is missing. |

Plus the connection errors (see the module introduction).

#### Example

```fm
JSONGetElement ( GFM ( "Mail.Status" ; $account ) ; "unseen" )
```

Returns the number of unread messages in the inbox.

#### Notes

If `uidNext` is greater than the last remembered UID plus 1, there are new messages. This is faster than `Mail.List`.

### Mail.ValidateAddress

```fm
Mail.ValidateAddress ( address )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1 · Example results checked on: macOS

Checks the syntax of an e-mail address and returns details as JSON: whether it is valid, the address in ASCII notation, the display name and, in case of an error, the reason.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `address` | Text | the address, also in the form `Name <address>` |

#### Return value

JSON:

| Key | Content |
|---|---|
| `valid` | `true` if the address is written validly |
| `address` | the address with the domain in ASCII notation (international domains as `xn--…`); empty if invalid |
| `display` | the address with the domain in Unicode notation; empty if invalid |
| `name` | the display name from `Name <address>`, without quotation marks; otherwise empty |
| `smtputf8` | `true` if the part before the @ contains non-ASCII characters (the server must then support SMTPUTF8) |
| `reason` | the reason in words if the address is invalid, e.g. “@ fehlt” (@ missing) or “Domain ohne Punkt” (domain without a dot); otherwise empty |

An invalid address is **not an error** in terms of the error codes: the function reports it via `valid` and `reason`.

#### Errors

| Code | When |
|---|---|
| `MAIL_TIMEOUT` | The engine does not respond within 30 seconds. |
| `MAIL_ENGINE` | The Mail Engine is missing, does not start or has crashed. |

#### Example

Read the display name from an address:

```fm
JSONGetElement ( GFM ( "Mail.ValidateAddress" ; "Anna <anna@test.local>" ) ; "name" )
```

Result: `Anna`

An international domain:

```fm
JSONGetElement ( GFM ( "Mail.ValidateAddress" ; "info@müller.example" ) ; "address" )
```

Returns `info@xn--mller-kva.example`, the notation that SMTP servers expect.

#### Notes

The check follows RFC 5321 and 5322, in a practical way and without network access:

- at most 254 characters, at most 64 before the @; no control characters
- before the @, no dot at the beginning, at the end or twice in a row; spaces only in quotation marks (`"a b"@example.com`)
- the domain needs a dot; each part at most 63 characters, not starting or ending with `-`; the top-level domain must not consist of digits only
- IP addresses in square brackets are allowed (`x@[192.0.2.1]`, `x@[IPv6:2001:db8::1]`)

The check does not tell you whether the domain or the mailbox exists.

#### Replaces

Mailit: address validation. New are the display name and the ASCII notation of international domains.

## MySQL module

Connections to MySQL and MariaDB servers: connect, query, write data, transactions. No MySQL client library and no ODBC driver is needed on the computer.

**Platforms:** currently macOS and Linux, also on FileMaker Server (except `MySQL.RequestAsync`). On Windows, the functions return `NOT_SUPPORTED_ON_PLATFORM`.

**SQL Engine:** The work is done by a separate program, the SQL Engine. It is part of the plug-in: on macOS it is located in the plug-in bundle; on Linux it is contained in the plug-in file and is unpacked into the gFM Core settings folder on first use. It starts on the first call of a `MySQL` function and keeps the connections open. Networking, TLS and the MySQL protocol thus run outside FileMaker: a server that hangs blocks only the engine. If the engine crashes, the next call restarts it; the open connections are then lost.

**Connection handle:** `MySQL.Connect` returns a number, the connection handle. All other functions receive this handle as their first parameter. Calls on the same connection run one after another; different connections run concurrently (up to 8 requests). The engine itself closes a connection that has not been used for longer than `idleMinutes` (default 60 minutes). If a connection drops, `MYSQL_CONNECTION_LOST` is returned with `detail.handleClosed`; the handle is then invalid and you connect again.

**Policy `sql-policy.json`:** On startup, the engine reads the file `sql-policy.json` from the gFM Core settings folder (macOS: `~/Library/Application Support/gFM Core`, Linux: `~/.config/gfm-core` or `$XDG_CONFIG_HOME/gfm-core`). What counts is the folder of the user account under which FileMaker or FileMaker Server runs.

- **If the file is missing or invalid, test mode applies:** connections are allowed only to `localhost`, `127.0.0.1`, `::1` and via Unix sockets.
- For live operation: `{"mode": "production"}`. All servers are then allowed as long as `allowHosts` is missing. With `allowHosts` (list, wildcards `*` and `?`), only the servers listed are allowed.
- Outside localhost, the engine requires TLS with certificate verification. A connection without TLS needs `"allowPlaintext": true`; TLS without certificate verification needs `"allowInsecureTls": true`.
- Blocked targets result in `MYSQL_POLICY` before a connection is established.
- The engine reads the file only on startup. After a change, stop the engine with `MySQL.EngineStop`.

```json
{"mode": "production", "allowHosts": ["db.example.com"]}
```

**Values:**

- Integers are returned as JSON numbers. `DECIMAL`, `FLOAT` and `DOUBLE` are returned as JSON numbers with their text unchanged, without rounding.
- Dates as `YYYY-MM-DD`, timestamps as `YYYY-MM-DD hh:mm:ss` (with fractions `.ffffff` if present), times as `[-]hh:mm:ss`. `JSON` columns are returned as text, `NULL` as `null`.
- Binary columns are returned as Base64.
- Every connection works with `utf8mb4`.

**Parameters:** Do not insert values into the SQL text; pass them as parameters instead: as a JSON array for `?` or as a JSON object for `:name`. A single value can also be passed directly; a FileMaker number then stays a number, even with a German decimal comma. In JSON, text stays text and numbers stay numbers (decimals exactly), `true`/`false` become 1/0, `null` becomes `NULL`, `{"base64": "…"}` becomes a binary value, and other objects and arrays become JSON text. Pass dates and times as text in MySQL format (`YYYY-MM-DD`), because a FileMaker date would arrive in the format of the file.

**Security:** Passwords, SQL text and values never appear in the log; the engine records only the operation, connection handle, status, row count and duration there. Do not store passwords in plain-text fields. Pass them, for example, from a variable that you fill only immediately before connecting.

**Errors:** Server errors are returned as `MYSQL_SERVER` with the server's `detail.errno` and `detail.sqlstate` (e.g. 1064 syntax error, 1146 unknown table). The engine maps some server error numbers to its own codes: rejected login, expired password and missing access to the database → `MYSQL_AUTH`; too many connections or blocked host → `MYSQL_CONNECT`; lock wait timeout (1205) and `max_execution_time` (3024) → `MYSQL_TIMEOUT`; aborted connection → `MYSQL_CONNECTION_LOST`.

### MySQL.Begin

```fm
MySQL.Begin ( handle )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Starts a transaction on the connection. All subsequent changes take effect only with `MySQL.Commit` and can be discarded with `MySQL.Rollback`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Connection handle from `MySQL.Connect` |

#### Return value

JSON `{"inTransaction": true}`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `handle` is empty. |
| `INVALID_PARAMETER` | `handle` is not a positive number. |
| `MYSQL_UNKNOWN_HANDLE` | The connection is not open (or no longer open). |
| `MYSQL_SERVER` | The server refuses. |
| `MYSQL_CONNECTION_LOST` | The connection has dropped; the handle is then invalid. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

Two postings as a single unit – as a sequence of script steps with “Set Variable”:

```fm
GFM ( "MySQL.Begin" ; $connection )
```

```fm
GFM ( "MySQL.Execute" ; $connection ; "UPDATE account SET balance = balance - ? WHERE id = ?" ; "[100, 1]" )
```

```fm
GFM ( "MySQL.Execute" ; $connection ; "UPDATE account SET balance = balance + ? WHERE id = ?" ; "[100, 2]" )
```

```fm
GFM ( "MySQL.Commit" ; $connection )
```

If a step fails, call `MySQL.Rollback` instead of `MySQL.Commit`.

#### Notes

Without `MySQL.Begin`, every statement takes effect immediately (autocommit). A transaction applies to the connection, not to the script: statements from another script on the same handle are part of it.

`MySQL.ExecuteBatch` does not create a transaction of its own within a running transaction.

#### Replaces

MBS `SQL.Commit`: With gFM Core, every statement takes effect immediately (autocommit); there is no need to commit after each statement. For several statements as a single unit, use `MySQL.Begin`, `MySQL.Commit` and `MySQL.Rollback`.

### MySQL.Close

```fm
MySQL.Close { ( handle ) }
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 0–1

Closes a connection or, without a handle, all connections.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` (optional) | Number | Connection handle; empty or omitted: all connections |

#### Return value

JSON `{"closed": n}` with the number of connections closed. An unknown or already closed handle results in `{"closed": 0}`, not in an error. If the SQL Engine is not running, the result is also `{"closed": 0}`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `handle` is not a positive number. |

#### Example

```fm
GFM ( "MySQL.Close" ; $connection )
```

Returns `{"closed":1}` if the connection was open.

#### Notes

A transaction that is still open is not committed on closing. Call `MySQL.Commit` first.

#### Replaces

MBS `SQL.FreeConnection`.

### MySQL.Commit

```fm
MySQL.Commit ( handle )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Commits the transaction started with `MySQL.Begin`. Without a running transaction, the call has no effect.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Connection handle from `MySQL.Connect` |

#### Return value

JSON `{"inTransaction": false}`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `handle` is empty. |
| `INVALID_PARAMETER` | `handle` is not a positive number. |
| `MYSQL_UNKNOWN_HANDLE` | The connection is not open (or no longer open). |
| `MYSQL_SERVER` | The server refuses. |
| `MYSQL_CONNECTION_LOST` | The connection has dropped; the changes of the transaction then do not take effect. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

```fm
GFM ( "MySQL.Commit" ; $connection )
```

Returns `{"inTransaction":false}`; the changes since `MySQL.Begin` take effect.

#### Replaces

MBS `SQL.Commit`. Without `MySQL.Begin`, the call is unnecessary, because every statement takes effect immediately.

### MySQL.Connect

```fm
MySQL.Connect ( connection { ; user ; password ; options } )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–4

Opens a connection to a MySQL or MariaDB server and returns its handle.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `connection` | Text or JSON | Server and database as `server@database`, `server:port@database`, `[::1]:port@database`, `@database` (localhost) or `/path/mysql.sock@database` (Unix socket). Or a JSON object with the keys from the table below. |
| `user` (optional) | Text | User name; overrides `user` from the JSON |
| `password` (optional) | Text | Password; overrides `password` from the JSON |
| `options` (optional) | JSON | Further keys from the table below, e.g. `{"tls": "verify", "caFile": "…"}` |

Keys of the connection details:

| Key | Meaning |
|---|---|
| `dsn` | Notation `server@database` as in the `connection` parameter |
| `host`, `port`, `database` | Individually instead of `dsn`; default port 3306 |
| `socket` | Path to a Unix socket (without TLS) |
| `user`, `password` | Login; `user` is required |
| `tls` | `off` (unencrypted), `require` (encrypted, certificate not verified), `verify_ca` (certificate chain verified), `verify` (chain and host name verified). Default: `verify`, for localhost `off` |
| `caFile` | Your own certificate authority as a PEM file (native, absolute path) for `verify_ca` and `verify` |
| `connectTimeoutMs` | Time limit for establishing the connection, 1000–120000, default 15000 |
| `readTimeoutMs` | Time limit for each response from the server, 1000–3600000, default 300000 |
| `idleMinutes` | Minutes without use after which the engine closes the connection, 1–1440, default 60 |

#### Return value

The connection handle (a number greater than 0). `MySQL.Connections` shows the server, database, TLS mode and server version.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `connection` is empty. |
| `INVALID_PARAMETER` | `connection` begins with `{` but is not a valid JSON object, or `options` is not a JSON object. |
| `MYSQL_INVALID_REQUEST` | Server or user missing, invalid port, unknown `tls`, or `caFile` not found. |
| `MYSQL_POLICY` | The policy blocks the server or the TLS mode. |
| `MYSQL_CONNECT` | Server not reachable, name cannot be resolved, connection refused or too many connections. |
| `MYSQL_TLS` | TLS negotiation or certificate verification failed, or the server does not support TLS or requires it; for certificate errors, `detail.hint` names possible causes. |
| `MYSQL_AUTH` | Login rejected, no privileges for the database, or authentication method not supported. |
| `MYSQL_TIMEOUT` | The server does not respond within the time limit. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

```fm
GFM ( "MySQL.Connect" ; "db.example.com@shop" ; "erika" ; $password )
```

Returns the connection handle, e.g. 1. Without a policy for live operation, the result is `MYSQL_POLICY`, because `db.example.com` is not localhost.

With a custom port and your own certificate authority:

```fm
GFM ( "MySQL.Connect" ; "db.example.com:3307@shop" ; "erika" ; $password ; JSONSetElement ( "{}" ; [ "tls" ; "verify" ; JSONString ] ; [ "caFile" ; "/etc/ssl/muster-ca.pem" ; JSONString ] ) )
```

#### Notes

**TLS on macOS:** Certificate verification is performed by the system. macOS rejects server certificates with a validity period of more than 825 days and requires the host name or IP address in the `subjectAltName`. The certificates that MySQL generates itself during installation are valid for ten years and therefore fail with `verify` and `verify_ca`. Remedy: a server certificate from your own certificate authority with a validity period of at most 825 days, specified with `caFile`. Alternatively, `tls` = `require` (encrypted, without certificate verification); outside localhost, this requires `"allowInsecureTls": true` in the policy.

With `caching_sha2_password` without TLS, the engine fetches the server's public key and encrypts the password with it.

`LOAD DATA LOCAL INFILE` receives an empty file from the engine: the engine does not read files for the server.

#### Replaces

MBS `SQL.NewConnection`, `SQL.SetClient`, `SQL.SetConnectionOption` and `SQL.Connect` in one call. The notation `server@database` stays the same. There is no equivalent for `SQL.SetClient`, because only MySQL/MariaDB is supported.

### MySQL.Connections

```fm
MySQL.Connections
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Lists the open connections of the SQL Engine, without passwords.

#### Parameters

None

#### Return value

A JSON array with one object per connection:

| Key | Content |
|---|---|
| `handle` | Connection handle |
| `host`, `port`, `database`, `user` | Target and user (`port` is `null` for a Unix socket) |
| `tls` | TLS mode: `off`, `require`, `verify_ca` or `verify` |
| `serverVersion`, `connectionId` | Version of the server and connection ID on the server |
| `openSeconds`, `idleSeconds` | Seconds since connecting or since last use |
| `inTransaction` | `true` while a transaction started with `MySQL.Begin` is running |

If the SQL Engine is not running, the result is `[]`.

#### Errors

| Code | When |
|---|---|
| `MYSQL_ENGINE` | The SQL Engine has crashed. |

#### Example

```fm
ValueCount ( JSONListKeys ( GFM ( "MySQL.Connections" ) ; "" ) )
```

Returns the number of open connections.

### MySQL.Engine

```fm
MySQL.Engine
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Shows the state of the SQL Engine: whether it is running, which version it is and which policy applies. The call does not start the engine.

#### Parameters

None

#### Return value

JSON:

| Key | Content |
|---|---|
| `running` | `true` if the engine is running |
| `pid` | Process ID, otherwise `null` |
| `path` | Path of the program |
| `starts` | How often gFM Core has started the engine since the plug-in was loaded |
| `pendingAsync` | Number of pending requests from `MySQL.RequestAsync` |
| `hello` | Only while it is running: `engine`, `version`, `protocol`, `pid`, `drivers`, `ops` (all operations) and `policy` with `mode` (`test` or `production`), `allowHosts`, `allowPlaintext`, `allowInsecureTls` and `source` (path of the policy or `default`) |

#### Errors

No errors of its own.

#### Example

```fm
JSONGetElement ( GFM ( "MySQL.Engine" ) ; "hello.policy.mode" )
```

Returns `production` or `test` if the engine is running.

### MySQL.EngineStop

```fm
MySQL.EngineStop
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Stops the SQL Engine and closes all connections in the process. The next call of a `MySQL` function restarts it.

#### Parameters

None

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "MySQL.EngineStop" )
```

#### Notes

This is necessary after a change to `sql-policy.json`, because the engine reads the policy only on startup. All connection handles become invalid; open transactions are not committed. Pending requests from `MySQL.RequestAsync` receive an error response with `MYSQL_ENGINE` in the callback.

### MySQL.Execute

```fm
MySQL.Execute ( handle ; sql { ; parameters ; options } )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–4

Executes a statement that changes data or tables: INSERT, UPDATE, DELETE, CREATE and others. Without parameters, a single call may also contain several statements separated by semicolons.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Connection handle from `MySQL.Connect` |
| `sql` | Text | The statement; values as `?` or `:name` |
| `parameters` (optional) | JSON or value | JSON array for `?`, JSON object for `:name`, or a single value (see the module introduction) |
| `options` (optional) | JSON | `timeoutMs`: how long gFM Core waits for the response, default 330000 (5.5 minutes) |

#### Return value

JSON:

| Key | Content |
|---|---|
| `affectedRows` | Number of affected rows (the sum for several statements) |
| `lastInsertId` | ID from `AUTO_INCREMENT` of the last inserted row, otherwise `null` |
| `warnings` | Number of warnings |
| `warningList` | Only if there are warnings: up to 20 entries with `level`, `code`, `message`, only from the last statement |
| `info` | Additional message from the server, if it provides one |
| `resultSets` | Number of results (one per statement) |
| `ms` | Duration in milliseconds |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `handle` or `sql` is empty. |
| `INVALID_PARAMETER` | `handle` is not a positive number, `parameters` begins with `[` or `{` but is not valid JSON, or `options` is not a JSON object. |
| `MYSQL_INVALID_REQUEST` | The number of parameters does not match the statement (`detail.expected`, `detail.given`), or `?` and `:name` are mixed. |
| `MYSQL_UNKNOWN_HANDLE` | The connection is not open (or no longer open). |
| `MYSQL_SERVER` | The server rejects the statement; `detail.errno` and `detail.sqlstate` give the reason. |
| `MYSQL_TIMEOUT` | Time limit, lock wait timeout or `max_execution_time` exceeded, or gFM Core did not receive a response within `timeoutMs`. |
| `MYSQL_CONNECTION_LOST` | The connection has dropped; the handle is then invalid. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

Create a customer and read the new ID:

```fm
JSONGetElement ( GFM ( "MySQL.Execute" ; $connection ; "INSERT INTO customer (name, city) VALUES (?, ?)" ; JSONSetElement ( "[]" ; [ 0 ; "Erika Muster" ; JSONString ] ; [ 1 ; "Berlin" ; JSONString ] ) ) ; "lastInsertId" )
```

Returns the ID assigned by the server.

Named parameters:

```fm
GFM ( "MySQL.Execute" ; $connection ; "UPDATE customer SET city = :city WHERE id = :id" ; JSONSetElement ( "{}" ; [ "city" ; "Hamburg" ; JSONString ] ; [ "id" ; 42 ; JSONNumber ] ) )
```

Returns JSON; `affectedRows` gives the number of changed rows.

#### Notes

With parameters, the statement runs as a prepared statement; values never get into the SQL text. Without parameters, it runs as text. So always pass values from fields as parameters, never with `&` in the SQL text.

A single text that begins with `[` or `{` is read as JSON. Pass such values in a JSON array.

#### Replaces

MBS `SQL.NewCommand`, `SQL.Execute` and `SQL.FreeCommand` in one call, without a command object. FileMaker numbers with a German decimal comma arrive correctly.

### MySQL.ExecuteBatch

```fm
MySQL.ExecuteBatch ( handle ; sql ; rows { ; options } )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 3–4

Executes a statement for many parameter rows, e.g. to insert many records. By default, this happens in a transaction: if one row fails, none of them takes effect.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Connection handle from `MySQL.Connect` |
| `sql` | Text | The statement with `?` or `:name` |
| `rows` | JSON | Array of parameter rows; each row is an array (for `?`) or an object (for `:name`) |
| `options` (optional) | JSON | `transaction`: 1 (default) = all rows in a transaction of their own, 0 = each row takes effect immediately. `timeoutMs`: how long gFM Core waits, default 330000 |

#### Return value

JSON:

| Key | Content |
|---|---|
| `affectedRows` | Sum of the affected rows |
| `rows` | Number of parameter rows |
| `lastInsertId` | Last ID from `AUTO_INCREMENT`, otherwise `null` |
| `transaction` | `true` if the function used a transaction of its own |
| `ms` | Duration in milliseconds |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `handle`, `sql` or `rows` is empty. |
| `INVALID_PARAMETER` | `handle` is not a positive number, `rows` is not a JSON array, or `options` is not a JSON object. |
| `MYSQL_INVALID_REQUEST` | A row is neither an array nor an object or does not match the statement; `detail.row` gives the row (starting at 1). |
| `MYSQL_UNKNOWN_HANDLE` | The connection is not open (or no longer open). |
| `MYSQL_SERVER` | The server rejects a row. `detail.row` gives the row; `detail.rolledBack` indicates whether the function's own transaction was rolled back. |
| `MYSQL_TIMEOUT` | Time limit or lock wait timeout exceeded. |
| `MYSQL_CONNECTION_LOST` | The connection has dropped; the handle is then invalid. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

```fm
GFM ( "MySQL.ExecuteBatch" ; $connection ; "INSERT INTO product (sku, stock) VALUES (?, ?)" ; "[[\"A-100\", 12], [\"A-200\", 0], [\"A-300\", 5]]" )
```

Returns JSON with `affectedRows` 3 and `rows` 3.

#### Notes

If a transaction is already running on the connection (`MySQL.Begin`), the rows belong to it. The function then does not create a transaction of its own and does not roll back on an error; you decide that with `MySQL.Commit` or `MySQL.Rollback`.

The statement is prepared once and executed for each row, all in a single call.

#### Replaces

Several MBS calls of `SQL.Execute` for rows of the same kind.

### MySQL.Ping

```fm
MySQL.Ping ( handle )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Checks whether the connection still exists.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Connection handle from `MySQL.Connect` |

#### Return value

JSON `{"alive": true, "ms": n}` with the response time in milliseconds. If the connection no longer exists, an error is returned.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `handle` is empty. |
| `INVALID_PARAMETER` | `handle` is not a positive number. |
| `MYSQL_UNKNOWN_HANDLE` | The connection is not open (or no longer open), e.g. closed after being idle. |
| `MYSQL_CONNECTION_LOST` | The connection has dropped; the handle is then invalid. |
| `MYSQL_TIMEOUT` | The server does not respond in time. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

```fm
JSONGetElement ( GFM ( "MySQL.Ping" ; $connection ) ; "alive" )
```

Returns 1 if the connection exists.

#### Notes

After `MYSQL_UNKNOWN_HANDLE` or `MYSQL_CONNECTION_LOST`, connect again with `MySQL.Connect`.

### MySQL.Query

```fm
MySQL.Query ( handle ; sql { ; parameters ; options } )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–4

Executes a query and returns columns and rows as JSON or, like `ExecuteSQL`, as text.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Connection handle from `MySQL.Connect` |
| `sql` | Text | The query; values as `?` or `:name` |
| `parameters` (optional) | JSON or value | JSON array for `?`, JSON object for `:name`, or a single value (see the module introduction) |
| `options` (optional) | JSON | See below |

Options:

| Key | Meaning |
|---|---|
| `format` | `rows` (default): each row is an array; `objects`: each row is an object with the column names; `text`: text as with `ExecuteSQL` |
| `maxRows` | At most this many rows, default 100000 |
| `columnSeparator`, `rowSeparator` | Separators for `text`; default tab and ¶. They may be several characters long. |
| `timeoutMs` | How long gFM Core waits for the response, default 330000 |

#### Return value

With `rows` or `objects`, JSON:

| Key | Content |
|---|---|
| `columns` | For each column `name`, `type` (e.g. `INT`, `VARCHAR`, `DECIMAL`, `DATE`), `nullable`; in addition `unsigned`, `binary` and `table` where applicable |
| `rows` | The rows |
| `rowCount` | Number of rows returned |
| `truncated` | `true` if there were more than `maxRows` rows |
| `resultSets` | Number of results |
| `affectedRows` | Only if the statements changed rows |
| `ms` | Duration in milliseconds |

With `text`, only the text; `NULL` becomes empty text.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `handle` or `sql` is empty. |
| `INVALID_PARAMETER` | `handle` is not a positive number, `parameters` begins with `[` or `{` but is not valid JSON, or `options` is not a JSON object. |
| `MYSQL_INVALID_REQUEST` | Unknown `format`, number of parameters does not match, `?` and `:name` mixed. |
| `MYSQL_UNKNOWN_HANDLE` | The connection is not open (or no longer open). |
| `MYSQL_SERVER` | The server rejects the query; `detail.errno` and `detail.sqlstate` give the reason. |
| `MYSQL_TIMEOUT` | Time limit or `max_execution_time` exceeded, or gFM Core did not receive a response within `timeoutMs`. |
| `MYSQL_CONNECTION_LOST` | The connection has dropped; the handle is then invalid. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

A single value as the parameter, result as objects:

```fm
GFM ( "MySQL.Query" ; $connection ; "SELECT id, name FROM customer WHERE city = ? ORDER BY name" ; "Berlin" ; "{\"format\": \"objects\"}" )
```

Returns JSON; for each customer, `rows` contains an object such as `{"id": 42, "name": "Erika Muster"}`.

As text, for example for a value list:

```fm
GFM ( "MySQL.Query" ; $connection ; "SELECT name FROM customer WHERE city = ?" ; "Berlin" ; "{\"format\": \"text\"}" )
```

Returns the names, one per line.

#### Notes

With several statements in one call, the function returns the rows of the first result that has columns.

`maxRows` protects against very large results. If `truncated` is `true`, narrow down the query or read in parts (`LIMIT`).

#### Replaces

MBS `SQL.NewCommand`, `SQL.Execute`, `SQL.FetchNext` and `SQL.GetFieldAsText`: the query returns all rows at once.

### MySQL.Request

```fm
MySQL.Request ( request { ; timeoutMs } )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Sends any request as JSON to the SQL Engine. This gives you direct access to all operations and keys of the engine, including those without a function of their own.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `request` | JSON | Object with `op` and the parameters of the operation |
| `timeoutMs` (optional) | Number | How long gFM Core waits for the response, default 330000 |

Operations:

| `op` | Parameters | Result |
|---|---|---|
| `mysql.connect` | `connection` (object as with `MySQL.Connect`) | `handle`, `host`, `port`, `database`, `user`, `tls`, `serverVersion`, `connectionId`, `connectMs` |
| `mysql.execute` | `handle`, `sql`, `params`; with `batch` (rows) and `transaction` as with `MySQL.ExecuteBatch` | As with `MySQL.Execute` or `MySQL.ExecuteBatch` |
| `mysql.query` | `handle`, `sql`, `params`, `format`, `maxRows`, `columnSeparator`, `rowSeparator` | As with `MySQL.Query` (for `text`, the JSON with the key `text`) |
| `mysql.begin`, `mysql.commit`, `mysql.rollback` | `handle` | `inTransaction` |
| `mysql.ping` | `handle` | `alive`, `ms` |
| `mysql.close` | `handle` or `all: true` | `closed` |
| `mysql.list` | – | `connections` |
| `ping`, `policy`, `hello` | – | `{"pong": true}`, the policy in effect, or the details from `MySQL.Engine` |

#### Return value

The result of the operation as JSON.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `request` is empty. |
| `INVALID_PARAMETER` | `request` is not a JSON object or `op` is missing. |
| `MYSQL_INVALID_REQUEST` | Unknown operation (`detail.ops` lists all of them) or parameters missing or incorrect. |
| `MYSQL_TIMEOUT` | No response within `timeoutMs`. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

In addition, all errors of the respective operation.

#### Example

Connect and receive all details of the connection:

```fm
GFM ( "MySQL.Request" ; JSONSetElement ( "{}" ; [ "op" ; "mysql.connect" ; JSONString ] ; [ "connection.dsn" ; "db.example.com@shop" ; JSONString ] ; [ "connection.user" ; "erika" ; JSONString ] ; [ "connection.password" ; $password ; JSONString ] ) )
```

Returns JSON with `handle`, `serverVersion`, `tls` and `connectMs`.

#### Notes

Parameters are not converted here: specify numbers as JSON numbers (`JSONNumber`) and paths as native paths.

### MySQL.RequestAsync

```fm
MySQL.RequestAsync ( request ; file ; script )
```

Platforms: macOS, Linux · FileMaker Server: no · Status: stable · Parameters: 3

Sends a request like `MySQL.Request` in the background. The function returns immediately; when the response has arrived, gFM Core calls a script and passes it the response as the script parameter.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `request` | JSON | Object with `op` and the parameters (see `MySQL.Request`) |
| `file` | Text | File that contains the script; empty = current file |
| `script` | Text | Name of the script that receives the response |

#### Return value

The ID of the request as text, e.g. `a12`.

The script receives the complete response of the engine as JSON in its parameter:

- Success: `{"id": "a12", "ok": true, "result": {…}}`
- Error: `{"id": "a12", "ok": false, "error": {"code": "MYSQL_SERVER", "message": "…", "detail": {…}}}`

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `request` or `script` is empty. |
| `INVALID_PARAMETER` | `request` is not a JSON object or `op` is missing. |
| `MYSQL_ENGINE` | The SQL Engine is missing or does not start. |

Errors of the operation itself are not returned as the result but in the script parameter (`ok` = `false`).

#### Example

```fm
GFM ( "MySQL.RequestAsync" ; JSONSetElement ( "{}" ; [ "op" ; "mysql.query" ; JSONString ] ; [ "handle" ; $connection ; JSONNumber ] ; [ "sql" ; "SELECT COUNT(*) FROM orders WHERE status = 'new'" ; JSONString ] ) ; "" ; "Process MySQL response" )
```

Returns the request ID. The script “Process MySQL response” later reads the count with `JSONGetElement ( Get ( ScriptParameter ) ; "result.rows[0][0]" )`.

#### Notes

The script runs as soon as FileMaker is idle, that is, when no other script is running. Use the `id` to match the response to its request.

If the file contains the extended privilege `fmplugin`, the privilege set of the logged-in account needs it so that gFM Core may call the script. Otherwise FileMaker rejects the call with error 825.

The function is not available on FileMaker Server (`NOT_SUPPORTED_ON_SERVER`). Use `MySQL.Request` or the other functions there.

### MySQL.Rollback

```fm
MySQL.Rollback ( handle )
```

Platforms: macOS, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Discards all changes since `MySQL.Begin`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Connection handle from `MySQL.Connect` |

#### Return value

JSON `{"inTransaction": false}`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `handle` is empty. |
| `INVALID_PARAMETER` | `handle` is not a positive number. |
| `MYSQL_UNKNOWN_HANDLE` | The connection is not open (or no longer open). |
| `MYSQL_SERVER` | The server refuses. |
| `MYSQL_CONNECTION_LOST` | The connection has dropped; the handle is then invalid. |
| `MYSQL_ENGINE` | The SQL Engine is missing, does not start or has crashed. |

#### Example

```fm
GFM ( "MySQL.Rollback" ; $connection )
```

Returns `{"inTransaction":false}`; the changes since `MySQL.Begin` are discarded.

#### Notes

Without a running transaction, the call has no effect: statements in autocommit mode have already taken effect.

## OCR module

Text recognition in images: scanned receipts, photos of documents, screenshots. gFM Core uses the text recognition of the operating system and needs no language data of its own.

- **macOS:** Apple Vision (macOS 10.15 and later), with language correction.
- **Windows:** Windows.Media.Ocr (Windows 10 and 11). For each language, the Windows language pack with text recognition must be installed.

The module is not available on Linux.

### OCR.Text

```fm
OCR.Text ( image { ; languages ; mode } )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 1–3

Recognizes the text in an image and returns it line by line in reading order.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `image` | Container | The image, e.g. a scan as PNG, JPEG or TIFF |
| `languages` (optional) | Text | One or more languages, separated by `+`, `,`, `;` or ¶. Three-letter codes such as `deu`, `eng`, `fra`, `ita`, `spa`, two-letter codes such as `de`, `en`, or language identifiers such as `de-DE`. Default: `deu` |
| `mode` (optional) | Text | `accurate` (default, thorough) or `fast` (faster, less accurate). No effect on Windows |

**Language codes:** `deu`/`ger`/`de` → German, `eng`/`en` → English, `fra`/`fre`/`fr` → French, `ita`/`it` → Italian, `spa`/`es` → Spanish, `por`/`pt` → Portuguese (Brazil), `nld`/`dut` → Dutch, `pol` → Polish, `rus` → Russian, `ukr` → Ukrainian, `jpn` → Japanese, `kor` → Korean, `chi_sim` → Chinese (Simplified), `chi_tra` → Chinese (Traditional). Other values are passed unchanged to the system as a language identifier.

#### Return value

The recognized text. Each line of the image is on a line of its own (separated by ¶), from top to bottom. Pieces of text that are side by side at the same height (such as the columns of a table) are placed on one line from left to right, separated by a space. If the image contains no text, the result is empty.

#### Errors

| Code | When |
|---|---|
| `IMAGE_NOT_AN_IMAGE` | `image` is not a container, is empty or contains no image. |
| `IMAGE_DECODE_ERROR` | The image cannot be read. |
| `IMAGE_TOO_LARGE` | The image is wider or taller than 32767 pixels. |
| `INVALID_PARAMETER` | `mode` is not `accurate` or `fast`. |
| `OCR_ERROR` | None of the languages is supported (`detail.languages` lists the rejected languages, `detail.supported` the available ones), or recognition fails or, on Windows, takes longer than 120 seconds. |
| `NOT_SUPPORTED_ON_PLATFORM` | macOS earlier than 10.15. |

#### Example

Text from a scanned receipt, German and English:

```fm
GFM ( "OCR.Text" ; $scan ; "deu+eng" )
```

The result is the recognized text, one line per line of text in the scan.

Only the first line, fast recognition:

```fm
GetValue ( GFM ( "OCR.Text" ; $image ; "de-DE" ; "fast" ) ; 1 )
```

#### Notes

**Several languages:** On macOS, all specified languages that Vision knows are used; unsupported ones are skipped. Windows recognizes text with exactly one language: the first one specified for which a language pack is installed.

**Image quality:** Transparent areas are filled with white before recognition. On Windows, very large images are scaled down to the maximum size supported by text recognition.

**Platforms:** The result may differ between macOS and Windows, because different recognition methods are at work.

#### Replaces

MBS `OCR.Initialize`, `OCR.SetImage`, `OCR.GetText`, `OCR.SetPageSegMode` and `OCR.CleanUp` (Tesseract) in one call. A path to Tesseract language data is no longer needed; the language codes `deu`, `eng`, `fra`, `ita` and `spa` remain valid. The system detects the page layout itself.

## PDF module

Read PDF files (properties, embedded files, invoice data) and convert them to PDF/A-3b – optionally with an embedded e-invoice according to ZUGFeRD, Factur-X or XRechnung (CII). gFM Core does not redraw the PDF: pages, fonts and images remain exactly as FileMaker Pro or another program wrote them. Only the information that PDF/A requires is added.

The functions are stateless: the PDF goes in as a container or path, and the result comes back as text, JSON or a container. There is nothing to open or release. Everything runs locally on all platforms and on FileMaker Server, without any additional installation.

**Parameter `pdf`:** a container with the PDF (as “Save Records as PDF” delivers it to a container field or a variable) or a path to the PDF file, as a FileMaker path (`filemac:/…`, `filewin:/…`, `file:…`) or as a native path. Files up to 512 MB.

**Terms:**

- **PDF/A-3b:** ISO standard for long-term archiving. “b” means that the document will look exactly the same later as it does today. Version 3 allows embedded files, such as the invoice XML. Prerequisites include embedded fonts, no encryption, colors that match the color profile of the output intent, and no active content such as JavaScript. `PDF.CheckPDFA` shows which of these a PDF meets, what gFM Core fixes itself during conversion, and what prevents PDF/A.
- **ZUGFeRD / Factur-X:** hybrid e-invoice – a PDF for humans with the invoice XML (CII syntax) as an attachment. ZUGFeRD 2.1 and later and Factur-X 1.0 are technically identical. The profiles are called MINIMUM, BASIC WL, BASIC, EN 16931 (formerly COMFORT) and EXTENDED; in addition, there is XRECHNUNG for an XRechnung in CII syntax.
- **CII / UBL:** the two XML syntaxes of the European standard EN 16931. Only CII is embedded in a PDF; UBL invoices (XRechnung UBL, Peppol) are sent as a separate XML file.

The invoice XML itself is created, validated and read by the functions of the `EInvoice` module; `EInvoice.PDF` creates the XML and the PDF/A-3b in one call.

### PDF.Attachment

```fm
PDF.Attachment ( pdf ; name|number { ; output } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Returns a file embedded in a PDF as text or a container, or a single detail about it.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | The PDF |
| `name` / `number` | Text or number | Name or file name of the attachment (first exact, then case-insensitive) or its number, starting at 1, in the order of `PDF.Attachments` |
| `output` (optional) | Text | `text` (default): content as text; `container`: content as a container; `size`: size in bytes; `json`: all details as with `PDF.Attachments`; `name`, `filename`, `mimetype`, `description`, `relationship`: only this detail |

#### Return value

- `text`: the content as text. UTF-8 remains unchanged (a BOM is removed), UTF-16 with a BOM is converted, other bytes are read as ISO-8859-1.
- `container`: a file container with the content; the file name is the file name of the attachment.
- `size`: the number of bytes after decompression.
- `json`: an object with the same keys as an entry of `PDF.Attachments`.
- The other values return the respective detail as text.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `name` / `number` is empty. |
| `PDF_ATTACHMENT_NOT_FOUND` | There is no attachment with this name or number, or the attachment is only linked and not embedded (for `text`, `container` and `size`). `detail.count` gives the number of attachments. |
| `INVALID_PARAMETER` | `output` is not one of the values listed. |
| `PDF_NOT_A_PDF` | The container is empty or contains no PDF, or the data does not begin with a PDF header. |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted. |
| `PDF_UNSUPPORTED` | The attachment is compressed with a method that gFM Core does not decompress. |
| `PDF_TOO_LARGE` | The file is larger than 512 MB or the decompressed attachment is larger than 256 MB. |
| `FILE_NOT_FOUND` | The path does not point to a file. |

#### Example

File name and content of the first attachment:

```fm
Let ( [
  name = GFM ( "PDF.Attachment" ; $pdf ; 1 ; "filename" ) ;
  content = GFM ( "PDF.Attachment" ; $pdf ; 1 )
] ;
  name & ¶ & content
)
```

The embedded invoice XML as a file container, for example to store it in a container field:

```fm
GFM ( "PDF.Attachment" ; $pdf ; "factur-x.xml" ; "container" )
```

#### Notes

A name takes precedence over a number: if an attachment is named “2”, the key `2` returns this attachment and not the second one. For the invoice XML of an e-invoice, `PDF.InvoiceXML` is more convenient, because it looks for the file name itself.

#### Replaces

MBS `DynaPDF.GetEmbeddedFile` with the details `Name`, `MimeType`, `Description` and `Content`. Differences: numbering starts at 1 (DynaPDF: 0), and there is no need to open and import the PDF first.

### PDF.Attachments

```fm
PDF.Attachments ( pdf )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Lists all files embedded in a PDF as a JSON array.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | The PDF |

#### Return value

A JSON array with one object per attachment; without attachments, `[]`. Order: the files from the PDF's embedded files directory, then files entered only as associated files (`/AF`), then file attachments on the pages.

| Key | Content |
|---|---|
| `index` | Sequential number starting at 1 (for `PDF.Attachment`) |
| `name` | Name in the directory of the PDF, otherwise the file name |
| `filename` | File name |
| `description` | Description |
| `mimeType` | File type, e.g. `text/xml` |
| `relationship` | Relationship to the document, e.g. `Alternative`, `Data`, `Source` |
| `size` | Size in bytes as stated in the PDF; -1 if the PDF does not state a size |
| `modDate` | Modification date as ISO 8601, if readable |
| `embedded` | `true` if the content is contained in the PDF (`false`: only a reference) |
| `inAF` | `true` if the file is in the document's list of associated files (`/AF`), as PDF/A-3 provides for invoice data |

#### Errors

| Code | When |
|---|---|
| `PDF_NOT_A_PDF` | The container is empty or contains no PDF, or the data does not begin with a PDF header. |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted. |
| `PDF_TOO_LARGE` | The file is larger than 512 MB. |
| `FILE_NOT_FOUND` | The path does not point to a file. |

#### Example

File names of all attachments as a list:

```fm
Let ( [
  attachments = GFM ( "PDF.Attachments" ; $pdf ) ;
  n = ValueCount ( JSONListKeys ( attachments ; "" ) )
] ;
  While ( [ i = 0 ; names = "" ] ; i < n ; [ names = List ( names ; JSONGetElement ( attachments ; "[" & i & "].filename" ) ) ; i = i + 1 ] ; names )
)
```

#### Notes

`PDF.Attachment` with `output` = `size` returns the exact size of an attachment. Only the number of attachments is also available in `PDF.Info` (`attachments`).

### PDF.CheckPDFA

```fm
PDF.CheckPDFA ( pdf { ; icc } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.15.1 · Status: stable · Parameters: 1–2

Checks whether a PDF can be converted to PDF/A-3b, without converting it. The function runs through the same checks as `PDF.ToPDFA` and `PDF.EInvoice` and reports what prevents PDF/A and what the conversion would change in the source file.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | the PDF |
| `icc` (optional) | Container or path | the color profile that you intend to pass to `PDF.ToPDFA` or `PDF.EInvoice` later. Default: as there |

#### Return value

JSON:

| Key | Content |
|---|---|
| `possible` | `true` if the conversion would succeed |
| `pages` | number of pages |
| `outputIntent` | name of the output intent, e.g. `sRGB IEC61966-2.1` |
| `outputIntentSource` | where the color profile would come from: `parameter` (the `icc` parameter), `pdf` (output intent of the source file, PDF/A or PDF/X) or `builtin` (built-in sRGB) |
| `colorComponents` | color channels of the profile: `1` (grayscale), `3` (RGB) or `4` (CMYK) |
| `fontsNotEmbedded` | names of the fonts that are not embedded (array) |
| `problems` | findings that prevent PDF/A (array) |
| `fixes` | changes that the conversion would make to the source file (array) |

Each entry in `problems` and `fixes` has `code`, `rule` (section of ISO 19005-2/-3, e.g. `6.2.4.3`), `message` (description), `count` (number of occurrences) and `pages` (affected pages, at most 20; empty if it affects the document as a whole). Identical findings are combined into one entry.

Findings in `problems` – they can be fixed only if the originating program writes the PDF differently:

| Code | Finding |
|---|---|
| `DEVICE_CMYK` | CMYK colors, but no CMYK color profile. With a CMYK profile in the `icc` parameter, the conversion usually succeeds. |
| `DEVICE_RGB` | RGB colors, but the color profile is not an RGB profile |
| `APPEARANCE_MISSING` | Annotations or form fields without a stored appearance |
| `APPEARANCE_FORM` | Appearance in a form that PDF/A does not permit |
| `ANNOTATION_TYPE` | Annotations that PDF/A prohibits: 3D, sound, movie, screen |
| `SIGNED` | The PDF is digitally signed; the conversion would invalidate the signature. Convert the unsigned version and sign it afterwards. |
| `FORM_XFA_ONLY`, `FORM_XFA_DYNAMIC` | Form only in XFA (Adobe LiveCycle) or dynamic XFA form |
| `FIELD_ACTIONS` | Actions on form fields that cannot be removed |
| `TRANSFER_FUNCTION`, `HALFTONE` | Transfer functions or halftone specifications in the graphics state (prepress) |
| `BLEND_MODE`, `RENDERING_INTENT` | unknown blend mode or unknown rendering intent |
| `IMAGE_BITS`, `INLINE_IMAGE_FILTER`, `INLINE_IMAGE_INTERPOLATE` | Images with an unacceptable bit depth, compression or image smoothing |
| `POSTSCRIPT` | PostScript objects |
| `EXTERNAL_STREAM`, `STREAM_FILTER`, `STREAM_LZW` | Data in external files, unknown or encrypted compression, LZW data that cannot be repacked |
| `PAGE_SIZE`, `NESTING` | Page smaller than 3 or larger than 14,400 points; graphics state nested more than 28 levels deep |
| `CONTENT_OPERATOR`, `CONTENT_UNREADABLE` | Page content with unknown commands or unreadable |

Changes in `fixes` – the conversion makes them itself; the appearance and content of the pages stay the same:

| Code | Change |
|---|---|
| `ACTIONS`, `OUTLINE_ACTIONS` | JavaScript, program launch, multimedia, form reset and the like removed from links and bookmarks; web links and jumps within the document remain |
| `DOCUMENT_ACTIONS`, `DOCUMENT_JAVASCRIPT`, `PAGE_ACTIONS` | automatic actions and JavaScript of the document and the pages removed |
| `WIDGET_ACTIONS`, `FIELD_ACTIONS` | actions on form fields and buttons removed (calculate, validate, format, click) |
| `FORM_XFA`, `FORM_NEED_APPEARANCES` | XFA data removed, the form keeps its fields; fields are shown with their stored appearance |
| `ANNOTATION_FLAGS` | annotations made printable |
| `ANNOTATION_HIDDEN` | hidden annotations removed (they were neither visible nor printed) |
| `APPEARANCE_STATES` | additional appearances (mouse over, pressed) removed |
| `OPTIONAL_CONTENT` | layer configuration added; hidden layers stay hidden |
| `ATTACHMENT_NAMES`, `ATTACHMENT_MIME`, `ATTACHMENT_RELATIONSHIP`, `ATTACHMENT_ASSOCIATION` | file name, MIME type (`application/octet-stream`) and relationship (`Unspecified`) added to attachments and linked to the document |
| `METADATA` | XMP metadata removed from pages, images or fonts; the document’s metadata remains |
| `STREAM_LZW` | LZW compression replaced by Flate |
| `TRANSFER_IDENTITY` | ineffective transfer functions removed |
| `IMAGE_ALTERNATES`, `IMAGE_INTERPOLATE`, `OPI`, `FORM_POSTSCRIPT`, `REFERENCE_XOBJECT` | alternate images, image smoothing, references to prepress images, PostScript substitute data and references to pages of other files removed |
| `PERMISSIONS` | extended usage rights for Adobe Reader removed; their signature would be invalid after the conversion |
| `ALTERNATE_PRESENTATIONS`, `PRESENTATION_STEPS`, `REQUIREMENTS` | slide shows and requirements for the viewer removed |
| `FONT_CHARSET` | incomplete character set information of font subsets removed (`/CIDSet`, `/CharSet`) |

#### Errors

| Code | When |
|---|---|
| `PDF_NOT_A_PDF` | The container is empty or contains no PDF, or the data does not begin with a PDF header. |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted; PDF/A does not allow encryption. |
| `PDF_UNSUPPORTED` | The PDF contains data compressed with an unsupported method. |
| `PDF_TOO_LARGE` | The file is larger than 512 MB or a decompressed part is larger than 256 MB. |
| `INVALID_PARAMETER` | The color profile is invalid or not suitable for output intents, or the container for `icc` contains no file. |
| `FILE_NOT_FOUND` | A path (`pdf` or `icc`) does not point to a file. |

Missing fonts and the findings in `problems` are not errors of this function; they appear in the result.

#### Example

```fm
Let ( [
  ~check = GFM ( "PDF.CheckPDFA" ; Receipts::PDF )
] ;
  If ( JSONGetElement ( ~check ; "possible" ) ;
    "PDF/A möglich" ;
    JSONGetElement ( ~check ; "problems[0].message" ) ) )
```

For a FileMaker PDF, the result is `PDF/A möglich`. For a PDF with CMYK colors, the message for `DEVICE_CMYK` appears there.

#### Notes

**When to check:** `PDF.ToPDFA` and `PDF.EInvoice` run the checks themselves and reject with `PDF_PDFA_NOT_POSSIBLE`; you do not have to call `PDF.CheckPDFA` beforehand. The function is useful for PDFs from other programs, for example when importing receipts, and when approving a layout with embedded PDFs (e.g. letterhead).

**Limits:** The checks cover what can be determined from the PDF structure. Whether each font contains all the characters used and whether its width information is correct is not checked by gFM Core; FileMaker handles this correctly when saving as PDF. For approval, additionally check a few results with a PDF/A validator, e.g. veraPDF.

#### Replaces

The checking part of `DynaPDF.CheckConformance`. When converting, DynaPDF redraws pages on request; gFM Core does not: whatever could be fixed only by redrawing is listed here under `problems`.

### PDF.EInvoice

```fm
PDF.EInvoice ( pdf ; xml { ; resultName ; profile ; language ; icc } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–6

Turns a PDF and a finished invoice XML (CII) into a PDF/A-3b with an embedded invoice: ZUGFeRD, Factur-X or XRechnung in a PDF. The function derives the file name, profile and relationship of the attachment from the XML.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | The PDF of the invoice, e.g. from “Save Records as PDF” |
| `xml` | Text or container | The invoice XML in CII syntax as text or as an XML file in a container. A path is not possible here. |
| `resultName` (optional) | Text | File name of the result container. Default: the file name of the PDF, otherwise `rechnung.pdf` |
| `profile` (optional) | Text | Force a profile instead of reading it from the XML: `MINIMUM`, `BASIC WL`, `BASIC`, `EN 16931` (also `COMFORT`), `EXTENDED` or `XRECHNUNG`; not case-sensitive. For ZUGFeRD 2.0 only `MINIMUM`, `BASIC WL`, `BASIC`, `EXTENDED`; for ZUGFeRD 1.0 `BASIC`, `COMFORT`, `EXTENDED`. Default: from the XML |
| `language` (optional) | Text | Language of the document, e.g. `de-DE`. Default: unchanged |
| `icc` (optional) | Container or path | Custom color profile (ICC, RGB, CMYK or grayscale) for the output intent. Default: the color profile of a PDF/A or PDF/X output intent of the source file (since 0.15.1), otherwise the built-in sRGB profile |

#### Return value

A container (PDF) with the PDF/A-3b. The XML is embedded under the name that the profile specifies:

| Profile of the XML | File name | Relationship |
|---|---|---|
| Factur-X / ZUGFeRD 2.1 and later | `factur-x.xml` | `Alternative`; for MINIMUM and BASIC WL `Data` |
| XRechnung (CII) | `xrechnung.xml` | `Alternative` |
| ZUGFeRD 2.0 | `zugferd-invoice.xml` | `Alternative`; for MINIMUM and BASIC WL `Data` |
| ZUGFeRD 1.0 | `ZUGFeRD-invoice.xml` | `Alternative` |

In addition, the function writes the PDF/A and invoice identification into the XMP metadata, aligns title, author, subject and keywords with the metadata, adds the output condition (OutputIntent) with the color profile and sets the producer to the previous producer with the suffix “gFM Core” and the version. Existing attachments are kept; an attachment with the same file name is replaced.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `xml` is empty. |
| `PDF_NOT_A_PDF` | The container is empty or contains no PDF, or the data does not begin with a PDF header. |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted; PDF/A does not allow encryption. |
| `PDF_UNSUPPORTED` | The PDF contains data compressed with an unsupported method. |
| `PDF_TOO_LARGE` | The file is larger than 512 MB or a decompressed part is larger than 256 MB. |
| `PDF_FONTS_NOT_EMBEDDED` | Fonts are not embedded in the PDF; `detail.fonts` lists them, `detail.problems` lists further findings (since 0.15.1). |
| `PDF_PDFA_NOT_POSSIBLE` | The PDF contains something that PDF/A prohibits and that cannot be fixed without redrawing, such as CMYK colors without a CMYK color profile or a signature; `detail.problems` lists each finding as `PDF.CheckPDFA` does (since 0.15.1). |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a CII invoice (e.g. UBL) or its profile is unknown. |
| `XML_PARSE_ERROR` | The XML is not well-formed. |
| `INVALID_PARAMETER` | `profile` is unknown or does not match the ZUGFeRD version, the color profile is invalid or not suitable for output intents, or a container for `xml` or `icc` contains no file. |
| `FILE_NOT_FOUND` | A path (`pdf` or `icc`) does not point to a file. |

#### Example

Save the invoice as a PDF, then embed the XML:

```fm
GFM ( "PDF.EInvoice" ; $pdf ; $xml ; "RE-2026-0001.pdf" ; "" ; "de-DE" )
```

The result is a container `RE-2026-0001.pdf`. `PDF.Info` shows whether everything worked: `pdfa` is then `3B`, and `einvoice.file` is the name of the embedded XML.

#### Notes

**Last step:** Call the function only when the PDF is finished. Programs that rewrite the PDF afterwards (for example to append pages) may lose the attachment and the PDF/A identification.

**Fonts:** PDF/A requires embedded fonts. The function does not embed fonts afterwards but reports `PDF_FONTS_NOT_EMBEDDED`. In the layout, use fonts that are embedded when saving as PDF.

**What changes in the PDF:** header version 1.7; JavaScript, automatic document actions and open actions with JavaScript or program launch are removed; annotations are made printable; incomplete character set information of font subsets (`/CIDSet`, `/CharSet`) is removed. From 0.15.1, the function fixes everything that can be fixed without redrawing, such as impermissible actions on links, bookmarks and form fields, XFA form data, LZW compression, or missing information on attachments; hidden annotations are removed. The complete list is under `fixes` for `PDF.CheckPDFA`. What the function has changed, it writes to the log as an entry with the level `info` (see `Core.Log`); for PDFs from FileMaker, this is usually only `FONT_CHARSET`. The content and appearance of the pages remain unchanged. The function does not create a structure tree (tagged PDF); PDF/A-3b does not require one.

**What prevents PDF/A (since 0.15.1):** Some things can be fixed only by redrawing the pages, and gFM Core does not do that. Instead of writing a file that calls itself PDF/A but is not, the function then reports `PDF_PDFA_NOT_POSSIBLE`. The most common reasons are CMYK colors without a CMYK color profile (for example from an embedded letterhead), form fields without a stored appearance, and signed PDFs. You can check this beforehand with `PDF.CheckPDFA`.

**Color profile:** FileMaker PDFs are RGB; the built-in sRGB profile is suitable for them. You need a custom profile only for PDFs with CMYK content. If the source file already has a PDF/A or PDF/X output intent, the function uses its profile (since 0.15.1).

Create an invoice from the JSON model and embed it in one step: `EInvoice.PDF`.

#### Replaces

The entire DynaPDF sequence from `DynaPDF.New` to `DynaPDF.Release`: `DynaPDF.SetImportFlags`, `DynaPDF.OpenPDFFromFile`, `DynaPDF.ImportPDFFile`, `DynaPDF.SetLanguage` (parameter `language`), `DynaPDF.SetReplaceICCProfileData` (parameter `icc`), `DynaPDF.AttachFileText` with `DynaPDF.AssociateEmbFile` (parameter `xml`), `DynaPDF.CheckConformance` with `DynaPDF.AddOutputIntentEx` and `DynaPDF.Save` (result container). `DynaPDF.CreateStructureTree` is no longer needed. Difference: gFM Core determines the file name, description and relationship of the attachment from the XML instead of using fixed values.

### PDF.Info

```fm
PDF.Info ( pdf )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Returns the version, page count, metadata, PDF/A and e-invoice identification and the number of attachments of a PDF as JSON.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | The PDF |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `version` | PDF version from the file header, e.g. `1.7` |
| `pages` | Page count |
| `title`, `author`, `subject`, `keywords`, `creator`, `producer` | Metadata of the PDF (title, author, subject, keywords, creator, producer) |
| `created`, `modified` | Creation and modification date as ISO 8601, e.g. `2026-12-09T15:30:00+01:00`; empty if not readable |
| `pdfa` | PDF/A identification from the metadata, e.g. `3B`; empty if the PDF has none |
| `einvoice` | `null` or the e-invoice identification from the metadata: `file` (name of the invoice XML), `level` (profile, e.g. `EN 16931`), `version` |
| `attachments` | Number of attachments (as with `PDF.Attachments`) |
| `fontsNotEmbedded` | Names of the fonts that are not embedded (array); empty if all fonts are embedded |
| `repaired` | `true` if the cross-reference table of the PDF was damaged and gFM Core searched for the objects |

#### Errors

| Code | When |
|---|---|
| `PDF_NOT_A_PDF` | The container is empty or contains no PDF, or the data does not begin with a PDF header. |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted. |
| `PDF_TOO_LARGE` | The file is larger than 512 MB. |
| `FILE_NOT_FOUND` | The path does not point to a file. |

#### Example

Page count of a PDF created by `SwissQR.Bill` (payment part of a Swiss QR bill):

```fm
Let ( [
  data = "{\"iban\":\"CH4431999123000889012\",\"amount\":\"1949.75\",\"currency\":\"CHF\",\"reference\":\"210000000003139471430009017\",\"creditor\":{\"name\":\"Beispiel AG\",\"street\":\"Musterweg\",\"buildingNumber\":\"1\",\"postcode\":\"2501\",\"city\":\"Biel\",\"country\":\"CH\"}}" ;
  pdf = GFM ( "SwissQR.Bill" ; data )
] ;
  JSONGetElement ( GFM ( "PDF.Info" ; pdf ) ; "pages" )
)
```

Result: `1`

Before `PDF.EInvoice`, check whether all fonts are embedded:

```fm
JSONGetElement ( GFM ( "PDF.Info" ; $pdf ) ; "fontsNotEmbedded" )
```

If all fonts are embedded, the result is `[]`.

#### Notes

To check whether a PDF can be read at all, use `Left ( GFM ( "PDF.Info" ; $pdf ) ; 11 ) = "{\"gfmError\""`. `pdfa` and `einvoice` reflect what the PDF states about itself; this is not a check for PDF/A conformance.

#### Replaces

MBS `DynaPDF.GetEmbeddedFileCount` (key `attachments`) and `DynaPDF.GetPDFVersionEx` (key `version`).

### PDF.InvoiceProfile

```fm
PDF.InvoiceProfile ( xml )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Detects the profile, file name and syntax of an invoice XML (ZUGFeRD, Factur-X, XRechnung in CII). This lets you check before embedding how `PDF.EInvoice` will classify the XML.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `xml` | Text or container | The invoice XML as text or as an XML file in a container |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `family` | `factur-x` (Factur-X, ZUGFeRD 2.1 and later, XRechnung CII), `zugferd2` (ZUGFeRD 2.0) or `zugferd1` (ZUGFeRD 1.0) |
| `level` | Profile: `MINIMUM`, `BASIC WL`, `BASIC`, `EN 16931`, `EXTENDED`, `XRECHNUNG`; for ZUGFeRD 1.0 `BASIC`, `COMFORT`, `EXTENDED` |
| `filename` | File name under which the XML is embedded, e.g. `factur-x.xml` |
| `relationship` | Relationship of the attachment: `Alternative`, for MINIMUM and BASIC WL `Data` |
| `guideline` | The specification identifier from the XML |
| `syntax` | `CII` or `CII-D14` (ZUGFeRD 1.0) |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `xml` is empty. |
| `EINVOICE_UNKNOWN_PROFILE` | The XML is not a CII invoice (e.g. a UBL invoice) or its profile is unknown. |
| `XML_PARSE_ERROR` | The XML is not well-formed. |
| `INVALID_PARAMETER` | The container contains no file. |

#### Example

Profile of a Factur-X invoice in the EN 16931 profile:

```fm
Let ( [
  xml = GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "zugferd-en16931" ) ; "zugferd-en16931" ) ;
  p = GFM ( "PDF.InvoiceProfile" ; xml )
] ;
  JSONGetElement ( p ; "level" ) & "|" & JSONGetElement ( p ; "filename" )
)
```

Result: `EN 16931|factur-x.xml`

A UBL invoice cannot be embedded:

```fm
JSONGetElement ( GFM ( "PDF.InvoiceProfile" ; GFM ( "EInvoice.Create" ; GFM ( "EInvoice.Template" ; "xrechnung-ubl" ) ; "xrechnung-ubl" ) ) ; "gfmError.code" )
```

Result: `EINVOICE_UNKNOWN_PROFILE`

### PDF.InvoiceXML

```fm
PDF.InvoiceXML ( pdf )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Returns the invoice XML of a ZUGFeRD, Factur-X or XRechnung PDF as text. If the PDF contains no invoice data, the result is empty.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | The PDF |

#### Return value

The XML as text, or empty. The search order is: the file name from the XMP metadata of the PDF, then `factur-x.xml`, `xrechnung.xml` and `zugferd-invoice.xml` (not case-sensitive), then the first embedded XML file whose content is an invoice (CII or UBL).

#### Errors

| Code | When |
|---|---|
| `PDF_NOT_A_PDF` | The container is empty or contains no PDF, or the data does not begin with a PDF header. |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted. |
| `PDF_UNSUPPORTED` | The attachment is compressed with an unsupported method. |
| `PDF_TOO_LARGE` | The file is larger than 512 MB or the decompressed attachment is larger than 256 MB. |
| `FILE_NOT_FOUND` | The path does not point to a file. |

#### Example

Incoming PDF: does it contain invoice data?

```fm
Let ( xml = GFM ( "PDF.InvoiceXML" ; $pdf ) ; If ( IsEmpty ( xml ) ; "no e-invoice" ; GFM ( "PDF.InvoiceProfile" ; xml ) ) )
```

#### Notes

In case of an error, the result is not empty but the error JSON; check for it before `IsEmpty`. `EInvoice.Read` returns the values of the invoice as JSON directly from the PDF.

Since ZUGFeRD 2.6, the embedded invoice may have the file type `application/xml` instead of `text/xml`. gFM Core finds it regardless of the stated type; when embedding with `PDF.EInvoice`, it continues to write `text/xml`.

#### Replaces

The loop over `DynaPDF.GetEmbeddedFileCount` and `DynaPDF.GetEmbeddedFile` when only the invoice is needed.

### PDF.ToPDFA

```fm
PDF.ToPDFA ( pdf { ; resultName ; language ; icc } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–4

Converts a PDF to PDF/A-3b without embedding invoice data – for example for archive copies of letters or receipts.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `pdf` | Container or path | The PDF |
| `resultName` (optional) | Text | File name of the result container. Default: the file name of the PDF, otherwise `rechnung.pdf` |
| `language` (optional) | Text | Language of the document, e.g. `de-DE`. Default: unchanged |
| `icc` (optional) | Container or path | Custom color profile (ICC, RGB, CMYK or grayscale). Default: the color profile of a PDF/A or PDF/X output intent of the source file (since 0.15.1), otherwise the built-in sRGB profile |

#### Return value

A container (PDF) with the PDF/A-3b. XMP metadata with the PDF/A identification, the output condition with the color profile and aligned metadata are added, as with `PDF.EInvoice`.

#### Errors

| Code | When |
|---|---|
| `PDF_NOT_A_PDF` | The container is empty or contains no PDF, or the data does not begin with a PDF header. |
| `PDF_PARSE_ERROR` | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | The PDF is encrypted; PDF/A does not allow encryption. |
| `PDF_UNSUPPORTED` | The PDF contains data compressed with an unsupported method. |
| `PDF_TOO_LARGE` | The file is larger than 512 MB or a decompressed part is larger than 256 MB. |
| `PDF_FONTS_NOT_EMBEDDED` | Fonts are not embedded in the PDF; `detail.fonts` lists them, `detail.problems` lists further findings (since 0.15.1). |
| `PDF_PDFA_NOT_POSSIBLE` | The PDF contains something that PDF/A prohibits and that cannot be fixed without redrawing, such as CMYK colors without a CMYK color profile or a signature; `detail.problems` lists each finding as `PDF.CheckPDFA` does (since 0.15.1). |
| `INVALID_PARAMETER` | The color profile is invalid or not suitable for output intents, or the container for `icc` contains no file. |
| `FILE_NOT_FOUND` | A path (`pdf` or `icc`) does not point to a file. |

#### Example

```fm
GFM ( "PDF.ToPDFA" ; Get ( DocumentsPath ) & "brief.pdf" ; "brief-archiv.pdf" ; "de-DE" )
```

The result is a container `brief-archiv.pdf`; for this container, `PDF.Info` reports the value `3B` under `pdfa`.

#### Notes

The notes on fonts, changes to the PDF and color profile under `PDF.EInvoice` apply in the same way; a PDF can be checked beforehand with `PDF.CheckPDFA`. For e-invoices, `PDF.EInvoice` or `EInvoice.PDF` is the right way: `PDF.ToPDFA` does not write an invoice identification into the metadata. Existing attachments are kept.

## Payment module

Validate payment identifiers and create payment references. Everything runs locally, without network access, and also on FileMaker Server.

Only the structure is ever checked, with length, characters and check digit. gFM Core cannot determine this way whether a bank, a creditor or an account actually exists. Validate and create IBANs with the IBAN module (`IBAN.Check`, `IBAN.Create`).

The terms:

- **BIC** (Business Identifier Code, ISO 9362): identifier of a bank with 8 or 11 characters, e.g. for SEPA files.
- **Creditor ID** (creditor identifier, German: Gläubiger-ID): identifier of every company that collects SEPA direct debits. A German creditor ID has 18 characters, e.g. `DE98ZZZ09999999999`.
- **Leitweg-ID**: address for e-invoices to public-sector clients in Germany, e.g. `04011000-1234512345-06`. It consists of a coarse address, an optional fine address and two check digits.
- **RF reference** (structured creditor reference according to ISO 11649): `RF`, two check digits and up to 21 letters or digits. The payer makes the credit transfer with it instead of free-text remittance information, and you can match the payment unambiguously.
- **QR reference**: reference of the Swiss QR bill with 27 digits; the last one is a check digit (modulo 10 recursive). Create it with `SwissQR.Reference`.

### Payment.RFReference

```fm
Payment.RFReference ( base )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Creates an RF creditor reference according to ISO 11649 from your own identifier, such as an invoice or customer number. You can print the reference on invoices, write it into a GiroCode or use it in a SEPA credit transfer.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `base` | Text | Your own identifier: at most 21 letters (A–Z) and digits. Spaces are removed, lowercase letters are converted to uppercase. |

#### Return value

The RF reference in electronic format without spaces: `RF`, two check digits, then the base.

If the base contains characters other than letters and digits (e.g. a hyphen) or more than 21 characters, the result is empty.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `base` is empty. |

#### Example

```fm
GFM ( "Payment.RFReference" ; "539007547034" )
```

Result: `RF18539007547034`

#### Notes

On paper, the RF reference is usually printed in groups of four (`RF18 5390 0754 7034`). `Payment.Validate` and the SEPA functions accept both formats.

Remove hyphens and other separators from the base before calling the function, e.g. with `Filter ( number ; "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789" )`.

### Payment.Validate

```fm
Payment.Validate ( type ; value )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Checks the structure and check digit of a BIC, creditor ID, Leitweg-ID, RF reference, QR reference or IBAN. Useful when entering master data and before creating payment files.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `type` | Text | What is checked: `bic`, `creditorId` (creditor ID), `leitwegId`, `rf` (RF reference), `qrReference` (QR reference) or `iban`. Not case-sensitive. Instead of `creditorId`, `Gläubiger-ID` and `glaeubigerid` are also accepted; instead of `leitwegId`, also `Leitweg-ID`; instead of `qrReference`, also `qrr`. |
| `value` | Text | The value to check |

What is checked for each `type`:

| `type` | Check |
|---|---|
| `bic` | 8 or 11 characters; the first six are letters (bank and country), the rest letters or digits. Spaces, hyphens and periods are ignored; lowercase letters are allowed. |
| `creditorId` | 8 to 35 letters and digits, starting with the country code and two check digits; German creditor IDs have exactly 18 characters. Check digits according to ISO 7064 (modulo 97); the creditor business code (positions 5 to 7) is not included. Spaces, hyphens and periods are ignored. |
| `leitwegId` | Coarse address (2 to 12 digits), optional fine address (up to 30 letters or digits) and two check digits, separated by hyphens; check digits according to modulo 97-10. |
| `rf` | `RF`, two check digits and up to 21 letters or digits (5 to 25 characters in total); check digits according to modulo 97. Spaces are ignored. |
| `qrReference` | Exactly 27 digits; the last one is the check digit (modulo 10 recursive). Spaces are ignored. |
| `iban` | Like `IBAN.Check` with the output `valid` |

#### Return value

1 if the value is valid, otherwise 0. An empty `value` results in 0.

An invalid value is **not an error** in the sense of the error codes: the function reports it with 0.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `type` is empty. |
| `INVALID_PARAMETER` | `type` is not one of the values listed. |

#### Example

Validate a creditor ID before saving:

```fm
GFM ( "Payment.Validate" ; "creditorId" ; "DE98ZZZ09999999999" )
```

Result: `1`

A BIC with only four characters is invalid:

```fm
GFM ( "Payment.Validate" ; "bic" ; "COBA" )
```

Result: `0`

Validate the Leitweg-ID of a public authority:

```fm
GFM ( "Payment.Validate" ; "leitwegId" ; "04011000-1234512345-06" )
```

Result: `1`

Validate the QR reference of a Swiss QR bill:

```fm
GFM ( "Payment.Validate" ; "qrReference" ; "210000000003139471430009017" )
```

Result: `1`

#### Notes

A valid check digit protects against typing errors, but it does not prove that the bank, the creditor or the authority exists. `IBAN.Check` returns the name of the bank for a German IBAN if the Bundesbank's bank code (BLZ) file is available.

## Printer module

List the computer's printers, query the default printer and change it – for example to switch to the label printer before the “Print” script step.

The functions are available on macOS and Windows in FileMaker Pro; on FileMaker Server they report `NOT_SUPPORTED_ON_SERVER`.

Each printer has a **name** and an **ID**:

- **macOS:** The name is the printer name displayed in the print dialog; the ID is the name of the CUPS queue (e.g. `Buero_Laser`).
- **Windows:** Name and ID are the same: the printer name as shown under “Printers & scanners”; for connected network printers, `\\Server\Share`.

### Printer.Default

```fm
Printer.Default ( { type } )
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–1

Returns the default printer of the logged-in user.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `type` (optional) | Text | `name` (default) or `id` for the ID |

#### Return value

Name or ID of the default printer; empty if none is set.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `type` is neither `name` nor `id`. |
| `PRINTER_ERROR` | macOS only: the printer list is not available. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

```fm
GFM ( "Printer.Default" )
```

The result is the name of the default printer, e.g. `Büro Laserdrucker`.

### Printer.List

```fm
Printer.List ( { type } )
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–1

Lists all printers known to the system: local printers and connected network printers.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `type` (optional) | Text | `name` (default): names; `id`: IDs; `json`: all details as JSON |

#### Return value

With `name` or `id`, a list with one printer per line (separated by ¶); empty if there is no printer.

With `json`, a JSON array with one object per printer:

| Key | Content |
|---|---|
| `name` | Name |
| `id` | ID |
| `default` | `true` for the default printer |

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `type` is not one of the three values. |
| `PRINTER_ERROR` | The printer list is not available. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

Number of printers:

```fm
ValueCount ( GFM ( "Printer.List" ) )
```

Name of the first printer from the JSON list:

```fm
JSONGetElement ( GFM ( "Printer.List" ; "json" ) ; "[0].name" )
```

#### Notes

On Windows, gFM Core reads only the entries of the printer management and does not query print servers; a print server that cannot be reached therefore does not hold up FileMaker.

#### Replaces

MBS `Printer.PrinterCount` (`ValueCount ( GFM ( "Printer.List" ) )`) and `Printer.PrinterName` (`GetValue ( GFM ( "Printer.List" ) ; i + 1 )`, because MBS counts from 0).

### Printer.SetDefault

```fm
Printer.SetDefault ( printer )
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 1

Makes a printer the default printer of the logged-in user.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `printer` | Text | Name or ID of the printer; on Windows also the share name of a local printer |

#### Return value

Empty text on success. If the printer is already the default printer, nothing changes.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `printer` is empty. |
| `PRINTER_NOT_FOUND` | There is no printer with this name; `detail.available` lists the existing ones. |
| `PRINTER_ERROR` | The printer list is not available or the system refuses the change. |
| `NOT_SUPPORTED_ON_SERVER` | Call on FileMaker Server or in a server schedule. |

#### Example

```fm
Let ( [
  r = GFM ( "Printer.SetDefault" ; "Label printer" ) ;
  error = GFM ( "Core.LastError" )
] ;
  If ( IsEmpty ( error ) ; "ok" ; JSONGetElement ( error ; "gfmError.code" ) )
)
```

The result is `ok` or, for example, `PRINTER_NOT_FOUND`.

#### Notes

The change applies to the logged-in user and therefore also to other programs, like a change in the system settings. If necessary, note the previous default printer with `Printer.Default` beforehand and restore it afterwards.

On macOS, the name must match exactly, including case. On Windows, case does not matter. If “Let Windows manage my default printer” is turned on there, Windows turns this setting off when the printer is changed.

#### Replaces

MBS `Printer.SetDefaultPrinter`. For an unknown name, gFM Core reports `PRINTER_NOT_FOUND` with the list of existing printers.

## Process module

Start helper programs and communicate with them through their input and output – for example a command-line tool for a conversion or a program that answers requests as JSON lines (NDJSON). `Process.Run` handles short calls in one step. For longer-running programs, there are individual steps:

1. `Process.Start` starts the program and returns a handle.
2. `Process.Write` and `Process.WriteLine` send data to the program; `Process.CloseInput` signals the end of the input.
3. `Process.Read`, `Process.ReadLine` and `Process.ReadError` fetch what the program has output; `Process.OnData` can start a script for this.
4. `Process.Wait`, `Process.IsRunning`, `Process.ExitCode` and `Process.Status` show the state; `Process.Terminate` ends the program.
5. `Process.Release` releases the handle.

**Allowed programs only.** A calculation can contain any text, including a program path that comes from data. That is why gFM Core starts a program only if it is explicitly allowed. At least one of these conditions must be met:

1. **Checksum in the calculation:** The `sha256` option gives the SHA-256 of the program file, and it matches. Then exactly this file starts, and not a replaced or modified one.
2. **Bundled:** The program is part of gFM Core itself, e.g. one of the bundled engines.
3. **Allowlist:** The program is listed in the file `process-allow.json` in the gFM Core settings folder (macOS: `~/Library/Application Support/gFM Core`, Windows: `%LOCALAPPDATA%\gFM Core`, Linux: `~/.config/gfm-core`). This file is located outside the FileMaker file. Only someone who may write to this folder on the computer can therefore allow programs.

If none of them applies, the result is `PROCESS_NOT_ALLOWED`. The allowlist is structured as follows:

```json
{"programs":[
  {"path":"/usr/bin/sort"},
  {"path":"/usr/local/bin/werkzeug","sha256":"…"}
]}
```

If an entry has a `sha256`, it must match as well; otherwise the result is `PROCESS_HASH_MISMATCH`. Paths are compared after symbolic links have been resolved. An invalid allowlist is ignored; gFM Core notes this in the log `gfm-core.log`.

**Without a shell.** The program and its arguments are passed individually to the operating system; no shell is involved. Wildcards such as `*`, redirections, pipes and variables such as `$HOME` are therefore not evaluated, and spaces or quotation marks in arguments do not need to be escaped. The program needs an absolute path (on Windows `C:\…` or `\\server\…`); `PATH` is not searched. Native paths and FileMaker paths work as described in the File module.

**Handles.** `Process.Start` returns a handle (1, 2, 3 …) that all other functions expect as `handle`. It remains valid until you release it with `Process.Release` – even after the program has ended, so that you can still read the exit code and the remaining output. An unknown or released handle results in `PROCESS_UNKNOWN_HANDLE`.

**Non-blocking.** Input and output run in the background. `Process.Write` only queues data, and `Process.Read` returns what has arrived so far; neither of them waits. Only `Process.Wait`, `Process.Run` and `Process.Terminate` wait, and FileMaker is blocked during this time. gFM Core buffers up to 256 MB per output stream. When the buffer is full, gFM Core continues reading only after you fetch data; until then, the program waits when writing. The input also holds up to 256 MB.

**Text and line endings.** Text is sent to the program as UTF-8 and comes back as UTF-8; for binary data, there are the encodings `base64` and `hex`. Line endings remain unchanged. In FileMaker text, ¶ is character 13 (CR), but many programs expect LF (`Char ( 10 )`). That is why `Process.WriteLine` appends LF.

**Environment.** The program inherits the environment variables of the FileMaker process; adjust them with the options `env` and `clearEnv`.

**Lifetime.** Processes belong to the FileMaker session that started them. When the session ends – for example a script on FileMaker Server – or the plug-in is shut down, gFM Core ends its processes as well. Each program runs in a process group of its own (on Windows, in a job object); when it is ended, the programs it started itself end too.

### Process.Available

```fm
Process.Available ( handle )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Returns the number of bytes in standard output that have arrived but have not yet been fetched.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |

#### Return value

The number of bytes; 0 if nothing is waiting.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
If ( GFM ( "Process.Available" ; $handle ) > 0 ; GFM ( "Process.Read" ; $handle ) ; "" )
```

#### Notes

`Process.Status` gives the bytes of the error output under `availableError`.

#### Replaces

MBS `Shell.AvailableBytesOutput`.

### Process.CloseInput

```fm
Process.CloseInput ( handle )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Closes the program's input as soon as all queued data has been written. The program then sees the end of its input.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
GFM ( "Process.CloseInput" ; $handle )
```

#### Notes

Many tools (e.g. for sorting or compressing) produce output only when their input has ended. After `Process.CloseInput`, every further `Process.Write` results in the error `PROCESS_INPUT_CLOSED`.

#### Replaces

MBS `Shell.CloseInput`.

### Process.ExitCode

```fm
Process.ExitCode ( handle )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Returns the exit code of the program as soon as it has ended.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |

#### Return value

The exit code as a number, usually 0 for success. While the program is running, empty text. If it was terminated by a signal n on macOS or Linux, the code is 128 + n – e.g. 143 after SIGTERM and 137 after SIGKILL. On Windows, a program ended with `Process.Terminate` returns 137.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
Let ( c = GFM ( "Process.ExitCode" ; $handle ) ; Case ( IsEmpty ( c ) ; "still running" ; c = 0 ; "done" ; "Error " & c ) )
```

#### Replaces

MBS `Shell.ExitCode`.

### Process.IsRunning

```fm
Process.IsRunning ( handle )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Checks whether the program is still running.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |

#### Return value

1 while the program is running, otherwise 0.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
GFM ( "Process.IsRunning" ; $handle ) = 1
```

#### Notes

In conditions, compare with `= 1`. An error JSON contains digits and would otherwise count as true; with `= 1`, an unknown handle counts as “not running”.

#### Replaces

MBS `Shell.IsRunning`.

### Process.List

```fm
Process.List
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Lists all processes that gFM Core has started and not yet released.

#### Parameters

None

#### Return value

A JSON array with one object per process, structured as with `Process.Status`; `[]` if there are none. The list includes the processes of all FileMaker sessions in this FileMaker application or on this server.

#### Errors

None.

#### Example

Number of registered processes:

```fm
ValueCount ( JSONListKeys ( GFM ( "Process.List" ) ; "" ) )
```

Read the individual entries with `JSONGetElement ( list ; "[0].running" )` and so on.

### Process.OnData

```fm
Process.OnData ( handle ; file ; script { ; parameter } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: no · Status: stable · Parameters: 3–4

Starts a FileMaker script as soon as the program delivers new output and when it ends. This way, you do not have to wait in a loop.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |
| `file` | Text | Name of the FileMaker file that contains the script; empty: the current file |
| `script` | Text | Name of the script; empty: remove the callback |
| `parameter` (optional) | Text | Script parameter; if omitted, a JSON object with `handle` (the handle), `running` (`true`/`false`) and `available` (bytes in standard output) |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
GFM ( "Process.OnData" ; $handle ; "" ; "Process output" )
```

In the script “Process output”, get the handle from the parameter and read the output:

```fm
GFM ( "Process.Read" ; JSONGetElement ( Get ( ScriptParameter ) ; "handle" ) )
```

#### Notes

**When the script starts:** when there is new output on standard output or error output, and when the program ends. gFM Core starts it only when FileMaker is not running a script, at most one script at a time and at most ten times per second per process. If several blocks arrive in between, there is one call for all of them. After the program has ended, the script runs one last time; then the callback is removed. A new call of `Process.OnData` replaces the previous callback.

**Fetching:** The callback does not read anything itself. Fetch the data in the script with `Process.Read`, `Process.ReadLine` or `Process.ReadError`.

**Privileges:** If the file that contains the script has the extended privilege `fmplugin`, it must be enabled in the privilege set of the logged-in account (or `fmpluginGFMC`). Otherwise FileMaker refuses to start the script (error 825); gFM Core notes this in the log `gfm-core.log`.

**Server:** There are no callbacks on FileMaker Server; the function is not available there.

#### Replaces

MBS `Shell.SetDataAvailableScript`.

### Process.Read

```fm
Process.Read ( handle { ; maxBytes ; encoding } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Fetches the standard output of the program that has arrived so far, without waiting.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |
| `maxBytes` (optional) | Number | At most this many bytes; 0 or empty (default): everything that is there |
| `encoding` (optional) | Text | `utf8` (default): as text, complete characters only; `base64` or `hex` (lowercase): byte-exact for binary data |

#### Return value

The fetched output; empty text if nothing is there. Fetched data is removed from the buffer.

With `utf8`, a character whose bytes have not all arrived yet remains in the buffer until the rest is there. The result may therefore be slightly shorter than `maxBytes`.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |
| `INVALID_PARAMETER` | `maxBytes` is negative or `encoding` is unknown. |

#### Example

Fetch everything that is there:

```fm
GFM ( "Process.Read" ; $handle )
```

Binary output as hex:

```fm
GFM ( "Process.Read" ; $handle ; 0 ; "hex" )
```

#### Notes

Immediately after a program has ended, the last part of its output may still be on its way for a moment. If you only need the complete output of a short call, use `Process.Run`: it also waits for this.

#### Replaces

MBS `Shell.ReadOutputText`. With `hex`, gFM Core returns lowercase letters, MBS uppercase letters.

### Process.ReadError

```fm
Process.ReadError ( handle { ; maxBytes ; encoding } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Fetches the error output (stderr) of the program that has arrived so far, without waiting. Otherwise like `Process.Read`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |
| `maxBytes` (optional) | Number | At most this many bytes; 0 or empty (default): everything that is there |
| `encoding` (optional) | Text | `utf8` (default), `base64` or `hex` – as with `Process.Read` |

#### Return value

The fetched error output; empty text if nothing is there.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |
| `INVALID_PARAMETER` | `maxBytes` is negative or `encoding` is unknown. |

#### Example

```fm
GFM ( "Process.ReadError" ; $handle )
```

#### Notes

Read the error output regularly as well if a program writes a lot to it. If its buffer is full, the program waits.

#### Replaces

MBS `Shell.ReadErrorText`.

### Process.ReadLine

```fm
Process.ReadLine ( handle )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Fetches the next complete line of standard output without waiting – useful for programs that respond line by line.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |

#### Return value

The line without the terminating LF. If no complete line is there yet, empty text. After the output has ended, a remainder without a line ending is returned as the last line.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

Read a response in JSON format:

```fm
JSONGetElement ( GFM ( "Process.ReadLine" ; $handle ) ; "result" )
```

#### Notes

**Empty line or no line:** Both result in empty text. Distinguish them with `Process.Available` before and after the call: if the number has decreased, an empty line was fetched; otherwise, no complete line is available yet.

**CR LF:** Lines are split only at LF. If a program writes line endings as CR LF, the CR remains at the end of the line; remove it with `Substitute ( line ; Char ( 13 ) ; "" )`.

### Process.Release

```fm
Process.Release ( handle )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Releases the handle. If the program is still running, gFM Core ends it.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |

#### Return value

Empty text.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has already been released. |

#### Example

```fm
GFM ( "Process.Release" ; $handle )
```

#### Notes

A running program is ended as with `Process.Terminate`, but with a grace period of 1 second instead of 2 seconds. Output that has not been fetched is lost. Release every handle when you no longer need it.

#### Replaces

MBS `Shell.Release`.

### Process.Run

```fm
Process.Run ( program ; arguments { ; options ; input ; timeoutMs } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–5

Starts an allowed program, writes `input` to its input, waits for it to end and returns the exit code and the outputs as JSON. The simplest form for short calls.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `program` | Path | Absolute path of the program |
| `arguments` | JSON | Array of arguments as with `Process.Start`; empty: none |
| `options` (optional) | JSON | `cwd`, `env`, `clearEnv`, `sha256` as with `Process.Start` |
| `input` (optional) | Text | Text for standard input (UTF-8); the input is then closed |
| `timeoutMs` (optional) | Number | Maximum waiting time in milliseconds; default 30000. 0, negative values and values above 600000 mean 600000 (10 minutes) |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `exitCode` | Exit code of the program (signal n: 128 + n); `null` if it cannot be determined |
| `stdout` | Standard output as text |
| `stderr` | Error output as text |
| `timedOut` | `true` if the time ran out and gFM Core ended the program |

Invalid UTF-8 sequences in `stdout` and `stderr` are replaced by the replacement character U+FFFD.

#### Errors

| Code | When |
|---|---|
| `PROCESS_NOT_ALLOWED` | The program is not allowed (see the module introduction). |
| `PROCESS_HASH_MISMATCH` | The SHA-256 from `options` or from the allowlist does not match the program. |
| `INVALID_PARAMETER` | `arguments` or `options` is invalid (as with `Process.Start`), or the program path is not absolute. |
| `FILE_NOT_FOUND` | The allowed program does not exist. |
| `ACCESS_DENIED` | The program is not executable, or it cannot be read to verify the checksum – also if it is specified with `sha256` but is missing. |
| `PROCESS_START_FAILED` | The operating system refused to start the program. |
| `PROCESS_BUFFER_FULL` | `input` is larger than 256 MB. |
| `PROCESS_INPUT_CLOSED` | The program ended before `input` had been passed. |
| `PATH_INVALID` | A FileMaker path cannot be converted. |

#### Example

Sort two lines (`/usr/bin/sort` must be on the allowlist). The lines are separated with LF because `sort` does not recognize a CR as a line ending:

```fm
GFM ( "Process.Run" ; "/usr/bin/sort" ; "" ; "" ; Substitute ( "Pear¶Apple" ; ¶ ; Char ( 10 ) ) ; 5000 )
```

The result contains `"exitCode":0`, `"timedOut":false` and, in `stdout`, the lines `Apple` and `Pear`.

#### Notes

**FileMaker waits:** Until the program ends or the time runs out, FileMaker is blocked. If the time runs out, gFM Core ends the program together with its child processes (macOS/Linux: SIGTERM, after 1 second SIGKILL; Windows: close the input, end the program after 1 second). After the program has ended, `Process.Run` waits briefly until all output has arrived.

**Large outputs:** gFM Core accepts up to 256 MB per output stream; beyond that, the program waits until the output is fetched, and `Process.Run` only ends when the time limit is reached. For larger outputs or long runs, use `Process.Start` and fetch the output continuously with `Process.Read`.

### Process.Start

```fm
Process.Start ( program ; arguments { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Starts an allowed program without a shell and returns the handle with which you address it through the other Process functions.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `program` | Path | Absolute path of the program |
| `arguments` | JSON | Array of arguments, e.g. `["--format","pdf"]`. Texts and numbers are passed unchanged to the program, `true`/`false` as text. Empty: no arguments |
| `options` (optional) | JSON | Object with the keys from the table below |

Options:

| Key | Meaning |
|---|---|
| `cwd` | Working folder of the program (native or FileMaker path); default: unchanged |
| `env` | Object with environment variables, e.g. `{"LANG":"de_DE.UTF-8"}`; adds to or overrides the inherited environment |
| `clearEnv` | `true` or 1: do not inherit the environment of FileMaker. Then only `env` and a simple search path apply (macOS/Linux `PATH=/usr/bin:/bin`, Windows `SystemRoot` and `PATH` pointing to System32) |
| `sha256` | SHA-256 of the program file as hex text (uppercase or lowercase); allows the program if it matches |

#### Return value

The handle of the process (an integer starting at 1).

#### Errors

| Code | When |
|---|---|
| `PROCESS_NOT_ALLOWED` | The program is not allowed (see the module introduction); `detail.allowlist` gives the path of the allowlist. |
| `PROCESS_HASH_MISMATCH` | The SHA-256 from `options` or from the allowlist does not match; `detail.actual` gives the actual value. |
| `INVALID_PARAMETER` | `arguments` is not a JSON array or contains something other than texts, numbers and Boolean values; `options` is not a JSON object, contains an unknown option or an `env` that is not an object; a variable name is empty or contains `=`; the program path is not absolute. |
| `FILE_NOT_FOUND` | The allowed program does not exist. |
| `ACCESS_DENIED` | The program is not executable, or it cannot be read to verify the checksum – also if it is specified with `sha256` but is missing. |
| `PROCESS_START_FAILED` | The operating system refused to start the program. |
| `PATH_INVALID` | A FileMaker path cannot be converted. |

#### Example

Start a program with a checksum; `JSONSetElement` builds the arguments:

```fm
GFM ( "Process.Start" ;
  "/usr/local/bin/werkzeug" ;
  JSONSetElement ( "[]" ; [ 0 ; "--input" ; JSONString ] ; [ 1 ; $path ; JSONString ] ) ;
  JSONSetElement ( "{}" ; "sha256" ; $checksum ; JSONString ) )
```

A program from the allowlist with its own working folder and an environment variable:

```fm
GFM ( "Process.Start" ; "/usr/bin/sort" ; "[\"-r\"]" ; "{\"cwd\":\"/tmp\",\"env\":{\"LC_ALL\":\"C\"}}" )
```

#### Notes

**Record the checksum:** Determine the SHA-256 once with `Hash.File` when you set up the program, and store it. If it is calculated in the same calculation as the start, it protects against nothing. After an update of the program, the checksum changes; you then get `PROCESS_HASH_MISMATCH` until you store the new value.

**Cleaning up:** Release the handle with `Process.Release` when you no longer need the program.

#### Replaces

MBS `Shell.New` with `Shell.Execute`. With gFM Core, the arguments are passed as a JSON array, and the program must be allowed.

### Process.Status

```fm
Process.Status ( handle )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Returns the state of a process as JSON.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `handle` | The handle |
| `pid` | Process ID in the operating system |
| `program` | Path of the program |
| `running` | `true` while the program is running |
| `exitCode` | Exit code; `null` while the program is running |
| `available` | Bytes in standard output, not yet fetched |
| `availableError` | Bytes in error output, not yet fetched |
| `written` | Bytes actually written to the program so far |

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
JSONGetElement ( GFM ( "Process.Status" ; $handle ) ; "availableError" )
```

### Process.Terminate

```fm
Process.Terminate ( handle { ; immediately } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Ends the program together with the programs it started itself.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |
| `immediately` (optional) | 1/0 | 1: force-quit immediately; 0 (default): first ask the program to quit, force-quit after 2 seconds |

#### Return value

The exit code after the end (as with `Process.ExitCode`), or empty text if the program has not ended yet. If it had already ended, nothing happens and you receive its exit code.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
GFM ( "Process.Terminate" ; $handle )
```

#### Notes

**macOS and Linux:** gFM Core sends SIGTERM to the process group and SIGKILL after 2 seconds; with `immediately` = 1, SIGKILL right away. A program that can be ended with SIGTERM then usually returns the exit code 143.

**Windows:** Windows has no SIGTERM. gFM Core therefore first closes the program's input and, after 2 seconds, ends it together with its job object (exit code 137); with `immediately` = 1, right away.

FileMaker waits during this time. The handle remains valid so that you can read the remaining output; then release it with `Process.Release`.

#### Replaces

MBS `Shell.Terminate`. gFM Core ends the entire process group.

### Process.Wait

```fm
Process.Wait ( handle ; ms )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Waits until the program ends – at most for the specified time.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |
| `ms` | Number | Maximum waiting time in milliseconds. 0: only check. Negative values and values above 600000 mean 600000 (10 minutes) |

#### Return value

1 if the program has ended (also if it had already ended before), 0 if it is still running after the time has elapsed.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |

#### Example

```fm
If ( GFM ( "Process.Wait" ; $handle ; 5000 ) = 1 ; GFM ( "Process.ExitCode" ; $handle ) ; "still running" )
```

#### Notes

FileMaker is blocked while the function waits. For long runs, `Process.OnData` is the better choice.

#### Replaces

MBS `Shell.Wait`. MBS expects seconds, gFM Core milliseconds.

### Process.Write

```fm
Process.Write ( handle ; text { ; encoding } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Writes text or bytes to the program's input. The data is queued and written in the background; the function does not wait.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |
| `text` | Text | The data |
| `encoding` (optional) | Text | `utf8` (default): the text as UTF-8; `base64`: the text is Base64, the decoded bytes are written; `hex`: the text is hex (without spaces), the bytes are written |

#### Return value

The number of bytes queued.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |
| `PROCESS_INPUT_CLOSED` | The input is closed (`Process.CloseInput`) or the program has ended. |
| `PROCESS_BUFFER_FULL` | More than 256 MB are waiting to be read by the program. |
| `INVALID_PARAMETER` | `encoding` is unknown, or the Base64 or hex text is invalid. |

#### Example

```fm
GFM ( "Process.Write" ; $handle ; "Grüße" & Char ( 10 ) )
```

This results in 8: `ü` and `ß` each take two bytes in UTF-8, plus the LF.

Three bytes as hex:

```fm
GFM ( "Process.Write" ; $handle ; "00ff0a" ; "hex" )
```

#### Notes

A ¶ in the text is sent to the program as CR (character 13). For lines with LF, use `Process.WriteLine` or `Char ( 10 )`. `Process.Status` shows under `written` how many bytes have actually been written.

#### Replaces

MBS `Shell.WriteInputText`.

### Process.WriteLine

```fm
Process.WriteLine ( handle ; text )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Writes a text and a line ending (LF) to the program's input – suitable for programs that read line by line, for example with JSON lines (NDJSON).

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `handle` | Number | Handle from `Process.Start` |
| `text` | Text | The line without a line ending |

#### Return value

The number of bytes queued, including the LF.

#### Errors

| Code | When |
|---|---|
| `PROCESS_UNKNOWN_HANDLE` | The handle is unknown or has been released. |
| `PROCESS_INPUT_CLOSED` | The input is closed or the program has ended. |
| `PROCESS_BUFFER_FULL` | More than 256 MB are waiting to be read by the program. |

#### Example

Send a request as a JSON line:

```fm
GFM ( "Process.WriteLine" ; $handle ; JSONSetElement ( "{}" ; [ "id" ; 1 ; JSONNumber ] ; [ "op" ; "ping" ; JSONString ] ) )
```

#### Notes

The text itself should not contain line breaks; a ¶ in it would be sent to the program as CR.

#### Replaces

MBS `Shell.WriteInputText` with an appended line ending.

## Progress module

A progress window for long scripts: title, text above and below the bar, a bar in percent or as an activity indicator, and a cancel button. The window floats above FileMaker, does not take the focus away from FileMaker and shows changes immediately, even while a script is running. There is one progress window per FileMaker application.

There are two ways to control the window:

- **Start, Step, End** – the convenient way: `Progress.Start` sets the total, each `Progress.Step` counts on and reports whether the user has canceled; gFM Core calculates the percentage and the remaining time itself. The window appears only if the work takes longer (default: 500 milliseconds). These three functions run everywhere: without a user interface (FileMaker Server, also on Linux), they only count, and the same script runs unchanged on the server.
- **Individual commands** – `Progress.Show`, `Progress.SetValue`, `Progress.SetTopText`, `Progress.SetBottomText`, `Progress.SetTitle`, `Progress.SetButton`, `Progress.Update`, `Progress.Cancelled` and `Progress.Hide` let you control every detail yourself. They are available on macOS and Windows; on FileMaker Server they do nothing and return empty text or 0. They are not available on Linux (`NOT_SUPPORTED_ON_PLATFORM`).

The user cancels with a mouse click on the button. On Windows, the window cannot be operated with the keyboard; on macOS, the Esc key works only if you have clicked the window first.

A typical script with Start, Step and End:

```text
Set Variable [ $x ; GFM ( "Progress.Start" ; "Exporting receipts" ; "" ; JSONSetElement ( "{}" ; "total" ; Get ( FoundCount ) ; JSONNumber ) ) ]
Go to Record/Request/Page [ First ]
Loop
  Exit Loop If [ GFM ( "Progress.Step" ; "Receipt " & Receipts::ReceiptNumber ) ]
  # … work for each record …
  Go to Record/Request/Page [ Next ; Exit after last: On ]
End Loop
Set Variable [ $duration ; GFM ( "Progress.End" ) ]
```

### Progress.Cancelled

```fm
Progress.Cancelled
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 0

Queries whether the user has clicked the cancel button since the window was last shown.

#### Parameters

None

#### Return value

1 if the cancel button was clicked, otherwise 0. Always 0 without a user interface.

#### Errors

No errors of its own.

#### Example

In the loop body of a script:

```fm
GFM ( "Progress.Cancelled" )
```

As the condition of “Exit Loop If”, this ends the loop as soon as the user cancels.

#### Notes

`Progress.Cancelled` itself accepts a pending click on the cancel button; a separate `Progress.Update` beforehand is not necessary. After the click, the button is disabled. `Progress.Show` resets the state.

#### Replaces

MBS `ProgressDialog.GetCancel`.

### Progress.End

```fm
Progress.End
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Ends a progress started with `Progress.Start` and closes the window.

#### Parameters

None

#### Return value

The duration since `Progress.Start` in seconds, rounded to one decimal place. If no progress was running, 0.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Progress.End" )
```

After a run of two and a half seconds, the result is the number 2.5.

#### Notes

The window is closed only if `Progress.Start` or `Progress.Step` opened it. A window opened with `Progress.Show` is closed by `Progress.Hide`.

### Progress.Hide

```fm
Progress.Hide
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 0

Hides the progress window.

#### Parameters

None

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
IsEmpty ( GFM ( "Progress.Hide" ) )
```

Result: `1`

#### Notes

Title and texts remain stored; a later `Progress.Show` without parameters shows them again.

#### Replaces

MBS `ProgressDialog.Hide`. MBS returns `OK`, gFM Core empty text.

### Progress.SetBottomText

```fm
Progress.SetBottomText ( text )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 1

Sets the text below the bar, for example “Step 2 of 5”.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `text` | Text | The new text; empty clears it |

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
IsEmpty ( GFM ( "Progress.SetBottomText" ; "Step 2" ) )
```

Result: `1`

#### Notes

The text can also be set before `Progress.Show`; it then appears when the window is shown. `Progress.Step` overwrites it with the counter and the remaining time.

#### Replaces

MBS `ProgressDialog.SetBottomText`.

### Progress.SetButton

```fm
Progress.SetButton ( text )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 1

Sets the label of the button or hides the button.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `text` | Text | Label, e.g. `Stop`; empty hides the button |

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

Window without a button, if canceling is not intended:

```fm
GFM ( "Progress.SetButton" ; "" )
```

#### Notes

The default is “Cancel” in the language of the gFM Core windows (see `Core.Settings`). The label remains until you change it again or `Progress.Start` sets a new one.

#### Replaces

MBS `ProgressDialog.SetButtonCaption`.

### Progress.SetTitle

```fm
Progress.SetTitle ( text )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 1

Sets the window title.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `text` | Text | The title |

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Progress.SetTitle" ; "Data synchronization" )
```

#### Notes

The default is “gFM”.

#### Replaces

MBS `ProgressDialog.SetTitle`.

### Progress.SetTopText

```fm
Progress.SetTopText ( text )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 1

Sets the highlighted text above the bar; it usually describes the current task.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `text` | Text | The new text; empty clears it |

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Progress.SetTopText" ; "Synchronizing customers …" )
```

#### Notes

The window shortens texts that are too long with “…”.

#### Replaces

MBS `ProgressDialog.SetTopText`.

### Progress.SetValue

```fm
Progress.SetValue ( value )
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 1

Sets the position of the bar in percent or switches to an activity indicator if the total amount is unknown.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `value` | Number | 0 to 100; values above 100 show a full bar. Negative or empty: activity indicator (indeterminate progress) |

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

Decimals and empty values are allowed:

```fm
GFM ( "Progress.SetValue" ; 25 / 2 ) & GFM ( "Progress.SetValue" ; "" ) & "[ok]"
```

Result: `[ok]`

Percentage from the record number:

```fm
GFM ( "Progress.SetValue" ; Get ( RecordNumber ) / Get ( FoundCount ) * 100 )
```

#### Notes

The value is read as a FileMaker number; text such as “12,5” from a German environment counts as 12.5.

#### Replaces

MBS `ProgressDialog.SetProgress` (which also uses -1 for indeterminate progress).

### Progress.Show

```fm
Progress.Show { ( title ; topText ; bottomText ; button ) }
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 0–4

Shows the progress window. Parameters that are specified replace the title, texts and label; omitted ones remain as they were last set.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `title` (optional) | Text | Window title. Default the first time: “gFM” |
| `topText` (optional) | Text | Text above the bar |
| `bottomText` (optional) | Text | Text below the bar |
| `button` (optional) | Text | Label of the button; empty hides it. Default the first time: “Cancel” in the language of the gFM Core windows |

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

A complete sequence with the individual commands:

```fm
Let ( [
  a = GFM ( "Progress.Show" ; "Export" ; "Top" ; "Bottom" ) ;
  b = GFM ( "Progress.SetValue" ; 50 ) ;
  c = GFM ( "Progress.SetBottomText" ; "Step 2" ) ;
  d = GFM ( "Progress.Update" ) ;
  e = GFM ( "Progress.Cancelled" ) ;
  f = GFM ( "Progress.Hide" )
] ;
  a & b & c & d & "|" & e & "|" & f
)
```

Result: `|0|`

#### Notes

The window appears above the FileMaker window, on Windows on the same screen. `Progress.Show` resets the state of `Progress.Cancelled`.

On FileMaker Server, `Progress.Show` only stores the texts and shows nothing.

#### Replaces

MBS `ProgressDialog.Show`. MBS returns `OK`, gFM Core empty text. Texts set before `Progress.Show` are kept, as with MBS.

### Progress.Start

```fm
Progress.Start ( title ; text { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0–3

Begins a progress with a known or unknown total. The window appears only if the work takes longer than the delay; short runs thus remain without a window.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `title` | Text | Window title; if the parameter is missing, “gFM” applies |
| `text` | Text | Text above the bar |
| `options` (optional) | JSON | Settings, see below |

| Option | Meaning |
|---|---|
| `total` | Number of steps. If not specified or 0: activity indicator instead of percent |
| `cancel` | Label of the button. Default: “Cancel” in the language of the gFM Core windows; empty: no button |
| `delayMs` | Delay in milliseconds before the window appears; 0 shows it immediately. Default: the setting `progressDelayMs` (500, see `Core.SetSetting`) |

#### Return value

The number 1.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `options` is not valid JSON. |

#### Example

Three steps, window immediately:

```fm
Let ( [
  a = GFM ( "Progress.Start" ; "Export" ; "Start" ; "{\"total\":3,\"delayMs\":0}" ) ;
  b = GFM ( "Progress.Step" ; "one" ) ;
  c = GFM ( "Progress.Step" ; "two" ; 2 ) ;
  d = GFM ( "Progress.End" )
] ;
  a & "|" & b & c & "|" & ( d ≥ 0 )
)
```

Result: `1|00|1`

Total from the found set:

```fm
GFM ( "Progress.Start" ; "Exporting invoices" ; "" ; JSONSetElement ( "{}" ; "total" ; Get ( FoundCount ) ; JSONNumber ) )
```

#### Notes

Without a user interface, `Progress.Start` only counts; `Progress.Step` then always returns 0, and `Progress.End` returns the duration.

A new `Progress.Start` starts over, even if the previous progress was not ended with `Progress.End`.

#### Replaces

MBS `ProgressDialog.Show` together with the calls for setting up the title, texts and button before a loop.

### Progress.Step

```fm
Progress.Step { ( text ; steps ) }
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0–2

Counts on, updates the bar and the remaining time and reports whether the user has canceled. Intended for the condition of “Exit Loop If”.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `text` (optional) | Text | New text above the bar; empty leaves it unchanged |
| `steps` (optional) | Number | Count on by this many steps. Default: 1 |

#### Return value

1 if the cancel button was clicked, otherwise 0.

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "Progress.Step" ; "Receipt " & Receipts::ReceiptNumber )
```

In the script as the condition of “Exit Loop If”: the result 1 ends the loop.

#### Notes

Below the bar, the window shows the counter, with `total` also the total and, after two seconds, an estimated remaining time, e.g. “12 von 250 · noch etwa 2 Min.” (“12 of 250 · about 2 min. left”). The window is redrawn at most 20 times per second so that many small steps do not slow down the script.

As long as the window has not yet appeared (delay `delayMs`), nobody can cancel; `Progress.Step` then returns 0. Without a preceding `Progress.Start`, `Progress.Step` begins a progress without a total.

#### Replaces

The MBS sequence `ProgressDialog.SetProgress`, `ProgressDialog.SetBottomText`, `ProgressDialog.Update` and `ProgressDialog.GetCancel` in each loop iteration.

### Progress.Update

```fm
Progress.Update
```

Platforms: macOS, Windows · FileMaker Server: yes · Status: stable · Parameters: 0

Redraws the window and accepts a click on the cancel button.

#### Parameters

None

#### Return value

Empty text.

#### Errors

No errors of its own.

#### Example

```fm
IsEmpty ( GFM ( "Progress.Update" ) )
```

Result: `1`

#### Notes

`Progress.Update` processes only events of the progress window. On macOS, FileMaker receives all other events after the script, in their original order. On Windows, mouse movements and clicks on other windows are discarded; keyboard input and all other messages are kept for FileMaker.

#### Replaces

MBS `ProgressDialog.Update`.

## SEPA module

Create SEPA payment files from JSON: credit transfers in the pain.001 format and direct debits in the pain.008 format according to ISO 20022. You then upload the files in online banking or in your banking software. gFM Core only creates the files; it does not send anything and needs no network. The functions also run on FileMaker Server.

Before writing, gFM Core checks all details: IBAN (check digits and SEPA area), BIC, creditor ID, mandate, amounts, lengths and characters. If it finds errors, no file is created. Instead, the function reports `SEPA_INVALID` and lists every faulty item in `detail.problems` with `path` (e.g. `payments[2].creditor.iban`) and `message`.

The terms:

- **pain.001** (Customer Credit Transfer Initiation): an order to your own bank to execute one or more credit transfers. The default is version pain.001.001.09; optionally pain.001.001.03 for banks that only accept the older version.
- **pain.008** (Customer Direct Debit Initiation): an order to collect SEPA direct debits. The default is pain.008.001.08; optionally pain.008.001.02.
- **Batch**: a block within a file with a common execution date (for direct debits, additionally the same direct debit type and sequence). gFM Core forms the batches itself and calculates the number of transactions and the control sum for each batch and for the entire file.
- **End-to-end ID**: your identifier of a payment (at most 35 characters). It appears on the payee's bank statement. If it is missing, gFM Core writes `NOTPROVIDED`.
- **Mandate**: the payer's authorization to collect, with the mandate reference and the date of signature.

**Amounts** are specified as a number or as text: `100.00`, `"100.00"` or `"100,00"`. Allowed are 0.01 to 999,999,999.99 with at most two decimal places. gFM Core calculates exactly, without rounding errors and independently of the locale of the file. Thousands separators are not allowed.

**Dates** as text `2026-12-15` or `15.12.2026`. In the file, they appear as `YYYY-MM-DD`.

**Character set:** In SEPA files, banks accept only a restricted character set. gFM Core therefore converts names and remittance information: umlauts are transliterated (`Müller` becomes `Mueller`), accented letters become the base letter (`é` becomes `e`), `&` becomes `+`, typographic quotation marks and dashes are replaced, and characters that cannot be represented become a period. With the option `charset` = `dk`, Ä, Ö, Ü, ä, ö, ü, ß as well as `&`, `*`, `$` and `%` are kept, as permitted by the rules of the German Banking Industry Committee (Deutsche Kreditwirtschaft). Names are truncated after 70 characters.

**Common options** (`options`, JSON object) of both functions:

| Key | Meaning |
|---|---|
| `version` | Version of the file, see the individual functions |
| `charset` | `epc` (default): basic character set, umlauts are transliterated; `dk`: additionally umlauts, ß and `& * $ %` |
| `creationDateTime` | Creation time in the file, e.g. `2026-12-10T10:00:00`; default: now (local time) |
| `pretty` | `true` (default): indented with line breaks; `false`: without indentation and line breaks |

**Output** (`target`): empty returns the file as text. A file name without a path, e.g. `ueberweisung.xml`, returns a container with this file. A path (with `/` or `\` or as a FileMaker path) writes the file there and replaces an existing file; the result is then the path.

### SEPA.CreditTransfer

```fm
SEPA.CreditTransfer ( data { ; options ; target } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Creates a SEPA credit transfer file (pain.001) with one or more credit transfers from your account. Typical for payment runs to suppliers, salaries or refunds.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `data` | JSON | Originator and payments; for the structure, see below |
| `options` (optional) | JSON | Common options (see the module introduction). `version`: `pain.001.001.09` (default, also `09`) or `pain.001.001.03` (also `03`). Default: empty |
| `target` (optional) | Text | Empty (default): file as text; file name: container; path: write the file |

Structure of `data`:

| Key | Meaning |
|---|---|
| `debtor` | Originator, i.e. your account: `name`, `iban`, `bic` (optional). Required. |
| `payments` | Array of credit transfers (see below). At least one. |
| `executionDate` | Requested execution date; default: today |
| `messageId` | Identifier of the file, at most 35 characters from `A–Z a–z 0–9 / - ? : ( ) . , ' +` and spaces, not starting with `/` and without `//`; default: generated (`GFM…`) |
| `initiatingParty` | Submitting party; default: name of the originator |
| `batchBooking` | `true` (default): batch booking on your account; `false`: each payment individually |
| `instant` | `true`: instant credit transfer (SEPA Instant); default `false` |
| `categoryPurpose` | Category of the payments as a four-character ISO 20022 code, e.g. `SALA` (salary) or `SUPP` (supplier) |
| `currency` | Only `EUR` (default) |

Each payment in `payments`:

| Key | Meaning |
|---|---|
| `amount` | Amount in euros. Required. |
| `creditor` | Payee: `name`, `iban`, `bic` (optional). Required. |
| `remittance` | Remittance information, at most 140 characters |
| `reference` | Structured reference (RF reference according to ISO 11649) instead of `remittance`; only one of the two |
| `endToEndId` | Your identifier of the payment (at most 35 characters, characters as with `messageId`); default `NOTPROVIDED` |
| `purpose` | Purpose of the payment as a four-character ISO 20022 code, e.g. `GDDS` |
| `ultimateDebtor` | Different originator (on whose behalf you are paying) |
| `ultimateCreditor` | Different payee |
| `executionDate` | Separate execution date; the payment is then placed in a batch of its own |
| `currency` | Only `EUR` |

#### Return value

The credit transfer file (XML, UTF-8) as text, as a container or – with a path in `target` – the path of the written file.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `data` is empty. |
| `INVALID_PARAMETER` | `data` or `options` is not valid JSON, or `data` is not a JSON object. |
| `SEPA_INVALID` | Details are missing or invalid, e.g. an IBAN with wrong check digits, an amount outside the permitted range, remittance information that is too long, no payments, an unknown `version`. `detail.problems` lists every item. |
| `PATH_INVALID` | The path in `target` cannot be converted. |
| `ACCESS_DENIED` | The file in `target` cannot be written. |
| `IO_ERROR` | Error while writing the file. |

#### Example

Two credit transfers as text; the file contains two payments with the control sum 100.10:

```fm
GFM ( "SEPA.CreditTransfer" ; "{\"messageId\":\"T-1\",\"debtor\":{\"name\":\"Muster GmbH\",\"iban\":\"DE89370400440532013000\"},\"executionDate\":\"2026-12-15\",\"payments\":[{\"amount\":\"100.00\",\"creditor\":{\"name\":\"Erika Mustermann\",\"iban\":\"AT611904300234573201\"},\"remittance\":\"Invoice 4711\"},{\"amount\":\"0.10\",\"creditor\":{\"name\":\"Erika Mustermann\",\"iban\":\"AT611904300234573201\"}}]}" ; "{\"creationDateTime\":\"2026-12-10T10:00:00\"}" )
```

Result (pattern): `(?s)pain\.001\.001\.09.*<NbOfTxs>2</NbOfTxs>.*<CtrlSum>100\.10</CtrlSum>`

A negative amount is rejected:

```fm
GFM ( "SEPA.CreditTransfer" ; "{\"debtor\":{\"name\":\"Muster GmbH\",\"iban\":\"DE89370400440532013000\"},\"payments\":[{\"amount\":\"-5\",\"creditor\":{\"name\":\"Erika Mustermann\",\"iban\":\"AT611904300234573201\"}}]}" )
```

Result (pattern): `"code":"SEPA_INVALID"`

Compile the data with `JSONSetElement` and write the file to the Documents folder for a bank that only accepts the older version:

```fm
Let ( [
  data = JSONSetElement ( "{}" ;
    [ "debtor.name" ; "Muster GmbH" ; JSONString ] ;
    [ "debtor.iban" ; "DE89370400440532013000" ; JSONString ] ;
    [ "executionDate" ; "2026-12-15" ; JSONString ] ;
    [ "payments[0].amount" ; "249.90" ; JSONString ] ;
    [ "payments[0].creditor.name" ; "Erika Mustermann" ; JSONString ] ;
    [ "payments[0].creditor.iban" ; "AT611904300234573201" ; JSONString ] ;
    [ "payments[0].remittance" ; "Invoice 2026-0042" ; JSONString ] ;
    [ "payments[0].endToEndId" ; "RE-2026-0042" ; JSONString ]
  ) ;
  options = JSONSetElement ( "{}" ; "version" ; "pain.001.001.03" ; JSONString )
] ;
  GFM ( "SEPA.CreditTransfer" ; data ; options ; Get ( DocumentsPath ) & "ueberweisung.xml" )
)
```

The result is the path of the written file.

#### Notes

The payments of one execution date are placed in a common batch. Several execution dates result in several batches in the same file.

Remittance information with more than 140 characters is not truncated but reported as an error. Shorten it beforehand if necessary.

Which version your bank accepts is stated in its documentation on data exchange.

The BIC is optional. If it is missing for the originator, gFM Core writes `NOTPROVIDED` for the originator's bank; if it is missing for the payee, the payee's bank is omitted from the file.

gFM Core only checks whether the execution date is a valid date. A date in the past is not rejected.

### SEPA.DirectDebit

```fm
SEPA.DirectDebit ( data { ; options ; target } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Creates a SEPA direct debit file (pain.008) with which you collect amounts from the accounts of your customers or members. Prerequisites are a creditor ID and a signed mandate for each payer.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `data` | JSON | Creditor and direct debits; for the structure, see below |
| `options` (optional) | JSON | Common options (see the module introduction). `version`: `pain.008.001.08` (default, also `08`) or `pain.008.001.02` (also `02`). Default: empty |
| `target` (optional) | Text | Empty (default): file as text; file name: container; path: write the file |

Structure of `data`:

| Key | Meaning |
|---|---|
| `creditor` | Creditor, i.e. your account: `name`, `iban`, `bic` (optional) and `creditorId` (creditor ID). Required. |
| `debits` | Array of direct debits (see below). At least one. |
| `collectionDate` | Due date (day of the debit). Required, even if individual direct debits have a date of their own. |
| `sequenceType` | Sequence: `FRST` (first direct debit of a mandate), `RCUR` (recurring direct debit, default), `OOFF` (one-off direct debit), `FNAL` (final direct debit) |
| `localInstrument` | Direct debit type: `CORE` (SEPA Core Direct Debit, default) or `B2B` (SEPA Business-to-Business Direct Debit) |
| `messageId` | Identifier of the file as with `SEPA.CreditTransfer`; default: generated |
| `initiatingParty` | Submitting party; default: name of the creditor |
| `batchBooking` | `true` (default): batch booking on your account; `false`: each direct debit individually |
| `categoryPurpose` | Category as a four-character ISO 20022 code |

Each direct debit in `debits`:

| Key | Meaning |
|---|---|
| `amount` | Amount in euros. Required. |
| `mandateId` | Mandate reference, at most 35 characters (characters as with `messageId`). Required. |
| `mandateDate` | Date on which the mandate was signed. Required. |
| `debtor` | Payer: `name`, `iban`, `bic` (optional). Required. |
| `remittance` | Remittance information, at most 140 characters |
| `reference` | RF reference instead of `remittance`; only one of the two |
| `endToEndId` | Your identifier of the direct debit; default `NOTPROVIDED` |
| `purpose` | Purpose as a four-character ISO 20022 code |
| `ultimateDebtor` | Different payer |
| `collectionDate`, `sequenceType`, `localInstrument` | Different details for this direct debit; it is then placed in a batch of its own |
| `amendment` | Change to the mandate since the last direct debit, see below |

Mandate amendment (`amendment`), all keys optional:

| Key | Meaning |
|---|---|
| `originalMandateId` | Previous mandate reference |
| `originalCreditorId` | Previous creditor ID |
| `originalCreditorName` | Previous name of the creditor |
| `originalDebtorIban` | Previous IBAN of the payer |
| `debtorAgentChanged` | `true` if the payer has changed banks (the file then contains `SMNDA`) |

#### Return value

The direct debit file (XML, UTF-8) as text, as a container or – with a path in `target` – the path of the written file.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `data` is empty. |
| `INVALID_PARAMETER` | `data` or `options` is not valid JSON, or `data` is not a JSON object. |
| `SEPA_INVALID` | Details are missing or invalid, e.g. a creditor ID with wrong check digits, a missing mandate reference or signature date, a missing due date, an unknown sequence or direct debit type. `detail.problems` lists every item. |
| `PATH_INVALID` | The path in `target` cannot be converted. |
| `ACCESS_DENIED` | The file in `target` cannot be written. |
| `IO_ERROR` | Error while writing the file. |

#### Example

A recurring direct debit as text:

```fm
GFM ( "SEPA.DirectDebit" ; "{\"messageId\":\"TEST-2\",\"creditor\":{\"name\":\"Muster GmbH\",\"iban\":\"DE89370400440532013000\",\"creditorId\":\"DE98ZZZ09999999999\"},\"collectionDate\":\"2026-12-20\",\"sequenceType\":\"RCUR\",\"localInstrument\":\"CORE\",\"debits\":[{\"amount\":\"49.90\",\"mandateId\":\"M-001\",\"mandateDate\":\"2025-01-15\",\"debtor\":{\"name\":\"Erika Mustermann\",\"iban\":\"AT611904300234573201\"},\"remittance\":\"Membership fee\"}]}" )
```

Result (pattern): `(?s)pain\.008\.001\.08.*<CtrlSum>49\.90</CtrlSum>.*<SeqTp>RCUR</SeqTp>.*<MndtId>M-001</MndtId>`

Create the file as a container, for example to store it in a container field or to save it with `Export Field Contents`:

```fm
GFM ( "SEPA.DirectDebit" ; $directDebits ; "" ; "lastschrift.xml" )
```

#### Notes

The direct debits are grouped into batches by due date, direct debit type and sequence. You can therefore mix first and recurring direct debits, or core and business-to-business direct debits, in one call.

gFM Core only checks whether the due date is a valid date. It does not check your bank's lead times.

The BIC is optional. If it is missing, gFM Core writes `NOTPROVIDED` for the bank of the creditor or of the payer.

## SQL module

FileMaker SQL with write access: create, change and delete records without opening a layout. The native function `ExecuteSQL` can only read (SELECT). The functions of this module use the same SQL interface of FileMaker but also accept INSERT, UPDATE and DELETE. Schema changes (ALTER, CREATE, DROP) run via `SQL.ExecuteOnIdle`.

Everything runs in FileMaker itself, without a network and without external programs, on macOS, Windows and Linux as well as on FileMaker Server.

**Common terms**

- **`file`:** Name of an open FileMaker file without extension, as returned by `Get ( FileName )`. Empty means the current file.
- **`table`, field names:** as in `ExecuteSQL`, the names of table occurrences and fields. gFM Core puts them in quotation marks itself; names with spaces, umlauts or periods therefore work without your own quotation marks. A name with quotation marks or control characters is rejected (`SQL_INVALID_IDENTIFIER`).
- **Values** are never inserted into the SQL text but bound as parameters. The FileMaker type is preserved: numbers, dates, times and timestamps arrive as such, and text arrives character for character (including quotation marks, paragraph marks, tabs and emojis). Content therefore cannot alter an SQL statement.

**Errors from FileMaker:** If FileMaker rejects a statement, the result is `SQL_ERROR`. `detail.fmError` contains the FileMaker error number (e.g. 8310 for a syntax error, 100 if the file is not open), and `detail.fmMessage` the message of the SQL interface if FileMaker provides one (such as “FQL0007/… The column named …” for an unknown field). In addition, there are `detail.file` and `detail.sql`. A violated field validation (e.g. “not empty”) also results in `SQL_ERROR`; the record is then not created.

### SQL.Delete

```fm
SQL.Delete ( file ; table ; keyField ; keyValue )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 4

Deletes exactly one record that has the key value in the key field. If there is no such record or there are several, nothing is deleted and the function reports an error.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | Name of the open file; empty = current file |
| `table` | Text | Table occurrence |
| `keyField` | Text | Field used to find the record, e.g. the primary key ID |
| `keyValue` | Text, number, date … | Value to search for; must not be empty |

#### Return value

The number 1.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `table`, `keyField` or `keyValue` is empty. There is no delete without a condition. |
| `INVALID_PARAMETER` | `file` is empty and the current file cannot be determined. |
| `SQL_INVALID_IDENTIFIER` | The table or field name contains quotation marks or control characters. |
| `SQL_NO_RECORD` | No record has this key value. |
| `SQL_NOT_UNIQUE` | Several records have this key value; nothing was deleted. `detail.matches` gives the number. |
| `SQL_ERROR` | FileMaker rejects the statement (see the module introduction). |

#### Example

An empty key value deletes nothing:

```fm
GFM ( "SQL.Delete" ; "" ; "Customers" ; "CustomerNumber" ; "" )
```

Result (pattern): `"code":"MISSING_PARAMETER"`

Delete a customer by their number:

```fm
GFM ( "SQL.Delete" ; "" ; "Customers" ; "CustomerNumber" ; "K-1001" )
```

Returns 1 if there was exactly one customer “K-1001”.

#### Notes

For `SQL_NO_RECORD` and `SQL_NOT_UNIQUE`, `detail` contains `table`, `keyField`, `keyValue` and `matches`.

gFM Core counts the matches before deleting. If another user changes records between counting and deleting, the result may differ.

#### Replaces

MBS `FM.DeleteRecord`. Differences: on success, gFM Core returns 1 instead of “OK”. An empty key value results in `MISSING_PARAMETER`.

### SQL.DeleteAll

```fm
SQL.DeleteAll ( file ; table ; keyField ; keyValue )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 4

Deletes all records that have the key value in the key field. If there are none, this is not an error.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | Name of the open file; empty = current file |
| `table` | Text | Table occurrence |
| `keyField` | Text | Field used to find the records |
| `keyValue` | Text, number, date … | Value to search for; must not be empty |

#### Return value

The number of records deleted; 0 if there was no match.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `table`, `keyField` or `keyValue` is empty. |
| `INVALID_PARAMETER` | `file` is empty and the current file cannot be determined. |
| `SQL_INVALID_IDENTIFIER` | The table or field name contains quotation marks or control characters. |
| `SQL_ERROR` | FileMaker rejects the statement (see the module introduction). |

#### Example

Delete all lines of an invoice:

```fm
GFM ( "SQL.DeleteAll" ; "" ; "LineItems" ; "InvoiceID" ; $invoiceID )
```

Returns the number of lines deleted, 0 if there was no match.

#### Notes

The number is the number of matches that gFM Core counted before deleting.

#### Replaces

MBS `FM.DeleteRecords`. Difference: on success, gFM Core returns the number instead of “OK”; without a match, 0 (MBS: “OK”).

### SQL.Execute

```fm
SQL.Execute ( file ; sql { ; columnSeparator ; rowSeparator ; parameter1 ; … } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–-1

Executes any FileMaker SQL statement: SELECT like `ExecuteSQL`, plus INSERT, UPDATE and DELETE. Pass values as `?` parameters.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | Name of the open file; empty = current file |
| `sql` | Text | The SQL statement, values as `?` |
| `columnSeparator` (optional) | Text | Character between the columns of the result; only the first character counts. Default: comma |
| `rowSeparator` (optional) | Text | Character between the rows; only the first character counts. Default: ¶ |
| `parameter1` (optional) | Any | Value for the first `?` |
| `…` (optional) | Any | Values for the further `?`, in the same order |

If you pass parameters but do not want to change the separators, specify `""` for both separators.

#### Return value

For SELECT, the result as text, character for character as with `ExecuteSQL`, with the same separators. For INSERT, UPDATE and DELETE, empty.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `sql` is empty. |
| `INVALID_PARAMETER` | `file` is empty and the current file cannot be determined. |
| `SQL_ERROR` | FileMaker rejects the statement, e.g. syntax error, unknown field, file not open (see the module introduction). |

#### Example

A syntax error is returned as an error with the FileMaker error number:

```fm
GFM ( "SQL.Execute" ; "" ; "SELEKT 1" )
```

Result (pattern): `"code":"SQL_ERROR".*"fmError":8310`

Query with a parameter and custom separators:

```fm
GFM ( "SQL.Execute" ; "" ; "SELECT Name, City FROM Customers WHERE Postcode = ? ORDER BY Name" ; "|" ; "" ; "10115" )
```

Returns one line “Name|City” per customer, with the lines separated by ¶.

Changing data, which `ExecuteSQL` cannot do:

```fm
GFM ( "SQL.Execute" ; "" ; "UPDATE Invoices SET Status = ? WHERE DueDate < ? AND Status = ?" ; "" ; "" ; "reminded" ; Get ( CurrentDate ) ; "open" )
```

Returns empty text if FileMaker has executed the statement.

#### Notes

Unlike `ExecuteSQL`, the function does not return “?” on an error but the error JSON with the error number and message from FileMaker.

An UPDATE or DELETE statement without WHERE changes or deletes all records of the table. For changes via a key, `SQL.Update` and `SQL.Delete` are safer: they check the number of matches beforehand.

In a workflow, you can call `SQL.Execute` at any point from version 0.20.3 on. In 0.20.0 to 0.20.2, FileMaker rejected the statement if the workflow had calculated something before (error 825, or error 5 on FileMaker Server); nothing was written in that case.

#### Replaces

MBS `FM.ExecuteSQL` and `FM.ExecuteFileSQL`. MBS `FM.UpdateRecords2` (two key fields) becomes an UPDATE with two conditions, e.g. `"UPDATE … SET … = ? WHERE a = ? AND b = ?"`.

### SQL.ExecuteOnIdle

```fm
SQL.ExecuteOnIdle ( file ; sql )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2

Executes a schema change (ALTER, CREATE or DROP) as soon as FileMaker is idle. FileMaker does not execute such statements during a calculation; the function therefore places them in a queue.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | Name of the open file; empty = current file |
| `sql` | Text | The statement; it must begin with ALTER, CREATE or DROP |

#### Return value

Empty. The statement is then only queued. `SQL.LastIdleError` tells you afterwards whether it has run.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `sql` is empty. |
| `INVALID_PARAMETER` | The statement does not begin with ALTER, CREATE or DROP (`detail.keyword` gives the first word), the queue is full (100 statements), or the current file cannot be determined. |

#### Example

Create a field and then check the result. The two calculations go in two “Set Variable” steps in the script, with a short pause in between. First:

```fm
GFM ( "SQL.ExecuteOnIdle" ; "" ; "ALTER TABLE Customers ADD Note2 VARCHAR" )
```

Then, in the script, use “Pause/Resume Script” with a short duration (e.g. 0.1 seconds) so that FileMaker can execute the statement, and then:

```fm
GFM ( "SQL.LastIdleError" )
```

Returns 0 if the field was created, otherwise the FileMaker error number.

#### Notes

On FileMaker Server, gFM Core 0.20.2 and later executes the statement immediately; no script pause is needed there. `SQL.LastIdleError` reports the result there as well. Up to 0.20.1 the function had no effect on the server; use `SQL.Execute` with the same statement there.

In FileMaker Pro, FileMaker executes the statements in order, one per idle cycle: when no script is running or a script is paused. As long as a script keeps running without a pause, the statement stays in the queue.

Schema changes require full access privileges in FileMaker. Change data with `SQL.Execute`; this function accepts only ALTER, CREATE and DROP.

Errors during execution are not returned to the caller. gFM Core writes them to the log (`gfm-core.log`) and remembers the number for `SQL.LastIdleError`.

#### Replaces

MBS `FM.ExecuteSQLOnIdle`. Differences: the file is the first parameter (empty = current file); on success, empty text is returned instead of “OK”; only schema changes are allowed.

### SQL.Insert

```fm
SQL.Insert ( file ; table ; field1 ; value1 { ; field2 ; value2 … } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 4–-1

Creates a new record and fills the specified fields. Field names and values follow one another in pairs.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | Name of the open file; empty = current file |
| `table` | Text | Table occurrence |
| `field1` | Text | Name of the first field |
| `value1` | Any | Value for the first field |
| `field2` (optional) | Text | Name of the second field |
| `value2 …` (optional) | Any | Value for the second field; any number of further pairs |

An empty field name as the last argument (without a value) is skipped. A call that is assembled from a list can thus end with `; ""`. An empty value, on the other hand, is a real value: the field remains empty.

#### Return value

Empty if the record was created.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `table` or a field name is empty. |
| `INVALID_PARAMETER` | `file` is empty and the current file cannot be determined. |
| `SQL_PARAMETER_COUNT` | Field names and values are not specified in pairs, or no field is specified at all. |
| `SQL_INVALID_IDENTIFIER` | The table or field name contains quotation marks or control characters. |
| `SQL_ERROR` | FileMaker rejects the statement, e.g. unknown field or violated field validation (see the module introduction). |

#### Example

Names with quotation marks are rejected before FileMaker executes anything:

```fm
GFM ( "SQL.Insert" ; "" ; "Customers\" ; DROP" ; "Name" ; "x" )
```

Result (pattern): `"code":"SQL_INVALID_IDENTIFIER"`

```fm
GFM ( "SQL.Insert" ; "" ; "Customers" ; "Name" ; "Erika Muster" ; "Street No" ; "Musterweg 5" ; "FirstContact" ; Get ( CurrentDate ) )
```

Returns empty text; the new customer has been created, and the date field contains today's date as a date.

#### Notes

The function does not return a primary key of the new record. If you need one, generate it beforehand (e.g. with `Get ( UUID )`) and write it as one of the fields.

#### Replaces

MBS `FM.InsertRecord`. Difference: on success, gFM Core returns empty text instead of “OK”.

### SQL.LastIdleError

```fm
SQL.LastIdleError
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns the result of the statement last executed with `SQL.ExecuteOnIdle`.

#### Parameters

None

#### Return value

0 if the statement was executed; otherwise the FileMaker error number. Also 0 as long as no statement has run during idle time yet.

#### Errors

No errors of its own.

#### Example

```fm
If ( GFM ( "SQL.LastIdleError" ) ≠ 0 ; "Field could not be created" ; "" )
```

Returns empty text if the last schema change has run.

#### Notes

The value applies to the statement executed last. If several statements are in the queue, each one overwrites the value of the previous one. A statement that is still waiting does not change it; query the value only after a pause (see `SQL.ExecuteOnIdle`).

In FileMaker Pro the value applies to all open files, on FileMaker Server to your own session.

#### Replaces

MBS `FM.ExecuteSQL.LastError` after `FM.ExecuteSQLOnIdle`.

### SQL.Update

```fm
SQL.Update ( file ; table ; keyField ; keyValue ; field1 ; value1 { ; … } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 6–-1

Changes exactly one record that has the key value in the key field. If there is no such record or there are several, nothing is changed and the function reports an error.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | Name of the open file; empty = current file |
| `table` | Text | Table occurrence |
| `keyField` | Text | Field used to find the record |
| `keyValue` | Text, number, date … | Value to search for |
| `field1` | Text | Name of the first field to change |
| `value1` | Any | New value |
| `…` (optional) | | Further pairs of field name and value |

As with `SQL.Insert`, an empty field name as the last argument is skipped.

#### Return value

The number 1.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `table`, `keyField` or a field name is empty. |
| `INVALID_PARAMETER` | `file` is empty and the current file cannot be determined. |
| `SQL_PARAMETER_COUNT` | Field names and values are not specified in pairs. |
| `SQL_INVALID_IDENTIFIER` | The table or field name contains quotation marks or control characters. |
| `SQL_NO_RECORD` | No record has this key value. |
| `SQL_NOT_UNIQUE` | Several records have this key value; nothing was changed. `detail.matches` gives the number. |
| `SQL_ERROR` | FileMaker rejects the statement (see the module introduction). |

#### Example

A field name without a value is detected before any change:

```fm
GFM ( "SQL.Update" ; "" ; "Customers" ; "CustomerNumber" ; "K-1001" ; "City" ; "Berlin" ; "Phone" )
```

Result (pattern): `"code":"SQL_PARAMETER_COUNT"`

```fm
GFM ( "SQL.Update" ; "" ; "Customers" ; "CustomerNumber" ; "K-1001" ; "City" ; "Berlin" ; "Revenue" ; 125000 / 100 )
```

Returns 1 if there was exactly one customer “K-1001”.

#### Notes

For `SQL_NO_RECORD` and `SQL_NOT_UNIQUE`, `detail` contains `table`, `keyField`, `keyValue` and `matches`.

gFM Core counts the matches before changing. If another user changes records between counting and writing, the result may differ.

#### Replaces

MBS `FM.UpdateRecord`. Difference: on success, gFM Core returns 1 instead of “OK”. As with MBS, no match and several matches are errors.

### SQL.UpdateAll

```fm
SQL.UpdateAll ( file ; table ; keyField ; keyValue ; field1 ; value1 { ; … } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 6–-1

Changes all records that have the key value in the key field. If there are none, the function reports an error.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `file` | Text | Name of the open file; empty = current file |
| `table` | Text | Table occurrence |
| `keyField` | Text | Field used to find the records |
| `keyValue` | Text, number, date … | Value to search for |
| `field1` | Text | Name of the first field to change |
| `value1` | Any | New value |
| `…` (optional) | | Further pairs of field name and value |

#### Return value

The number of records changed.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `table`, `keyField` or a field name is empty. |
| `INVALID_PARAMETER` | `file` is empty and the current file cannot be determined. |
| `SQL_PARAMETER_COUNT` | Field names and values are not specified in pairs. |
| `SQL_INVALID_IDENTIFIER` | The table or field name contains quotation marks or control characters. |
| `SQL_NO_RECORD` | No record has this key value. |
| `SQL_ERROR` | FileMaker rejects the statement (see the module introduction). |

#### Example

Set all lines of an order to “delivered”:

```fm
GFM ( "SQL.UpdateAll" ; "" ; "LineItems" ; "OrderID" ; $orderID ; "Status" ; "delivered" ; "DeliveryDate" ; Get ( CurrentDate ) )
```

Returns the number of lines changed.

#### Notes

Unlike with `SQL.DeleteAll`, no match is an error (`SQL_NO_RECORD`). Catch it if “nothing to change” is fine for you.

The number is the number of matches that gFM Core counted before changing.

#### Replaces

MBS `FM.UpdateRecords`. Difference: on success, gFM Core returns the number instead of “OK”. No match is an error in both.

## Scan module

Scan documents and import scanned files. gFM Core addresses scanners through the operating system: on macOS via Image Capture (USB, network and shared scanners), on Windows via Windows Image Acquisition (WIA 2.0, USB and network scanners). gFM Core needs no additional scanning software; it uses the scanners the system knows.

| Function | Purpose |
|---|---|
| `Scan.Devices` | List scanners |
| `Scan.SelectDevice` | Choose a scanner in a selection window; the choice applies to subsequent scans |
| `Scan.Panel` | The system's scan window with preview and all settings |
| `Scan.Acquire` | Scan without a window using fixed settings, e.g. duplex scanning of receipts through the feeder |
| `Scan.ImportFolder` | Import files from a folder that a network scanner scans into |

`Scan.Devices`, `Scan.SelectDevice`, `Scan.Panel` and `Scan.Acquire` are available on macOS and Windows in FileMaker Pro; on FileMaker Server they return `NOT_SUPPORTED_ON_SERVER`. `Scan.ImportFolder` runs everywhere, including on FileMaker Server.

**Procedure:** Windows and scans are modal – the function returns only when the scan is finished or the window has been closed, and it delivers the files as JSON. The script then simply continues, for example with “Insert File” and the path from `fileMakerPath`. During a scan, FileMaker does not respond to input. Only one scan or scan window can run at a time.

**Device:** If no device is specified, gFM Core uses the scanner last chosen with `Scan.SelectDevice`, otherwise the only connected one. If there are several and none has been chosen, the functions return `SCAN_NO_DEVICE` with the list of names in `detail.devices`. The choice applies until FileMaker quits; if needed, store the name yourself and pass it as the `device` option.

**Files:** Each file in the result is an object with `name`, `path` (native path), `fileMakerPath` and `size` (bytes). Without the `folder` option, gFM Core creates a new folder in the temporary folder for each call (`gFM Core/Scan/…`). Existing files are never overwritten; instead, “(2)”, “(3)” … is appended to the name.

### Scan.Acquire

```fm
Scan.Acquire { ( options ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–1

Scans without a window using fixed settings: source (flatbed or feeder), duplex, resolution, color, paper size and file format. For recurring tasks such as scanning receipts through the feeder.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `options` (optional) | JSON | Settings, see below. Default: all defaults |

| Option | Meaning |
|---|---|
| `device` | Name or identifier (`id` from `Scan.Devices`) of the scanner |
| `source` | `auto` (default), `flatbed` (glass) or `feeder` (document feeder) |
| `duplex` | `true`: both sides; feeder only. Default: `false` |
| `resolution` | Resolution in dpi, 50 to 2400. Default: 300; the nearest value the scanner supports is used |
| `colorMode` | `color` (default), `gray` or `bw` (black and white) |
| `paper` | `max` (default: entire area), `a4`, `a5`, `letter` or `legal` |
| `format` | `pdf` (default), `jpg`, `png` or `tiff` |
| `combine` | only with `pdf`: `true` (default) combines all pages into one PDF file, `false` produces one PDF per page |
| `folder` | Target folder (native or FileMaker path); is created if necessary. Default: new folder in the temporary folder |
| `name` | File name without extension. Default: `Scan` |
| `timeoutSeconds` | Time limit for the scan in seconds, 10 to 3600. Default: 300 |

Yes/no options accept `true`/`false`, 1/0 or text such as `ja`.

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `files` | the files created (see module introduction) |
| `pages` | number of pages scanned |
| `device` | name of the scanner |
| `source` | source used, e.g. `flatbed` or `feeder` |
| `resolution` | resolution used, in dpi |
| `format` | file format as specified |
| `folder` | target folder (native) |
| `ms` | duration in milliseconds |

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `options` is not a JSON object, a value is not permitted, the requested source is not available (`detail.units`), the feeder cannot scan both sides, `duplex` was set without the feeder, or the scanner does not support the color mode. |
| `SCAN_NO_DEVICE` | No scanner found, the specified one is unknown, or there are several and none has been chosen. |
| `SCAN_BUSY` | A scan or scan window is already running, or another program is using the scanner. |
| `SCAN_FAILED` | The scanner does not respond, delivers no page (feeder empty?) or was disconnected, the time limit has expired, the PDF file cannot be created, or Windows Image Acquisition is not available. |
| `IO_ERROR` | The target folder cannot be created or a file cannot be written. |
| `PATH_INVALID` | `folder` is a FileMaker path that cannot be converted. |
| `NOT_SUPPORTED_ON_SERVER` | Called on FileMaker Server or in a server schedule. |

#### Example

Receipts, both sides, through the feeder in grayscale as one PDF file:

```fm
GFM ( "Scan.Acquire" ; JSONSetElement ( "{}" ;
  [ "source" ; "feeder" ; JSONString ] ;
  [ "duplex" ; 1 ; JSONBoolean ] ;
  [ "colorMode" ; "gray" ; JSONString ] ;
  [ "resolution" ; 300 ; JSONNumber ]
) )
```

The result is, for example, `{"files":[{"name":"Scan.pdf","path":"…","fileMakerPath":"…","size":184233}],"pages":4,"device":"Büroscanner","source":"feeder","resolution":300,"format":"pdf","folder":"…","ms":21400}`.

Path of the first file for “Insert File”:

```fm
JSONGetElement ( $scan ; "files[0].fileMakerPath" )
```

#### Notes

With `source` = `auto`, macOS uses the source set on the scanner or the first one; Windows uses the flatbed if there is one, otherwise the feeder. With the flatbed, `paper` limits the scan area; with the feeder, it selects the paper size, provided the scanner knows it.

When `timeoutSeconds` has elapsed, gFM Core cancels the scan. If the scanner on Windows does not respond to that either, the call returns 15 seconds later with `SCAN_FAILED`, and the scanner remains busy (`SCAN_BUSY`) until the driver gives up.

With `jpg`, `png` and `tiff`, one file is created per page. On Windows, gFM Core assembles the PDF files from the pages itself: JPEG pages unchanged, others lossless.

#### Replaces

On Windows, MBS `Twain.*` and `WIA.*`.

### Scan.Devices

```fm
Scan.Devices { ( waitTime ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–1

Lists the scanners the system knows.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `waitTime` (optional) | Number | macOS only: wait this many milliseconds for scanners, at most 60000. Default: 2000 on the first call, 0 thereafter |

#### Return value

A JSON array with one object per scanner:

| Key | Content |
|---|---|
| `name` | name of the scanner |
| `id` | identifier assigned by the system |
| `transport` | connection: `usb` or `network`; on macOS also `bluetooth` or the system's designation, on Windows `other` or `unknown` |
| `selected` | `true` for the scanner chosen with `Scan.SelectDevice` |

#### Errors

| Code | When |
|---|---|
| `SCAN_FAILED` | Windows only: Windows Image Acquisition is not available (the “Windows Image Acquisition (WIA)” service is not running). |
| `NOT_SUPPORTED_ON_SERVER` | Called on FileMaker Server or in a server schedule. |

#### Example

Names of all scanners:

```fm
Let ( [ j = GFM ( "Scan.Devices" ) ; n = ValueCount ( JSONListKeys ( j ; "" ) ) ] ;
  While ( [ i = 0 ; out = "" ] ; i < n ; [ out = List ( out ; JSONGetElement ( j ; "[" & i & "].name" ) ) ; i = i + 1 ] ; out )
)
```

The result is a list such as `Büroscanner¶Multifunktionsgerät 2. OG`; empty if there are no scanners.

#### Notes

On macOS, gFM Core searches for scanners in the background from the first `Scan.*` call onward. Local devices are available immediately, network scanners report gradually; this is why the first call waits two seconds. If a network scanner is missing, call `Scan.Devices` with a longer wait time. On Windows, the system reports all scanners immediately.

#### Replaces

MBS `ImageCapture.*`; `ImageCapture.Initialize` is not needed because the search starts with the first call.

### Scan.ImportFolder

```fm
Scan.ImportFolder ( folder { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Returns the files that a network scanner has scanned into a folder, oldest first, and optionally moves them to a folder for processed files. For scanners and multifunction devices that are not addressed directly but scan to a shared folder.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `folder` | Path | the scan folder, native or as a FileMaker path |
| `options` (optional) | JSON | Settings, see below |

| Option | Meaning |
|---|---|
| `types` | File extensions as an array (`["pdf","jpg"]`) or text (`"pdf,jpg"`). Default: `pdf`, `jpg`, `jpeg`, `png`, `tif`, `tiff`, `heic` |
| `minAgeSeconds` | only files that have been unchanged for at least this many seconds. Default: 3 |
| `moveTo` | Folder to which the files found are moved; is created if necessary |
| `limit` | at most this many files. Default: 0 (all) |
| `recursive` | `true` or 1: also search subfolders. Default: `false` |

#### Return value

A JSON array, oldest file first (by modification date, by name if equal). For each file:

| Key | Content |
|---|---|
| `name` | file name |
| `path` | native path; with `moveTo`, the new path |
| `fileMakerPath` | the same path as a FileMaker path |
| `size` | size in bytes |
| `modified` | modification time in local time, `YYYY-MM-DD hh:mm:ss` |

No matching file: `[]`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `folder` is empty. |
| `INVALID_PARAMETER` | `options` is not a JSON object or `types` is empty. |
| `FILE_NOT_FOUND` | The folder does not exist. |
| `NOT_A_DIRECTORY` | The path points to a file. |
| `ACCESS_DENIED` | The folder or a file may not be read or moved. |
| `IO_ERROR` | Reading or moving failed. |
| `PATH_INVALID` | A FileMaker path cannot be converted. |

#### Example

Fetch at most ten PDF files and move them to the subfolder “erledigt” (done):

```fm
GFM ( "Scan.ImportFolder" ; "/Volumes/Scans/Eingang" ;
  JSONSetElement ( "{}" ;
    [ "types" ; "pdf" ; JSONString ] ;
    [ "moveTo" ; "/Volumes/Scans/Eingang/erledigt" ; JSONString ] ;
    [ "limit" ; 10 ; JSONNumber ]
  )
)
```

The result is, for example, `[{"name":"Scan 0001.pdf","path":"/Volumes/Scans/Eingang/erledigt/Scan 0001.pdf","fileMakerPath":"…","size":95210,"modified":"2026-12-11 09:41:07"}]`.

#### Notes

Hidden files (name begins with a dot), empty files and files younger than `minAgeSeconds` are skipped – the scanner is probably still writing them.

With `moveTo`, the files have already been moved when the call returns: import them using the paths in the result; a second call will not find them again. With `recursive`, `moveTo` should be outside the scan folder; otherwise the next call will find the processed files again. Files with the same name in the target are not overwritten; instead, “(2)”, “(3)” … is appended.

On FileMaker Server, the path is interpreted from the server's point of view; the scan folder must be reachable there.

### Scan.Panel

```fm
Scan.Panel { ( options ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–1

Opens the system's scan window with preview. The user sets the area, resolution and color; on macOS they can also scan several times. After the window is closed, the function returns all scanned files.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `options` (optional) | JSON | Settings, see below |

| Option | Meaning |
|---|---|
| `device` | Name or identifier of the scanner |
| `title` | macOS only: window title. Default: “Scan” in the language of the gFM Core windows |
| `folder` | Target folder (native or FileMaker path); is created if necessary. Default: new folder in the temporary folder |
| `name` | File name without extension. Default: `Scan` |
| `mode` | macOS only: `simple` (default) or `advanced` for the detailed settings |
| `format` | empty (default): files as the scan window delivers them; `pdf`: combine all pages into one PDF file |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `files` | the scanned files (see module introduction); `[]` if nothing was scanned |
| `device` | name of the scanner |
| `folder` | target folder (native) |
| `error` | empty, or the last error message of the scan window |

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `options` is not a JSON object, or `format` is neither empty nor `pdf`. |
| `SCAN_NO_DEVICE` | No scanner found, the specified one is unknown, or there are several and none has been chosen. |
| `SCAN_BUSY` | A scan or scan window is already running. |
| `SCAN_FAILED` | The scanned pages cannot be combined into a PDF file, or on Windows, Windows Image Acquisition is not available. |
| `IO_ERROR` | The target folder cannot be created or a file cannot be written. |
| `PATH_INVALID` | `folder` is a FileMaker path that cannot be converted. |
| `NOT_SUPPORTED_ON_SERVER` | Called on FileMaker Server or in a server schedule. |

#### Example

```fm
GFM ( "Scan.Panel" ; JSONSetElement ( "{}" ;
  [ "title" ; "Scan receipt" ; JSONString ] ;
  [ "name" ; "Beleg" ; JSONString ] ;
  [ "format" ; "pdf" ; JSONString ]
) )
```

After the window is closed, the result is, for example, `{"files":[{"name":"Beleg.pdf",…}],"device":"Büroscanner","folder":"…","error":""}`.

#### Notes

On macOS, the user closes the window with “Done” (in the language of the gFM Core windows), the Esc key or the close button. On Windows, gFM Core shows the Windows scan dialog; there, Windows determines the title and mode.

Errors that occur only in the scan window are not reported as an error code but in `error`; the files scanned up to that point are still listed in `files`.

#### Replaces

MBS `IKScannerDevicePanel.*` (`Reset`, `SetScannerDeviceName`, `SetDownloadsDirectory`, `SetDocumentName`, `SetWindowTitle`, `SetTrigger`, `Show`). Instead of a trigger script that runs after each scan, `Scan.Panel` returns with all files; whatever should happen to the files follows in the same script.

### Scan.SelectDevice

```fm
Scan.SelectDevice { ( title ) }
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0–1

Shows a window for choosing the scanner. The choice then applies to `Scan.Acquire` and `Scan.Panel` if no `device` is specified there.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `title` (optional) | Text | macOS only: window title. Default: “Select scanner” in the language of the gFM Core windows |

#### Return value

The name of the chosen scanner; empty if the user cancels.

#### Errors

| Code | When |
|---|---|
| `SCAN_BUSY` | A scan or scan window is already running. |
| `SCAN_NO_DEVICE` | Windows only: there is no scanner. |
| `SCAN_FAILED` | Windows only: Windows Image Acquisition is not available. |
| `NOT_SUPPORTED_ON_SERVER` | Called on FileMaker Server or in a server schedule. |

#### Example

```fm
GFM ( "Scan.SelectDevice" ; "Select scanner for receipts" )
```

The result is the name, e.g. `Büroscanner`, or empty after canceling. Store it only if it is not empty.

#### Notes

On macOS, the window shows local and network scanners, but no cameras. On Windows, the Windows selection dialog appears with its own title.

The choice applies until FileMaker quits. To make it survive a restart, store the name and pass it as `device` to `Scan.Acquire` and `Scan.Panel`.

#### Replaces

MBS `IKDeviceBrowserPanel.*` including `IKDeviceBrowserPanel.SelectedDeviceName` and the trigger script: `Scan.SelectDevice` is modal and returns the name directly.

## SwissQR module

Create, validate and read Swiss QR bills. They are based on the Swiss Implementation Guidelines for the QR-bill (IG QR-bill), version 2.4; the content of the code has version `0200`. Everything runs locally, without network access, and also on FileMaker Server.

A QR bill has a **payment part** at the bottom with the Swiss QR Code (QR code with the Swiss cross) and a **receipt** to its left. The payer scans the code with their banking app; account, amount and reference are then already filled in. `SwissQR.Bill` lays out the payment part and receipt as PDF, as SVG or as texts for your own layout. Printing always uses the finished content of the code, so the visible details and the code always match. `Barcode.SwissQR` also returns just the QR code as an image; `EInvoice.SwissQR` creates the data from an e-invoice.

The terms:

- **QR-IBAN**: an IBAN from Switzerland or Liechtenstein with an institution identifier (IID) between 30000 and 31999. It always goes with a QR reference. You will find it in your bank's e-banking.
- **QR reference** (`QRR`): 27 digits with a check digit, only together with a QR-IBAN. Create it with `SwissQR.Reference`.
- **RF reference** (`SCOR`): creditor reference according to ISO 11649, together with a normal IBAN. Create it with `Payment.RFReference`.
- **No reference** (`NON`): normal IBAN; the payer then sees only the message.
- **Bill information**: structured details for the payer's accounting (invoice number, date, VAT …) in the S1 syntax, e.g. `//S1/10/10201409/11/190512`. Create it with `SwissQR.BillInformation`.

**Data of a QR bill** (JSON object, for `SwissQR.Bill`, `SwissQR.Check` and `Barcode.SwissQR`):

| Key | Meaning |
|---|---|
| `iban` | Creditor's account: IBAN or QR-IBAN from CH or LI. Required. |
| `creditor` | Creditor, structured address: `name`, `street`, `buildingNumber`, `postcode`, `city`, `country` (two-letter country code). `name`, `postcode`, `city` and `country` are required. |
| `amount` | Amount, 0.01 to 999999999.99 with at most two decimal places, as a number or text; empty: the payer enters the amount themselves. |
| `currency` | `CHF` (default) or `EUR` |
| `debtor` | Debtor (party liable to pay), same structure as `creditor`; optional. Without `debtor`, the payment part gets an empty field to fill in. |
| `reference` | QR reference or RF reference; empty: no reference |
| `referenceType` | `QRR`, `SCOR` or `NON`; default: derived from `reference` (empty: `NON`, begins with `RF`: `SCOR`, otherwise `QRR`) |
| `message` | Message to the payer |
| `billInformation` | Bill information according to S1 (text, see `SwissQR.BillInformation`) |
| `alternativeSchemes` | Array with at most two alternative schemes (e.g. eBill), each as text or as an object with `instruction`; at most 100 characters each |

**Rules** that gFM Core checks when creating a bill:

- QR-IBAN only with a QR reference, QR reference only with a QR-IBAN.
- QR-IBAN and QR reference only in CHF (new in IG 2.4). For invoices in EUR, use the normal IBAN with an RF reference or without a reference.
- Structured addresses only. A postcode with a country prefix (`CH-8000`) becomes `8000`.
- Lengths: name and street 70 characters each, building number and postcode 16 each, city 35. Message and bill information together at most 140 characters.
- Character set: Latin letters with accents (Basic Latin, Latin-1, Latin Extended-A), Ș ș Ț ț and €. gFM Core replaces typographic quotation marks, dashes and ellipses itself; line breaks and tabs become spaces, leading and trailing spaces are removed, and multiple spaces become one. Other characters, such as emojis or Cyrillic letters, are an error.

If the bill violates a rule, `SwissQR.Bill` and `Barcode.SwissQR` report the error `SEPA_INVALID` with all findings in `detail.problems` (each with `path` and `message`). `SwissQR.Check` checks the same rules without raising an error and says for each finding what to do.

### SwissQR.Bill

```fm
SwissQR.Bill ( bill { ; options ; pdf } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Creates the payment part with receipt of a QR bill: as PDF (default), appended to or placed on an existing PDF, as SVG, as texts for your own FileMaker layout, as the content of the code, or just the QR code as PNG.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `bill` | JSON | Data of the QR bill (see module introduction) |
| `options` (optional) | JSON | Output and layout, see below. Default: empty |
| `pdf` (optional) | Container or path | an existing PDF, such as the invoice. The payment part is appended or placed on the last page (`placement`). Only with the `pdf` output. |

Options:

| Key | Meaning |
|---|---|
| `output` | `pdf` (default): PDF container; `svg`: SVG as text, e.g. for a web viewer; `json` (also `texts`): texts for your own layout; `payload` (also `text`): content of the code as text; `png`: just the Swiss QR Code with the Swiss cross as an image |
| `language` | Language of the headings: `de` (default), `fr`, `it`, `rm`, `en` |
| `format` | `a4` (default): A4 portrait with the payment part at the bottom; `bill`: only the section measuring 210 × 105 mm |
| `separator` | Separator line above the payment part: `scissors` (default): lines with a scissors symbol; `text`: lines with “Separate before paying in” above them; `line`: lines only; `none`: none (for preprinted, perforated paper) |
| `placement` | only with `pdf`: `append` (default): new A4 page at the end; `overlay`: at the bottom of the last page |
| `filename` | File name of the container; default `qr-rechnung.pdf` or the name of the PDF passed, with `png` `swissqr.png`. For a PDF, `.pdf` is appended if missing. |
| `title` | Document title of the generated PDF or SVG; default “QR-bill” in the selected language |
| `scale` | `png` only: size of a module in pixels, greater than 0 and at most 50; default 4 |

#### Return value

Depending on `output`:

- `pdf`: a container with the PDF. With the `pdf` parameter, it is the PDF passed, with the payment part.
- `svg`: the payment part as SVG text (210 mm wide, 297 or 105 mm high depending on `format`).
- `png`: a container with the Swiss QR Code as PNG. The resolution is set so that the code appears in the prescribed size of 46 × 46 mm.
- `payload`: the content of the code as text, lines separated by LF.
- `json`: all texts for your own layout, formatted ready for printing, lines separated by ¶:

| Key | Content |
|---|---|
| `language` | language of the headings |
| `payload` | content of the code (for `Barcode.SwissQR` or `output` `png`) |
| `separate` | text above the separator line, e.g. “Separate before paying in” |
| `receipt` | receipt: `title`, `account`, `reference` (only with a reference), `payableBy`, `currency`, `amount`, `acceptancePoint` (heading “Acceptance point”) |
| `paymentPart` | payment part: `title`, `account`, `reference` (only with a reference), `additionalInformation` (message and bill information, only if present), `payableBy`, `currency`, `amount`, `alternativeSchemes` |

The parts `account`, `reference`, `additionalInformation`, `payableBy`, `currency` and `amount` each have `heading` and `text` (the value). `payableBy` and `amount` also have `blankField`: `true` if the field stays empty and needs corner marks for filling in. `alternativeSchemes` is an array with `name` and `text`. IBAN, reference and amount are already in print format (e.g. `CH44 3199 9123 0008 8901 2` and `1 949.75`).

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `bill` is empty. |
| `INVALID_PARAMETER` | `bill` or `options` is not valid JSON, or an option has an unknown value (e.g. `language`, `output`, `placement`, `scale`). |
| `SEPA_INVALID` | The bill data violate a rule (see module introduction); `detail.problems` names each location. |
| `FILE_NOT_FOUND` | `pdf` is a FileMaker path at which there is no file. |
| `PDF_NOT_A_PDF` | `pdf` is not a PDF. |
| `PDF_PARSE_ERROR` | The structure of the PDF in `pdf` cannot be read. |
| `PDF_ENCRYPTED` | The PDF in `pdf` is encrypted. |
| `PDF_UNSUPPORTED` | `placement` is `overlay`, but the last page is not A4 portrait. |

#### Example

Payment part as a one-page PDF:

```fm
Let ( c = GFM ( "SwissQR.Bill" ; "{\"iban\":\"CH4431999123000889012\",\"amount\":\"1949.75\",\"currency\":\"CHF\",\"reference\":\"210000000003139471430009017\",\"creditor\":{\"name\":\"Muster AG\",\"street\":\"Musterweg\",\"buildingNumber\":\"1\",\"postcode\":\"2501\",\"city\":\"Biel\",\"country\":\"CH\"}}" ) ; GetAsText ( c ) & "|" & JSONGetElement ( GFM ( "PDF.Info" ; c ) ; "pages" ) )
```

Result (pattern): `\.pdf\|1$`

Assemble the data with `JSONSetElement` and append the payment part in French to the invoice in `$pdf`:

```fm
Let ( [
  bill = JSONSetElement ( "{}" ;
    [ "iban" ; "CH4431999123000889012" ; JSONString ] ;
    [ "amount" ; "1949.75" ; JSONString ] ;
    [ "reference" ; GFM ( "SwissQR.Reference" ; "2026 0042" ) ; JSONString ] ;
    [ "creditor.name" ; "Muster AG" ; JSONString ] ;
    [ "creditor.street" ; "Musterweg" ; JSONString ] ;
    [ "creditor.buildingNumber" ; "1" ; JSONString ] ;
    [ "creditor.postcode" ; "2501" ; JSONString ] ;
    [ "creditor.city" ; "Biel" ; JSONString ] ;
    [ "creditor.country" ; "CH" ; JSONString ] ;
    [ "debtor.name" ; "Erika Mustermann" ; JSONString ] ;
    [ "debtor.street" ; "Musterstrasse" ; JSONString ] ;
    [ "debtor.buildingNumber" ; "12" ; JSONString ] ;
    [ "debtor.postcode" ; "8000" ; JSONString ] ;
    [ "debtor.city" ; "Zürich" ; JSONString ] ;
    [ "debtor.country" ; "CH" ; JSONString ]
  ) ;
  options = JSONSetElement ( "{}" ; "language" ; "fr" ; JSONString )
] ;
  GFM ( "SwissQR.Bill" ; bill ; options ; $pdf )
)
```

Get texts for your own layout, such as the lines of the account in the payment part:

```fm
JSONGetElement ( GFM ( "SwissQR.Bill" ; $bill ; "{\"output\":\"json\"}" ) ; "paymentPart.account.text" )
```

#### Notes

**PDF/A:** The PDF uses the standard font Helvetica without embedding it. It is therefore not PDF/A. If you need the payment part in a PDF/A (for example in a ZUGFeRD invoice), lay it out in the FileMaker layout, using `output` `json` for the texts and `png` for the code, and create the PDF/A with `EInvoice.PDF`.

**Placed on the last page** (`overlay`): The last page must be A4 portrait, and the bottom 105 mm must remain empty; gFM Core draws the payment part over the existing content.

**Long details:** gFM Core sets anything that does not fit into the space provided in a smaller size, down to 6 pt. If that is not enough, the street is omitted on the receipt, and as a last resort the text is shortened with “...”. The code always contains the complete details.

### SwissQR.BillInformation

```fm
SwissQR.BillInformation ( data )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Creates bill information in the S1 syntax from JSON, or splits S1 text into JSON. The bill information is contained in the QR code and helps the payer post the invoice automatically.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `data` | JSON or text | a JSON object from which S1 text is created, or S1 text (begins with `//S1/`) that is split into JSON |

Keys of the JSON object, all optional:

| Key | S1 tag | Meaning |
|---|---|---|
| `invoiceNumber` | 10 | Invoice number |
| `invoiceDate` | 11 | Invoice date (`yyyy-mm-dd` or `dd.mm.yyyy`) |
| `customerReference` | 20 | Customer's reference, e.g. their order number |
| `vatNumber` | 30 | The biller's UID (Swiss enterprise identification number); `CHE-123.456.789 MWST` becomes the nine digits |
| `vatDate` | 31 | Date of supply |
| `vatPeriod` | 31 | Supply period as an object with `start` and `end` (instead of `vatDate`) |
| `vatRates` | 32 | VAT rates as an array of objects with `rate` (rate in percent) and `amount` (amount to which the rate applies). A single rate without an amount applies to the entire invoice amount; it can also be given as a number instead of an array. |
| `importTax` | 33 | Import VAT as an array of objects with `rate` and `amount` (both required) |
| `conditions` | 40 | Payment terms as an array of objects with `discount` (cash discount in percent) and `days` (days), both required; a `0` discount means net |
| `other` | others | further tags as an object with two-digit tags as keys, e.g. `{"50":"…"}` |

Keys that begin with `_` are ignored.

#### Return value

From JSON: the S1 text, e.g. `//S1/10/10201409/11/190512`. Slashes and backslashes in values are escaped with `\`. Without any details, the result is empty.

From S1 text: a JSON object with the keys above. Dates are given as `yyyy-mm-dd`, the UID as `CHE-123.456.789`, rates and amounts as numbers. Unknown tags are placed under `other`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `data` is empty. |
| `INVALID_PARAMETER` | `data` is neither valid JSON nor S1 text; an unknown key, an unreadable date, a UID without nine digits, a missing rate or amount, a duplicate tag; S1 text with an incorrect structure (tags not two digits, not in ascending order). |

#### Example

Create bill information (example from the IG QR-bill):

```fm
GFM ( "SwissQR.BillInformation" ; "{\"invoiceNumber\":\"10201409\",\"invoiceDate\":\"2019-05-12\",\"customerReference\":\"140.000-53\",\"vatNumber\":\"CHE-106.017.086 MWST\",\"vatDate\":\"08.05.2018\",\"vatRates\":[{\"rate\":7.7}],\"conditions\":[{\"discount\":2,\"days\":10},{\"discount\":0,\"days\":30}]}" )
```

Result: `//S1/10/10201409/11/190512/20/140.000-53/30/106017086/31/180508/32/7.7/40/2:10;0:30`

Read bill information:

```fm
Let ( info = GFM ( "SwissQR.BillInformation" ; "//S1/10/10201409/11/190512/20/140.000-53/30/106017086/31/180508/32/7.7/40/2:10;0:30" ) ; JSONGetElement ( info ; "invoiceDate" ) & "|" & JSONGetElement ( info ; "vatNumber" ) )
```

Result: `2019-05-12|CHE-106.017.086`

#### Notes

The message (`message`) and the bill information together may be at most 140 characters long. Leave out less important details if they do not fit.

gFM Core reads two-digit years in S1 text as 20xx.

### SwissQR.Check

```fm
SwissQR.Check ( bill )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Checks the data of a QR bill according to the same rules as `SwissQR.Bill` and returns all findings with a hint on what to do. Unlike `SwissQR.Bill`, the function does not raise an error for invalid data. Useful for checking input before you print a bill.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `bill` | JSON | Data of the QR bill (see module introduction) |

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `valid` | `true` if the data result in a valid QR bill |
| `errors` | Array of errors, each with `field` (e.g. `creditor.postcode`), `message` and `hint` (what to do) |
| `warnings` | Array of notices that do not make the code invalid, structured like `errors`; e.g. a building number that is in `street` instead of `buildingNumber` |
| `payload` | Content of the code; empty if the data are invalid |

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `bill` is empty. |
| `INVALID_PARAMETER` | `bill` is not valid JSON. |

#### Example

```fm
GFM ( "SwissQR.Check" ; "{\"iban\":\"CH4431999123000889012\",\"amount\":\"1949.75\",\"currency\":\"CHF\",\"reference\":\"210000000003139471430009017\",\"creditor\":{\"name\":\"Muster AG\",\"street\":\"Musterweg\",\"buildingNumber\":\"1\",\"postcode\":\"2501\",\"city\":\"Biel\",\"country\":\"CH\"}}" )
```

Result (pattern): `"valid":true`

Show the first finding with its hint:

```fm
Let ( p = GFM ( "SwissQR.Check" ; $bill ) ;
  JSONGetElement ( p ; "errors[0].message" ) & ¶ & JSONGetElement ( p ; "errors[0].hint" )
)
```

### SwissQR.Read

```fm
SwissQR.Read ( content )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Reads the content of a Swiss QR Code, for example from a handheld scanner or from text recognition, and checks it. This lets you record incoming QR bills without typing in the account, amount and reference.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `content` | Text, container or path | the content of the code as text (lines separated by LF, CR LF or ¶), a container with a text file, or its path |

#### Return value

A JSON object with the same keys as the data of a QR bill (see module introduction): `iban`, `creditor`, `amount` (text, empty if there is no amount), `currency`, `debtor` (only if specified), `referenceType`, `reference`, `message`, `billInformation`, `alternativeSchemes`. In addition:

| Key | Content |
|---|---|
| `valid` | `true` if the content is a valid QR bill |
| `problems` | Array of findings, each with `path` and `message`: structural errors (first line not `SPC`, wrong version, too few or too many lines, combined address of type K) and rule violations (check digits, lengths, characters, QR-IBAN and reference) |
| `formatted` | `iban`, `reference` and `amount` in print format |
| `billInformationDetails` | the bill information split up as with `SwissQR.BillInformation`, if it follows the S1 syntax |
| `version` | Version of the content, e.g. `0200` |

Invalid content is not an error in the sense of the error codes: the function reports it via `valid` and `problems`.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `content` is empty. |
| `FILE_NOT_FOUND` | `content` is a FileMaker path at which there is no file. |
| `INVALID_PARAMETER` | The container does not contain a file. |

#### Example

Get the amount of a scanned QR bill from the variable `$scan` in print format, or show the first finding:

```fm
Let ( r = GFM ( "SwissQR.Read" ; $scan ) ;
  If ( IsEmpty ( JSONGetElement ( r ; "problems[0].message" ) ) ;
    JSONGetElement ( r ; "formatted.amount" ) ;
    JSONGetElement ( r ; "problems[0].message" )
  )
)
```

#### Notes

The result has the same form as the data for `SwissQR.Bill`. You can therefore pass it on unchanged, for example to output a scanned bill again as a payment part.

If the content arrives through a text field, for example from a handheld scanner that types like a keyboard, the lines are separated by ¶. gFM Core reads this form too.

### SwissQR.Reference

```fm
SwissQR.Reference ( base { ; output } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Creates a QR reference (27 digits) from your own number, e.g. from the customer and invoice number. The number is padded with leading zeros to 26 digits; the 27th digit is the check digit (modulo 10, recursive).

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `base` | Text | up to 26 digits; spaces are ignored |
| `output` (optional) | Text | `electronic` (default, also `elektronisch`): 27 digits without spaces; `formatted` (also `papier`): print format with two digits and five groups of five |

#### Return value

The QR reference as text.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `base` is empty or contains only spaces. |
| `INVALID_PARAMETER` | `base` contains characters other than digits (e.g. `RE-1`) or more than 26 digits, or `output` is not one of the values listed. |

#### Example

```fm
GFM ( "SwissQR.Reference" ; "21000000000313947143000901" )
```

Result: `210000000003139471430009017`

```fm
GFM ( "SwissQR.Reference" ; "21000000000313947143000901" ; "formatted" )
```

Result: `21 00000 00003 13947 14300 09017`

Create a reference from the customer and invoice number:

```fm
GFM ( "SwissQR.Reference" ; $customerNumber & Right ( "00000000" & $invoiceNumber ; 8 ) )
```

#### Notes

A QR reference always goes with a QR-IBAN. With a normal IBAN, use an RF reference (`Payment.RFReference`) instead. You can check a QR reference with `Payment.Validate` and the type `qrReference`.

Prepare invoice numbers containing letters or hyphens beforehand, e.g. with `Filter ( number ; "0123456789" )`.

## System module

Information about the computer and the environment: operating system and architecture, FileMaker application, hardware, environment variables and the paths of the most important user folders. All functions run on macOS, Windows and Linux, including on FileMaker Server; they only read and change nothing.

`System.Folder` returns paths either as native paths (`/Users/erika/Desktop`, `C:\Users\erika\Desktop`) or as FileMaker paths for script steps such as “Insert File” or “Export Records”.

### System.Env

```fm
System.Env ( name )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Reads an environment variable of the FileMaker process.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name of the variable, e.g. `HOME` or `USERPROFILE` |

#### Return value

The value as text; empty if the variable is not set.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `name` is empty. |

#### Example

```fm
IsEmpty ( GFM ( "System.Env" ; "GFM_GIBTS_NICHT" ) )
```

Result: `1`

Home folder on macOS:

```fm
GFM ( "System.Env" ; "HOME" )
```

The result is, for example, `/Users/erika`; on Windows, `USERPROFILE` returns e.g. `C:\Users\erika`.

#### Notes

On macOS and Linux, the name is case-sensitive; on Windows it is not.

The variables that apply are those with which FileMaker was started. For example, an application launched from the Finder on macOS does not see variables that are set only in the Terminal configuration.

#### Replaces

MBS `EnvironmentVariables.Value`.

### System.Folder

```fm
System.Folder ( type { ; format } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–2

Returns the path of a standard folder of the logged-in user, e.g. for temporary files or as the start folder of a dialog.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `type` | Text | which folder, see the table below; not case-sensitive |
| `format` (optional) | Text | `native` (default): operating-system path without a trailing separator; `filemaker`: FileMaker path with a trailing `/` |

| `type` | macOS | Windows | Linux |
|---|---|---|---|
| `temp` | The user's temporary folder | `%TEMP%` | `TMPDIR`, otherwise `/tmp` |
| `home` | Home folder | User profile | Home folder |
| `appdata` | `~/Library/Application Support` | `%APPDATA%` (Roaming) | `XDG_DATA_HOME`, otherwise `~/.local/share` |
| `localappdata` | same as `appdata` | `%LOCALAPPDATA%` | same as `appdata` |
| `desktop` | `~/Desktop` | Desktop | `~/Desktop` |
| `documents` | `~/Documents` | Documents | `~/Documents` |
| `downloads` | `~/Downloads` | Downloads | `~/Downloads` |
| `logs` | `~/Library/Logs` | `%LOCALAPPDATA%` | `~/.local/state` |

#### Return value

The path as text.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `type` is empty. |
| `INVALID_PARAMETER` | `type` is unknown (`detail.erlaubt` lists the values) or `format` is neither `native` nor `filemaker`. |
| `FILE_NOT_FOUND` | The system does not name a folder for this type. |
| `PATH_INVALID` | The path cannot be converted into a FileMaker path. |

#### Example

Home folder as a FileMaker path:

```fm
GFM ( "System.Folder" ; "home" ; "filemaker" )
```

Result (pattern): `^file(mac|win)?:/.+/$`

An unknown type:

```fm
GFM ( "System.Folder" ; "gibtsnicht" )
```

Result (pattern): `"code":"INVALID_PARAMETER"`

Temporary folder, native:

```fm
GFM ( "System.Folder" ; "temp" )
```

On macOS, this is a folder under `/var/folders/…`; on Windows, e.g. `C:\Users\erika\AppData\Local\Temp`.

#### Notes

`System.Folder` does not check whether the folder exists; on Linux, for example, `Desktop` or `Downloads` are often missing.

Specify `format` only if you need it: an empty text does not count as the default but leads to `INVALID_PARAMETER`.

#### Replaces

MBS `Folders.SystemTemporary` (`temp`) and `Folders.UserHome` (`home`).

### System.Hardware

```fm
System.Hardware
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns the computer name, the logged-in user, the model, the serial number (macOS), the memory and the number of processor cores.

#### Parameters

none

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `computerName` | Computer name; on macOS the name from “General › About” |
| `userName` | Login name of the operating-system user (not the FileMaker account) |
| `model` | Model identifier, on macOS e.g. `Mac14,2`; on Windows the product name from the BIOS |
| `serialNumber` | Serial number of the computer, macOS only; otherwise empty |
| `physicalMemory` | Memory (RAM) in bytes; -1 if unknown |
| `availableMemory` | Available memory in bytes; -1 if unknown |
| `logicalCpus` | Number of logical processor cores |

#### Errors

No errors of its own.

#### Example

```fm
JSONGetElement ( GFM ( "System.Hardware" ) ; "computerName" )
```

The result is the computer name, e.g. `Erikas MacBook Pro`.

Memory in GB:

```fm
Round ( JSONGetElement ( GFM ( "System.Hardware" ) ; "physicalMemory" ) / 1024 ^ 3 ; 0 )
```

#### Notes

The serial number, computer name and user name can be linked to individuals. Store or transmit them only if you really need them.

#### Replaces

MBS `SystemInfo.ComputerName`, `SystemInfo.UserName`, `SystemInfo.MacModel`, `SystemInfo.MacSerialNumber`, `SystemInfo.PhysicalRAM`, `SystemInfo.AvailableRAM` and `NumberOfProcessors` from `SystemInfo.WindowsSystemInfo`.

### System.Info

```fm
System.Info
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 0

Returns the operating system, the architecture and the FileMaker application in which gFM Core is running. Scripts use this to choose platform-specific approaches, such as the appropriate helper program.

#### Parameters

none

#### Return value

A JSON object:

| Key | Content |
|---|---|
| `os` | `macOS`, `Windows` or `Linux` |
| `osVersion` | Version of the operating system, e.g. `15.2` (macOS), `10.0.19045` (Windows); on Linux the kernel version |
| `processArch` | Architecture of the FileMaker process: `arm64` or `x86_64` |
| `machineArch` | Architecture of the computer; differs from `processArch` under Rosetta 2 or Windows emulation |
| `fileMaker.application` | `Pro`, `Pro Advanced`, `Runtime`, `Server`, `Web`, `Server-Skripte`, `Data API`, `Kommandozeile` or `unbekannt (n)` |
| `fileMaker.version` | Version text of the FileMaker application |
| `fileMaker.extnVersion` | Version of the plug-in interface |
| `fileMaker.userInterface` | `true` in FileMaker Pro and Runtime, otherwise `false` |
| `plugin.name`, `plugin.version` | `gFM Core` and its version |

#### Errors

No errors of its own.

#### Example

```fm
GFM ( "System.Info" )
```

Result (pattern): `^\{"os":"(macOS|Windows)","osVersion":"\d+[\d.]*","processArch":"(arm64|x86_64)","machineArch":"(arm64|x86_64)","fileMaker":\{"application":"Pro"`

Is FileMaker Pro running under Rosetta 2 on a Mac with Apple silicon?

```fm
Let ( i = GFM ( "System.Info" ) ; JSONGetElement ( i ; "processArch" ) <> JSONGetElement ( i ; "machineArch" ) )
```

The result is 1 if the process and the computer have different architectures.

#### Notes

`fileMaker.userInterface` shows whether functions with windows (dialogs, progress windows, scanners) can run here.

#### Replaces

MBS `SystemInfo.MachoArchInfo` and `SystemInfo.WindowsSystemInfo`, as far as the architecture is concerned (`processArch`, `machineArch`).

## Text module

Format numbers and dates according to a pattern and fill text templates with data – independently of the locale of the FileMaker file. gFM Core calculates numbers exactly as decimal numbers (up to 18 digits), not as floating-point numbers; rounding is commercial (half away from zero).

**Language.** It determines the thousands and decimal separators as well as the names of months and weekdays:

| Language | Thousands | Decimal | Names |
|---|---|---|---|
| `de` (default), `de-DE` | `.` | `,` | German |
| `de-AT` | `.` | `,` | German, January as “Jänner” |
| `de-CH`, `de-LI` | `’` | `.` | German |
| `en`, `en-US`, `en-GB` | `,` | `.` | English |
| `fr`, `fr-FR` | narrow space | `,` | French |
| `fr-CH` | narrow space | `.` | French |
| `it`, `it-IT` | `.` | `,` | Italian |
| `it-CH` | `’` | `.` | Italian |
| `iso` | none | `.` | English |

**Number pattern.** In the pattern, `0` stands for a required digit and `#` for a digit that appears only when needed. A comma in the integer part turns on thousands grouping, and the period separates the decimal places – regardless of which characters the language outputs. Text before and after the digits is kept (`#,##0.00 €`). A `%` in the pattern multiplies the value by 100. The minus sign is placed before the first digit. Examples: `#,##0.00`, `0.00`, `0.###`, `000`, `0%`.

**Date pattern.**

| Character | Meaning |
|---|---|
| `yyyy`, `yy` | Year with four or two digits |
| `MMMM`, `MMM` | Month name, full or abbreviated |
| `MM`, `M` | Month with two digits or without a leading zero |
| `dd`, `d` | Day with two digits or without a leading zero |
| `EEEE`, `EEE` | Weekday, full or abbreviated |
| `HH`, `H` | Hour 0–23 |
| `hh`, `h` | Hour 1–12 (without AM/PM) |
| `mm`, `ss` | Minute, second |
| `Q` | Quarter |
| `ww`, `w` | Calendar week according to ISO 8601 |
| `'…'` | Text in apostrophes is taken literally; `''` produces an apostrophe |

Short forms: `iso` (`yyyy-MM-dd`, for timestamps `yyyy-MM-ddTHH:mm:ss`), `de` (`dd.MM.yyyy`, for timestamps `dd.MM.yyyy HH:mm`) and `datev` (`ddMM`).

### Text.Format

```fm
Text.Format ( value ; pattern { ; language } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Formats a number, a date or a timestamp according to a pattern. The result is the same in every FileMaker file, regardless of which system formats it uses – important for exports and printouts.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `value` | Number, date, timestamp or text | the value. Text is read as a date if the pattern is a date pattern (`2026-12-10`, `10.12.2026` or `12/10/2026`, optionally with a time), otherwise as a number with a period or comma. |
| `pattern` | Text | Number or date pattern, or short form (see module introduction) |
| `language` (optional) | Text | Language of the output; default `de` |

#### Return value

The formatted text. An empty `value` results in empty text.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `value` is neither a number nor a readable date, the number pattern contains neither `#` nor `0`, or `language` is unknown. |
| `NUMBER_OVERFLOW` | The number is too large for exact calculation (more than 18 digits). |

#### Example

Amount with thousands separator and currency:

```fm
GFM ( "Text.Format" ; 12345 / 10 ; "#,##0.00 €" )
```

Result: `1.234,50 €`

The same number, negative, with English separators:

```fm
GFM ( "Text.Format" ; -12345 / 10 ; "#,##0.00" ; "en" )
```

Result: `-1,234.50`

Percent:

```fm
GFM ( "Text.Format" ; 19 / 100 ; "0%" )
```

Result: `19%`

Date written out:

```fm
GFM ( "Text.Format" ; Date ( 12 ; 10 ; 2026 ) ; "EEEE, d. MMMM yyyy" )
```

Result: `Donnerstag, 10. Dezember 2026`

Timestamp:

```fm
GFM ( "Text.Format" ; Timestamp ( Date ( 12 ; 10 ; 2026 ) ; Time ( 14 ; 5 ; 0 ) ) ; "dd.MM.yyyy HH:mm" )
```

Result: `10.12.2026 14:05`

Date as text, e.g. from JSON:

```fm
GFM ( "Text.Format" ; "2026-12-10" ; "dd.MM.yy" )
```

Result: `10.12.26`

Calendar week with literal text:

```fm
GFM ( "Text.Format" ; Date ( 12 ; 10 ; 2026 ) ; "'KW' ww" )
```

Result: `KW 50`

#### Notes

**Date or number:** A FileMaker date and a timestamp are always formatted as a date, a FileMaker number always as a number. A number with a date pattern is therefore an error. A time on its own cannot be formatted; pass a timestamp instead.

**Calendar week:** `yyyy` is the calendar year, not the year of the ISO week. Around the turn of the year, the week may therefore belong to the previous or the following year.

### Text.Template

```fm
Text.Template ( template ; data { ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–3

Fills a text template with values from JSON: placeholders, conditions, loops and formatting. Intended for letter and mail texts, document lines or export lines that would otherwise be built from long `Substitute` chains.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `template` | Text | the template with placeholders in `{{…}}` |
| `data` | JSON | the values, usually an object; empty = no values |
| `options` (optional) | JSON | `escape`: `html` or `xml` – escape special characters in inserted values; `strict`: `true` – missing values are an error; `language`: language for number and date patterns, default `de` |

The template supports:

- `{{path}}` – insert a value. Paths such as `customer.name` or `items[0].price`.
- `{{path | pattern}}` – format a value: number and date patterns as with `Text.Format`, plus `upper` and `lower` (upper or lower case for A–Z and ä, ö, ü) and `trim` (remove spaces and tabs at the beginning and end).
- `{{#if path}}…{{else}}…{{/if}}` – section only if the value is “true”; `{{else}}` is optional.
- `{{#unless path}}…{{/unless}}` – section only if the value is not “true”.
- `{{#each path}}…{{/each}}` – section for each element of an array (for an object, for each value). An `{{else}}` inside it applies to an empty or missing list.
- Inside `{{#each}}`: `{{.}}` (or `{{this}}`) is the current element, `{{@index}}` its number starting at 0, `{{@number}}` starting at 1; `{{@first}}` and `{{@last}}` yield 1 for the first or last element, otherwise nothing.
- `{{! comment }}` – does not appear in the result.

Every value counts as “true” except `false`, `null`, `0`, empty text, the text `"0"`, empty arrays and objects, and missing values.

Texts are inserted unchanged, numbers as they appear in the JSON, `true`/`false` as `1`/`0`, arrays and objects as JSON text. Missing values and `null` produce nothing.

#### Return value

The filled-in text.

#### Errors

| Code | When |
|---|---|
| `TEMPLATE_ERROR` | The template is faulty: `{{` without `}}`, unknown block, block without a path, `{{else}}` or `{{/…}}` without a matching block, unclosed block; `detail.position` gives the location. With `strict`, also: a value or list is missing, a loop variable is unknown, or a value does not match the pattern. |
| `INVALID_PARAMETER` | `data` or `options` is not valid JSON, or `language` is unknown (checked as soon as a value is formatted according to a pattern). |
| `NUMBER_OVERFLOW` | A number is too large for formatting (more than 18 digits). |

#### Example

Placeholder, amount and loop:

```fm
GFM ( "Text.Template" ; "Hallo {{name}}: {{betrag | #,##0.00}} €{{#each p}} {{@number}}.{{.}}{{/each}}" ; JSONSetElement ( "{}" ; [ "name" ; "Welt" ; JSONString ] ; [ "betrag" ; 12345 / 10 ; JSONNumber ] ; [ "p" ; "[\"a\",\"b\"]" ; JSONArray ] ) )
```

Result: `Hallo Welt: 1.234,50 € 1.a 2.b`

List separated by commas, without a comma after the last element:

```fm
GFM ( "Text.Template" ; "{{#each l}}{{.}}{{#unless @last}}, {{/unless}}{{/each}}" ; "{\"l\":[1,2,3]}" )
```

Result: `1, 2, 3`

Escaping for HTML:

```fm
GFM ( "Text.Template" ; "<p>{{x}}</p>" ; "{\"x\":\"<b>&\"}" ; "{\"escape\":\"html\"}" )
```

Result: `<p>&lt;b&gt;&amp;</p>`

A letter text with a condition; `$data` contains, for example, `{"customer":{"name":"Mustermann"},"outstanding":49.9,"due":"2026-12-20"}`:

```fm
GFM ( "Text.Template" ;
  "Dear Ms. {{customer.name}},¶¶{{#if outstanding}}Please transfer {{outstanding | #,##0.00}} € by {{due | dd.MM.yyyy}}.{{else}}Thank you for your payment.{{/if}}" ;
  $data )
```

With this data, the second paragraph reads “Please transfer 49,90 € by 20.12.2026.”

#### Notes

**Blank lines:** If a block tag (`{{#…}}`, `{{else}}`, `{{/…}}`) or a comment stands alone on a line, the entire line including its line ending is removed. This prevents empty lines where a section is omitted.

**Name lookup:** Inside `{{#each}}`, gFM Core looks up a name first in the current element, then in the outer levels up to `data`. This lets you reach header details from within a loop over the line items.

**Escaping:** `escape` applies only to inserted values (`&`, `<`, `>`, `"` and `'`), not to the text of the template. For HTML mails, you should set `html` so that values from fields cannot alter the markup.

**Formatting:** A date pattern requires a date text such as `2026-12-20` or `20.12.2026`, a number pattern requires a number. If the value does not match, it remains unchanged (with `strict`, it is an error).

## Window module

Information about the windows of FileMaker Pro. The functions are available only on macOS and Windows with a user interface; on FileMaker Server they return `NOT_SUPPORTED_ON_SERVER`.

### Window.ID

```fm
Window.ID
```

Platforms: macOS, Windows · FileMaker Server: no · Status: stable · Parameters: 0

Returns a number for the frontmost FileMaker window. The number stays the same as long as the window is open. This lets a script remember which window it was started from and later check whether that window is still in front.

#### Parameters

none

#### Return value

A number; 0 if no FileMaker window is found.

- **macOS:** the system's window number of FileMaker's main window or key window; if there is none, that of the frontmost visible window. Document windows take precedence over palettes.
- **Windows:** the identifier (handle) of the active document window; 0 if FileMaker is not in the foreground and no window is active.

#### Errors

| Code | When |
|---|---|
| `NOT_SUPPORTED_ON_SERVER` | Called on FileMaker Server or in a server schedule. |

#### Example

Remember the window at the start of a script and compare it later:

```fm
Let ( $$startWindow = GFM ( "Window.ID" ) ; $$startWindow )
```

```fm
GFM ( "Window.ID" ) = $$startWindow
```

The second result is 1 as long as the same window is in front.

#### Notes

The number comes from the operating system. It has nothing to do with the window name in FileMaker and is valid only while the window is open; after FileMaker is restarted, the numbers are different. Therefore, do not store them permanently.

#### Replaces

MBS `Window.Current`.

## Workflow module

Your own convenience functions for FileMaker: a workflow combines FileMaker functions, gFM Core functions, functions of installed third-party plug-ins and other workflows into a new function with a name, parameters and a return value. You then call it like any other function:

```fm
GFM ( "Custom.PDF.Archive" ; Receipts::PDF ; "Invoice 4711" )
```

The module is **free and open source**, needs no license and runs without AI, without a cloud and without a network. Workflows are created in three equivalent ways: as JSON by hand, step by step with the builder functions (`Workflow.New` to `Workflow.Save`) or by a tool that generates JSON. All three produce the same definition and go through the same check and the same runtime. The free sample file **gFM Workflow Studio** provides a user interface for this in ten languages.

**Platforms:** macOS, Windows and Linux, FileMaker 19 or later (on Linux, FileMaker Server 20.1 or later for x86_64 and 21.0 or later for arm64), also on FileMaker Server and in the Data API, provided the plug-in is loaded there. FileMaker 17 and 18 do not load gFM Core. On FileMaker Server, the script engine loads plug-ins from the database server’s `Extensions` folder, and the Web Publishing Engine (Data API, WebDirect) loads them from its own plug-in folder; third-party plug-ins must also be located and enabled there.

**Third-party plug-ins:** A workflow calls only what is installed, enabled and licensed on the computer. gFM Core contains no third-party code and does not bypass any license check. If a plug-in is missing, the call ends before the first step with `WORKFLOW_PLUGIN_MISSING`.

**From draft to call:** Saving alone does not make a workflow executable. `Workflow.Release` releases the saved version and records its checksum. Later changes are a new draft; until the next release, calls use the old version. If someone alters the released version without going through gFM Core, it no longer runs. Imported workflows (`origin` = `imported`) and those with `agent.generatedBy` (`origin` = `ai`) can be released only with the checksum from `Workflow.Preview`: whoever releases a workflow should have seen what it does.

**Storage locations (`storage`):** If the same name exists more than once, the order of this table applies.

| Storage | Meaning |
|---|---|
| `session` | in memory, until the file or FileMaker is closed |
| `solution` | in the current file, table `gFM_Workflow` with the fields `WorkflowID` (text), `Name` (text), `Revision` (number) and `Record` (text). Applies to all clients of the file; FileMaker controls write access |
| `user` | default: files in the gFM Core settings folder, for all solutions of this user account. On FileMaker Server, separate for each file and FileMaker account |
| `shared` | folder from `workflow-policy.json`, e.g. on a network drive; the file system controls access |

**Effects:** Every function has an effect. gFM Core knows the effects of FileMaker and gFM Core functions; for third-party plug-ins, the definition states them in `effects`. A workflow has the effects of all its steps, including the steps of nested workflows.

| Effect | Meaning |
|---|---|
| `none` | only calculates (declaration for third-party functions) |
| `read` | reads records, files or system information |
| `write` | creates or changes |
| `network` | communicates with other computers or services |
| `execute` | starts programs or scripts |
| `destructive` | deletes or overwrites |
| `undeclared` | third-party function whose effect is not declared |

Reading is always allowed. All other effects must be listed in `allow` when releasing; otherwise `Workflow.Release` reports which ones are missing.

**Format `gfm-workflow`:** A definition is a JSON object. `name` and `steps` are required; gFM Core adds everything else or treats it as empty. Your own entries begin with `x-`. `Workflow.Schema` returns the schema.

| Key | Meaning |
|---|---|
| `format`, `schemaVersion` | `gfm-workflow` and `1.0`. gFM Core rejects a higher major version with `WORKFLOW_SCHEMA` |
| `id` | unique and unchangeable; if it is missing, gFM Core assigns a UUID |
| `name` | name used in calls: namespace, dot, function, e.g. `Custom.PDF.Archive`. The namespace is `Custom`; the policy can allow others |
| `title`, `description`, `author`, `version`, `categories`, `tags` | description. `version` consists of digits and dots |
| `requires` | `gfmCore` and `fileMaker` (minimum versions), `plugins` (required plug-ins, see below) |
| `parameters` | inputs: `name`, `type`, `required`, `default`, `description`, `example`. Without `default`, a parameter is required, except with `"required": false`. An empty required parameter counts as missing |
| `steps` | the steps, in order |
| `cleanup` | steps that always run at the end, even after an error |
| `return` | return value: `value` (expression) and `type` |
| `limits` | the workflow’s own limits `maxSteps` and `maxDurationMs`, at most those of the policy |
| `documentation` | `usage` and `examples` with `title`, `parameters`, `result`, `call` |
| `agent` | notes for AI tools: `whenToUse`, `whenNotToUse`, `generatedBy`, `sources`. They do not influence the run; with `generatedBy`, the release needs a confirmation |

**Types:** `any`, `text`, `number`, `date`, `time`, `timestamp`, `boolean`, `json`, `list` (one value per line) and `container`. A value that does not match ends with `WORKFLOW_PARAMETER` or `WORKFLOW_VALUE`. Values from FileMaker keep their type and precision between steps. Containers stay containers and are never converted to Base64.

**Expressions:** Wherever a value is expected, you can use a fixed value (text, number, `true`, `null`) or an object with exactly one of these entries:

| Entry | Meaning |
|---|---|
| `{"ref": "params.title"}` | an input parameter, unchanged and with its type |
| `{"ref": "steps.pdf"}` | the result of an earlier step |
| `{"ref": "loop.item"}`, `loop.index` | in a loop: the current value and the number of the round, starting at 1 |
| `{"ref": "error.code"}`, `error.message`, `error.step` | in `onError` and `cleanup`: the last error |
| `{"template": "No. {params.no}"}` | text with placeholders; `{{` and `}}` stand for curly braces |
| `{"value": [1, 2]}` | fixed value, required for lists and objects |
| `{"constant": "JSONString"}` | only as an argument of FileMaker functions: a constant; for `Get`, the name of the requested item |

**Steps:** Every step has an `id` (letters, digits, `_`) and exactly one kind:

| Kind | Meaning |
|---|---|
| `call` | calls a function: `provider`, `function`, `arguments` and, for third-party plug-ins, `effects` |
| `calculate` | FileMaker calculation with placeholders, e.g. `"Round ( {params.net} * 1.19 ; 2 )"` |
| `assign` | stores an expression |
| `if` | condition with the step lists `then` and `else` |
| `forEach` | repeats `steps` for each value of a list or JSON array |
| `while` | repeats `steps` as long as the condition is true; `maxIterations` is required |
| `fail` | aborts with its own `code` and its own `message` |
| `return` | ends the workflow immediately with this result |

In addition, there are entries that are possible with every kind:

| Entry | Meaning |
|---|---|
| `title`, `note` | description for people |
| `type` | type of the result; the value is checked and converted |
| `when` | condition: if it is not met, the step is skipped and its result is empty |
| `onError` | `stop` (default), `continue` (continue with an empty result) or `{"value": …}` (continue with a fallback value) |
| `disabled` | `true` leaves the step out |
| `release` | only with `call`: a call that frees the resource of this step at the end of the run or round, even after an error |
| `test` | only with `call`: `{"result": …}`, the result in the dry run if the step does not run there |
| `collect` | only in loops: one value per round, as a JSON array, or with `"type": "list"` as a value list. Without `collect`, the result is the number of rounds |

**Conditions:** `{"op": "eq", "left": …, "right": …}` with `eq`, `ne`, `lt`, `le`, `gt`, `ge`, `contains`, `startsWith` or `endsWith`, plus `isEmpty`, `isNotEmpty` and `isTrue` without `right`. Combine them with `{"and": [ … ]}`, `{"or": [ … ]}` and `{"not": … }`. If one side is a number, gFM Core compares numbers. Text comparisons are case-sensitive, except with `"ignoreCase": true`.

**Providers (`provider`):**

| Provider | Meaning |
|---|---|
| `filemaker` | FileMaker functions by their English names, e.g. `Upper` or `Get` |
| `gfm` | gFM Core functions, e.g. `PDF.Info` |
| `workflow` | released workflows; `arguments` is a list or an object with parameter names |
| `mbs` | MBS FileMaker Plugin |
| `baseelements` | BaseElements; the functions begin with `BE_` |
| your own ID | any other plug-in, described in `requires.plugins` |

You describe another plug-in like this. `calls` specifies the call form: `direct` with the common beginning of all function names (`prefix`), or `dispatcher` with the function whose first parameter is the function name (`function`). `errors` states how to recognize an error: by the beginning of the result (`prefix`) or by a function without parameters that returns the error status (`check`; without an error it is empty, `0` or a value from `ok`).

```json
{"requires": {"plugins": [{
  "id": "acme", "name": "Acme Tools", "minVersion": "2.1",
  "calls": {"style": "dispatcher", "function": "Acme"},
  "errors": {"prefix": "[Acme]"}
}]}}
```

**Calculations (`calculate`):** FileMaker functions, fields as `Table::Field`, `Let` and `While` are allowed. Values come in through placeholders, which gFM Core passes as values and never as calculation text: the content of a parameter is never executed. Blocked are `Evaluate`, `EvaluationError`, `SetRecursion`, `Self`, variables (`$`, `$$`) and functions that are not in the catalog, which includes custom functions and plug-in functions; a step calls those with `call`. Decimal numbers are always written with a point.

**Limits:** A policy `workflow-policy.json` in the gFM Core settings folder sets upper limits that no workflow exceeds. Without the file, the defaults apply. Unknown keys and unreadable files block the module with `WORKFLOW_STORAGE` instead of lifting the limits.

| Key | Meaning |
|---|---|
| `effects` | allowed effects, e.g. `["read", "write"]`. Default: all |
| `maxDepth` | maximum nesting of workflows, 1–32, default 8 |
| `maxSteps` | maximum number of steps run per call, default 10000 |
| `maxDurationMs` | maximum duration per call, default 300000 (5 minutes) |
| `namespaces` | allowed namespaces, default `["Custom"]`. gFM Core modules are not possible |
| `blockedProviders` | blocked providers, e.g. `["mbs"]` |
| `allowFormulas` | `false` blocks steps with `calculate` |
| `sharedFolder` | folder of the `shared` storage; if not specified, this storage does not exist |

**What is technically not possible:**

- FileMaker provides no way to interrupt a running plug-in call. `maxDurationMs` takes effect between steps, not in the middle of one.
- FileMaker cannot undo a step that has an effect. The dry run therefore does not run such steps but reports them (see `Workflow.Test`).
- gFM Core cannot check whether a third-party plug-in keeps to what is declared in `effects`. Enter what the plug-in’s documentation says.
- Only MBS lists its functions itself. For BaseElements and other plug-ins, you enter the name by hand.
- A workflow does not appear as a separate function in FileMaker’s function list. The call always goes through `GFM`.
- When a number becomes text, it uses FileMaker’s decimal separator so that `GetAsNumber` can read it again. JSON always uses the point. Date and time become `YYYY-MM-DD` and `hh:mm:ss`.
- A workflow does not change records through FileMaker functions, because calculations cannot do that. It can write with `SQL.Insert`, `SQL.Update` and other gFM Core functions.
- Functions of the modules `Workflow`, `License` and `LicenseAdmin` as well as `Core.SetSetting` and `AI.AllowScripts` are blocked in workflows.

All functions that return JSON write text in UTF-8 without line breaks. `JSONFormatElements` makes it readable.

### Workflow.AddCondition

```fm
Workflow.AddCondition ( draft ; stepID ; condition )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 3

Defines when a step of a draft runs (`when`).

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID from `Workflow.New` or `Workflow.Edit` |
| `stepID` | Text | the step |
| `condition` | JSON | the condition; empty removes it |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `WORKFLOW_NOT_FOUND` | The step does not exist. |
| `INVALID_PARAMETER` | `condition` is not a JSON object. |

#### Example

```fm
GFM ( "Workflow.AddCondition" ; $draft ; "stamp" ;
  "{ \"op\": \"isNotEmpty\", \"left\": { \"ref\": \"params.stamp\" } }" )
```

### Workflow.AddParameter

```fm
Workflow.AddParameter ( draft ; name { ; type ; info } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 2–4

Adds an input parameter to a draft. If the name already exists, the parameter is replaced.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `name` | Text | letters, digits and `_`, beginning with a letter |
| `type` (optional) | Text | a type of the format, default `text` |
| `info` (optional) | JSON | `required`, `default`, `description`, `example` and `position` (starting at 1) |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `INVALID_PARAMETER` | The name, the type or `info` is invalid. |

#### Example

```fm
GFM ( "Workflow.AddParameter" ; $draft ; "rate" ; "number" ; "{ \"default\": 19, \"description\": \"Tax rate\" }" )
```

### Workflow.AddStep

```fm
Workflow.AddStep ( draft ; step { ; position } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 2–3

Adds a step to a draft.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `step` | JSON | the step with exactly one kind. If `id` is missing, gFM Core assigns one |
| `position` (optional) | Number or JSON | position starting at 1, `{"after": "id"}`, `{"before": "id"}`, `{"into": "id", "branch": "then"}` (also `else`, `steps`; with `index` at a specific position) or `{"cleanup": true}`. Default: at the end |

#### Return value

The `id` of the step.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `INVALID_PARAMETER` | `step` is not an object or has no kind or several kinds, or `position` is invalid. |
| `WORKFLOW_EXISTS` | The `id` is already in use. |
| `WORKFLOW_NOT_FOUND` | The step given in `position` does not exist. |

#### Example

```fm
GFM ( "Workflow.AddStep" ; $draft ;
  "{ \"id\": \"gross\", \"calculate\": \"Round ( {params.net} * ( 1 + {params.rate} / 100 ) ; 2 )\", \"type\": \"number\" }" )
```

#### Notes

The builder checks only the structure. `Workflow.Validate` tells you whether functions, arguments and references are correct; a draft may be incomplete in the meantime.

### Workflow.Delete

```fm
Workflow.Delete ( name { ; storage ; revision } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–3

Deletes a saved workflow together with its release.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name or `id` |
| `storage` (optional) | Text | only in this storage. Default: the first one that knows the name |
| `revision` (optional) | Number | deletes only if the saved version still has this revision |

#### Return value

The `id` of the deleted workflow.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_CONFLICT` | The workflow has been changed in the meantime. |
| `WORKFLOW_STORAGE` | The storage is not writable. |

#### Example

```fm
GFM ( "Workflow.Delete" ; "Custom.PDF.Archive" ; "user" )
```

#### Notes

Other workflows that call this one no longer run afterwards. `Workflow.Dependencies` lists them in `usedBy`.

### Workflow.Dependencies

```fm
Workflow.Dependencies ( workflow { ; storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Lists what a workflow needs: plug-ins, functions and other workflows, including those in nested calls, and which of them are missing.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `workflow` | Text or JSON | Name, `id`, draft or definition |
| `storage` (optional) | Text | storage if a name is given |

#### Return value

| Key | Meaning |
|---|---|
| `ready` | `true` if nothing is missing and the check reports no error |
| `plugins` | required plug-ins with `minVersion`, `installedVersion` and `state` |
| `missing` | missing, disabled or outdated plug-ins with `reason` and `message` |
| `workflows` | called workflows with `released` and `scope` |
| `functions` | functions used, with `provider` and `effects`; `through` names the nested workflow |
| `effects` | effects of the whole workflow |
| `minimumFileMaker` | oldest FileMaker version that knows all FileMaker functions used |
| `usedBy` | saved workflows that call this one |

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open. |

#### Example

```fm
JSONGetElement ( GFM ( "Workflow.Dependencies" ; "Custom.PDF.Archive" ) ; "ready" )
```

### Workflow.Discard

```fm
Workflow.Discard ( draft )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1

Closes a draft without saving it. Saved workflows are not affected.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |

#### Return value

1, or 0 if the draft was not open.

#### Errors

| Code | When |
|---|---|
| `MISSING_PARAMETER` | `draft` is missing. |

#### Example

```fm
GFM ( "Workflow.Discard" ; $draft )
```

### Workflow.Edit

```fm
Workflow.Edit ( workflow { ; storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Opens a saved workflow or a definition as a draft for the builder functions.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `workflow` | Text or JSON | Name, `id` or definition |
| `storage` (optional) | Text | storage if a name is given |

#### Return value

The ID of the draft, e.g. `draft-…`. It is valid in this session and file.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_SCHEMA` | The format is unknown or newer than this plug-in. |
| `WORKFLOW_LIMIT` | More than 200 drafts are open. |

#### Example

```fm
GFM ( "Workflow.Edit" ; "Custom.PDF.Archive" )
```

#### Notes

A definition with the `id` of a saved workflow belongs to that workflow again: `Workflow.Save` writes a new version. This lets you edit exported JSON by hand and save it back.

### Workflow.Execute

```fm
Workflow.Execute ( name { ; parameterJSON ; name1 ; value1 ; ... } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–-1

Runs a released workflow and returns its result with the type from `return`.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name, `id` or the tool name from `Workflow.ToolSchema` (`Custom-PDF-Archive`) |
| `parameterJSON` (optional) | JSON | the parameters as an object, e.g. `{"title": "Invoice"}` |
| `name1`, `value1` … (optional) | Any | further parameters as pairs. Required for containers, useful for exact numbers and dates. A pair takes precedence over the entry in the JSON |

#### Return value

The result of the workflow. A list is returned with one value per line, a container as a container.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_NOT_RELEASED` | It is not released, or the released version was altered. |
| `WORKFLOW_PARAMETER` | A parameter is missing, unknown or does not match the type (`detail.parameter`). |
| `WORKFLOW_PLUGIN_MISSING` | A plug-in is missing, disabled or too old (`detail.plugins`). |
| `WORKFLOW_PERMISSION` | The release or the policy does not allow an effect (`detail.missing`). |
| `WORKFLOW_STEP` | A step has failed. `detail.step` names it, `detail.cause` gives the error. |
| `WORKFLOW_ABORTED` | A `fail` step aborted the run (`detail.reason`). |
| `WORKFLOW_RECURSION` | The workflow calls itself or is nested too deeply. |
| `WORKFLOW_LIMIT` | Too many steps, too many rounds or too long a duration. |

#### Example

```fm
GFM ( "Workflow.Execute" ; "Custom.PDF.Archive" ; "{ \"title\": \"Invoice 4711\" }" ; "file" ; Receipts::PDF )
```

The same as a direct call, with the parameters in the order of the definition:

```fm
GFM ( "Custom.PDF.Archive" ; Receipts::PDF ; "Invoice 4711" )
```

#### Notes

In a direct call, an empty parameter takes its default value, as with the functions of gFM Core. If you want to pass an empty value explicitly, name the parameter in the JSON or as a pair. In a direct call too, a single JSON object is treated as a list of named parameters, unless the first parameter itself has the type `json`. gFM Core functions always take precedence; a workflow cannot hide any of them.

`Workflow.LastRun` returns the log of the run.

### Workflow.Export

```fm
Workflow.Export ( name { ; storage ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–3

Returns the definition of one workflow or a library of several.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name, `id` or draft. Several names (one per line) or `*` result in a library |
| `storage` (optional) | Text | only from this storage |
| `options` (optional) | JSON | `library`: name of the library; creates one even for a single workflow. `draft`: `true` returns the draft instead of the released version |

#### Return value

The definition as JSON; for several workflows, `{"format": "gfm-workflow-library", "name", "exported", "workflows": [ … ]}`. Releases and account names are not included.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | One of the workflows does not exist. |
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open. |

#### Example

```fm
GFM ( "File.Write" ; Get ( DocumentsPath ) & "library.json" ; GFM ( "Workflow.Export" ; "*" ; "solution" ; "{ \"library\": \"Receipts\" }" ) )
```

### Workflow.Functions

```fm
Workflow.Functions ( provider { ; search } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Lists the functions of a provider that can be used in workflows, with their effects.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `provider` | Text | `filemaker`, `gfm`, `workflow` or `mbs` |
| `search` (optional) | Text | only functions whose name (for `gfm` also the description) contains the text |

#### Return value

JSON array with `function` and `effects`. For `filemaker` also `group`, `since` and `calculateOnly`, for `gfm` `signature` and `description`, for `workflow` `description` and `scope`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | The provider is unknown or does not provide a list (BaseElements). |
| `WORKFLOW_PLUGIN_MISSING` | The plug-in is not installed or not enabled. |
| `WORKFLOW_STEP` | The plug-in reports an error, e.g. because its license is missing. |

#### Example

```fm
JSONGetElement ( GFM ( "Workflow.Functions" ; "filemaker" ; "Upper" ) ; "[0].function" )
```

Result: `Upper`

#### Notes

MBS provides only names, no effects; its functions therefore appear in the list as `undeclared`.

### Workflow.Import

```fm
Workflow.Import ( json { ; storage ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–3

Imports a workflow or a library. Everything arrives as a draft: nothing is released or run in the process.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `json` | JSON | definition or library |
| `storage` (optional) | Text | target, default `user` |
| `options` (optional) | JSON | `onConflict`, if the name or `id` already exists with different content: `fail` (default), `skip`, `replace` (new draft, the released version continues to run) or `rename` (new name with a number) |

#### Return value

JSON array with, for each workflow, `name`, `id`, `action` (`added`, `unchanged`, `skipped`, `replaced`, `renamed`), `version`, `status` and the result of the check (`valid`, `problems`, `warnings`, `effects`).

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_SCHEMA` | The JSON is neither a workflow nor a library, or the format is newer than this plug-in. |
| `WORKFLOW_EXISTS` | The name or `id` exists with different content (`onConflict` = `fail`), or the library contains a name twice. |
| `WORKFLOW_INVALID` | A name is invalid or its namespace is not allowed. |
| `WORKFLOW_STORAGE` | The storage is not writable. |

#### Example

```fm
GFM ( "Workflow.Import" ; $json ; "solution" ; "{ \"onConflict\": \"replace\" }" )
```

#### Notes

gFM Core first checks everything and then writes. A library with a conflict or an invalid name does not change the storage. Descriptions in imported workflows are text from someone else: check the sequence in `Workflow.Preview`, not just the description.

### Workflow.Info

```fm
Workflow.Info ( name { ; storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Returns the details of a saved workflow.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name or `id` |
| `storage` (optional) | Text | only in this storage |

#### Return value

The entries from `Workflow.List`, plus:

| Key | Meaning |
|---|---|
| `release` | release with `at`, `by` (account name), `sha256`, `grants` and `intact` (`false`: altered afterwards) |
| `parameters`, `returnType` | inputs and return type |
| `author`, `requires`, `documentation`, `agent` | from the definition |
| `sha256` | checksum of the current version (draft, otherwise release) |
| `valid`, `problems`, `warnings`, `effects` | result of the check, as with `Workflow.Validate` |

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |

#### Example

```fm
JSONGetElement ( GFM ( "Workflow.Info" ; "Custom.PDF.Archive" ) ; "release.at" )
```

### Workflow.LastRun

```fm
Workflow.LastRun ( )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 0

Returns the log of the last run in this session and file, even after an error.

#### Return value

JSON, empty if nothing has run yet:

| Key | Meaning |
|---|---|
| `workflow`, `id`, `version`, `scope`, `runId` | what was run |
| `test` | `true` for a dry run |
| `ok`, `error` | success or error with `code`, `message` and `detail` |
| `durationMs`, `stepsExecuted` | duration and number of steps |
| `result` | type and size of the result, in a dry run also the value |
| `warnings` | notes, e.g. that a resource could not be freed |
| `steps` | for each step `id`, `title`, `kind`, `status`, `durationMs`, `error`, `iteration`; for nested workflows, `run` with their log |

`status` is `ok`, `failed`, `skipped` (condition not met), `continued` (error, continued with an empty result), `replaced` (error, continued with a fallback value) or `simulated` (dry run, not run).

#### Errors

None of its own.

#### Example

```fm
JSONFormatElements ( GFM ( "Workflow.LastRun" ) )
```

#### Notes

For a real run, the log contains no values, only types and lengths. It lists at most 500 steps; `stepsOmitted` counts any others.

### Workflow.List

```fm
Workflow.List ( { storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 0–1

Lists the saved workflows.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `storage` (optional) | Text | only this storage. Default: all |

#### Return value

JSON array with `name`, `id`, `scope`, `origin` (`own`, `imported`, `ai`), `title`, `description`, `version`, `status` (`draft`, `released` or `changed`: released and changed afterwards), `releasedVersion`, `grants`, `categories`, `tags`, `revision`, `created` and `modified`. `shadowed` appears for workflows that are hidden by one with the same name in a storage that takes precedence.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | The storage does not exist here. |
| `WORKFLOW_STORAGE` | The storage is not readable. |

#### Example

```fm
GFM ( "Workflow.List" ; "solution" )
```

### Workflow.MoveStep

```fm
Workflow.MoveStep ( draft ; stepID ; position )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 3

Moves a step of a draft, including into or out of a branch.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `stepID` | Text | the step |
| `position` | Number or JSON | as with `Workflow.AddStep`. A number refers to the list that contains the step |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `WORKFLOW_NOT_FOUND` | The step does not exist. |
| `INVALID_PARAMETER` | `position` is invalid or lies within the step itself. |

#### Example

```fm
GFM ( "Workflow.MoveStep" ; $draft ; "check" ; "{ \"before\": \"save\" }" )
```

### Workflow.New

```fm
Workflow.New ( name { ; info } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Starts a new workflow as a draft. The draft lives in memory until you save it with `Workflow.Save` or close the file.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name with namespace, e.g. `Custom.Price.Gross` |
| `info` (optional) | JSON | as with `Workflow.SetInfo` |

#### Return value

The ID of the draft. All builder functions accept it, as do `Workflow.Validate`, `Workflow.Preview`, `Workflow.Test`, `Workflow.Export` and `Workflow.Dependencies`.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_INVALID` | The name is invalid. |
| `INVALID_PARAMETER` | `info` is not a JSON object or contains something that is not allowed. |
| `WORKFLOW_LIMIT` | More than 200 drafts are open. |

#### Example

```fm
Let ( [
  $draft = GFM ( "Workflow.New" ; "Custom.Price.Gross" ; "{ \"title\": \"Gross price\" }" ) ;
  ~a = GFM ( "Workflow.AddParameter" ; $draft ; "net" ; "number" ) ;
  ~b = GFM ( "Workflow.AddStep" ; $draft ; "{ \"id\": \"gross\", \"calculate\": \"Round ( {params.net} * 1.19 ; 2 )\" }" ) ;
  ~c = GFM ( "Workflow.SetReturn" ; $draft ; "{ \"ref\": \"steps.gross\" }" ; "number" ) ;
  ~d = GFM ( "Workflow.Release" ; $draft ; "user" )
] ;
  GFM ( "Custom.Price.Gross" ; 100 )
)
```

Returns 119. The function is then available in every file of this user.

### Workflow.Plugins

```fm
Workflow.Plugins ( { options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 0–1

Lists the plug-ins installed in FileMaker.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `options` (optional) | JSON | `paths`: `1` also returns the file paths |

#### Return value

JSON array with `name`, `id` (four-character ID), `version`, `state` (e.g. `Enabled`), `enabled`, `description` and `provider`. `provider` is the built-in provider name (`gfm`, `mbs`, `baseelements`) or empty: in that case, describe the plug-in in `requires.plugins`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | `options` contains something unknown. |

#### Example

```fm
GFM ( "Workflow.Plugins" )
```

#### Notes

Before FileMaker 19.2.2, `id` and `description` are missing.

### Workflow.Policy

```fm
Workflow.Policy ( )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 0

Shows the upper limits in effect and the available storage locations.

#### Return value

The keys of the policy with the values in effect, plus `file` (path of the policy), `fileExists` and `scopes` (storage locations that are possible here; `solution` only if the file has the table `gFM_Workflow`).

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_STORAGE` | `workflow-policy.json` is unreadable or contains something unknown. |

#### Example

```fm
JSONGetElement ( GFM ( "Workflow.Policy" ) ; "scopes" )
```

#### Notes

The policy can be changed only as a file, not from within FileMaker. Every call reads it again.

### Workflow.Preview

```fm
Workflow.Preview ( workflow { ; storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Shows the sequence of a workflow in readable form without running anything. The basis for releasing imported workflows and for step lists in your own user interfaces.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `workflow` | Text or JSON | Name, `id`, draft or definition |
| `storage` (optional) | Text | storage if a name is given |

#### Return value

| Key | Meaning |
|---|---|
| `signature` | the call with parameters |
| `text` | the entire sequence as text |
| `steps` | flat step list with `id`, `kind`, `title`, `depth`, `parent`, `branch`, `path`, `summary` and `condition` |
| `sha256` | checksum for `confirm` in `Workflow.Release` |
| `valid`, `problems`, `warnings`, `effects` | result of the check |

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open. |

#### Example

```fm
JSONGetElement ( GFM ( "Workflow.Preview" ; "Custom.PDF.Archive" ) ; "text" )
```

### Workflow.Register

```fm
Workflow.Register ( definition { ; storage ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–3

Saves a definition as a new workflow and, if requested, releases it immediately.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `definition` | JSON | the definition |
| `storage` (optional) | Text | default `user` |
| `options` (optional) | JSON | `release`: `true` releases it, `allow`: list of allowed effects |

#### Return value

JSON with `id`, `name`, `scope`, `status`, `version`, `revision`, `sha256` and the result of the check.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_EXISTS` | The name or `id` is already in use in this storage. |
| `WORKFLOW_INVALID` | The name is invalid, or, with `release`, the definition has errors (`detail.problems`). |
| `WORKFLOW_NOT_RELEASED` | With `release`: the definition contains `agent.generatedBy`. Workflows generated by AI need a confirmation with `Workflow.Release`. |
| `WORKFLOW_PERMISSION` | With `release`: an effect is missing from `allow`. |
| `WORKFLOW_SCHEMA` | The format is unknown or newer than this plug-in. |
| `WORKFLOW_STORAGE` | The storage is not writable, or the file lacks the table `gFM_Workflow`. |

#### Example

```fm
GFM ( "Workflow.Register" ; $definition ; "solution" ; "{ \"release\": true, \"allow\": [\"write\"] }" )
```

#### Notes

Without `release`, the definition may still contain errors; the result lists them. With `release`, it is all or nothing: if the release fails, nothing is saved.

### Workflow.Release

```fm
Workflow.Release ( workflow { ; storage ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–3

Releases a workflow so that it can be run. A draft is saved first.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `workflow` | Text | Name, `id` or draft |
| `storage` (optional) | Text | storage; for a new draft, the target, default `user` |
| `options` (optional) | JSON | `allow`: list of allowed effects. `confirm`: `sha256` from `Workflow.Preview`, required for imported and generated workflows |

#### Return value

As with `Workflow.Register`.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_INVALID` | The check reports errors (`detail.problems`). |
| `WORKFLOW_PERMISSION` | An effect is missing from `allow` (`detail.missing`), or the policy prohibits it (`detail.blocked`). |
| `WORKFLOW_NOT_RELEASED` | The confirmation for a workflow from someone else is missing (`detail.sha256`, `detail.effects`). |
| `WORKFLOW_CONFLICT` | The workflow has changed since the preview. |
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |

#### Example

```fm
GFM ( "Workflow.Release" ; "Custom.PDF.Archive" ; "" ; "{ \"allow\": [\"write\"] }" )
```

#### Notes

gFM Core stores only the effects that the workflow needs, even if `allow` lists more. If a nested workflow later gains more effects, the calling workflow runs again only after a new release.

### Workflow.RemoveParameter

```fm
Workflow.RemoveParameter ( draft ; name )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 2

Removes an input parameter from a draft.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `name` | Text | the parameter |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `WORKFLOW_NOT_FOUND` | The parameter does not exist. |

#### Example

```fm
GFM ( "Workflow.RemoveParameter" ; $draft ; "rate" )
```

### Workflow.RemoveStep

```fm
Workflow.RemoveStep ( draft ; stepID )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 2

Removes a step, including the steps inside it, from a draft.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `stepID` | Text | the step |

#### Return value

The removed step as JSON, for reinserting with `Workflow.AddStep`.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `WORKFLOW_NOT_FOUND` | The step does not exist. |

#### Example

```fm
GFM ( "Workflow.RemoveStep" ; $draft ; "stamp" )
```

### Workflow.Revoke

```fm
Workflow.Revoke ( name { ; storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Revokes the release. The workflow stays saved as a draft and cannot be called until the next release.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name or `id` |
| `storage` (optional) | Text | only in this storage |

#### Return value

As with `Workflow.Register`.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_NOT_RELEASED` | It is not released. |

#### Example

```fm
GFM ( "Workflow.Revoke" ; "Custom.PDF.Archive" )
```

### Workflow.Save

```fm
Workflow.Save ( draft { ; storage ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–3

Saves a draft without releasing it. The draft stays open.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `storage` (optional) | Text | storage. Default: the previous one, for new drafts `user`. A different storage creates a copy |
| `options` (optional) | JSON | `force`: `true` skips the check of the version number |

#### Return value

As with `Workflow.Register`.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `WORKFLOW_CONFLICT` | Someone has changed the workflow in the meantime, or `version` is not higher than that of the released version. |
| `WORKFLOW_EXISTS` | The name is already in use in this storage. |
| `WORKFLOW_STORAGE` | The storage is not writable. |

#### Example

```fm
GFM ( "Workflow.Save" ; $draft ; "solution" )
```

### Workflow.Schema

```fm
Workflow.Schema ( )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 0

Returns the JSON Schema (Draft 2020-12) of the `gfm-workflow` format, for editors that check as you type and for tools that generate workflows.

#### Return value

The schema as JSON.

#### Errors

None of its own.

#### Example

```fm
JSONGetElement ( GFM ( "Workflow.Schema" ) ; "properties.format.const" )
```

Result: `gfm-workflow`

#### Notes

The schema describes the structure. Only `Workflow.Validate` checks whether functions, arguments and references are correct.

### Workflow.SetInfo

```fm
Workflow.SetInfo ( draft ; info )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 2

Sets the descriptive entries of a draft.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `info` | JSON | `name`, `title`, `version`, `description`, `author`, `categories`, `tags`, `requires`, `limits`, `documentation`, `agent` or your own entries with `x-`. `null` removes an entry |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `INVALID_PARAMETER` | `info` is not a JSON object or names something that is not set here (`id`, `steps`, `parameters`). |
| `WORKFLOW_INVALID` | The new name is invalid. |

#### Example

```fm
GFM ( "Workflow.SetInfo" ; $draft ; "{ \"version\": \"1.1.0\", \"description\": \"Gross price from net price and tax rate\" }" )
```

### Workflow.SetReturn

```fm
Workflow.SetReturn ( draft ; expression { ; type } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 2–3

Defines the return value of a draft.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `expression` | JSON or text | expression, e.g. `{"ref": "steps.pdf"}`. Empty: no return value |
| `type` (optional) | Text | type of the result, default `any` |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `INVALID_PARAMETER` | The type is unknown or the JSON is malformed. |

#### Example

```fm
GFM ( "Workflow.SetReturn" ; $draft ; "{ \"ref\": \"steps.pdf\" }" ; "container" )
```

### Workflow.Test

```fm
Workflow.Test ( workflow { ; parameterJSON ; options ; name1 ; value1 ; ... } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–-1

Runs a workflow, a draft or a definition as a dry run and returns the log with all values. Nothing needs to be released for this.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `workflow` | Text or JSON | Name, `id`, draft or definition |
| `parameterJSON` (optional) | JSON | the parameters as an object |
| `options` (optional) | JSON | `allow`: effects that may really be carried out. `scope`: storage if a name is given |
| `name1`, `value1` … (optional) | Any | further parameters as pairs, e.g. containers |

#### Return value

The log as with `Workflow.LastRun`, with `result` and the values of the steps (shortened to 500 characters). An error during the run is given in `error`; the function itself does not report it.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open. |
| `INVALID_PARAMETER` | `options` or `parameterJSON` is invalid. |

#### Example

```fm
JSONGetElement (
  GFM ( "Workflow.Test" ;
    "{ \"name\": \"Custom.Demo\", \"steps\": [ { \"id\": \"a\", \"calculate\": \"Upper ( {params.t} )\" } ], \"parameters\": [ { \"name\": \"t\" } ], \"return\": { \"value\": { \"ref\": \"steps.a\" } } }" ;
    "{ \"t\": \"hallo\" }" ) ;
  "result.value" )
```

Result: `HALLO`

#### Notes

Steps that only calculate or read really run in the dry run. Steps with any other effect do not run: they get the status `simulated` and return `test.result` from the definition, otherwise an empty value. `warnings` names each of these steps so that you know what the dry run does not show. If you list an effect in `allow`, it is carried out, with all its consequences. FileMaker cannot undo it.

Third-party functions whose effect is not declared (`undeclared`) do not run in the dry run either. If a plug-in is missing, the dry run reports this and leaves out its steps.

### Workflow.ToolSchema

```fm
Workflow.ToolSchema ( name { ; format ; storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–3

Describes a workflow as a tool for language models: purpose, parameters, return value, requirements, effects and permissions. This lets you offer it via tool calling or MCP without a model knowing how it works.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name or `id`. Several names (one per line) or `*` (all released ones) result in an array |
| `format` (optional) | Text | `mcp` (default), `openai` (also for `tools` in `AI.Chat`) or `anthropic` |
| `storage` (optional) | Text | only from this storage |

#### Return value

The tool description as JSON. The tool name is written with hyphens instead of dots (`Custom-PDF-Archive`) because language models do not allow dots in tool names; `Workflow.Execute` and `GFM` accept it in this form. The description text always ends with the effect.

The `mcp` format additionally contains `title`, `outputSchema`, `annotations` (`readOnlyHint`, `destructiveHint`, `idempotentHint`, `openWorldHint`) and, under `_meta` in the key `de.gofilemaker/workflow`:

| Key | Meaning |
|---|---|
| `function`, `id`, `version`, `sha256`, `scope`, `origin` | which workflow, in which version |
| `released`, `executable`, `blockers` | whether it can run now and what prevents it (`code`, `message`) |
| `effects` | possible effects |
| `permissions` | required (`required`), granted (`granted`) and missing (`missing`) effects |
| `confirmationRecommended` | `true`: ask a person before the call |
| `requires` | minimum versions and plug-ins |
| `returnType`, `containerParameters` | return type and parameters that are containers |
| `examples` | examples from `documentation` |

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist; a draft must be saved first. |
| `WORKFLOW_NOT_RELEASED`, `WORKFLOW_INVALID` | Only with `openai` and `anthropic`: the workflow is not executable. These formats cannot express that. |
| `INVALID_PARAMETER` | The format is unknown. |

#### Example

```fm
GFM ( "AI.Chat" ; "" ; "" ; $history ; JSONSetElement ( "{}" ; "tools" ; GFM ( "Workflow.ToolSchema" ; "*" ; "openai" ) ; JSONArray ) )
```

#### Notes

Steps, calculations and names of functions used never appear in the output. A language model cannot pass containers: the application adds these parameters to the call as a pair `name ; value`. `outputSchema` describes lists as an array, `Workflow.Execute` returns them as text with one value per line; the conversion is up to the application. The description of imported workflows is text from someone else. Pass on only tools that you have checked.

### Workflow.Update

```fm
Workflow.Update ( name ; definition { ; storage ; options } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 2–4

Saves a new version of an existing workflow as a draft. The released version continues to run until the next release.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `name` | Text | Name or `id` |
| `definition` | JSON | the new definition; `id` may be missing but must not belong to another workflow |
| `storage` (optional) | Text | only in this storage |
| `options` (optional) | JSON | `revision`: saves only if the saved version still has this revision. `force`: skips the check of the version number. `release` and `allow` as with `Workflow.Register` |

#### Return value

As with `Workflow.Register`.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_CONFLICT` | The revision no longer matches, the `id` belongs to another workflow, or `version` is not higher than that of the released version. |
| `WORKFLOW_EXISTS` | The new name is already in use. |
| `WORKFLOW_PERMISSION`, `WORKFLOW_INVALID`, `WORKFLOW_NOT_RELEASED` | Only with `release`, as with `Workflow.Release`. |

#### Example

```fm
GFM ( "Workflow.Update" ; "Custom.PDF.Archive" ; $definition ; "" ; JSONSetElement ( "{}" ; "revision" ; $revision ; JSONNumber ) )
```

### Workflow.UpdateStep

```fm
Workflow.UpdateStep ( draft ; stepID ; changes )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 3

Changes individual entries of a step. Anything not named in `changes` stays as it is.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `draft` | Text | ID of the draft |
| `stepID` | Text | the step |
| `changes` | JSON | the new entries; `null` removes one. A different kind replaces the previous one |

#### Return value

1.

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open in this session and file. |
| `WORKFLOW_NOT_FOUND` | The step does not exist. |
| `INVALID_PARAMETER` | `changes` is not a JSON object, or the step would then have no kind or several kinds. |
| `WORKFLOW_EXISTS` | The new `id` is already in use. |

#### Example

```fm
GFM ( "Workflow.UpdateStep" ; $draft ; "gross" ; "{ \"title\": \"Add the tax\", \"onError\": { \"value\": 0 } }" )
```

#### Notes

A new `id` does not update references in other steps. `Workflow.Validate` names every reference that then leads nowhere.

### Workflow.Validate

```fm
Workflow.Validate ( workflow { ; storage } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Since version: 0.20.0 · Status: stable · Parameters: 1–2

Checks a workflow completely without running anything: structure, names, functions and number of arguments, calculations, references, types of fixed values and effects.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `workflow` | Text or JSON | Name, `id`, draft or definition |
| `storage` (optional) | Text | storage if a name is given |

#### Return value

| Key | Meaning |
|---|---|
| `valid` | `true` if there are no errors |
| `problems` | errors with `path` (e.g. `steps[2].call.function`), `code` (`WF_…`) and `message` |
| `warnings` | notes in the same structure; they do not prevent the release |
| `effects` | effects |
| `name`, `sha256` | the checked workflow and its checksum |

#### Errors

| Code | When |
|---|---|
| `WORKFLOW_NOT_FOUND` | The workflow does not exist. |
| `WORKFLOW_DRAFT_UNKNOWN` | The draft is not open. |
| `WORKFLOW_SCHEMA` | The format is unknown or newer than this plug-in. |
| `INVALID_PARAMETER` | The definition is not valid JSON. |

#### Example

```fm
JSONGetElement (
  GFM ( "Workflow.Validate" ; "{ \"name\": \"Custom.Demo\", \"steps\": [ { \"id\": \"a\", \"call\": { \"provider\": \"filemaker\", \"function\": \"Uper\", \"arguments\": [\"x\"] } } ] }" ) ;
  "problems[0].path" )
```

Result: `steps[0].call.function`

#### Notes

Only the actual call shows whether a third-party plug-in knows a function. `Workflow.Dependencies` lists missing plug-ins.

## XML module

Read, validate and pretty-print XML: query values with XPath 1.0 (`XML.XPath`, `XML.XPathAll`), format XML with indentation (`XML.Format`) and validate it against an XML schema (`XML.Validate`) – for example e-invoices according to ZUGFeRD/Factur-X, XRechnung (CII or UBL) or ebInterface. It is based on the libxml2 library; everything runs locally.

**Text as UTF-8.** Text from FileMaker is always Unicode. A different encoding in the XML declaration (e.g. `encoding="ISO-8859-1"`) describes the original file and is not evaluated. A byte order mark at the beginning is allowed. `XML.XPath`, `XML.XPathAll` and `XML.Format` expect the XML as text; read an XML file beforehand with `File.Read`.

**Security.** XML from outside sources can contain attacks. gFM Core never loads external entities or DTDs, does not access the network, and enforces limits against entity expansion (“billion laughs”).

**Namespaces.** XPath 1.0 has no default namespace. You therefore address elements in a namespace either via a prefix that you define in the `namespaces` parameter, or without a prefix using `local-name()`, e.g. `/*[local-name()='Invoice']/*[local-name()='ID']`. The namespace list has the form `prefix=uri prefix2=uri2`. Separate the entries with spaces, ¶ or a vertical bar; `xmlns:` before the prefix and quotation marks around the URI are tolerated.

### XML.Format

```fm
XML.Format ( xml )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1

Outputs XML indented and easy to read, e.g. for display or before saving.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `xml` | Text | the XML |

#### Return value

The XML with the declaration `<?xml version="1.0" encoding="UTF-8"?>`, indented by two spaces per level. Lines are separated by ¶; there is no line break at the end. Whitespace that occurs only between elements is removed before indenting.

#### Errors

| Code | When |
|---|---|
| `XML_PARSE_ERROR` | The XML is empty or not well-formed; `detail` gives the line and column. |

#### Example

```fm
GFM ( "XML.Format" ; "<a><b>1</b></a>" )
```

Result (pattern): `^<\?xml version="1\.0" encoding="UTF-8"\?>\r<a>\r  <b>1</b>\r</a>$`

That is four lines: the declaration, `<a>`, the indented `<b>1</b>` and `</a>`.

#### Notes

For a file with LF line endings, replace ¶ before writing: `Substitute ( GFM ( "XML.Format" ; $xml ) ; ¶ ; Char ( 10 ) )`.

#### Replaces

BaseElements `BE_XMLTidy` and MBS `XML.Format`. Unlike MBS, gFM Core separates the lines with ¶ instead of LF and does not append a line break.

### XML.Validate

```fm
XML.Validate ( xml { ; schema ; output } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 1–3

Validates XML against an XML schema (XSD 1.0): against one of the built-in schemas for e-invoices or against your own. Errors are reported with the line, the node path and a German message.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `xml` | Text, container or path | the XML as text, as a container with the file, or as a path to an XML file (at most 512 MB) |
| `schema` (optional) | Text, container or path | empty or `auto` (default): choose a built-in schema based on the root element; a built-in name (table below); your own XSD as text, as a container or as a path to an XSD file |
| `output` (optional) | Text | `json` (default): result as JSON; `valid`: 1 or 0; `text`: one line per error |

Built-in schemas:

| Name | Schema | Other names |
|---|---|---|
| `cii` | UN/CEFACT Cross Industry Invoice D16B – ZUGFeRD 2.x/Factur-X (up to ZUGFeRD 2.6 / Factur-X 1.10, see notes), XRechnung CII | `zugferd`, `factur-x`, `facturx`, `xrechnung-cii`, `d16b` |
| `ubl` | OASIS UBL 2.1, Invoice or CreditNote depending on the root element – XRechnung UBL, Peppol BIS Billing | `xrechnung-ubl`, `peppol`, `ubl2.1` |
| `ubl-invoice` | OASIS UBL 2.1 Invoice | – |
| `ubl-creditnote` | OASIS UBL 2.1 CreditNote | – |
| `ebinterface` | ebInterface 6.1 (Austria) | `ebinterface-6.1` |

With `auto`, gFM Core recognizes the schema by the root element and its namespace: `CrossIndustryInvoice` (CII), `Invoice` or `CreditNote` (UBL 2.1), or `Invoice` (ebInterface 6.1).

#### Return value

With `output` = `json`, a JSON object:

| Key | Content |
|---|---|
| `valid` | `true` if the XML is well-formed and conforms to the schema |
| `wellFormed` | `false` if the XML is not well-formed |
| `schema` | the schema used: `cii`, `ubl-invoice`, `ubl-creditnote`, `ebinterface` or `custom` (your own schema) |
| `schemaLabel` | readable name of the schema |
| `errorCount` | number of all errors found |
| `truncated` | `true` if there are more than 100 errors; `errors` then contains only the first 100 |
| `errors`, `warnings` | one array each with `line` (line number), `path` (node path, e.g. `/rsm:CrossIndustryInvoice/rsm:ExchangedDocument/ram:ID`), `element`, `attribute` (only for errors in attributes), `message` (German message) and `detail` (original message from libxml2) |
| `notes` | adjustments to ZUGFeRD 2.6 as a list of texts, otherwise empty (see notes) |

With `valid`, the number 1 or 0. With `text`, one line per error in the form `Zeile 12: ram:ID: …`, separated by ¶; with more than 100 errors, “… und n weitere” (“… and n more”) follows. If the XML is valid, the text is empty.

XML that is not well-formed is **not an error** in the sense of the error codes: the function reports it via `valid` and `wellFormed`. The same applies to XML that uses external or undeclared entities; they are not loaded but reported as errors in `errors`.

#### Errors

| Code | When |
|---|---|
| `INVALID_PARAMETER` | A PDF was passed instead of XML; a container does not contain a file; `schema` is neither a known name nor an XSD (also with a native path to a missing file); with `auto`, no built-in schema matches the root element (`detail.root`, `detail.rootNamespace`); `output` is unknown; the file is larger than 512 MB. |
| `MISSING_PARAMETER` | `xml` is empty, or a container in `xml` or `schema` is empty. |
| `FILE_NOT_FOUND` | A FileMaker path in `xml` or `schema` does not point to a file, or a schema included by the schema is missing. |
| `XML_SCHEMA_ERROR` | The schema cannot be read or is faulty, is larger than 16 MB, refers to the network (e.g. `https://…`), declares external entities, refers outside its folder or consists of more than 200 files. Also: an XSD as text or container with `include`/`import`. |
| `ACCESS_DENIED` | A file may not be read. |
| `IO_ERROR` | Read error. |
| `PATH_INVALID` | A FileMaker path cannot be converted. |

#### Example

Validate against your own schema given as text – `x` is not an integer:

```fm
GFM ( "XML.Validate" ; "<a>x</a>" ; "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\"><xs:element name=\"a\" type=\"xs:int\"/></xs:schema>" )
```

Result (pattern): `^\{"valid":false,.*"element":"a"`

Validate an e-invoice in the variable `$xrechnung`, returning only whether it is valid or not:

```fm
GFM ( "XML.Validate" ; $xrechnung ; "auto" ; "valid" )
```

Validate an XML file as XRechnung (CII) and show the errors as text:

```fm
GFM ( "XML.Validate" ; Get ( DocumentsPath ) & "rechnung.xml" ; "xrechnung-cii" ; "text" )
```

If, for example, the file contains an amount with a comma, a line begins with something like `Zeile 42: ram:DuePayableAmount: Wert '394,33'`, and the message points out that the period is the decimal separator.

A schema that refers to the network is rejected:

```fm
GFM ( "XML.Validate" ; "<a/>" ; "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\"><xs:include schemaLocation=\"https://example.com/x.xsd\"/></xs:schema>" )
```

Result (pattern): `"code":"XML_SCHEMA_ERROR"`

#### Notes

**Schema only:** Structure and data types are checked according to the XML schema. Mandatory details and calculation rules of an e-invoice (BR-…, BR-DE-…) are checked by `EInvoice.Check`. For a ZUGFeRD or Factur-X PDF, extract the XML first with `PDF.InvoiceXML`, or check it directly with `EInvoice.Check`.

**ZUGFeRD 2.6 / Factur-X 1.10:** ZUGFeRD 2.6 is based on a newer CII version than the built-in schema D16B and allows some things that D16B requires otherwise: for example, `ApplicableHeaderTradeDelivery` may be missing, and in EXTENDED a line may have several prices. For a ZUGFeRD or Factur-X invoice, recognized by its specification identifier, gFM Core adjusts these points before the check and lists each adjustment in `notes`. Everything else is checked against D16B unchanged. To check strictly against D16B, use `schema` = `d16b`; an XRechnung is always checked strictly.

**Your own schemas with references:** Pass a schema that includes other files with `include` or `import` as a path to the XSD file. The references are resolved relative to this file and read only from its folder, never from the network. gFM Core caches schemas that have been read (the built-in ones permanently, your own ones the last eight).

**Path or text:** A FileMaker path to a missing file results in `FILE_NOT_FOUND`. A native path to a missing file, on the other hand, is read as text: in `xml` it results in “not well-formed”, in `schema` in the error `INVALID_PARAMETER`. If in doubt, check the path beforehand with `File.Exists`.

### XML.XPath

```fm
XML.XPath ( xml ; xpath { ; namespaces ; asText } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–4

Evaluates an XPath 1.0 expression and returns the first match as text.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `xml` | Text | the XML |
| `xpath` | Text | the XPath expression |
| `namespaces` (optional) | Text | Prefixes for the expression, e.g. `c=urn:c` (see module introduction) |
| `asText` (optional) | Text | `xml`: the inner XML of the match instead of its text, without the match's own tag. Other values (0, 1, True) change nothing. |

#### Return value

The text of the first match:

- **Element:** all text in it, including that of child elements, without comments; CDATA unchanged, entities resolved.
- **Attribute:** its value.
- **Text, CDATA or comment node:** its content.
- **Expression with a number, text or Boolean result** (`count()`, `sum()`, `string()`, comparisons): the result as text, e.g. `2`, `119.5` or `true` – with a period as the decimal separator.
- **No match:** empty text.

#### Errors

| Code | When |
|---|---|
| `XML_PARSE_ERROR` | The XML is empty or not well-formed; `detail` gives the line and column. |
| `XML_XPATH_ERROR` | The expression is faulty, uses an unknown prefix or cannot be evaluated. |
| `INVALID_PARAMETER` | An entry in `namespaces` has no `=`, or an empty prefix or URI. |

#### Example

Text of an element (the first match counts):

```fm
GFM ( "XML.XPath" ; "<a><b x=\"7\">Gebühr 12 €</b><b>zwei</b></a>" ; "/a/b" )
```

Result: `Gebühr 12 €`

An attribute:

```fm
GFM ( "XML.XPath" ; "<a><b x=\"7\">1</b></a>" ; "/a/b/@x" )
```

Result: `7`

The entire text of an element, without the comment:

```fm
GFM ( "XML.XPath" ; "<a><b>vor<c>1</c><!--k-->nach</b></a>" ; "/a/b" )
```

Result: `vor1nach`

With a prefix from the namespace list:

```fm
GFM ( "XML.XPath" ; "<r xmlns:c=\"urn:c\"><c:ID>RE-1</c:ID></r>" ; "/r/c:ID" ; "c=urn:c" )
```

Result: `RE-1`

Several prefixes, separated by a vertical bar:

```fm
GFM ( "XML.XPath" ; "<r xmlns:c=\"urn:c\" xmlns:d=\"urn:d\"><d:ID>D</d:ID></r>" ; "/r/d:ID" ; "c=urn:c|d=urn:d" )
```

Result: `D`

Without a prefix using `local-name()`, even with a default namespace:

```fm
GFM ( "XML.XPath" ; "<Invoice xmlns=\"urn:x\"><ID>9</ID></Invoice>" ; "/*[local-name()='Invoice']/*[local-name()='ID']" )
```

Result: `9`

Number of matches:

```fm
GFM ( "XML.XPath" ; "<a><b/><b/></a>" ; "count(/a/b)" )
```

Result: `2`

Inner XML instead of text:

```fm
GFM ( "XML.XPath" ; "<a><b><c>1</c></b></a>" ; "/a/b" ; "" ; "xml" )
```

Result: `<c>1</c>`

#### Notes

An empty text means either “no match” or “match without text”. If you need to tell them apart, query with `count()`.

#### Replaces

BaseElements `BE_XPath` with the same parameter order. As there, `asText` does not change the result; the inner XML with `xml` is available only in gFM Core. The namespace list may also be separated by a vertical bar or ¶.

### XML.XPathAll

```fm
XML.XPathAll ( xml ; xpath { ; namespaces ; format } )
```

Platforms: macOS, Windows, Linux · FileMaker Server: yes · Status: stable · Parameters: 2–4

Evaluates an XPath 1.0 expression and returns all matches – as a JSON array or as a list with one value per line.

#### Parameters

| Parameter | Type | Description |
|---|---|---|
| `xml` | Text | the XML |
| `xpath` | Text | the XPath expression |
| `namespaces` (optional) | Text | Prefixes for the expression (see module introduction) |
| `format` (optional) | Text | `json` (default): JSON array of texts; `lines`: the values separated by ¶ |

#### Return value

One value per match, according to the same rules as for `XML.XPath` (without inner XML). An expression that yields a number, text or Boolean returns exactly one value. No match: `[]` or empty text.

#### Errors

| Code | When |
|---|---|
| `XML_PARSE_ERROR` | The XML is empty or not well-formed. |
| `XML_XPATH_ERROR` | The expression is faulty, uses an unknown prefix or cannot be evaluated. |
| `INVALID_PARAMETER` | `format` is not `json` or `lines`, or an entry in `namespaces` is incomplete. |

#### Example

```fm
GFM ( "XML.XPathAll" ; "<a><b>1</b><b>2</b></a>" ; "/a/b" )
```

Result: `["1","2"]`

As lines:

```fm
GFM ( "XML.XPathAll" ; "<a><b>1</b><b>2</b></a>" ; "/a/b" ; "" ; "lines" )
```

Result (pattern): `^1\r2$`

#### Notes

If the values themselves contain line breaks, use `json`: with `lines`, the values can then no longer be separated. To get the default, omit `format` instead of passing an empty text.

#### Replaces

MBS `XML.Query`, if only the values of the matches are needed.

## Error codes

If a function fails, it returns a JSON object instead of a result:

```json
{"gfmError":{"code":"FILE_NOT_FOUND","num":2001,"message":"Datei nicht gefunden","function":"Hash.File","detail":{"path":"/Users/…/rechnung.pdf"}}}
```

| Field | Meaning |
|---|---|
| `code` | fixed name of the error – this is what you check in scripts |
| `num` | fixed number; the range indicates the module |
| `message` | explanation for humans; the wording may change with any version |
| `function` | the function called |
| `detail` | additional information, depending on the error (e.g. `path`, `signature`, `problems`) |

In scripts, never check the text of `message`; check `code` instead:

```fm
Let ( [
  r = GFM ( "Hash.File" ; $path ) ;
  errorCode = JSONGetElement ( r ; "gfmError.code" )
] ;
  If ( IsEmpty ( errorCode ) ; r ; "Error: " & errorCode )
)
```

`GFM ( "Core.LastError" )` also returns the last error – handy if the result has already been written to a field. More on this in the chapter “Fundamentals”, section “Evaluating errors”.

**Number ranges:** Core 1xxx, files 2xxx, SQL 3xxx (MySQL 31xx), XML 4xxx, processes 5xxx, image/barcode/OCR/printer 6xxx, PDF and e-invoice 7xxx, mail 8xxx, calendar/contacts/scanner 9xxx, payments 10xxx.

### General (Core)

| Code | Number | Meaning |
|---|---:|---|
| `UNKNOWN_FUNCTION` | 1001 | The function name does not exist. Check the spelling; `GFM ( "Core.Functions" )` returns the list. |
| `MISSING_PARAMETER` | 1002 | A required parameter is missing or empty. `detail.signature` shows the expected form. |
| `INVALID_PARAMETER` | 1003 | A parameter has an invalid value; `message` names it. |
| `TOO_MANY_PARAMETERS` | 1004 | More parameters than the function accepts. `detail.signature` shows the expected form. |
| `NOT_SUPPORTED_ON_PLATFORM` | 1005 | The function is not available on this operating system; `detail.platforms` lists the supported ones. |
| `NOT_SUPPORTED_ON_SERVER` | 1006 | The function requires a user interface and does not run on FileMaker Server or in a server schedule. |
| `NUMBER_OVERFLOW` | 1010 | Amount or quantity is too large for exact calculation. |
| `SCHEDULE_UNKNOWN` | 1010 | A scheduled script call with this number is unknown or has already been executed. |
| `TEMPLATE_ERROR` | 1020 | The text template is faulty (e.g. an unclosed placeholder). |
| `OUT_OF_MEMORY` | 1090 | Not enough memory for the task. |
| `INTERNAL_ERROR` | 1099 | Unexpected error in the plug-in. Please report it with `detail` and the version (`Core.Version`). |

> `NUMBER_OVERFLOW` and `SCHEDULE_UNKNOWN` currently have the same number, 1010. Therefore, distinguish these two errors by their `code`.

### Files, archives, clipboard

| Code | Number | Meaning |
|---|---:|---|
| `FILE_NOT_FOUND` | 2001 | The file or folder does not exist. |
| `FILE_EXISTS` | 2002 | A file already exists at the target; overwriting only with the corresponding option. |
| `NOT_A_DIRECTORY` | 2003 | The path points to a file; a folder was expected. |
| `ACCESS_DENIED` | 2004 | The operating system denies access (permissions, privacy settings, locked file). |
| `IO_ERROR` | 2005 | Reading or writing failed (disk full, network drive disconnected …). |
| `PATH_INVALID` | 2006 | The path is invalid or empty. Native paths and FileMaker paths (`filemac:`, `filewin:`) are allowed. |
| `FOLDER_NOT_EMPTY` | 2007 | The folder is not empty. Deleting it with its contents only with `recursive = 1`. |
| `HASH_UNSUPPORTED` | 2010 | The hash algorithm is not supported. |
| `ARCHIVE_UNSUPPORTED` | 2020 | The archive format, compression method or encryption is not supported. |
| `ARCHIVE_CORRUPT` | 2021 | The archive is damaged (structure, checksum or size does not match). |
| `ARCHIVE_UNSAFE_PATH` | 2022 | An entry would end up outside the target folder (absolute path, `..`, drive letter, link pointing outside); it is not written, and extraction is aborted. Files already extracted remain in place. |
| `CLIPBOARD_NO_IMAGE` | 6040 | There is no image on the clipboard. |

### SQL (FileMaker) and MySQL/MariaDB

| Code | Number | Meaning |
|---|---:|---|
| `SQL_ERROR` | 3001 | FileMaker rejects the SQL query; `detail.fmError` is the FileMaker error number, `detail.sql` the query. |
| `SQL_INVALID_IDENTIFIER` | 3002 | The table or field name is invalid. |
| `SQL_PARAMETER_COUNT` | 3003 | The number of `?` placeholders does not match the number of values. |
| `SQL_NO_RECORD` | 3004 | No record with this key value. |
| `SQL_NOT_UNIQUE` | 3005 | Several records found; exactly one was expected. |
| `MYSQL_INVALID_REQUEST` | 3101 | The request or parameters sent to the SQL Engine are faulty. |
| `MYSQL_CONNECT` | 3102 | Server not reachable or connection refused. |
| `MYSQL_TLS` | 3103 | Encrypted connection failed (certificate, TLS version). |
| `MYSQL_AUTH` | 3104 | Login rejected (user, password, permissions). |
| `MYSQL_SERVER` | 3105 | The server reports an SQL error; `detail.errno` and `detail.sqlstate` identify it. |
| `MYSQL_POLICY` | 3106 | Blocked by the `sql-policy.json` policy (e.g. host not allowed). |
| `MYSQL_UNKNOWN_HANDLE` | 3107 | The connection number is unknown or already closed. |
| `MYSQL_TIMEOUT` | 3108 | Timeout while connecting or during the query. |
| `MYSQL_CONNECTION_LOST` | 3109 | The connection was lost; the number is invalid, please reconnect. |
| `MYSQL_IO` | 3111 | Input or output error in the SQL Engine. |
| `MYSQL_ENGINE` | 3120 | The SQL Engine is missing, does not start or has crashed. `Core.Info` shows its status. |
| `MYSQL_INTERNAL` | 3199 | Unexpected error in the SQL Engine. |

### XML

| Code | Number | Meaning |
|---|---:|---|
| `XML_PARSE_ERROR` | 4001 | The XML is not well-formed; `detail` gives the line and column. |
| `XML_XPATH_ERROR` | 4002 | The XPath expression is faulty or uses an unknown prefix. |
| `XML_SCHEMA_ERROR` | 4003 | The schema cannot be read, is faulty or refers to the network (schemas are loaded only locally). |

### Processes

| Code | Number | Meaning |
|---|---:|---|
| `PROCESS_NOT_ALLOWED` | 5001 | The program is not on the allowlist. |
| `PROCESS_START_FAILED` | 5002 | The operating system refused to start it. |
| `PROCESS_UNKNOWN_HANDLE` | 5003 | The process number is unknown or already released. |
| `PROCESS_HASH_MISMATCH` | 5004 | The program's SHA-256 checksum does not match the allowlist entry. |
| `PROCESS_INPUT_CLOSED` | 5005 | The input is closed or the process has ended. |
| `PROCESS_BUFFER_FULL` | 5006 | The write buffer is full; read the output first or wait. |

### Image, barcode, text recognition, printer

| Code | Number | Meaning |
|---|---:|---|
| `IMAGE_NOT_AN_IMAGE` | 6001 | The parameter is not an image or not a container with an image. |
| `IMAGE_DECODE_ERROR` | 6002 | The image data cannot be read. |
| `IMAGE_ENCODE_ERROR` | 6003 | The PNG or JPEG could not be created. |
| `IMAGE_TOO_LARGE` | 6004 | One side is longer than 32,767 pixels (FileMaker limit). |
| `BARCODE_UNKNOWN_TYPE` | 6010 | The barcode type is unknown. |
| `BARCODE_ERROR` | 6011 | Data or options do not match the barcode type (e.g. characters, length, check digit). |
| `OCR_ERROR` | 6020 | Text recognition failed. |
| `PRINTER_NOT_FOUND` | 6030 | The printer does not exist. `Printer.List` lists the available printers. |
| `PRINTER_ERROR` | 6031 | The operating system reports a printer error. |

### PDF and e-invoice

| Code | Number | Meaning |
|---|---:|---|
| `PDF_NOT_A_PDF` | 7001 | The file is empty or not a PDF. |
| `PDF_PARSE_ERROR` | 7002 | The structure of the PDF cannot be read. |
| `PDF_ENCRYPTED` | 7003 | The PDF is encrypted (PDF/A prohibits encryption). |
| `PDF_UNSUPPORTED` | 7004 | A component (e.g. a compression filter) is not supported. |
| `PDF_ATTACHMENT_NOT_FOUND` | 7005 | The specified attachment does not exist in the PDF. |
| `PDF_TOO_LARGE` | 7006 | The decompressed data exceed the safety limit. |
| `PDF_FONTS_NOT_EMBEDDED` | 7007 | PDF/A is not possible because fonts are not embedded. Embed the fonts when saving as PDF in FileMaker. |
| `PDF_PDFA_NOT_POSSIBLE` | 7008 | PDF/A is not possible without redrawing, for example because of CMYK colors without a CMYK color profile, form fields without an appearance, or a signature; `detail.problems` lists each finding (since 0.15.1). |
| `EINVOICE_UNKNOWN_PROFILE` | 7010 | The profile of the e-invoice was not recognized. |
| `EINVOICE_INVALID` | 7011 | The invoice data are incomplete or contradictory; `detail.problems` lists each location. |
| `EINVOICE_UNSUPPORTED_FORMAT` | 7012 | The requested format is unknown. |
| `EINVOICE_PARSE_ERROR` | 7013 | The XML is not a readable e-invoice. |
| `EINVOICE_ATTACHMENT_NOT_FOUND` | 7014 | The attachment (number or file name) is missing from the e-invoice. |
| `EINVOICE_MAPPING` | 7015 | The mapping is faulty (expression or SQL); `detail.problems` names the locations. |

### Mail

| Code | Number | Meaning |
|---|---:|---|
| `MAIL_INVALID_REQUEST` | 8001 | The message, account or options are faulty. |
| `MAIL_CONNECT` | 8002 | The mail server is not reachable. |
| `MAIL_TLS` | 8003 | Encrypted connection failed (certificate, TLS version). |
| `MAIL_AUTH` | 8004 | Login rejected (user, password, token). |
| `MAIL_PROTOCOL` | 8005 | The server does not respond as the protocol (SMTP, IMAP, POP3) requires, or it rejects a folder with a reason, e.g. name already in use or missing permissions (`detail.reason`). |
| `MAIL_POLICY` | 8006 | Blocked by the `mail-policy.json` policy (e.g. server not allowed). |
| `MAIL_NOT_FOUND` | 8007 | The folder or message does not exist. |
| `MAIL_TIMEOUT` | 8008 | Timeout. |
| `MAIL_PARSE` | 8009 | The message (EML) cannot be read. |
| `MAIL_REJECTED` | 8010 | The server rejected the message or a recipient; `detail` contains the server's response. |
| `MAIL_IO` | 8011 | Reading or writing a file failed (attachment, storage folder). |
| `MAIL_ENGINE` | 8020 | The Mail Engine is missing, does not start or has crashed. `Core.Info` shows its status. |
| `MAIL_INTERNAL` | 8099 | Unexpected error in the Mail Engine. |

### Calendar, contacts, scanner

| Code | Number | Meaning |
|---|---:|---|
| `PIM_ACCESS_DENIED` | 9001 | No access to calendar or contacts. Grant FileMaker access in the macOS privacy settings. |
| `PIM_NOT_FOUND` | 9002 | The event, calendar or contact is unknown. |
| `PIM_SAVE_FAILED` | 9003 | Saving or deleting was rejected (e.g. read-only calendar). |
| `PIM_FETCH_FAILED` | 9004 | Reading failed. |
| `SCAN_NO_DEVICE` | 9101 | No scanner found, or the specified one is unknown. |
| `SCAN_FAILED` | 9102 | The scan or device session failed. |
| `SCAN_BUSY` | 9103 | A scan or scan window is already running. |

### Payments

| Code | Number | Meaning |
|---|---:|---|
| `SEPA_INVALID` | 10010 | Payment data incomplete or invalid; `detail.problems` lists each location. |
| `BANK_STATEMENT_UNKNOWN_FORMAT` | 10020 | The bank statement is neither camt nor MT940/MT942. |
| `BANK_STATEMENT_PARSE_ERROR` | 10021 | The bank statement cannot be read. |

### Licenses

A missing or expired license state is not an error: `License.Verify` then returns `access` `none` with a reason. These codes report incorrect use or malfunctions.

| Code | Number | Meaning |
|---|---:|---|
| `LICENSE_NOT_CONFIGURED` | 11001 | `License.Configure` is missing in this FileMaker session. |
| `LICENSE_CONFIG_INVALID` | 11002 | Integration package incomplete, verification key unreadable or under 3072 bits, or an entry in `License.Configure` is invalid (`detail.field`). |
| `LICENSE_STORE_INVALID` | 11003 | The license store is not valid JSON or belongs to a different product or issuer. |
| `LICENSE_NOT_ACTIVATED` | 11004 | There is no token for the installation on this computer, for example with a copied file. The solution offers activation. |
| `LICENSE_SECRET_STORE` | 11005 | Keychain, Windows Credential Manager, or file storage not available (`detail.reason`). |
| `LICENSE_HOST_ID` | 11006 | The computer’s identifier cannot be read. |
| `LICENSE_ENGINE` | 11007 | The license engine is missing or does not respond. |
| `LICENSE_NETWORK` | 11008 | No connection, TLS error, or timeout (`detail.reason`). A retry is safe. |
| `LICENSE_SERVER` | 11009 | The license server rejects the request: `detail.status`, `detail.code` (for example `activation.limit_reached`), `detail.messageKey`, `detail.retryable`. |
| `LICENSE_RESPONSE_INVALID` | 11010 | Response or proof does not match the request (signature, binding, nonce). |
| `LICENSE_PURCHASE_UNKNOWN` | 11011 | The purchase intent from `License.CheckoutURL` is not (or no longer) open on this computer, for example because it has already been collected (since 0.17.0). |
| `LICENSE_CATALOG_INVALID` | 11012 | No valid catalog: server not reachable and no cached catalog, signature wrong, or catalog expired (`detail.reason`, since 0.17.0). |
| `LICENSE_AMBIGUOUS` | 11013 | Several solutions are configured in this FileMaker session, and the calling file belongs to none of them (`detail.file`, `detail.products`). Add the `files` option in `License.Configure` (since 0.18.0). |

### License server administration

Codes of the `LicenseAdmin.*` commands (since 0.18.0). A rejection in `LicenseAdmin.Call` is not an error: it appears in the result with `ok` `false` and the server’s code.

| Code | Number | Meaning |
|---|---:|---|
| `LICENSEADMIN_NOT_PAIRED` | 12001 | There is no connection with this name on this computer (`detail.connection`). Use `LicenseAdmin.Pair` first. |
| `LICENSEADMIN_EXISTS` | 12002 | The connection already exists. With the option `replace` set to `true`, it is replaced. |
| `LICENSEADMIN_INVALID` | 12003 | A parameter is invalid: name, server address, access, method, path or query (`detail.field`). |
| `LICENSEADMIN_KEY` | 12004 | The device key cannot be created, cannot be used, or is missing (`detail.op`, `detail.status`). |
| `LICENSEADMIN_UNSUPPORTED` | 12005 | Administration runs only at a workstation on macOS or Windows, not on FileMaker Server, on Linux or in FileMaker Go. |
| `LICENSEADMIN_NETWORK` | 12006 | No connection to the license server, TLS error or timeout. A `POST` request can safely be repeated with the same `idempotencyKey`. |
| `LICENSEADMIN_REFUSED` | 12007 | The server rejects the pairing or the console link (`detail.status`, `detail.code`, e.g., `manage.pairing_invalid`, `manage.totp_invalid`). |
| `LICENSEADMIN_INACTIVE` | 12008 | The device was revoked on the server or has not been used for 90 days. Pair the connection again. |
| `LICENSEADMIN_RESPONSE` | 12009 | The server’s response is not JSON or is incomplete. |
| `LICENSEADMIN_STORE` | 12010 | The connection file in the settings folder is unreadable, damaged or not writable. |

### AI

Codes of the `AI` module (since 0.18.0). `detail` contains the server’s message, where available, and for connection errors also `reason` and `host`. A server that cannot be reached is not an error for `AI.Status`: it appears in the result under `error`.

| Code | Number | Meaning |
|---|---:|---|
| `AI_INVALID_REQUEST` | 14001 | The request to the AI Engine is malformed: unknown key in the connection, invalid address, tool name or input, or the server rejects parameters (e.g., an image that it does not accept). |
| `AI_NOT_CONFIGURED` | 14002 | The connection is unknown (use `AI.Connect` first), no model is specified, or, with the Local Connector, the selected AI computer is unknown. |
| `AI_POLICY` | 14003 | Blocked: the target is not allowed under `ai-policy.json`, or a cloud model, a model blocked in the connector, or a blocked AI computer was requested. |
| `AI_CONNECT` | 14004 | The server is not reachable: name cannot be resolved, connection refused or aborted. |
| `AI_TLS` | 14005 | TLS negotiation failed, certificate invalid, or fingerprint (`tlsPin`) does not match. |
| `AI_AUTH` | 14006 | API key missing or wrong (HTTP 401/403). |
| `AI_TIMEOUT` | 14007 | Timeout: the server does not respond within `timeoutMs` or `idleTimeoutMs`. |
| `AI_MODEL_NOT_FOUND` | 14008 | The model is not installed or not available on the server (`detail.model`). |
| `AI_MODEL_CAPABILITY` | 14009 | The model cannot do what the request requires: images, tools or embeddings (`detail.missing`). |
| `AI_BUSY` | 14010 | At capacity: the server reports HTTP 429 or 503, the connector is paused or blocked, or no slot of the engine (`maxParallel`) became free within `queueTimeoutMs`. |
| `AI_SERVER` | 14011 | Other rejection by the server; `detail.status` gives the HTTP status. |
| `AI_RESPONSE` | 14012 | The response is unreadable or incomplete, or, for `AI.JSON`, it does not match the schema even after the correction rounds (`detail.problems`). |
| `AI_CANCELLED` | 14013 | The job was cancelled (`AI.Cancel`, `AI.Release`). |
| `AI_JOB_UNKNOWN` | 14014 | The job does not exist (any more), it was released, or it belongs to another session. |
| `AI_JOB_RUNNING` | 14015 | `AI.Result` was called before the job finished. |
| `AI_TOOL` | 14016 | Tool call failed: no result within `toolTimeoutMs`, unknown `callId`, result delivered twice, or more rounds than `maxRounds`. |
| `AI_LIMIT` | 14017 | Limit exceeded: more than 64 tools, 512 messages, 16 images per message, 10000 texts or 256 jobs, a tool result over 1 MB, or request or response too large. |
| `AI_SCRIPT_NOT_ALLOWED` | 14018 | A script tool names a script that is not allowed with `AI.AllowScripts` in this session. |
| `AI_ENGINE` | 14020 | The AI Engine is missing, does not start or has crashed. `AI.Engine` shows the state. |
| `AI_INTERNAL` | 14099 | Internal error of the AI Engine. Please report it with the log (`Core.Log`). |

### Workflows

Codes of the `Workflow` module and of your own functions (since 0.20.0). If a step fails, the original error is given unchanged in `detail.cause`.

| Code | Number | Meaning |
|---|---:|---|
| `WORKFLOW_INVALID` | 15001 | The definition is faulty (`detail.problems`), or a name is invalid or its namespace not allowed. |
| `WORKFLOW_NOT_FOUND` | 15002 | The workflow, step or parameter does not exist. |
| `WORKFLOW_EXISTS` | 15003 | The name or `id` is already in use. |
| `WORKFLOW_CONFLICT` | 15004 | The saved version has been changed in the meantime, or the version number is not higher than that of the released version. |
| `WORKFLOW_NOT_RELEASED` | 15005 | The workflow is not released, was altered after its release, or the confirmation for a workflow from someone else is missing. |
| `WORKFLOW_PERMISSION` | 15006 | An effect is not released or is blocked by `workflow-policy.json` (`detail.missing`, `detail.blocked`). |
| `WORKFLOW_PARAMETER` | 15007 | A parameter is missing, unknown, duplicate or does not match the type (`detail.parameter`). |
| `WORKFLOW_STEP` | 15008 | A step has failed. `detail.step` names it, `detail.cause` gives the error. |
| `WORKFLOW_PLUGIN_MISSING` | 15009 | A required plug-in is missing, disabled or too old, or FileMaker or gFM Core is too old. |
| `WORKFLOW_RECURSION` | 15010 | The workflow calls itself, directly or indirectly, or is nested more deeply than `maxDepth`. |
| `WORKFLOW_LIMIT` | 15011 | A limit has been reached: steps, rounds, duration or open drafts. |
| `WORKFLOW_ABORTED` | 15012 | A `fail` step ended the workflow; `detail.reason` contains its `code`. |
| `WORKFLOW_DRAFT_UNKNOWN` | 15013 | The draft is not open in this session and file. |
| `WORKFLOW_STORAGE` | 15014 | The storage or `workflow-policy.json` cannot be read or written, or the file lacks the table `gFM_Workflow`. |
| `WORKFLOW_SCHEMA` | 15015 | The JSON is not a workflow, or its format is newer than this plug-in. |
| `WORKFLOW_VALUE` | 15016 | A value does not match the required type (`detail.expected`, `detail.found`). |

## Script step names in FileMaker language versions

FileMaker shows script steps and their options in the language of the installed FileMaker version, and scripts must be written with those names. Calculation functions (`GFM`, `JSONSetElement`, `Get ( DocumentsPath )` …) keep the English names used throughout this file. The names below were taken from the Claris FileMaker Pro Help of each language (help.claris.com/<language>/pro-help) on 11 December 2026. FileMaker has no Polish, Czech or Turkish version; the English names apply there. Portuguese is Brazilian Portuguese, the only Portuguese version of FileMaker. In the Dutch, Spanish, Italian and Portuguese versions, If, Else If, Else, End If, Loop, Exit Loop If and End Loop keep their English names.

### Script steps

| English | German | Dutch | French | Spanish | Italian | Portuguese (Brazil) |
|---|---|---|---|---|---|---|
| Set Variable | Variable setzen | Variabele instellen | Définir variable | Establecer variable | Imposta variabile | Definir variável |
| Set Field | Feldwert setzen | Veld instellen | Définir rubrique | Establecer campo | Imposta campo | Definir campo |
| If | Wenn | If | Si | If | If | If |
| Else If | Sonst, wenn | Else If | Sinon si | Else If | Else If | Else If |
| Else | Sonst | Else | Sinon | Else | Else | Else |
| End If | Ende (wenn) | End If | Fin de si | End If | End If | End If |
| Loop | Schleife (Anfang) | Loop | Boucle | Loop | Loop | Loop |
| Exit Loop If | Verlasse Schleife wenn | Exit Loop If | Fin de boucle si | Exit Loop If | Exit Loop If | Exit Loop If |
| End Loop | Schleife (Ende) | End Loop | Fin de boucle | End Loop | End Loop | End Loop |
| Go to Record/Request/Page | Gehe zu Datens./Abfrage/Seite | Ga naar record/verzoek/pagina | Afficher enreg/requête/page | Ir al registro/petición/página | Vai a Record/Richiesta/Pagina | Ir para registro/solicitação/página |
| New Record/Request | Neuer Datensatz/Abfrage | Nieuwe record/nieuw verzoek | Nouvel enreg./requête | Nuevo registro/petición | Nuovo record/richiesta | Novo registro/solicitação |
| Commit Records/Requests | Schreibe Änderung Datens./Abfrage | Records/verzoeken vastleggen | Valider enreg./requêtes | Consignar registros/peticiones | Salva record/richieste | Confirmar registros/solicitações |
| Go to Layout | Gehe zu Layout | Ga naar lay-out | Activer modèle | Ir a la presentación | Vai al formato | Ir para layout |
| Perform Script | Script ausführen | Script uitvoeren | Exécuter script | Ejecutar guión | Esegui script | Realizar script |
| Perform Script on Server | Script auf Server ausführen | Script op Server uitvoeren | Exécuter script sur serveur | Ejecutar guión en el servidor | Esegui script su server | Realizar script em servidor |
| Exit Script | Aktuelles Script verlassen | Script afsluiten | Fin de script | Salir del guión | Esci dallo script | Sair do script |
| Show Custom Dialog | Eigenes Dialogfeld anzeigen | Aangepast dialoogvenster tonen | Ouvrir boîte dial. person. | Mostrar cuadro de diálogo personalizado | Mostra finestra personalizzata | Mostrar caixa de diálogo personalizada |
| Save Records as PDF | Datensätze als PDF speichern | Records opslaan als PDF | Sauvegarder en PDF | Guardar registros como PDF | Salva record come PDF | Salvar registros como PDF |
| Set Error Capture | Fehleraufzeichnung setzen | Foutafvanging instellen | Gestion erreurs | Establecer captura de errores | Imposta cattura errori | Definir captura de erro |
| Allow User Abort | AnwenderAbbruchZulassen setzen | Onderbreken door gebruiker toestaan | Autoriser l'annulation par l'utilisateur | Permitir cancelación del usuario | Consenti interruzione utente | Permitir anulação pelo usuário |
| Freeze Window | Fenster fixieren | Venster vastzetten | Figer fenêtre | Congelar ventana | Blocca finestra | Congelar janela |
| Install OnTimer Script | BeiTimer-Script installieren | Interval timer script installeren | Installer un script sur temporisation | Instalar guión OnTimer | Installa script SuTimer | Instalar script OnTimer |
| Pause/Resume Script | Scriptpause setzen | Script onderbreken/hervatten | Suspendre/reprendre script | Pausar/reanudar guión | Pausa/continua lo script | Pausar/continuar script |
| Export Field Contents | Exportiere alle Feldwerte | Veldinhoud exporteren | Exporter contenu de rubrique | Exportar contenido del campo | Esporta contenuto campo | Exportar conteúdo do campo |
| Open Data File | Datendatei öffnen | Gegevensbestand openen | Ouvrir un fichier de données | Abrir archivo de datos | Apri file dati | Abrir arquivo de dados |
| Read from Data File | Von Datendatei lesen | Van gegevensbestand lezen | Lire depuis le fichier de données | Leer desde el archivo de datos | Leggi da file dati | Ler a partir do arquivo de dados |
| Write to Data File | In Datendatei schreiben | Naar gegevensbestand schrijven | Écrire dans le fichier de données | Escribir en el archivo de datos | Scrivi su file dati | Gravar no arquivo de dados |
| Close Data File | Datendatei schließen | Gegevensbestand sluiten | Fermer le fichier de données | Cerrar archivo de datos | Chiudi file dati | Fechar Arquivo de Dados |
| Create Data File | Datendatei erstellen | Gegevensbestand maken | Créer un fichier de données | Crear archivo de datos | Crea file dati | Criar Arquivo de Dados |
| Set Data File Position | Datendateiposition setzen | Positie gegevensbestand instellen | Définir la position dans le fichier de données | Establecer posición del archivo de datos | Imposta posizione file dati | Definir posição do arquivo de dados |
| Get File Exists | Dateiexistenz holen | Informatie over bestaan van bestand ophalen | Vérifier l'existence du fichier | Obtener archivo existente | Ottieni esistenza file | Obter arquivo existente |
| Get File Size | Dateigröße holen | Bestandsgrootte ophalen | Obtenir la taille du fichier | Obtener tamaño de archivo | Ottieni dimensioni file | Obter tamanho de arquivo |
| Delete File | Datei löschen | Bestand verwijderen | Supprimer le fichier | Eliminar archivo | Elimina file | Excluir Arquivo |
| Rename File | Datei umbenennen | Bestand hernoemen | Renommer le fichier | Cambiar nombre de archivo | Rinomina file | Renomear arquivo |
| Insert from URL | Aus URL einfügen | Invoegen vanuit URL | Insérer depuis URL | Insertar desde URL | Inserisci da URL | Inserir do URL |
| Open URL | URL öffnen | URL openen | Ouvrir URL | Abrir URL | Apri URL | Abrir URL |
| Perform JavaScript in Web Viewer | JavaScript in Web Viewer ausführen | JavaScript in Web Viewer uitvoeren | Exécuter JavaScript dans Web Viewer | Ejecutar JavaScript en el visualizador Web | Esegui JavaScript in visualizzatore Web | Executar JavaScript no Visualizador da Web |
| Insert File | Datei einfügen | Bestand invoegen | Insérer fichier | Insertar archivo | Inserisci file | Inserir arquivo |
| Insert Picture | Bild einfügen | Afbeelding invoegen | Insérer image | Insertar imagen | Inserisci immagine | Inserir imagem |
| Export Records | Datensätze exportieren | Records exporteren | Exporter enregistrements | Exportar registros | Esporta record | Exportar registros |
| Install Plug-In File | Plugin-Datei installieren | Plug-inbestand installeren | Installer le fichier de plug-in | Instalar archivo plug-in | Installa file plug-in | Instalar arquivo de plug-in |
| Print | Drucken | Afdrukken | Imprimer | Imprimir | Stampa | Imprimir |

### Options and values

| English | German | Dutch | French | Spanish | Italian | Portuguese (Brazil) |
|---|---|---|---|---|---|---|
| Value: | Wert: | Waarde: | Valeur: | Valor: | Valore: | Valor: |
| First | Erster | Eerste | Premièr(e) | Primero | Primo | Primeiro |
| Next | Nächster | Volgende | Suivant(e) | Siguiente | Successivo | Próximo |
| Exit after last: On | Nach letztem beenden: Ein | Afsluiten na laatste: Aan | Sortie après dernière: Oui | Salir después del último: Activo | Esci dopo l'ultimo: Attivata | Sair depois do último: Ativado |
| With dialog: Off | Mit Dialog: Aus | Met dialoogvenster: Uit | Avec boîte de dialogue: Non | Con diálogo: Inactivo | Con finestra di dialogo: Disattivata | Com diálogo: Desativado |
| original layout | Originallayout | originele lay-out | modèle d'origine | presentación original | formato originale | layout original |
| Parameter: | Parameter: | Parameter: | Paramètre: | Parámetro: | Parametro: | Parâmetro: |
| Text Result: | Textergebnis: | Tekstresultaat: | Texte de résultat: | Resultado de texto: | Risultato testo: | Resultado do texto: |
| Current record | Aktueller Datensatz | Huidige record | Enregistrement courant | Registro actual | Record corrente | Registro atual |
| Records being browsed | Datensätze in Ergebnismenge | Records die worden doorgebladerd | Enregistrements en cours d'utilisation | Registros que se están consultando | Record esaminati | Registros sendo procurados |
| On / Off | Ein / Aus | Aan / Uit | Oui / Non | Activo / Inactivo | Attivata / Disattivata | Ativado / Desativado |
| Interval: | Intervall: | Interval: | Intervalle: | Intervalo: | Intervallo: | Intervalo: |
| Target: | Ziel: | Doel: | Cible: | Destino: | Destinazione: | Destino: |
| Object Name: / Function Name: | Objektname: / Funktionsname: | Objectnaam: / Functienaam: | Nom d'objet: / Nom de la fonction: | Nombre del objeto: / Nombre de la función: | Nome oggetto: / Nome funzione: | Nome do objeto: / Nome da função: |

### Menus and dialogs

| English | German | Dutch | French | Spanish | Italian | Portuguese (Brazil) |
|---|---|---|---|---|---|---|
| Custom Functions | Eigene Funktionen | Eigen functies | Fonctions personnalisées | Funciones personalizadas | Funzioni personalizzate | Funções personalizadas |
| Manage Custom Functions | Eigene Funktionen verwalten | Eigen functies beheren | Gérer les fonctions personnalisées | Gestionar funciones personalizadas | Gestisci funzioni personalizzate | Gerenciar funções personalizadas |
| Use advanced tools | Erweiterte Werkzeuge verwenden | Geavanceerde tools gebruiken | Utiliser les outils avancés | Usar herramientas avanzadas | Utilizza strumenti avanzati | Usar Ferramentas avançadas |
| Plug-ins | Plugins | Plug-ins | Plug-Ins | Plug-ins | Plug-In | Plug-Ins |
| Scripts › Script Workspace | Scripts › Scriptarbeitsbereich | Scripts › Scriptwerkruimte | Scripts > Espace de travail de script | Guiones > Espacio de trabajo de guiones | Script › Area di lavoro script | Scripts > Espaço de trabalho de script |
| Data Viewer | Daten anzeigen | Gegevensinzage | Visualiseur de données | Visor de datos | Visualizzatore dati | Visualizador de dados |
| Allow JavaScript to perform FileMaker scripts | JavaScript darf FileMaker-Scripts ausführen | JavaScript toestaan om FileMaker-scripts uit te voeren | Autoriser JavaScript à exécuter des scripts FileMaker | Permitir a JavaScript ejecutar guiones de FileMaker | Consenti a Javascript di eseguire script FileMaker | Permitir que o JavaScript execute scripts do FileMaker |
