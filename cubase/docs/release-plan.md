# Release plan (first public beta)

**Released 26.11.2026:** Cubase-Sixty 0.1.0 (beta), a GitHub pre-release with tag `cubase-v0.1.0` (Rea-Sixty's
old tags v0.1.0 to v0.8.1 came over with the fork, so Cubase-Sixty's tags have the `cubase-` prefix). What comes
next is in [Missing features](missing-features.md).

What has to happen before Cubase-Sixty can go out as a beta, in this order. Features still missing are in
[Missing features](missing-features.md); they do not hold the beta back.

## 1. Closing and opening projects (done 8.11.2026)

- Find out what each surface shows when a project closes and another opens (a test on the hardware first).
- On close: every surface to a clean "no project" state (names, faders, meters, LEDs, the UF1 / UC1 screens).
- On open: everything picked up again (UF8 follow, UF1 PLUGIN, UC1 strip and bus comp, favourites, settings).
- Found (8.11.2026): on close each script's driver is deactivated (mOnDeactivate), on open activated again with the
  page; there is no project callback. After reopening, the UF8 did not bank to the selected track.
- Done: the scripts send SysEx 7C 00 / 01 on deactivate / activate. On close the bridge blanks each surface (UF8:
  strips empty, faders down, its own keys dark; UF1: only "No Proj.", the big display's fields blank; UC1: "No
  Project", bus comp row empty, rings and LEDs off). On open each surface puts back what Cubase does not send again
  (it sends only what changed), and the UF8's start-up follow runs again. 13.11.2026: the surfaces say "No
  Project" (the Hub), "Waiting for Cubase" (Cubase not running: the bridge looks for the Cubase process every
  2 s; a Cubase that ended with a project open is blanked as if it had closed it) or "Bridge off"; the faders go
  to 0 dB.

## 2. Different setups of the surfaces (done 9.11.2026)

- Always create every surface's MIDI ports, so all scripts load whatever is connected (a script loads only when its ports are there).
- Hot-plug: a surface connected or disconnected while Cubase runs comes and goes without a restart.
- Done (9.11.2026): the bridge makes all ports at start; a missing surface is looked for every 2 s, an unplugged
  one let go of and picked up again with the last state Cubase sent (the UF8's foot switches ignored for 4 s after
  each connect: an empty jack reports "pressed" and started the transport).
- ~~Move the jobs that serve every surface into the Helper script~~: not needed. With every surface's ports always
  made, every script is loaded in every setup, so the UF1 script's track stepping and the UC1 script's favourites
  serve the other surfaces whether or not the UF1 / UC1 is connected (the bridge no longer asks for the UF1 device
  before the UF8 / UC1 step tracks through it).
- Check each combination: UF8 alone, UF1 alone, UC1 alone, each pair, all three (fallbacks such as the UF1's BANK
  without a UF8). Done 9.11.2026: all work. Found on the way: single track steps stopped on folders (now stepped past
  and remembered); the UF1's BANK without a UF8 now banks the UF8 script's strips and selects on them (see
  [Banking and track stepping](banking.md)).
- Later: two UF8s (16 strips).

## 3. The bridge as a background app (done 9.11.2026)

- Starts by itself at login (before Cubase), no console window.
- Tray icon: status (which surfaces, Cubase connected), open the logs, restart, quit.
- Restarts itself if it crashes.
- Not a Windows service: services run in their own session, where the MIDI ports (WinMM), closing SSL 360 Core and the
  SSL plug-ins' connection would not work reliably.
- Done: `CubaseSixty.exe` runs the bridge without a console, restarts it if it stops (five
  times a minute at most), tray icon green / yellow / red with each surface's and Cubase's state from bridge.log,
  Restart bridge, Open logs folder, Start with Windows, Quit. Status lines in bridge.log without --trace ("Cubase
  connected", "Cubase: project open / no project"). A restarted bridge makes new ports, and Cubase
  connects to them again by itself after a little while (seen 9.11.2026; it had been assumed Cubase needed a
  restart). Quit / Restart ask the bridge to stop, so it blanks the surfaces first. The installer (step 5) sets
  Start with Windows. The surfaces say "Waiting for Cubase" until Cubase has sent anything; the tray app warns if
  Cubase has not come back 20 s after a restart.

## 4. Settings

- A Settings page opened from the tray icon (a local web page the bridge serves, shown in the browser), reading and
  writing `settings.txt` and `favourites.txt`; changes apply without a restart.
- Everything on the [settings wishlist](settings-wishlist.md): logging, the UC1 options, favourites (slots, sets, copy
  / own settings), track stepping, the secondary encoder's job, key assignments.
- Done so far (9.11.2026): the page itself (served by the bridge on 127.0.0.1 from port 23660, token and Host
  checked; saved on change, a change redraws what shows it), opened by a click on the tray icon or its Settings item;
  settings.txt written from one list of settings (Settings.cpp, defs()). On it: Devices (status, key / LED and
  display brightness, sleep when idle), Behaviour (track stepping, touch selects the track, the UF1's view at start,
  the UC1 secondary encoder at start, the UC1 knob step), UC1 keys (magnifier, 360, encoder push), Display (long
  track names, the UC1's 7-segment zeros), Favourites (eight per domain), Logging (script log), About.
- 12.11.2026: UC1 on Cubase's strip (loading the gate / compressor, DYN IN's compressor, the Bus Comp section's
  start).
- Left (the [settings wishlist](settings-wishlist.md)): F.ATT as a fast-attack switch, ROUTING order 10, favourite sets / copy
  settings, the Rea-Sixty candidates (soft-key bank at start, Identify, Sleep now, a second UF8, metering).

## 5. Installer and documentation

- An installer: the built bridge (with `libusb-1.0.dll`), the scripts into Cubase's MIDI Remote folder, the default
  settings, autostart, an uninstaller; a check for loopMIDI (its driver makes the ports) with a pointer to it.
- Release defaults: the script log off, a version number shown at start.
- 12.11.2026, started (wip/installer): an Inno Setup installer (`cubase\installer`, per user, no administrator
  rights; see its README), `cubase\VERSION`, `CubaseSixty.exe --quit`. Decided: Inno Setup; the WinUSB driver install
  built in (ported from Rea-Sixty: an optional installer step and a tray menu item). Then (12.11.2026): the driver step (installer
  task and the tray app's USB driver sub menu; tested), the release defaults (the script log off unless switched on,
  the version in the bridge's log and on the Settings page's About), the [user guide](user-guide.md) (first
  version). 13.11.2026: the guide rewritten to explain how to work with each surface (to be read against the
  hardware), and an HTML version in the Settings page's design (`cubase\tools\make-user-guide.py` makes
  `docs\user-guide.html` from the Markdown; installed, and opened from the tray menu's User guide item and the
  Start menu). READMEs and missing-features.md brought up to date first (value line 2 s, favourites 0.8 s).
- 13.11.2026: Geir tests the installed build for a few days before the first release. Left before releasing: the
  guide read against the hardware, the uninstaller tried, the FOCUS test log line made debug-only, a GitHub
  release with CubaseSixty-Setup-0.1.0.exe.
- 15.11.2026: the UF8 track views are done (track-views.md) and held the release back until then. Also left: Geir
  retests the UF1's EQ graph (PLUGIN view: an SSL channel strip's curve, flat with its EQ out; Cubase's own channel EQ
  on a track without one).
