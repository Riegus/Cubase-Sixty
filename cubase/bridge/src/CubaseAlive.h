#pragma once
//
// Is Cubase still running the scripts? Each script sends SysEx 7F 04 <source> every 2 s from its idle callback
// (bridge-midi-protocol.md, "Alive"). Cubase can switch the scripts off without their deactivate callback reaching
// the bridge (6.12.2026: the four devices inactive in the MIDI Remote Manager mid-session, no 7C 00, the surfaces lit
// and dead both ways until Cubase was restarted). Without this the bridge could not tell, and bridge.log could not
// say when it happened.
//
#include <cstddef>
#include <functional>
#include <string>

namespace cs::alive {

// Every message from a script's port, before anything else looks at it. source: 1 UF8, 2 UF1, 3 UC1, 4 Helper (as
// the script log). True: it was the alive message (drop it). Also notes 7C 00 (a script deactivated: Cubase closed
// the project, so none is expected to send any more) and 7C 01 (activated).
bool sysex(int source, const unsigned char* m, size_t len);

// From the main loop, about once a second. cubaseRunning: Cubase's process runs; projectOpen: the bridge has not
// seen "no project" (23.12.2026: the Helper says nothing when it is switched off, so after the others' 7C 00 its
// last alive messages counted it active again, and its silence 20 s later was taken for a dead Cubase while the
// surfaces showed No Project). changed(lost, who, silentMs) is called when the state turns: lost = a script that was
// sending has been silent for 20 s while active, with Cubase running and a project open (who: "UF8, UF1", silentMs:
// since the last one heard of those); back = all are sending again, or Cubase closed the project or quit (no message
// is expected then).
void tick(bool cubaseRunning, bool projectOpen,
          const std::function<void(bool lost, const std::string& who, long long silentMs)>& changed);

bool lost();

} // namespace cs::alive
