# Adaptive Input Buffer

Geode mod for Geometry Dash 2.2091 / Geode 6.0.0 / Android arm64.

## v0.2.5 diagnostic prototype

- The pause-menu play button still toggles the feature.
- **Wave observer only** is enabled by default. It leaves gameplay inputs unchanged.
- While the feature is toggled on, the observer samples the Wave's current/previous positions and vertical step every 4 game ticks (approximately once per game frame).
- It also logs Wave press/release edges with the player's position and movement values, plus up to six nearby collision-block object IDs, types, and positions.
- Diagnostic output is written to the Geode log; nothing is drawn over the level.
- The observer does not call collision routines or alter player physics.

## Important limitations

This is a data-gathering prototype, not adaptive buffering. It does not yet predict future collisions or change the timing of Wave inputs. Keep **Wave observer only** enabled while testing. Turning it off restores the older fixed-delay input prototype; that is not the adaptive behaviour being developed.

## Build

The Android arm64 package is produced by the repository's GitHub Actions workflow.
