# Test checklist

What to check before a branch is merged into `cubase`. Each branch says which sections it touches; those are checked
in full, the rest with the quick line at the top of each section. Started 10.11.2026, after a change to the UF1's send
V-pots broke the DAW view's left display line without anyone noticing until testing.

A branch that changes how a button, knob or fader behaves also updates [control-feel.md](control-feel.md) (and
[banking.md](banking.md) for banking / track stepping) before it is merged.

Setup: Breaking Free-02, bridge from the tray app, a track with several sends and an SSL plug-in, a track with only
Cubase's own strip. Bridge log and script log on.

## Start and connection

Quick: Cubase starts, all surfaces show the project.

- Script console: no errors after a Cubase start (Reload Scripts can show "DukValue is uninitialized" from Cubase).
- scripts.log: each script's "script loaded"; the UF1's "loaded to the end".
- Close the project (Hub): "No Project" on the surfaces, the UF8 and UF1 faders at 0 dB; reopen: everything back,
  faders on the tracks' levels. Quit from the tray: faders at 0 dB.
- The idle texts: the Hub "No Project" (UF8 strips 1-2, UF1, UC1); Cubase quit "Waiting for Cubase" (within 2 s);
  Cubase ended in Task Manager with a project open: blanked, "Waiting for Cubase"; tray Quit "Bridge off" / "Off".
- Restart the bridge from the tray (or dev-restart -BridgeOnly -Tray): within a second every display as before (UF8
  names, levels, LEDs, faders; UF1 name, time; UC1), the surfaces work in Cubase without Reload Scripts; scripts.log
  "a new bridge: N messages sent again" from each script.
- A project open with no track selected (after opening it from the Hub, and after a bridge restart + Reload
  Scripts): the UF1's small display blank, not "No Proj." / "Waiting".
- Alive (CubaseAlive.cpp): with a project open, switch the four CubaseSixty devices off in the MIDI Remote Manager.
  Either Cubase tells the scripts (bridge.log "Cubase: no project", the surfaces "No Project": note that, it is not
  what happened on 6.12.2026; 23.12.2026 it did, and the Helper's silence was then taken for a dead Cubase: fixed, no
  warning while there is no project) or it does not: then within ~22 s bridge.log "Cubase: the scripts stopped answering
  (UF8, UF1, UC1, Helper …)", the tray notice, "Cubase busy" on the UF8 (strips 1-3), UF1 and UC1 (or switch only the Helper off: Cubase
  does not tell it). Switch them on
  again: "Cubase: the scripts answer again" (or "project open") and the names back. No warning for: closing the
  project, quitting Cubase, Studio Setup and other dialogs left open for a minute, Cubase
  minimised or in the background (if one shows, note how long Cubase was busy). A mixdown export longer than 20 s does warn ("Cubase busy"),
  and clears by itself when it ends.

## UF8

Quick: banking, SEL, a fader, a V-pot.

- Bank left / right, Page left / right; banking ends at the first / last track.
- Follow selection: select a track in Cubase off the strips; the UF8 banks to it.
- A project opens: the UF8 goes from "No Project" straight to the selected track's bank (no other view or bank seen
  passing), SEL lit; with no track selected, the first bank after about 4 s, and a SEL press right after is quick.
