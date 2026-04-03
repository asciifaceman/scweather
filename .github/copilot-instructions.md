# Copilot Instructions

This repository is an ESP32 firmware project for a weather-station bridge built with PlatformIO and Arduino.

## Project goals

- Read WS5 board serial telemetry from UART2 on the ESP32.
- Parse and retain weather readings and parser health state.
- Expose Prometheus metrics at `/metrics`.
- Expose a lightweight browser control panel at `/` and machine-readable JSON at `/api/state`.
- Keep local developer workflows simple through `make` targets.

## Implementation rules

- Prefer minimal, direct firmware code over heavy dependencies unless a dependency solves a clear problem.
- Keep parser logic isolated so raw frame format changes do not spread through the web or metrics layers.
- Preserve the metrics names unless there is a strong reason to change them.
- Treat serial protocol details as potentially unstable until sample frames are captured in the repo.
- Keep secrets out of source control; use `include/local_config.h` for local overrides.

## Workflow rules

- When changing firmware behavior, update `README.md` if setup steps or exposed endpoints change.
- When adding commands, keep `Makefile` as the primary local entry point.
- Favor buildable, hardware-realistic changes over mock abstractions.
