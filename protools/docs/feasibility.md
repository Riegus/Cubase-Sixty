# Pro Tools port: feasibility and architecture (step 1)

Written 2026-12-03, before any code. It answers three questions: what Pro Tools lets an outside program control,
which parts of Cubase-Sixty carry over, and what in the bridge is Windows-only. The goal is **Pro Tools-Sixty on
macOS and Windows**, with Cubase-Sixty gaining macOS on the way. Points marked *verify* are taken from documentation
or other people's reports and need checking on real hardware (UF8, UF1 and UC1, one of each).

## Summary

- **Use HUI over virtual MIDI for the real-time parts, and PTSL for state and names.** This is the same split SSL 360
  v2.1.12 uses for its own Pro Tools integration: the UF8 and UF1 run a HUI layer, and SSL 360 connects to Pro
  Tools' PTSL service for track colours and 8-character names ([SSL support][ssl-pt]).
- **EUCON is not an option.** Avid has opened the EUCON SDK to software that is controlled, not to third-party control
  surfaces ([Resurface][resurface]), and its licence terms would not fit an MIT-licensed project.
- **The big job is moving the "brain" into the bridge.** In Cubase the behaviour lives in three MIDI Remote scripts
  inside Cubase (about 6,800 lines of JS). Pro Tools has no in-host scripting for surfaces, so that logic has to live
  in the bridge, in C++, talking HUI and PTSL.
- **The USB, protocol and SSL-plug-in layers carry over as they are.** They already build on macOS (Rea-Sixty's
  primary platform). The SSL 360 Core stand-in (gain reduction, meters) does not depend on the DAW at all.
- **The open question is plug-in control for the UC1 and the UF1 PLUGIN view.** Three candidate routes, each needing a
  spike (section 4).

## 1. What Pro Tools offers

### HUI and Mackie Control (MIDI)

Pro Tools still speaks both protocols to MIDI controllers (Setup > Peripherals > MIDI Controllers).

| | HUI | Mackie Control |
|---|---|---|
| Strips per device | 8 | 8 |
| Track names | 4 characters | about 6 characters *(verify)* |
| Faders, touch, mute, solo, select, rec arm | yes | yes |
| V-pots: pan, sends, plug-in parameters | yes | yes |
| Meters | yes, but they stop when EUCON is enabled ([Production Expert][pte-hui]) | yes *(verify the same EUCON caveat)* |
| Automation modes, transport, jog/scrub | yes | yes |
| Avid support status | "not officially supported (untested)" since Pro Tools 11 ([Production Expert][pte-hui]) | *(verify)* |

The number of MIDI controller slots in Peripherals limits how many virtual devices the bridge can present
(*verify*, believed to be 4, which is 32 strips: enough for UF8 + UF1, and for two UF8s later).

**Recommendation: HUI first**, because SSL chose it for the same hardware and it is the protocol Pro Tools maps most
fully. Rea-Sixty's `extension/src/MidiBridge.*` already translates Mackie Control frames to UF8 USB commands (macOS
Core MIDI), so a quick comparison with MCU is cheap if HUI disappoints.

### PTSL (Pro Tools Scripting SDK)

Read from `PTSL.proto` of SDK 2025.10 (the newest found; *verify* whether a 2026 SDK adds more). PTSL is gRPC,
request/response, on localhost.

Useful for us:

- `GetTrackList`: name, id, index, **colour (hex)**, parent folder, and selected / muted / soloed / rec-armed /
  hidden / inactive / open state per track. Full names and colours for the scribble strips come from here.
- `SelectTracksByName`, `SetTrackMuteState`, `SetTrackSoloState`, `SetTrackRecordEnableState`,
  `SetTrackInputMonitorState`, `SetTrackColor`, `GetColorPalette`.
- `GetMemoryLocations`, `SelectMemoryLocation`: markers **by name and position**, which Cubase cannot give
  (`cubase/docs/cubase-limitations.md`). Nav Mode can work as in Rea-Sixty.
- `TogglePlayState`, `ToggleRecordEnable`, `GetTransportState`, `BeginScrub` / `ContinueScrub` / `EndScrub`,
  counter formats.
- **Since Pro Tools 2025.10:** `GetTrackControlInfo`, `GetTrackControlBreakpoints`, `SetTrackControlBreakpoints` on
  volume, pan, mute, sends A–J and **insert plug-in parameters** (by parameter id or name). A single breakpoint at
  time 0 sets a static value.
- `SubscribeToEvents` / `PollEvents`: events exist only for session open/close, solo, mute, record arm, input monitor,
  menu items and batch jobs. There are **no events for volume, selection, names or colours**, so the bridge must poll
  `GetTrackList` for those.
- `InstallMenuHandler`: a menu entry in Pro Tools (for example "Cubase-Sixty Settings").

Not usable for real-time work: there is no fader stream and no meter data, and every call is a gRPC round trip. Faders,
V-pots and meters stay on HUI. Some 2025.06 commands (`EnableAPI`, `ExchangePublicKeys`) are marked
`category_private_api`; we should not need them, but *verify* that Geir's developer access covers everything else.

### EUCON

Not viable: the SDK is not open to third-party surface makers, it would need an Avid licence or NDA, and the only
alternative is reverse-engineering EuControl. Also, enabling EUCON stops HUI meters, so users who run an Avid surface
next to the UF8 need a note in the guide.

## 2. What carries over