- Faders: volume, touch; FLIP; send views (the route keys; each strip's value line "S1 <destination>" with the pan, "S1 -" without that send, "Pan" again after leaving; it follows banking and a send added); SSL Strip Mode (PLUGIN).
- V-pots: pan; push (centres the pan; Settings > Behaviour > UF8 V-pot push = editor: the channel editor); the top soft keys (SSL soft keys, Q1 / Q2, pages); Nav Mode (NAV held 0.7 s; V-POT / 1 = markers 1-8 / 9-15, each jumping to its marker, cycle markers 1-9 with Q1), NAV tap.
- SOLO / CUT / SEL with LEDs; REC / AUTO selection modes. SEL on the selected track (NORM): its first SSL channel
  strip's window opens / closes (no SSL strip: the channel editor; setting = editor: always the editor); the first press on another track only selects.
- PAN (V-pots back on pan from a soft-key parameter, the V-pot send view, FLIP; lit on pan); FINE (held and
  latched: pan, a focused parameter, a send level move a quarter as far); 360 opens the Settings page.
- CHANNEL encoder: each mode (hold its push and turn); zoom pad. FOCUS: the encoder on the value under the
  mouse pointer (a plug-in knob, a MixConsole fader); FOCUS lit; about as fast as a V-pot on pan; FINE a quarter.
- Faders on the printed scale: a track at 0 dB on "0", at -10 dB on "10"; a fader set on a mark gives that level in
  Cubase; the same in a fader send view (the dB value following the hand all the way down).
- Track views: Q3 opens the picker (current lit, empty views dark, Q3 lit off ALL); each view shows only its kind,
  with banking, follow selection (another kind leaves the bank), project track numbers and SSL plug-in names; the
  route (FLIP, a send view, Strip Mode) kept across a switch; switching lands on the selected track in one move.
- ARMED: only the armed tracks, eight at a time (BANK / PAGE through them, follows the selection to its eight);
  arming / disarming rearranges it; blank strips dark and dead to the hand; leaving and coming back right; arming a
  VCA brings its linked tracks; nothing armed: ARMED dark in the picker.
- REC: armable dim red, armed bright red, groups / FX / outputs dark, on every bank; VCAs armable.
- Settings > UF8 track views: the view at start (a view; "the last view used" across a Cubase restart); a view
  switched off is dark in the picker and does nothing.

## UF1

Quick: each view once, a V-pot in each, the CHANNEL encoder.

- Top: track name, number and colour; the small display's value line (pan at rest).
- Fader with touch; SOLO / CUT / SEL; pan knob (value line "Pan ...").
- **DAW view**: V-pots = sends 1-4 (5-8 key: 5-8). While turning, the left display shows "S1 <destination> -6.02dB" ("S1 -" for an empty slot) and the bar; SENDS cells: no "1" for an empty slot.
  Smooth on fast turns; after stopping, the value matches the MixConsole. Push = send on / off.
- **SENDS view**: the four cells show the send names and levels at all times; they follow a turn, a mouse change in
  the MixConsole, a track change, 5-8.
- **PLUGIN view, SSL plug-in**: its pages on the V-pots and display soft keys, ◀ ▶, the EQ curve.
- **PLUGIN view, no SSL plug-in**: Quick Controls on the V-pots; their names and values in the cells; "QC1 ..." on
  the left display while turning.
- **METER view** (with an SSL Meter plug-in): soft key 1 steps Overview, Analogue, RTA (and Loudness with a Meter
  Pro); each draws and moves with the audio; RESET clears the holds; the key's label names the screen. V-pot 1
  picks the instance; V-pots 2-4 change the Meter's settings (labels and values above them, the plug-in window
  follows), ◄ ► page; FINE lit and finer; PLAY on Loudness; PRESETS lists the Meter's presets and loads one;
  Digital Type / VU-PPM / RTA scale changed in the plug-in show on the UF1. A Meter in the Control Room (Monitor 1):
  drawn, its settings on the V-pots (over SSL's protocol), the plug-in's window and the UF1's screens follow; PLAY and
  PRESETS work; a change in the plug-in's window shows on the UF1. Loudness: the readouts as the plug-in's (True Peak
  Max holds, "---" after RESET), the time labels under the history as the plug-in's; PPM readouts not below 0.0.
- UF8 colour bars name the SSL plug-in on each track (CS 2 / 4K E / Link / BC 2; a plug-in added or removed shows
  within a second or two; empty strips plain); the selected track's strip has the number box dimmed, as the UF1, and
  it moves with the selection.
- A project with disabled tracks (they have no channel but keep their number): the UF8's, UF1's and UC1's track
  numbers are the MixConsole's, to the last channel, from the project's start without selecting; the UF1's EQ graph
  is the selected track's plug-in's; the UF8's plug-in names are right.
- UF8 track numbers (top left of each strip): the MixConsole's numbers, the same as the UF1 shows for the selected
  track, also with hidden tracks between; they follow banking and follow-selection; blank on empty strips and with no
  project; back after a bridge restart, a UF8 reconnect, and the same project closed and opened again (also in
  another view).
- UF1 METER: a V-pot push does nothing (no send of the selected track switches); in the presets browser V-pot 4's
  push still loads.
- UF1 soft keys in DAW / SENDS: labelled First / Prev / Next / Last Marker and do that (First: the earliest marker,
  also when it is not marker 1); Settings > UF1 soft keys = the list: the chosen commands and labels, changed at once; = the
  Mapping Assistant: USER 1-4, assignable in Cubase; in PLUGIN / METER / with MODE held the keys do what they did.
- UF1: the pan knob's push centres the pan (also on MASTER, and with FLIP); ◀ ▶ left of CYCLE go to the previous /
  next marker (with SHIFT the automation printed under them: ◀ OFF = Cross-Over, ▶ READ, CYCLE = WRT).
- CHANNEL encoder steps tracks (MixConsole mode skips folders and hidden tracks); push opens / closes the plug-in
  window; SHIFT + turn steps the plug-ins.
- BYPASS: bypasses all inserts and restores them; an insert bypassed beforehand stays bypassed (Settings >
  Behaviour > UF1 BYPASS key = all: it is switched on too); LED dim / bright
  / off (no inserts).
- ARROW, BANK (with and without a UF8), jog modes, SCRUB, SHUTTLE, 360°, NAV cross, transport keys with LEDs.

## UC1

Quick: select a track with an SSL strip, turn a knob; the bus comp.

- SSL channel strip: knobs and keys, rings and LEDs, gain reduction meters.
- Cubase's own strip: the knobs that map, module loading, DYN IN.
- Bus Comp section, its encoder; magnifier / 360 / secondary encoder push (as set on the Settings page).
- 7-segment track number; favourites (CS Fav / BC Fav).

## Settings page and tray

Quick: the page opens from the tray; one setting changed shows at once.

- Each section opens; a change is written to settings.txt and logged once. Search ("/"): matching settings from
  all sections, words marked; a choice changed from the results is saved; Escape clears.
  Behaviour: the UF8 / UF1 / UC1 buttons show those surfaces' settings (several at once, kept after a reload);
  the ones for all surfaces always.
- Tray icon colours; menu items; Start with Windows.

## Installer and user guide

Quick: the installer builds and installs over the previous version; the tray's User guide item opens the guide.

- `build-installer.ps1` builds; the licence page shows Cubase-Sixty's licence; publisher "Geir Sveen".
- Install with Cubase-Sixty running (it is stopped and started again); Settings > About shows the version.
- The USB driver task is ticked only when needed; tray menu USB driver > Install / Remove.
- Uninstall: the program and scripts are gone; it asks about settings and favourites.
- A change to a control: user-guide.md updated, `make-user-guide.py` run, both committed.
- The guide's search ("/"): sections listed, words marked, Enter / Shift+Enter step through, Escape clears.
