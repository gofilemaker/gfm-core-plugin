# Security policy

## Reporting a vulnerability

Please do **not** open a public issue for security problems. Report them privately instead:

- via GitHub: **Security → Report a vulnerability** in this repository, or
- by e-mail to **info@gofilemaker.de**.

Please include the output of `GFM ( "Core.Info" )`, your FileMaker product and version, the operating system and the steps to reproduce. Do not send customer data, credentials or license keys.

We confirm receipt within five working days, keep you informed and agree on the time of publication with you.

## Supported versions

Security fixes are made for the latest release. gFM Core is currently a pre-release (0.14.x); from 1.0.0 on, the current major and minor version is supported.

## Security model in short

A plug-in runs with all rights of the FileMaker process, so gFM Core starts restrictive: without a policy file, mail and MySQL only reach servers on localhost (test mode), and only the bundled engines may be started as external programs. Policies in the settings folder open this up deliberately. The handbook describes the policies in the chapter on security: https://gofilemaker.de/plugins/gfm-core/dokumentation/
