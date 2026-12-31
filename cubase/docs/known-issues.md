# Known issues

Bugs seen in testing and noted for later. Each entry: what happens, where, and what is known about the cause.

## Bridge

- **Open (20.11.2026): with Windows MIDI Services (MidiSrv) running, a quitting tray app never ends.** It logs
  "quit" (its own work done, ports closed) and stays with one thread inside Windows that nothing ends before a
  restart: not taskkill, not a MidiSrv restart. With MidiSrv stopped it ends at once (tested: "has ended"), so it is
  the new MIDI stack with the virtual MIDI driver (Microsoft lists teVirtualMIDI ports among those it has trouble
  with, and recommends its own loopback ports instead). Every quit did it, also after a PC restart. A stuck copy
  holds nothing else (the next copy makes its ports and works), but it keeps its program files loaded, so the
  installer stopped at "DeleteFile failed; code 5". Worked around: the installer moves files still in use aside
  (`<name>.old`, allowed for a loaded file) and installs the new ones; the tray app deletes the `.old` files once they
  are free (after the PC's next restart). Tested: two installs in a row. tray.log has the process id on each line
  and what `--quit` saw. The fix: Windows MIDI Services' own loopback ports where the service runs
  (missing-features.md).
- **Fixed (19.11.2026): installing with Cubase running left the surfaces dead.** The installer quits and restarts
  the tray app, which replaces the MIDI ports; Cubase half reconnected, and switched its scripts off 4 s after a
  project opened (the script console: "inactive (no project)" with the project open; nothing more reached the bridge).
  A Cubase restart brought them back. The installer and the uninstaller now ask for Cubase to be closed first.
- **Fixed (23.11.2026, tested at a restart): a message flashed when Windows shut down.** The tray app's window was
  message-only, which Windows does not tell about shutting down, so it took the bridge being ended for a crash and
  started it again (a notice could show). Its window is now a hidden top-level tool window; on Windows shutting down
  it logs "Windows is shutting down or signing out", stops the bridge and restarts or shows nothing.
- **Fixed, being watched (22.12.2026): Cubase-Sixty crashed several times as Windows shut down (14.12.2026).** No
  crash event in Windows' Application log; bridge.log ended before its "Stop asked for" line every time, also with
  Cubase closed and the controllers off minutes before. The likely cause: the bridge is a console program, and
  Windows ends a console program at shutdown at once, in the middle of its work, so C++'s clean-up at exit ran while
  its threads were still busy. The bridge now catches the console's shutdown / logoff / close events, stops its main
  loop and ends itself without that clean-up (PR 3). (17.12.2026 was thought to be a test of it, but the build did not have the fix.) 23.12.2026, the first sign-out with
  the fix: tray.log "the session ends: the bridge has stopped" in the same second, no crash. Both now write `logs\crash.log` and a
  dump on a crash, so if it comes back it shows where.
- **Fixed (23.11.2026, confirmed at a login): a port opened at login could refuse every send.** Right after login
  (with Windows MIDI Services running) the bridge opened "UF8 to Cubase" on its 11th-13th try, then the first SysEx
  failed ("MidiOutWinMM::sendMessage: error preparing sysex header"); the error was not caught, so the bridge ended
  and the tray app said it had restarted it (21.11.2026). Catching and retrying alone did not help: every send on
  that open failed, and the UF8 never reached Cubase; a fresh open did. Now a failed send opens the port again (at
  most every 2 s) and sends once more, and sends start only once the first open is done. Seen working at the
  23.11.2026 login: one failed send, "opened again (try 1)", "went through after opening it again", the UF8 fine.
- **Fixed (19.11.2026, confirmed at a restart): "The bridge stopped and was started again" right after logging in.**
  The tray app makes the MIDI ports at login and starts the bridge, which found a port but could not open it yet
  ("MidiOutWinMM::openPort: error creating Windows MM MIDI output port") and ended; the tray app started it again
  5 s later and it ran. Now the bridge tries a failed open again for up to 10 s before giving up.
- **Fixed (14.11.2026, wip/bridge-reconnect): the tray app holds the ports; a new bridge says hello, the scripts
  send their state again and the tray app gives it Cubase's own values. Back within a second, tested.**
  **Cubase does not reconnect reliably after a bridge restart** (14.11.2026). Bridge down about 6 s with Cubase and
  a project open: Cubase sent nothing for over 2 minutes; Reload Scripts brought back only Cubase → surfaces (the
  displays updated, faders, keys and the UF1 reached nothing); a Cubase restart fixed it. Matters for the release:
  the tray app restarts a bridge that stops. To measure first: how long Cubase takes to see the new ports, in each
  direction, with and without SSL plug-ins in the project; then whether the bridge can make Cubase look again, or
  at least tell the user (the surfaces) what to do. See cubase-limitations.md (bridge outage).

## All surfaces

- **Not ours (30.12.2026): the CubaseSixty devices inactive after a Cubase start with its audio driver unmapped.** Cubase
  16 asked about unmapped connections when the project opened (the ASIO driver had to be chosen again); the four
  scripts had loaded (Script Console: "script loaded", no errors) but were never activated, MIDI Remote Manager showed
  them inactive, and the surfaces stayed on "No Project". The bridge and its ports were fine (Cubase's own MIDI reached
  it). A Cubase restart fixed it. In the guide's "When something is wrong". Idea: the bridge could see from Cubase's
  window title ("Cubase Pro Project - <name>") that a project is open while the scripts say none, and say so.
- **Fixed (23.12.2026, tested): with Cubase 16 the UF1 and UC1 said "No Project" with a project open.** Cubase 16's
  program is "Cubase 16.exe" (Cubase 15: "Cubase15.exe"); the bridge's check for a running Cubase (Cubase.exe or
  Cubase<digits>.exe) did not find it, so 0.4 s after a project opened it took Cubase for gone ("no project (Cubase is
  not running)") and blanked the surfaces; the UF8 came back with Cubase's next values, the UF1 and UC1 did not, and on
  the Hub the UF8 said "Waiting for Cubase". The bridge's checks, the installer's and dev-restart.ps1 now allow a space
  before the version. Tested: a project open, closed to the Hub, Cubase quit; Settings > Setup finds Cubase 16_64.
