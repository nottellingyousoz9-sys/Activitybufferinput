# Adaptive Input Buffer

Geode mod for Geometry Dash 2.2091 / Geode 6.0.0 / Android arm64.

## Current prototype

- Activates at 80 attempts by default (configurable).
- Keeps an early normal jump input for up to 30 nominal 60 Hz frames (configurable up to 60).
- Replays the queued jump when the player next reaches the ground.
- Settings are in the Geode mod settings.
- No in-level indicator, notification, particles, or overlay.

## Scope and limitations

This first gameplay prototype buffers normal airborne jump presses only. It does **not** yet reliably buffer orb/ring taps, pads, portals, or other interactions. Those need separate interaction-aware handling; treating every airborne tap as a jump could cause orb inputs to be missed. This build is for testing the normal-jump path, not the complete requested feature.

## Build

The Android arm64 package is produced by the repository's GitHub Actions workflow.