| Part | Source | Pro Tools |
|---|---|---|
| UF8 / UF1 / UC1 USB drivers and frame protocols | `extension/src/` (survey section A) | unchanged |
| SSL 360 Core stand-in: gain reduction, SSL Meter data | `SslCoreImpersonator`, `SslMeterProtocol` | unchanged (DAW-independent) |
| SSL preset library | `SslPresets` (bridge), `SslPresetLibrary` (Rea-Sixty knows the macOS path) | unchanged, if presets can be loaded (section 4) |
| UF1 meter view | `Uf1Meter*` | unchanged |
| Bridge side of the surfaces | `Uf1Bridge`, `Uc1Bridge`, `main.cpp` | reused, but the DAW end changes from the Cubase MIDI protocol to HUI + PTSL |
| Surface behaviour (banking, modes, views) | `midi-remote/*.js` | **rewritten in C++ in the bridge** |
| Cubase-specific setup | `CubaseSetup` | replaced by Pro Tools setup (Peripherals, PTSL) |

Suggested bridge structure (step 2): **devices** (USB) ↔ **surface model** (modes, banks, views; shared) ↔
**DAW backend** (Cubase: MIDI Remote protocol; Pro Tools: HUI + PTSL). The Cubase backend keeps the existing scripts;
only the Pro Tools backend carries behaviour in C++.

## 3. Windows-only parts of the bridge

| File | What it uses | macOS replacement |
|---|---|---|
| `MidiPorts.cpp` | teVirtualMIDI (loopMIDI's driver) for virtual ports | Core MIDI virtual ports (RtMidi supports them; no extra driver) |
| `NetInit.cpp` | `WSAStartup` | nothing needed |
| `SettingsServer.cpp` | Winsock | POSIX sockets |
| `SslCoreGuard.cpp` | Toolhelp + `TerminateProcess` on `SSL360Core.exe` | find and end SSL 360 Core's process on macOS (*verify* its name and whether a launch agent restarts it) |
| `StopEvent.cpp` | named Windows event | signal or a local socket |
| `CubaseSetup.cpp` | process snapshot, Cubase paths | macOS paths for the MIDI Remote scripts |
| `SslPresets.h` | `%ProgramData%` | `/Library/Application Support/Solid State Logic/PlugIns/Presets` |
| `tray/` | Win32 tray app | macOS menu bar app |
| `installer/` | Inno Setup, WinUSB driver | `.pkg`, no driver (libusb works without one on macOS) |
| `CMakeLists.txt` | `LIBUSB_ROOT`, MSVC runtime copy | pkg-config path already exists |

None of these is large; the main work is the tray app and the installer. On macOS the bridge also needs to be signed
and notarized to run without warnings.

## 4. Feature map: Cubase-Sixty to Pro Tools

✅ = clear route, ⚠️ = route exists but needs a spike, ❌ = no route found.

| Feature | Route in Pro Tools | |
|---|---|---|
| Faders with touch, SEL / SOLO / CUT, rec arm, banking | HUI | ✅ |
| Pan on V-pots, FLIP | HUI | ✅ |
| Track names on scribble strips | HUI gives 4 characters; full names from PTSL, matched to strips by bank position | ⚠️ matching strips to tracks with hidden tracks and folders |
| Track colours | PTSL `GetTrackList` | ✅ |
| Level meters | HUI | ✅ (not with EUCON on) |
| Automation modes | HUI | ✅ |
| Sends on faders / V-pots | HUI send mode (sends A–J) | ✅ |
| Transport, jog, scrub, shuttle | HUI; PTSL scrub as backup | ✅ |
| Nav Mode (markers) | PTSL memory locations, by name | ✅ better than Cubase |
| Follow the track selection | PTSL `is_selected`, polled | ⚠️ polling delay |
| SSL gain reduction, UF1 METER view | SSL 360 Core stand-in | ✅ |
| UC1 and UF1 PLUGIN view on SSL plug-ins | (a) HUI plug-in edit mode, (b) PTSL `SetTrackControlBreakpoints` (2025.10+), (c) SSL's own plug-in protocol (encrypted Thrift; only the Meter's settings are written today) | ⚠️ **main spike** |
| SSL Strip Mode (fader on the channel strip's fader) | same as above | ⚠️ |
| UC1 / UF1 preset browser | depends on the plug-in route | ⚠️ |
| Open / close a plug-in window | HUI (insert select) *(verify)* | ⚠️ |
| Insert bypass | HUI | ✅ *(verify)* |
| Quick Controls fallback | no Pro Tools equivalent | ❌ (use HUI plug-in mode instead) |

## 5. Spikes for the next steps

1. **HUI loop on macOS** (start of step 3, can run before step 2 is finished): the bridge presents one virtual HUI
   device, Pro Tools moves a UF8 fader and the fader moves Pro Tools. Measures fader resolution and latency.
2. **PTSL client in C++**: connect, `GetTrackList`, colours and full names on the UF8. Decides the gRPC dependency
   (Avid's C++ SDK or generated from `PTSL.proto`).
3. **Plug-in parameters**: set an SSL Channel Strip parameter from the UC1 through each route in section 4 and
   measure latency, undo-history side effects and automation behaviour. This decides how the UC1 works.

## Sources

- [SSL: Pro Tools and SSL 360 versions for the enhanced integration][ssl-pt]
- [Resurface: Avid and future control surfaces][resurface]
- [Production Expert: HUI control surfaces with Pro Tools][pte-hui]
- PTSL SDK 2025.10 `PTSL.proto` (Avid), read 2026-12-03.
- [SSL 360 v2.1 in Pro Tools, Production Expert](https://www.production-expert.com/production-expert-1/ssl-360-v21-adds-deeper-logic-pro-and-pro-tools-integration-for-uc1-uf8-and-uf1)

[ssl-pt]: https://support.solidstatelogic.com/hc/en-gb/articles/38295880789789
[resurface]: https://resurface.audio/avid-and-future-control-surfaces/
[pte-hui]: https://www.production-expert.com/home-page/2019/3/3/using-a-hui-based-control-surface-with-pro-tools-you-must-read-this
