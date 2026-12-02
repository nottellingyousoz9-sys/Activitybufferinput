# Adaptive Input Buffer

A Geode mod project for Geometry Dash.

## Target

- Geometry Dash Android 2.2091
- Geode 6.0.0
- Android arm64-v8a

## Planned behaviour

- Begin buffering after 80 attempts by default.
- Buffer window: 30 frames by default, configurable up to 60.
- Intended to cover normal jumps and supported interactive objects.
- No in-level indicators, labels, particles, or notifications.
- Configuration will be available through Geode mod settings.

## Build status

This repository currently contains the Geode project scaffold and Android CI workflow.
The gameplay buffering implementation is not complete yet, so this is not an installable release.
