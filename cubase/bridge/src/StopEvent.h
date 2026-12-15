#pragma once
// The bridge stops when another program sets this named event (the tray app does, on Quit and Restart bridge):
// it blanks the surfaces and closes them first, which killing the process cannot do.
namespace cs {
constexpr const wchar_t* kStopEventName = L"Local\\CubaseSixtyBridgeStop";
void stopEventInit();
bool stopRequested();
// The console's own events (Ctrl+C, its window closed, the session ending): stop() is called, and for the last
// three Windows is held off for up to 4.5 s so the main loop can blank the surfaces and end the process itself
// (else Windows ends it with ExitProcess at once, in the middle of whatever it was doing).
void stopOnConsoleEvents(void (*stop)());
}
