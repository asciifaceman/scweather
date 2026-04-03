---
description: "Use when working on ESP32 firmware, WS5 UART parsing, PlatformIO build flow, Prometheus metrics, or the control panel UI in this repository."
applyTo: "platformio.ini,Makefile,README.md,include/**/*.h,src/**/*.cpp"
---

Treat this repository as embedded firmware first.

- Keep heap usage predictable and avoid unnecessary libraries.
- Preserve UART pin defaults unless the task explicitly changes hardware assumptions.
- Keep `/metrics` scrape-friendly and avoid HTML or JSON formatting in that endpoint.
- Keep `/api/state` as the source of truth for the control panel.
- If the WS5 serial format is still unknown, prefer extending the parser with isolated mappings rather than hard-coding assumptions across the app.