- **Open (6.12.2026, installed 0.1.0, not reproduced): Cubase switched the CubaseSixty scripts off mid-session.**
  All surfaces lit but dead both ways: a track clicked in Cubase reached nothing, UF1 keys reached the bridge
  (bridge.log: "last activity: UF1 key") but changed nothing in Cubase. MIDI Remote Manager: the four devices listed,
  not active. The bridge and tray app ran all along (no restart, no port lost, no "no project": the scripts' 7C 00
  never came). Last thing Cubase sent: a track change at 15:08:57; the surfaces slept 15:01-15:08 and 15:18-15:25
  (Sleep when idle, which only dims them), and Geir found them dead after the 15:25 wake. Meanwhile he was editing
  the Chord Track (moving and changing chord events), perhaps switching workspace. A Cubase restart fixed it. Not
  reproduced afterwards (selecting the Chord Track, moving / changing chords). scripts.log was empty (the Settings
  page's Script log is off by default), and the Script Console was not looked at before the restart.
  Next time, before restarting: copy the MIDI Remote Script Console and note what was done last.
  Since (on wip-cubase-alive, to test): each script sends "alive" (SysEx 7F 04) every 2 s; the bridge
  (CubaseAlive.cpp) logs "Cubase: the scripts stopped answering" after 20 s without, the tray app shows a notice and
  the surfaces say "Cubase busy" (bridge-midi-protocol.md, Alive). That gives the time it happens; the cause is
  still open. Tested 23.12.2026: switching only the Helper off gives the warning and switching it on clears it;
  all four off is "No Project" (Cubase tells the scripts); a 3-minute mixdown export paused all four scripts and
  warned after 20 s, cleared by itself at the end (hence "busy", not "restart"; detecting the export was left for later).
- **Fixed (16.11.2026): wrong track numbers in a project with disabled tracks.** A
  disabled track has no mixer channel but keeps its track index; the MixConsole numbers by that index and the SSL
  plug-ins announce it ("Vio S 2": 22). The UF1 and UF8 counted mixer channels (13), showed that, and asked SSL's
  connection for the plug-in on track 13: the UF1's EQ graph was another track's. Now they show and use the track index
  (the UF1 script sends it; see bridge-midi-protocol.md, Track numbers), as the UC1 always did.
  The script's channel tree (the VST Mixer's children) ended early (at index 46; the last group and the FX channels
  missing): the mixer reports as many children as there are channels but hands them out by track index, so with
  disabled tracks the holes repeat other channels and the last channels are past the count. The scripts now ask on
  until the list is empty (`mixerChildIds`): the track numbers, track stepping, the UF1's METER search and the UC1's
  bus comp search. (Should a list still end early, the bridge counts on from its end.)

## UF8

- **Fixed (26.12.2026): a strip's meter stayed up with the transport stopped, also on the next bank.** While the UF8
  is frozen for a bank jump (view switches, far selection jumps), the bridge dropped the meter messages; Cubase sends a
  meter only when it changes, so a fall to zero that came during a jump was never sent again (and the next track on
  that strip was at zero too, so nothing changed). The latest values are now kept during a freeze and drawn when it
  ends.
