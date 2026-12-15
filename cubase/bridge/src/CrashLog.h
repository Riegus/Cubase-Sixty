#pragma once
// When the bridge or the tray app crashes (an access violation and the like), a line in logs\crash.log says which
// program, when, the exception and the module + offset it happened in, and logs\<program>-crash.dmp holds a small
// minidump to look at in Visual Studio / WinDbg (15.12.2026: "Cubase-Sixty crashed when I turned the computer
// off", and nothing in the logs said where). Windows only; elsewhere nothing happens.
#include <filesystem>

namespace cs {
// Call once, early. program: a short name for the line and the dump file ("bridge", "tray").
void crashLogInit(const std::filesystem::path& logsDir, const wchar_t* program);
}
