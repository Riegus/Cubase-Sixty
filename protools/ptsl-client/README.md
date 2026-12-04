# PTSL client (Pro Tools side)

The part of the Pro Tools port that reads the session through Pro Tools' scripting service (PTSL): track names,
colours, folders, selection, mute / solo / arm, and markers (memory locations). The surfaces themselves and the HUI
layer are planned to come from [ORC](https://github.com/acklin83/ORC)'s DAW bridge; once its local protocol is
settled, the events below go there instead of to stdout. See [`../docs/feasibility.md`](../docs/feasibility.md) on the
`protools/step1-feasibility` branch for the background.

Status: works against the fake server in `tests/`; **not yet tried against Pro Tools.**

## What it does

`ptsl_probe` registers with PTSL and prints JSON lines:

| Command | Output |
|---|---|
| `ptsl_probe tracks` | one line per track: id, name, type, index, colour (`#RRGGBB`), parent folder, selected, muted, soloed, record_armed, hidden, inactive |
| `ptsl_probe markers` | one line per memory location: number, name, start / end time, colour index |
| `ptsl_probe watch` | a `snapshot` line, then one line per change: `track_added`, `track_changed` (with the `changed` fields), `track_removed`, `track_order`, `marker_added`, `marker_changed`, `marker_removed`, each with `poll_ms` (how long that poll took) |

PTSL has no events for names, colours or selection, so `watch` polls `GetTrackList` and `GetMemoryLocations`
(every 250 ms by default, `--interval`) and reports only what changed. If Pro Tools goes away it registers again.

Options: `--address host:port` (default `localhost:31416`), `--interval ms`, `--count n`, `--page-size n`,
`--version yyyy.mm` (the PTSL client version sent in each request; default 2025.10).

## Building

`PTSL.proto` comes with Avid's Pro Tools Scripting SDK and is marked confidential under the Avid SDK licence, so it is
**not in this repository** (and `.gitignore` keeps it out). Download the SDK from Avid's developer site and point the
build at it. Without `PTSL_PROTO`, only the session model and its tests build.

macOS:

```
brew install cmake grpc protobuf nlohmann-json
cmake -S protools/ptsl-client -B protools/ptsl-client/build -DPTSL_PROTO=/path/to/PTSL_SDK_CPP/Source/PTSL.proto
cmake --build protools/ptsl-client/build -j
```

Windows (vcpkg): `vcpkg install grpc nlohmann-json`, then the same with
`-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake`.

Tests:

```
protools/ptsl-client/build/test_session_model
protools/ptsl-client/build/fake_ptsl_server &          # listens on localhost:31417
protools/ptsl-client/build/ptsl_probe --address localhost:31417 --interval 50 --count 5 --page-size 2 watch
```

The fake server renames and recolours a track on the 3rd poll, and adds one and selects / mutes another on the 4th,
so `watch` prints a snapshot followed by those changes.

## Trying it with Pro Tools

1. Open a session in Pro Tools (PTSL is on by default in recent versions).
2. `ptsl_probe tracks` and `ptsl_probe markers`: check that names, colours and markers match the session.
3. `ptsl_probe watch`, then in Pro Tools rename a track, change its colour, select, mute, solo, arm, hide, move it
   into a folder, add and delete a marker. Each should print one line within a quarter of a second.
4. Note the `poll_ms` values with a large session (100+ tracks): they decide how often we can poll.

Things to look out for, because they are guesses from the SDK until checked: the colour format (`#AARRGGBB` is
assumed and normalised), whether enum values arrive as names or numbers (both are handled), and whether Pro Tools
asks to approve the connection the first time.