- **Limits in large projects** (19.11.2026, by design; not tested that far). The scripts' hidden channel lists hold
  the first 256 visible MixConsole channels (Helper, UF8, UF1: CHANNELS), 256 per filtered track view (VIEW_MAX) and
  128 recordable tracks (REC_CHANNELS). Past them: banking (Cubase's own bank zone) and track stepping (Direct Access,
  mixerChildIds) still work; follow selection, the track numbers and finding the selected track do not; the ARMED view
  misses armed tracks past the 128th recordable one. Kept small because Cubase re-checks every hidden list on each
  selection change (about 0.9 s of stall at 1,280 channels, banking.md). To raise: read in windows, as the track views
  are (16-channel windows), and measure the selection stall. Our sizes, not Cubase's: see missing-features.md, Not
  supported yet, for the plan.
- **Fixed (16.11.2026): the track numbers and plug-in names were blank after the same project was closed and opened
  again.** The bridge forgets the numbers when a project closes; the Helper sent them again only when a channel's name
  changed, which none does when the same project comes back. It now sends them at every activation (and 3 s later).
- **Not ours (15.11.2026): another controller's MIDI Remote scripts moved the selection when a project opened.** The
  selected track jumped twice a few seconds after the project opened (Vocals Main → the track before it → Audio FX, the
  last audio track), with every surface following. Traced to the zone moves at a project's start, before Cubase has a
  selected mixer channel; with the four CubaseSixty scripts off it still happened, with Geir's Arturia keyboard scripts
  off it did not. Left to the user (the guide's "When something is wrong" says so); a put-back in the Helper worked but
  was dropped as undoing someone else's change.
- **Fixed (15.11.2026): the view at start ALL was not applied.** Cubase opens the UF8 on the page it was last on (INSTR),
  and the bridge sent the start view only when it was not ALL. It is now always sent.

- **Fixed (15.11.2026, on `cubase`): the faders are placed by dB on the printed scale (see control-feel.md, Faders).**
  **The faders did not match the UF8's printed dB scale** (seen 15.11.2026, in every view; there from the start). The
  bridge drives the motors with Cubase's own fader position (pitch bend), which follows Cubase's fader curve: -14 dB
  in Cubase sits near the UF8's "30" mark (Geir: "it looks like the values should be doubled"; -3.85 dB sat near "5",
  -27 dB near "45"). Rea-Sixty places them by dB (REAPER's slider law plus a calibration table
  measured against the UF8's scale, `pbToLinearVolume` / `linearVolumeToPb` in extension/src/main.cpp). To do: learn
  Cubase's curve (14-bit position and its dB text, as the send level curve), place the motor by dB with Rea-Sixty's
  mapping, and turn the hand's position back the same way.

## UF1

- **Fixed (31.12.2026, tested): leftovers around "Waiting for Cubase" when the PC and the controllers were just
  started.** The UF8 showed the soft key labels and "dB" (its start wrote only the names, and its own idle text was
  taken for a track back on an empty strip); the UF1 showed BYPASS and "READY" when it was opened twice (it did not
  answer the first wake; its own "Waiting" in the cache was taken for Cubase's). Both now enter the no-project state on
  every connect. "for Cubase" then did not show on the UF1, though it was sent last: **bar style 04 (off) at 0x000d
  hides the value line's text (0x000e) as well as the bar.** With an idle text the style is now 02 (fill) at 0.
- **Fixed, being watched (27.12.2026): Cubase's play cursor jumped back a few seconds when the UF1 dropped off USB.**
  During playback the UF1 and UC1 vanished together (Windows: their hub, VID_0424 PID_2422, "surprise removed", 6
  devices) and came back 5 s later; the bridge's last input from the UF1 was an encoder event, and the cursor jumped
  back as a jog step does. The UF1's and UC1's input is now dropped while the link is failing and for 2 s after a
  connect, and logged ("UF1 input dropped"). The hub itself is the cause of the drop: power or cable Tested by pulling the hub's
  cable during playback: as the link failed the UF1 sent five PLAY button events within 0.1 s (kind 4, id 0x3D), all
  dropped; playback went on, the three controllers came back by themselves.
- **Fixed (26.12.2026, tested): "Waiting" at start showed the full channel view around it.** A bridge started with
  Cubase closed (after an install, or at login before Cubase) wrote only the name, so BYPASS, the model (CUBASE), the
  marker soft keys, JOG and FINE stayed. The start-up and idle texts now put the UF1 in its no-project state.
- **Fixed (23.12.2026, tested): with no project, parts of the last view stayed.** In METER the meter screen stayed
  under the No Project texts (also when Cubase quit), with soft key 1's field white and BYPASS on the small display;
  in PLUGIN the cells and the EQ curve, in SENDS the four sends; an open preset browser stayed open. Now the UF1 shows
  the channel view with its fields blank (the cells empty, the EQ line flat, the browser closed) and goes back to the
  view when a project opens. Also: the UC1's readout lines ("Window / not this track") blank, and the UF8's strips
  get "No Project" back after the CHANNEL encoder's job list. (The UC1's white colour field with no project is how it
  has always been: colour 0; left as it is.)
- **Fixed (22.11.2026): with no markers, First Marker and Last Marker were swapped.** With no marker, Locate Next
  Marker goes to the project end and Locate Previous Marker to the start, so First landed on the end and Last on the
  start. Cubase tells scripts nothing about markers (the transport's marker buttons read the same with and without:
  probed), but the position does: the bridge visits the far end first and notes its position (the time display's
  text); if the marker jump lands there, there was no marker, and it takes the near end. The cursor stops at the far
  end for a moment (about half a second in all; Geir: fine). Tested with and without markers, also on the first
  press after a restart (no position seen yet: the near end is visited first).
- **Fixed (21.11.2026): the UF1's fader did not match its printed dB scale.** A track at +6.02 dB (Cubase's top) put
  it on the "+12" mark while the UF8 showed +6: the UF1 still put Cubase's fader position straight onto the motor (the
  UF8 has placed by dB since 15.11). Now the same way as the UF8: Cubase's position -> dB -> the UF1's position for
  that dB, and the hand back, with the marks measured on the hardware (`kUf1Marks`, about 1 dB higher on the travel
  than the UF8's scaled). FLIP and Strip Mode stay linear. Tested both ways. (Neither surface goes past +6.02 dB:
  that is Cubase's top.)
- **V-pots not smooth: fixed on wip/uf1-vpot-test (10.11.2026), to be merged after the test checklist.** Cause: a
  MIDI Remote value binding on a send level makes Cubase pause ~0.8 s at a time while the level keeps changing (it
  answered about 1 step in 20); the scripts' own work was not it. The UF1's send V-pots now write and read the send
  slot's level through Direct Access (see cubase-limitations.md). The UF8's send views (faders and V-pots) the same way
  (12.11.2026), the bridge drawing the V-pot's ring and text itself. Left, taken as Cubase limits: on fast turns of
  a send the MixConsole trails (Cubase stalls while a send level changes quickly; see control-feel.md), and the dB
  text can correct itself by a digit when a turn ends (the bridge's estimate; it gets closer with use,
  cubase\level-curve.txt).
- **V-pots and some encoders no longer feel smooth** (noticed 9.11.2026). They were smooth on 6.11.2026 (a03b82a,
  SENDS view); the send lag noted since as a Cubase issue is probably the same regression. To find by halving the
  commits since a03b82a. Suspect: the UF1 script reading Cubase's channel EQ (40 parameters) seven times a second on
  every track and view since cf8f7a2 (7.11.2026).
- **Send levels lag** (UF8 send views, UF1 send V-pots). Moving a send with a fader or V-pot follows a little behind;
  volume and pan do not. The same on the UF1, so it is how Cubase handles send levels from MIDI Remote scripts, not
  the views. To look into: whether Direct Access on the send parameters is quicker.
- **Track change may lag a little** (since the CHANNEL encoder push / SHIFT + turn, 7.11.2026). Stepping the track
  with the UF1's CHANNEL encoder felt slower; sixteen insert viewers were replaced by one, which helped, but it is not
  sure it is as quick as before. To check against `cubase` without the change; suspects: the PLUGIN scan's extra slot
  reads, the insert viewer. Still slow (9.11.2026). Measured since: Cubase reports a new selection 0.7-0.9 s after
  the step (bridge.log), so the UF1's name and values follow that late. May be the same regression as the V-pots
  (above): to look at together. See [Banking and track stepping](banking.md).
  10.11.2026: much better after unticking **In 'All MIDI Inputs'** for the Cubase-Sixty ports (it had been on for
  all of them): new track reported 20-300 ms after a step, mostly, instead of 600-800 ms. A Mackie Control test
  showed Cubase selects within 1-20 ms; what lags is Cubase being busy after each selection change (the scripts'
  per-track work among it). Watch whether it stays quick.

## UC1

- **Fixed (25.12.2026): the surfaces did not stay asleep.** Sleep when idle (10 min) woke them or reset the countdown
  every few minutes with nobody there; bridge.log: "last activity: UC1 knob". Logged: the channel strip's HMF GAIN
  knob (0x04) gave a lone -1 now and then (an encoder that twitches). After a minute without input, or while asleep, a
  lone single step on a UC1 knob is now dropped (it neither wakes the surfaces nor reaches Cubase) and logged; a
  second step within a second counts as a hand.