- 16.11.2026: the FOCUS test log lines are debug-only (the script's with DEBUG, the bridge's with --trace). Left: the
  guide read against the hardware, the uninstaller and the tray's Quit tried, the GitHub release.
- 19.11.2026: the installer and uninstaller ask for Cubase to be closed first (tested); a MIDI port not ready at
  login is tried again (confirmed at a restart: "The bridge stopped and was started again" no longer shows). The
  installer built from `cubase` (app icon, Nav Mode 1-15) installed and tested: all three surfaces work. Left: the guide
  read against the hardware, the tray's Quit and the uninstaller tried, the GitHub release.
- 19.11.2026: setup made easier (tested): Cubase's two settings made by the installer or Settings > Setup after
  asking (a copy of Cubase's preferences kept), the C++ runtime beside the program, loopMIDI's page offered when the
  driver is missing, a Setup check and a reminder. Nuendo not supported yet; a Mac version and Windows MIDI Services'
  ports (no loopMIDI on Windows 11) planned after the release (missing-features.md).
- 20.11.2026: going back to SSL 360 and returning in one step each (tray: SSL controllers), tested both ways: the
  USB driver, Cubase's Mackie Control device (SSL V-MIDI Port 1 / Cubase-Sixty's MCU ports, after asking), Start with
  Windows, SSL 360 started / closed. The tray app says once why it cannot make its ports, ends a leftover bridge,
  logs and time-limits its quitting (tray.log); the installer closes Cubase-Sixty itself (Windows' own closing step
  off). Send destinations named on the UF8 and the UF1.
- 16.11.2026: the UF1's EQ graph retested (Geir). It showed another track's curve in a project with disabled tracks
  (wrong track numbers; fixed, see known-issues.md, All surfaces); right after the fix, METER too. `dev-restart.ps1 -Hub`
  starts Cubase without a project.
- A user guide: what each key does on each surface, the setup steps that stay manual (the Mackie Control device for
  scrubbing, SSL 360 not running), with links to the known issues and the Cubase limitations.
- 26.11.2026: the guide read against the hardware (UF8, UF1, UC1, then the rest; fixes on the way: send names, the
  FLIP gestures, the UF1's fader scale and marker ends, the UC1's Cubase compressor meter, notch and polarity, the
  favourites on the UF8's strips). The tray's Quit and the installer handle a copy stuck by Windows MIDI Services
  (held files moved aside); the uninstaller does too, and removes them at the next sign-in (tested with a restart).
  The release installer built from `cubase`, installed, uninstalled (with Cubase open it asks first) and installed
  again; the GitHub pre-release published.

## 0.1.1 (planned)

- In `cubase` (23.12.2026): the shutdown crash fix (PR 3; first sign-out through it fine), the alive messages ("Cubase
  busy" when Cubase stops running the scripts), Cubase 16 ("Cubase 16.exe"), No Project blanking every view (the
  UF1's METER, PLUGIN, SENDS and preset browser, the UC1's readouts, the UF8's lists), Sleep when idle
  not woken by a UC1 knob that twitches, UF8 meters no longer stuck after a bank jump, "Waiting for Cubase" at start with
  nothing left around it (UF8, UF1), no stray input (PLAY) from a UF1 or UC1 dropping off USB.
- Still to do: an SSL plug-in added to the selected track is not picked up until another track is selected (to measure
  with the script log on).
- Waits for Tobias Erichsen's answer (asked 23.12.2026): his virtualMIDI SDK page asks for clearance before software
  using it is distributed, which Cubase-Sixty does (teVirtualMIDI64.dll, the driver from loopMIDI or SSL 360). Windows
  MIDI Services' own loopback ports would end that, but Windows has them only from a 2027 update (25H2 and later).
