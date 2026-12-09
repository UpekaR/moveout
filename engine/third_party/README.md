# Third-party code

## nlohmann/json

- **Library:** JSON for Modern C++ (single header `nlohmann/json.hpp`)
- **Version:** 3.11.3
- **Source:** https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp
- **SHA-256 of the committed file:** `9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6`
- **Licence:** MIT. Copyright (c) 2013-2023 Niels Lohmann. The full licence text is in the header comment
  of `nlohmann/json.hpp` (SPDX-License-Identifier: MIT).
- **Use:** parsing the engine request (stdin), the config files and building the response. Included with
  `-isystem` so library warnings do not count against our own zero-warning rule.

No other third-party code is used by the engine.
