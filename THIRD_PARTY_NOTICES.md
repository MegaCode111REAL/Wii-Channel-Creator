# Third-party notices

## libwiiupdate

Wii Channel Creator uses the [libwiiupdate](https://github.com/quatric/libwiiupdate)
library as a Git submodule to check GitHub releases and safely install updates on
Wii hardware. It is licensed under GNU Affero General Public License v3.0
(AGPL-3.0). Its bundled mbedTLS components are Apache-2.0 (or GPL-2.0-or-later),
and miniz is MIT-licensed. The complete license texts and source are present in
the `libwiiupdate` submodule.

The library is built from source as part of the Wii build; no precompiled
third-party updater binary is downloaded or executed.
