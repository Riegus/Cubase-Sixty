// Cubase-Sixty tray app (Windows): runs the bridge in the background and keeps it running.
//
//   - Starts the bridge (cubase_sixty_bridge.exe, next to this program) without a console window, and starts it
//     again if it stops on its own (up to five times a minute; then it waits for "Restart bridge").
//   - A tray icon: green = the bridge runs and Cubase has a project open, yellow = the bridge runs but Cubase is not
//     there (yet) or shows the Hub, red = the bridge is not running. The menu shows each surface's and Cubase's
//     state (read from cubase\logs\bridge.log), and has Settings (the bridge's Settings page in the browser; also a
//     click on the icon), Restart bridge, Open logs folder, Start with Windows, Quit.
//   - Start with Windows: the usual per-user Run entry (HKCU\Software\Microsoft\Windows\CurrentVersion\Run).
//   - USB driver (a sub menu, when the driver scripts are installed beside the program in driver\): installs or removes
//     the WinUSB driver binding the bridge needs to open the controllers (Rea-Sixty's scripts, run elevated: one
//     administrator prompt). The bridge is stopped meanwhile and started again after.
//   - CubaseSixty.exe --quit asks the running copy to quit and waits for it (the installer uses it); --restart asks it
//     to restart the bridge (dev-restart.ps1 -BridgeOnly).
//   - One instance only. Not a Windows service on purpose (see docs\release-plan.md, step 3).
//
// The MIDI ports (14.11.2026): this program makes the ten Cubase-Sixty ports itself, as loopback ports (what one
// program writes, the others read: the way loopMIDI makes them), and starts the bridge with --loopmidi so it opens
// them as ordinary ports. They stay while the bridge restarts, so Cubase never loses them. Made by the bridge, they
// went away with it, and Cubase did not reliably find the new ones: minutes, or never, and Reload Scripts brought
// back only one direction (known-issues.md). If they cannot be made (no teVirtualMIDI driver, or a bridge running
// on its own holds the names), the bridge makes its own as before.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <shlobj.h>
#include <objbase.h>
#include <mmsystem.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <algorithm>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "CubaseSetup.h"
#include "CrashLog.h"

namespace fs = std::filesystem;

namespace {

constexpr UINT kTrayMsg = WM_APP + 1;
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 500;
enum : UINT { kCmdRestart = 100, kCmdLogs, kCmdAutostart, kCmdQuit, kCmdSettings, kCmdDriverInstall, kCmdDriverRemove, kCmdGuide,
              kCmdToSsl, kCmdToSixty };
const UINT kMsgDriverDone = WM_APP + 2;   // wParam: 0 install / 1 remove; lParam: the script's exit code, -1 cancelled, -2 not started
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kRunValue = L"Cubase-Sixty";

HWND g_wnd = nullptr;
NOTIFYICONDATAW g_nid{};
PROCESS_INFORMATION g_bridge{};
bool g_bridgeRunning = false;
bool g_quitting = false;
std::deque<std::chrono::steady_clock::time_point> g_restarts;   // automatic restarts in the last minute
bool g_gaveUp = false;
fs::path g_exeDir, g_bridgeExe, g_logsDir;
std::wstring g_bridgeArgs;
bool g_loopMidi = false;
// After a restart: Cubase connects to the new ports by itself (seen once, 9.11.2026). Not trusted blindly: if it
// was connected before and has not spoken again within 20 s, the app says to restart Cubase.
std::chrono::steady_clock::time_point g_expectCubaseBy{};
bool g_expectCubase = false;
// The bridge is held stopped (a driver install / removal is running): checkBridge does not start it again.
bool g_paused = false;

// ---------------------------------------------------------------------------------------------- the MIDI ports

// The teVirtualMIDI entry points (the bridge's MidiPorts.cpp loads the same ones).
struct VmPort;
using VmDataCb = void(CALLBACK*)(VmPort*, LPBYTE, DWORD, DWORD_PTR);
using FnCreate = VmPort*(CALLBACK*)(LPCWSTR, VmDataCb, DWORD_PTR, DWORD, DWORD);
using FnClose  = void(CALLBACK*)(VmPort*);
using FnSend   = BOOL(CALLBACK*)(VmPort*, LPBYTE, DWORD);
FnCreate g_vmCreate = nullptr;
FnClose  g_vmClose  = nullptr;
FnSend   g_vmSend   = nullptr;
std::vector<VmPort*> g_ports;
bool g_portsOurs = false;   // the ports are this program's (the bridge started with --loopmidi)

const wchar_t* const kPortNames[] = {
    L"Cubase-Sixty UF8 to Cubase",    L"Cubase-Sixty UF8 from Cubase",
    L"Cubase-Sixty Helper to Cubase", L"Cubase-Sixty Helper from Cubase",
    L"Cubase-Sixty UF1 to Cubase",    L"Cubase-Sixty UF1 from Cubase",
    L"Cubase-Sixty MCU to Cubase",    L"Cubase-Sixty MCU from Cubase",
    L"Cubase-Sixty UC1 to Cubase",    L"Cubase-Sixty UC1 from Cubase",
};

// What Cubase last sent on each "from Cubase" port, for a new bridge: Cubase's own values (fader positions, LEDs,
// meters: what the scripts' bindings send, which the scripts cannot send again) and whether a project is open (7C).
// The scripts send their own state again when the new bridge says hello (SysEx 7F 01). Keyed by kind: a note by
// channel and number, a controller by channel and number, pitch bend by channel.
struct Kept { unsigned long long seq = 0; std::vector<BYTE> msg; };
std::mutex g_keptMx;
std::map<VmPort*, std::map<unsigned, Kept>> g_kept;
std::vector<VmPort*> g_fromPorts;   // the "... from Cubase" ports
unsigned long long g_keptSeq = 0;

unsigned keptKey(const BYTE* d, DWORD n)
{
    const BYTE st = d[0], hi = st & 0xF0;
    if (st == 0xF0) return (n >= 6 && d[4] == 0x7C) ? 0xF07Cu : 0u;   // the project open / closed
    if (n >= 3 && (hi == 0x80 || hi == 0x90)) return (0x90u | (st & 0x0F)) << 8 | d[1];
    if (n >= 3 && (hi == 0xA0 || hi == 0xB0)) return unsigned(st) << 8 | d[1];
    if (n >= 3 && hi == 0xE0) return unsigned(st) << 8;
    if (n >= 2 && hi == 0xD0) return unsigned(st) << 8;
    return 0;
}

// What a program writes to a port goes back out of it, to the programs reading it. Whole messages (parsed), so a
// SysEx is passed on in one piece. (length 0: the port is being closed.)
void CALLBACK loopBack(VmPort* port, LPBYTE data, DWORD length, DWORD_PTR)
{
    if (!port || !data || !length || !g_vmSend) return;
    g_vmSend(port, data, length);
    if (std::find(g_fromPorts.begin(), g_fromPorts.end(), port) == g_fromPorts.end()) return;
    if (const unsigned key = keptKey(data, length)) {
        std::lock_guard<std::mutex> lk(g_keptMx);
        Kept& k = g_kept[port][key];
        k.seq = ++g_keptSeq;
        k.msg.assign(data, data + length);
    }
}

// A new bridge has opened the ports: what Cubase last sent, in the order it was sent.
void replayKept()
{
    std::vector<std::pair<VmPort*, Kept>> all;
    {
        std::lock_guard<std::mutex> lk(g_keptMx);
        for (auto& p : g_kept) for (auto& k : p.second) all.emplace_back(p.first, k.second);
    }
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.second.seq < b.second.seq; });
    for (auto& a : all) g_vmSend(a.first, a.second.msg.data(), DWORD(a.second.msg.size()));
}

void closePorts()
{
    if (g_vmClose) for (VmPort* p : g_ports) if (p) g_vmClose(p);
    g_ports.clear();
    g_fromPorts.clear();
    { std::lock_guard<std::mutex> lk(g_keptMx); g_kept.clear(); }
    g_portsOurs = false;
}

// A bridge from this folder still running when the tray app starts (20.11.2026: one left over held the port names, so
// the new ports could not be made and every new bridge stopped at once): ended first, as nothing else starts it.
void endLeftoverBridges()
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, L"cubase_sixty_bridge.exe") != 0) continue;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
        if (!h) continue;
        wchar_t path[MAX_PATH * 2];
        DWORD n = MAX_PATH * 2;
        std::error_code ec;
        if (QueryFullProcessImageNameW(h, 0, path, &n) && fs::equivalent(fs::path(path), g_bridgeExe, ec)) {
            TerminateProcess(h, 0);
            WaitForSingleObject(h, 3000);
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
}

// SSL 360 closed before Cubase-Sixty takes the controllers (20.11.2026): its window (SSL360Gui.exe) asked to close,
// then ended after 3 s if still there; its background program (SSL360Core.exe) ended. Returns whether any was running.
BOOL CALLBACK closeWindowsOf(HWND w, LPARAM pid)
{
    DWORD p = 0;
    GetWindowThreadProcessId(w, &p);
    if (p == DWORD(pid) && IsWindowVisible(w)) PostMessageW(w, WM_CLOSE, 0, 0);
    return TRUE;
}
bool closeSsl360()
{
    bool any = false;
    for (const wchar_t* exe : {L"SSL360Gui.exe", L"SSL360Core.exe"}) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) continue;
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof pe;
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
            if (_wcsicmp(pe.szExeFile, exe) != 0) continue;
            any = true;
            HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
            if (!h) continue;
            if (_wcsicmp(exe, L"SSL360Gui.exe") == 0) {
                EnumWindows(closeWindowsOf, LPARAM(pe.th32ProcessID));
                if (WaitForSingleObject(h, 3000) == WAIT_OBJECT_0) { CloseHandle(h); continue; }
            }
            TerminateProcess(h, 0);
            WaitForSingleObject(h, 3000);
            CloseHandle(h);
        }
        CloseHandle(snap);
    }
    return any;
}

// Why the ports could not be made ("" = they were): shown once, instead of restarting a bridge that cannot run without
// them (20.11.2026: it restarted again and again, with "The bridge stopped and was started again" each time).
std::wstring g_portsProblem;
void trayLog(const std::wstring& line);
bool makePorts()
{
    HMODULE lib = LoadLibraryW(L"teVirtualMIDI64.dll");
    if (!lib) {
        g_portsProblem = L"The virtual MIDI driver (teVirtualMIDI) was not found on this PC (Windows error " + std::to_wstring(GetLastError()) +
                         L"). It comes with loopMIDI (free) and with SSL 360: install loopMIDI, then start Cubase-Sixty again.";
        trayLog(g_portsProblem);
        return false;
    }
    g_vmCreate = reinterpret_cast<FnCreate>(GetProcAddress(lib, "virtualMIDICreatePortEx2"));
    g_vmClose  = reinterpret_cast<FnClose>(GetProcAddress(lib, "virtualMIDIClosePort"));
    g_vmSend   = reinterpret_cast<FnSend>(GetProcAddress(lib, "virtualMIDISendData"));
    if (!g_vmCreate || !g_vmClose || !g_vmSend) {
        g_portsProblem = L"The virtual MIDI driver (teVirtualMIDI) on this PC is too old. Install the current loopMIDI, then start Cubase-Sixty again.";
        trayLog(g_portsProblem);
        return false;
    }
    constexpr DWORD kParseRx = 1, kBoth = 12, kMaxSysex = 65535;
    for (const wchar_t* name : kPortNames) {
        VmPort* p = g_vmCreate(name, &loopBack, 0, kMaxSysex, kBoth | kParseRx);
        if (!p) {   // all or none
            const DWORD e = GetLastError();
            const std::wstring port = L"\"" + std::wstring(name) + L"\"";
            if (e == ERROR_ALREADY_EXISTS)
                g_portsProblem = L"A MIDI port named " + port + L" exists already: another copy of Cubase-Sixty is running, or loopMIDI has "
                                 L"ports with Cubase-Sixty's names. Quit the other copy (or delete those ports in loopMIDI), then start Cubase-Sixty again.";
            else if (e == ERROR_PATH_NOT_FOUND || e == ERROR_FILE_NOT_FOUND || e == ERROR_MOD_NOT_FOUND)
                g_portsProblem = L"The virtual MIDI driver (teVirtualMIDI) is not installed or not running (Windows error " + std::to_wstring(e) +
                                 L"), for example after SSL 360 or loopMIDI was removed or reinstalled. Install loopMIDI, restart the PC, then start Cubase-Sixty again.";
            else if (e == ERROR_REVISION_MISMATCH)
                g_portsProblem = L"The virtual MIDI driver (teVirtualMIDI) is older than its program files (Windows error 1306). Install the current loopMIDI and restart the PC.";
            else
                g_portsProblem = L"The virtual MIDI driver refused to make the port " + port + L" (Windows error " + std::to_wstring(e) +
                                 L"). Installing the current loopMIDI and restarting the PC usually helps.";
            trayLog(g_portsProblem);
            closePorts();
            return false;
        }
        g_ports.push_back(p);
        if (wcsstr(name, L"from Cubase")) g_fromPorts.push_back(p);
    }
    g_portsOurs = true;
    return true;
}

// Whether Windows lists all ten ports yet, as inputs and as outputs. A new port shows up a moment after it is made
// (14.11.2026: the bridge started at once did not find a single one).
bool portsVisible()
{
    auto listed = [](bool input, const wchar_t* name) {
        const UINT n = input ? midiInGetNumDevs() : midiOutGetNumDevs();
        for (UINT i = 0; i < n; ++i) {
            if (input) { MIDIINCAPSW c{}; if (midiInGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR && wcscmp(c.szPname, name) == 0) return true; }
            else { MIDIOUTCAPSW c{}; if (midiOutGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR && wcscmp(c.szPname, name) == 0) return true; }
        }
        return false;
    };
    for (const wchar_t* name : kPortNames)
        if (!listed(true, name) || !listed(false, name)) return false;
    return true;
}

// What bridge.log says.
struct Status {
    std::string uf8 = "not found", uf1 = "not found", uc1 = "not found";
    std::string cubase = "not seen yet";
    bool projectOpen = false;
    std::string settingsUrl;   // the bridge's Settings page ("Settings page: http://127.0.0.1:<port>/")
} g_status;
std::uintmax_t g_logPos = 0;
fs::file_time_type g_logTime{};

std::wstring widen(const std::string& s)
{
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// The logs folder the bridge uses: <...>\cubase\logs when the bridge sits under cubase\bridge (as built), else
// "logs" next to it (ScriptLog.cpp, logDir).
fs::path logsDirFor(const fs::path& exeDir)
{
    for (fs::path p = exeDir; !p.empty() && p != p.parent_path(); p = p.parent_path())
        if (p.filename() == "bridge") return p.parent_path() / "logs";
    return exeDir / "logs";
}

// ---------------------------------------------------------------------------------------------- the icon

// A small mixing surface in the status colour, drawn at run time (no resource file): a rounded panel with three
// fader slots and their caps at different heights. Drawn at 4x and averaged down, for smooth edges at any size.
HICON makeIcon(COLORREF rgb)
{
    const int size = GetSystemMetrics(SM_CXSMICON);
    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof bi;
    bi.bV5Width = size;
    bi.bV5Height = -size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;
    void* bits = nullptr;
    HDC dc = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, dc);
    auto* px = static_cast<uint32_t*>(bits);

    // The design on a 16-unit square (u = x / size * 16).
    struct Rgba { double r, g, b, a; };
    const Rgba panel{GetRValue(rgb) / 255.0, GetGValue(rgb) / 255.0, GetBValue(rgb) / 255.0, 1};
    const Rgba rim{panel.r * 0.5, panel.g * 0.5, panel.b * 0.5, 1};
    const Rgba slot{0.12, 0.12, 0.12, 1};
    const Rgba cap{1, 1, 1, 1};
    auto inRound = [](double x, double y, double x0, double y0, double x1, double y1, double rad) {
        if (x < x0 || x > x1 || y < y0 || y > y1) return false;
        const double cx = x < x0 + rad ? x0 + rad : x > x1 - rad ? x1 - rad : x;
        const double cy = y < y0 + rad ? y0 + rad : y > y1 - rad ? y1 - rad : y;
        return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rad * rad;
    };
    const double slotsX[3] = {4.5, 8.0, 11.5};
    const double capsY[3] = {9.5, 5.0, 7.5};   // fader positions
    auto sample = [&](double u, double v) -> Rgba {
        Rgba c{0, 0, 0, 0};
        if (inRound(u, v, 0.5, 1.0, 15.5, 15.0, 2.5)) c = rim;
        if (inRound(u, v, 1.5, 2.0, 14.5, 14.0, 1.8)) c = panel;
        for (int k = 0; k < 3; ++k) {
            if (inRound(u, v, slotsX[k] - 0.6, 3.5, slotsX[k] + 0.6, 12.5, 0.6)) c = slot;
            if (inRound(u, v, slotsX[k] - 1.6, capsY[k] - 1.1, slotsX[k] + 1.6, capsY[k] + 1.1, 0.5)) c = cap;
        }
        return c;
    };
    constexpr int ss = 4;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            double r = 0, g = 0, b = 0, a = 0;
            for (int sy = 0; sy < ss; ++sy)
                for (int sx = 0; sx < ss; ++sx) {
                    const Rgba c = sample((x + (sx + 0.5) / ss) * 16.0 / size, (y + (sy + 0.5) / ss) * 16.0 / size);
                    r += c.r * c.a; g += c.g * c.a; b += c.b * c.a; a += c.a;
                }
            const double n = ss * ss;
            const uint32_t A = uint32_t(a / n * 255 + 0.5);
            const uint32_t R = uint32_t(r / n * 255 + 0.5), G = uint32_t(g / n * 255 + 0.5), B = uint32_t(b / n * 255 + 0.5);
            px[y * size + x] = (A << 24) | (R << 16) | (G << 8) | B;   // premultiplied
        }
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii{TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}

HICON g_icons[3]{};   // red, yellow, green

std::wstring tooltip()
{
    std::wstring t = L"Cubase-Sixty: ";
    if (!g_bridgeRunning) t += g_gaveUp ? L"bridge stopped (restart it from the menu)" : L"bridge not running";
    else t += L"UF8 " + widen(g_status.uf8) + L", UF1 " + widen(g_status.uf1) + L", UC1 " + widen(g_status.uc1);
    if (t.size() > 127) t.resize(127);
    return t;
}

void updateIcon()
{
    const int level = !g_bridgeRunning ? 0 : g_status.projectOpen ? 2 : 1;
    g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_SHOWTIP;   // (NIF_SHOWTIP: version 4 icons show no tip otherwise)
    g_nid.hIcon = g_icons[level];
    wcsncpy_s(g_nid.szTip, tooltip().c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

void notify(const std::wstring& title, const std::wstring& text)
{
    if (g_quitting) return;   // (also while Windows shuts down: nothing left to read it)
    g_nid.uFlags = NIF_INFO;
    wcsncpy_s(g_nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(g_nid.szInfo, text.c_str(), _TRUNCATE);
    g_nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

// ---------------------------------------------------------------------------------------------- the bridge

bool startBridge()
{
    g_status = Status{};
    g_logPos = 0;
    // stdout / stderr to NUL: the bridge writes its own log (bridge.log); no console window.
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = nul;
    si.hStdError = nul;
    std::wstring cmd = L"\"" + g_bridgeExe.wstring() + L"\"" + g_bridgeArgs;
    const BOOL ok = CreateProcessW(g_bridgeExe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                   g_exeDir.c_str(), &si, &g_bridge);
    CloseHandle(nul);
    g_bridgeRunning = ok != FALSE;
    if (ok) CloseHandle(g_bridge.hThread);
    updateIcon();
    return g_bridgeRunning;
}

void stopBridge()
{
    if (!g_bridgeRunning) return;
    // Ask politely (the named event the bridge watches, StopEvent.h): it blanks the surfaces and closes them. Ended
    // the hard way only if it has not gone within 5 s.
    if (HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\CubaseSixtyBridgeStop")) { SetEvent(ev); CloseHandle(ev); }
    if (WaitForSingleObject(g_bridge.hProcess, 5000) != WAIT_OBJECT_0) {
        trayLog(L"the bridge had not stopped after 5 s: ended");
        TerminateProcess(g_bridge.hProcess, 0);
        WaitForSingleObject(g_bridge.hProcess, 5000);
    }
    CloseHandle(g_bridge.hProcess);
    g_bridge = {};
    g_bridgeRunning = false;
}

void restartBridge(bool automatic)
{
    const bool cubaseWasThere = g_status.cubase != "not seen yet";
    stopBridge();
    Sleep(1500);   // let Windows release the USB devices and the ports (the bridge now closes them itself first)
    if (!startBridge()) return;
    if (automatic)
        notify(L"The bridge stopped and was started again",
               L"Cubase should connect to it again after a few seconds. bridge.previous.log (Open logs folder) says why it stopped.");
    g_expectCubase = cubaseWasThere && !g_loopMidi;
    g_expectCubaseBy = std::chrono::steady_clock::now() + std::chrono::seconds(20);
}

// The bridge ended without being asked to: start it again, unless that has happened five times in a minute.
void checkBridge()
{
    if (!g_bridgeRunning || WaitForSingleObject(g_bridge.hProcess, 0) != WAIT_OBJECT_0) return;
    DWORD code = 0;
    GetExitCodeProcess(g_bridge.hProcess, &code);
    CloseHandle(g_bridge.hProcess);
    g_bridge = {};
    g_bridgeRunning = false;
    updateIcon();
    if (g_quitting || g_paused) return;
    // No ports (the tray app could not make them, and the bridge could not either): restarting cannot help. Said once.
    if (!g_portsOurs && !g_portsProblem.empty()) {
        g_gaveUp = true;
        updateIcon();
        MessageBoxW(nullptr, (L"Cubase-Sixty cannot run: it could not make its MIDI ports.\n\n" + g_portsProblem).c_str(),
                    L"Cubase-Sixty", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    while (!g_restarts.empty() && now - g_restarts.front() > std::chrono::minutes(1)) g_restarts.pop_front();
    if (g_restarts.size() >= 5) {
        g_gaveUp = true;
        updateIcon();
        notify(L"The bridge keeps stopping", L"It stopped five times in a minute (exit code " + std::to_wstring(code) +
               L"). See bridge.log (Open logs folder), then Restart bridge.");
        return;
    }
    g_restarts.push_back(now);
    restartBridge(true);
}

// The tray app's own few lines: logs\tray.log (why the ports could not be made).
void trayLog(const std::wstring& line)
{
    std::error_code ec;
    fs::create_directories(g_logsDir, ec);
    FILE* f = _wfopen((g_logsDir / L"tray.log").c_str(), L"a, ccs=UTF-8");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    // The process id on each line (20.11.2026: a copy stuck while exiting held the program files; which quit was it?).
    fwprintf(f, L"%04d-%02d-%02d %02d:%02d:%02d [%lu] %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
             GetCurrentProcessId(), line.c_str());
    fclose(f);
}

// ---------------------------------------------------------------------------------------------- bridge.log

void readLogLine(const std::string& line)
{
    auto has = [&](const char* s) { return line.find(s) != std::string::npos; };
    struct { const char* name; std::string* state; } surfaces[] = {{"UF8", &g_status.uf8}, {"UF1", &g_status.uf1}, {"UC1", &g_status.uc1}};
    for (auto& s : surfaces) {
        const std::string n = s.name;
        if (has((n + " connected").c_str())) *s.state = "connected";
        else if (has((n + " not found").c_str())) *s.state = "not found";
        else if (has(("The " + n + " stopped answering or was unplugged").c_str())) *s.state = "unplugged";
    }
    if (const size_t at = line.find("Settings page: http://"); at != std::string::npos) {
        std::string url = line.substr(at + 15);
        while (!url.empty() && (url.back() == '\r' || url.back() == ' ')) url.pop_back();
        g_status.settingsUrl = url;
    }
    // The bridge is up with its ports open: what Cubase last sent, for it (nothing yet on the first start).
    if (has("Bridging; Ctrl+C to stop") && g_portsOurs) replayKept();
    if (has("Cubase connected")) { g_status.cubase = "connected"; g_status.projectOpen = true; }
    if (has("Cubase: project open")) { g_status.cubase = "project open"; g_status.projectOpen = true; }
    if (has("Cubase: no project")) { g_status.cubase = "no project (the Hub)"; g_status.projectOpen = false; }
    // Cubase stopped running the scripts (the bridge's CubaseAlive.h): the surfaces are dead until Cubase restarts.
    if (has("Cubase: the scripts stopped answering")) {
        g_status.cubase = "busy or not answering";
        // 23.12.2026: also shown during a long export (Cubase pauses the scripts; it clears by itself afterwards).
        notify(L"Cubase is not answering the controllers",
               L"Cubase has not answered the controllers for 20 s. If it is exporting or busy, wait. If it stays like this, "
               L"save your project and restart Cubase.");
    }
    if (has("Cubase: the scripts answer again")) g_status.cubase = "project open";
    // Cubase's own settings are incomplete (the bridge checks at its start, unless the reminder is off): once per run.
    static bool setupReminded = false;
    if (has("Cubase setup: not complete") && !setupReminded) {
        setupReminded = true;
        notify(L"Cubase is not fully set up for Cubase-Sixty",
               L"Click the tray icon: Settings > Setup shows what is missing and can set it up for you (it asks first).");
    }
}

// Reads what has been added to bridge.log since the last look (it is started anew with each bridge).
void readLog()
{
    const fs::path file = g_logsDir / "bridge.log";
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    if (ec) return;
    if (size < g_logPos) g_logPos = 0;   // a new bridge, a new log
    if (size == g_logPos) return;
    std::ifstream in(file, std::ios::binary);
    in.seekg(std::streamoff(g_logPos));
    std::string line;
    const std::string old = std::string(g_status.uf8 + g_status.uf1 + g_status.uc1 + g_status.cubase);
    while (std::getline(in, line)) {
        if (in.eof()) break;   // an unfinished last line: read it next time
        g_logPos += line.size() + 1;
        readLogLine(line);
    }
    if (old != g_status.uf8 + g_status.uf1 + g_status.uc1 + g_status.cubase) updateIcon();
}

// ---------------------------------------------------------------------------------------------- Cubase's settings

std::wstring widenUtf8(const std::string& s)
{
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), int(w.size()));
    return w;
}
// Waits for Cubase to be closed (Cubase writes its preferences when it quits). False: the user gave up.
bool cubaseClosedForSetup(const wchar_t* title)
{
    while (cs::cubaseSetup::cubaseRunning())
        if (MessageBoxW(nullptr, L"Cubase is running. Close it, then click Retry. (Cubase writes these settings itself when it quits.)",
                        title, MB_RETRYCANCEL | MB_ICONWARNING | MB_SETFOREGROUND) != IDRETRY) return false;
    return true;
}
// Cubase's settings for Cubase-Sixty (the installer's --setup-cubase; taking the controllers back): what would change,
// made only on Yes. sayIfNothing: tell the user when there is nothing to do.
void setupCubaseInteractive(bool sayIfNothing)
{
    namespace cst = cs::cubaseSetup;
    const wchar_t* title = L"Cubase-Sixty: set up Cubase";
    const auto folders = cst::inspect();
    if (folders.empty()) {
        MessageBoxW(nullptr, L"Cubase's preferences were not found, so its settings for Cubase-Sixty could not be checked.\n\n"
                    L"Start Cubase once, quit it, then open Cubase-Sixty's Settings page (click the tray icon) > Setup.",
                    title, MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        return;
    }
    const std::string planned = cst::plannedChanges(folders);
    if (planned.empty()) {
        if (sayIfNothing) MessageBoxW(nullptr, L"Cubase is set up for Cubase-Sixty already.", title, MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        return;
    }
    const std::wstring ask = L"Cubase-Sixty would make these changes in Cubase's preferences:\n\n" + widenUtf8(planned) +
        L"\nA copy of each preferences file is kept beside it, as \"Defaults (before Cubase-Sixty).xml\".\n\n"
        L"Make these changes now? (No: nothing is changed. You can do it later on the Settings page, Setup, or by hand "
        L"as the user guide describes.)";
    if (MessageBoxW(nullptr, ask.c_str(), title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON1 | MB_SETFOREGROUND) != IDYES) return;
    if (!cubaseClosedForSetup(title)) return;
    MessageBoxW(nullptr, widenUtf8(cst::apply()).c_str(), title, MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
}

// Giving the controllers back to SSL 360 and taking them again (20.11.2026): the USB driver alone was not enough (SSL
// 360 drives Cubase through the Mackie Control device on SSL V-MIDI Port 1, which pointed to Cubase-Sixty's port, and
// Cubase-Sixty closes SSL360Core while it runs). Set while the driver script for it runs.
enum class Handover { None, ToSsl, ToSixty };
Handover g_handover = Handover::None;
std::string g_handoverReport;   // what was done in Cubase's preferences

// ---------------------------------------------------------------------------------------------- USB driver

// The WinUSB driver binding for the UF8 / UC1 / UF1 (driver\install-driver.ps1 and uninstall-driver.ps1 beside the
// program: Rea-Sixty's scripts). Run elevated on a thread (the administrator prompt and the install take a while);
// the result comes back as kMsgDriverDone.
bool g_driverJob = false;
// The user guide: installed beside the exe; in a development tree it is in cubase\docs.
fs::path userGuidePath()
{
    std::error_code ec;
    if (fs::exists(g_exeDir / L"user-guide.html", ec)) return g_exeDir / L"user-guide.html";
    for (fs::path p = g_exeDir; !p.empty() && p != p.parent_path(); p = p.parent_path())
        if (fs::exists(p / L"docs" / L"user-guide.html", ec)) return p / L"docs" / L"user-guide.html";
    return {};
}

bool driverScriptsThere()
{
    std::error_code ec;
    return fs::exists(g_exeDir / L"driver" / L"install-driver.ps1", ec) && fs::exists(g_exeDir / L"driver" / L"rea_sixty_winusb.inf", ec);
}
void runDriverScript(bool remove)
{
    if (g_driverJob) return;
    g_driverJob = true;
    const std::wstring script = (g_exeDir / L"driver" / (remove ? L"uninstall-driver.ps1" : L"install-driver.ps1")).wstring();
    const HWND wnd = g_wnd;
    std::thread([script, remove, wnd] {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);   // ShellExecuteEx wants an apartment
        const std::wstring args = L"-NoProfile -ExecutionPolicy Bypass -File \"" + script + L"\"";
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof sei;
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = L"runas";
        sei.lpFile = L"powershell.exe";
        sei.lpParameters = args.c_str();
        sei.nShow = SW_HIDE;
        LPARAM result = -2;
        if (!ShellExecuteExW(&sei) || !sei.hProcess) {
            if (GetLastError() == ERROR_CANCELLED) result = -1;
        } else {
            WaitForSingleObject(sei.hProcess, INFINITE);
            DWORD code = 1;
            GetExitCodeProcess(sei.hProcess, &code);
            CloseHandle(sei.hProcess);
            result = LPARAM(code);
        }
        if (SUCCEEDED(co)) CoUninitialize();
        PostMessageW(wnd, kMsgDriverDone, remove ? 1 : 0, result);
    }).detach();
}

// ---------------------------------------------------------------------------------------------- autostart

bool autostartOn()
{
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof buf;
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS;
}

void setAutostart(bool on)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    if (on) {
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(nullptr, self, MAX_PATH);
        const std::wstring v = L"\"" + std::wstring(self) + L"\"";
        RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()), DWORD((v.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, kRunValue);
    }
    RegCloseKey(key);
}

// ---------------------------------------------------------------------------------------------- the menu

void showMenu()
{
    HMENU m = CreatePopupMenu();
    auto info = [&](const std::wstring& t) { AppendMenuW(m, MF_STRING | MF_GRAYED, 0, t.c_str()); };
    if (g_bridgeRunning) {
        info(L"Bridge: running");
        info(L"UF8: " + widen(g_status.uf8));
        info(L"UF1: " + widen(g_status.uf1));
        info(L"UC1: " + widen(g_status.uc1));
        info(L"Cubase: " + widen(g_status.cubase));
    } else {
        info(g_gaveUp ? L"Bridge: stopped (it kept stopping)" : L"Bridge: not running");
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_bridgeRunning && !g_status.settingsUrl.empty() ? 0 : MF_GRAYED), kCmdSettings, L"Settings...");
    SetMenuDefaultItem(m, kCmdSettings, FALSE);
    if (!userGuidePath().empty()) AppendMenuW(m, MF_STRING, kCmdGuide, L"User guide");
    AppendMenuW(m, MF_STRING, kCmdRestart, g_bridgeRunning ? L"Restart bridge" : L"Start bridge");
    AppendMenuW(m, MF_STRING, kCmdLogs, L"Open logs folder");
    AppendMenuW(m, MF_STRING | (autostartOn() ? MF_CHECKED : 0), kCmdAutostart, L"Start with Windows");
    if (driverScriptsThere()) {
        HMENU d = CreatePopupMenu();
        AppendMenuW(d, MF_STRING | (g_driverJob ? MF_GRAYED : 0), kCmdToSsl, L"Give them back to SSL 360...");
        AppendMenuW(d, MF_STRING | (g_driverJob ? MF_GRAYED : 0), kCmdToSixty, L"Use them with Cubase-Sixty again...");
        AppendMenuW(d, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(d, MF_STRING | (g_driverJob ? MF_GRAYED : 0), kCmdDriverInstall, L"Install the USB driver only...");
        AppendMenuW(d, MF_STRING | (g_driverJob ? MF_GRAYED : 0), kCmdDriverRemove, L"Remove the USB driver only...");
        AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(d), L"SSL controllers");
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, kCmdQuit, L"Quit (stops the bridge)");
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_wnd);   // so the menu closes when clicking elsewhere
    TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_wnd, nullptr);
    PostMessageW(g_wnd, WM_NULL, 0, 0);
    DestroyMenu(m);
}

LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    static UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (msg == taskbarCreated) {   // Explorer restarted: put the icon back
        Shell_NotifyIconW(NIM_ADD, &g_nid);
        updateIcon();
        return 0;
    }
    switch (msg) {
    // Windows is shutting down or signing out (23.11.2026: a message flashed at shutdown; the tray app did not know,
    // took the bridge being ended for a crash and started it again). Nothing is restarted or shown from here on.
    case WM_QUERYENDSESSION:
        if (!g_quitting) trayLog(L"Windows is shutting down or signing out");
        g_quitting = true;
        return TRUE;
    case WM_ENDSESSION:
        if (wp) {
            trayLog(L"the session ends: stopping the bridge");
            stopBridge();
            trayLog(L"the session ends: the bridge has stopped");
        } else {
            trayLog(L"the shutdown was cancelled: carrying on");
            g_quitting = false;
            if (!g_bridgeRunning) startBridge();
        }
        return 0;
    case kTrayMsg:
        // A click opens the Settings page (the menu while there is none); the right button the menu.
        // (Version 4 icons: a click comes as NIN_SELECT, the right button as WM_CONTEXTMENU; each once.)
        if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT) {
            if (g_bridgeRunning && !g_status.settingsUrl.empty()) PostMessageW(h, WM_COMMAND, kCmdSettings, 0);
            else showMenu();
        } else if (LOWORD(lp) == WM_CONTEXTMENU) showMenu();
        return 0;
    case kMsgDriverDone: {
        g_driverJob = false;
        g_paused = false;
        const bool remove = wp == 1;
        const long long code = static_cast<long long>(lp);
        const Handover handover = g_handover;
        g_handover = Handover::None;
        if (handover == Handover::ToSsl) {
            // Back to SSL 360: on success Cubase-Sixty quits (Start with Windows is off already); else it carries on.
            std::wstring text;
            // SSL 360's window program (20.11.2026: the controllers came back to SSL 360 only once it was started).
            wchar_t pf[MAX_PATH] = L"";
            ExpandEnvironmentStringsW(L"%ProgramFiles%\\Solid State Logic\\SSL 360\\SSL360Gui.exe", pf, MAX_PATH);
            std::error_code ec;
            const bool sslThere = fs::exists(fs::path(pf), ec);
            if (code == 0)
                text = L"The controllers are SSL 360's again.\n\n" + widenUtf8(g_handoverReport) +
                       L"\nClick OK: " +
                       (sslThere ? L"Cubase-Sixty starts SSL 360 and quits (if the controllers do not reach it, unplug and replug them). " : L"Cubase-Sixty quits; start SSL 360 (it was not found where it is usually installed). ") +
                       L"In SSL 360, set the UF8's layer to Cubase (SSL's UF8 user guide, Cubase/Nuendo); if SSL 360 does not see the "
                       L"controllers, run its installer again.\n\n"
                       L"To come back: start Cubase-Sixty from the Start menu, then SSL controllers > Use them with Cubase-Sixty again.";
            else {
                setAutostart(true);
                text = std::wstring(code == -1 ? L"Cancelled at the Windows permission prompt: the USB driver is still Cubase-Sixty's."
                                               : L"Removing the USB driver failed (the reason is in %TEMP%\\rea_sixty_winusb_uninstall.log).") +
                       L"\n\nCubase-Sixty carries on." + (g_handoverReport.empty() ? std::wstring()
                       : L" In Cubase's preferences: " + widenUtf8(g_handoverReport) + L"(Settings > Setup sets it back for Cubase-Sixty.)");
            }
            MessageBoxW(nullptr, text.c_str(), L"Cubase-Sixty: give the controllers back to SSL 360", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
            if (code == 0) {
                if (sslThere) ShellExecuteW(nullptr, L"open", pf, nullptr, fs::path(pf).parent_path().c_str(), SW_SHOWNORMAL);   // (in its own folder: not ours, which the installer replaces)
                PostMessageW(h, WM_COMMAND, kCmdQuit, 0);
                return 0;
            }
            g_gaveUp = false;
            g_restarts.clear();
            startBridge();
            return 0;
        }
        g_gaveUp = false;
        g_restarts.clear();
        startBridge();
        const std::wstring logName = remove ? L"rea_sixty_winusb_uninstall.log" : L"rea_sixty_winusb_install.log";
        std::wstring text;
        if (code == 0) text = remove ? L"The driver is removed. If SSL 360 does not see the controllers, unplug and replug them, or reinstall SSL 360."
                                     : L"The driver is installed. If the controllers do not come alive within a few seconds, unplug and replug them.";
        else if (code == -1) text = L"Cancelled at the Windows permission prompt. Nothing was changed.";
        else if (code == -2) text = L"The script could not be started.";
        else text = (remove ? L"Removing the driver failed. " : L"Installing the driver failed. ") + std::wstring(L"The reason is in %TEMP%\\") + logName + L".";
        MessageBoxW(nullptr, text.c_str(), L"Cubase-Sixty: USB driver", MB_OK | (code == 0 ? MB_ICONINFORMATION : MB_ICONWARNING) | MB_SETFOREGROUND);
        if (handover == Handover::ToSixty && code == 0) setupCubaseInteractive(true);   // then Cubase's settings, after asking
        return 0;
    }
    case WM_TIMER:
        checkBridge();
        if (g_bridgeRunning) readLog();
        if (g_expectCubase && g_status.cubase != "not seen yet") g_expectCubase = false;   // it came back
        if (g_expectCubase && g_bridgeRunning && std::chrono::steady_clock::now() > g_expectCubaseBy) {
            g_expectCubase = false;
            notify(L"Cubase has not connected to the bridge again", L"Restart Cubase so it finds the bridge's MIDI ports.");
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case kCmdRestart:
            g_gaveUp = false;
            g_restarts.clear();
            restartBridge(false);
            break;
        case kCmdSettings:
            if (!g_status.settingsUrl.empty())
                ShellExecuteW(nullptr, L"open", widen(g_status.settingsUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case kCmdGuide: {
            const fs::path g = userGuidePath();
            if (!g.empty()) ShellExecuteW(nullptr, L"open", g.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }
        case kCmdLogs:
            fs::create_directories(g_logsDir);
            ShellExecuteW(nullptr, L"open", g_logsDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case kCmdAutostart:
            setAutostart(!autostartOn());
            break;
        case kCmdDriverInstall:
        case kCmdDriverRemove: {
            const bool remove = LOWORD(wp) == kCmdDriverRemove;
            const wchar_t* text = remove
                ? L"This removes the WinUSB driver for the SSL UF8, UC1 and UF1, so that SSL 360 can use them again.\n\n"
                  L"Cubase-Sixty (and Rea-Sixty, which uses the same driver) will no longer see the controllers.\n"
                  L"Windows asks for administrator permission.\n\nGo on?"
                : L"This installs the WinUSB driver for the SSL UF8, UC1 and UF1, so that Cubase-Sixty can use them.\n\n"
                  L"Have the controllers plugged in and switched on now. SSL 360 will no longer see them (the SSL controllers sub menu "
                  L"gives them back).\nWindows asks for administrator permission.\n\nGo on?";
            if (MessageBoxW(nullptr, text, L"Cubase-Sixty: USB driver", MB_OKCANCEL | MB_ICONINFORMATION | MB_SETFOREGROUND) != IDOK) break;
            g_paused = true;   // the bridge lets go of the devices meanwhile, and is not started again until the script is done
            stopBridge();
            updateIcon();
            runDriverScript(remove);
            break;
        }
        case kCmdToSsl: {
            namespace cst = cs::cubaseSetup;
            const wchar_t* title = L"Cubase-Sixty: give the controllers back to SSL 360";
            const std::string planned = cst::plannedSsl(cst::inspect());
            const std::wstring ask =
                L"This gives the SSL controllers back to SSL 360:\n\n"
                L"1. Cubase-Sixty's USB driver is removed (Windows asks for administrator permission).\n"
                L"2. Cubase's Mackie Control device is set to SSL 360's port, as SSL 360 needs it:\n" +
                (planned.empty() ? std::wstring(L"  (it is already, or there is nothing to change)\n") : widenUtf8(planned)) +
                L"   Cubase must be closed; a copy of its preferences file is kept.\n"
                L"3. Start with Windows is switched off.\n"
                L"4. Cubase-Sixty quits.\n\n"
                L"Its settings, favourites and Cubase scripts stay, so you can come back at any time. Go on?";
            if (MessageBoxW(nullptr, ask.c_str(), title, MB_OKCANCEL | MB_ICONQUESTION | MB_SETFOREGROUND) != IDOK) break;
            g_handoverReport.clear();
            if (!planned.empty()) {
                if (!cubaseClosedForSetup(title)) break;
                g_handoverReport = cst::applySsl();
            }
            setAutostart(false);
            g_handover = Handover::ToSsl;
            g_paused = true;
            stopBridge();
            updateIcon();
            runDriverScript(true);
            break;
        }
        case kCmdToSixty: {
            const wchar_t* ask =
                L"This takes the SSL controllers for Cubase-Sixty again:\n\n"
                L"1. SSL 360 is closed, if it runs. Have the controllers plugged in and switched on.\n"
                L"2. Cubase-Sixty's USB driver is installed (Windows asks for administrator permission); SSL 360 no longer sees them.\n"
                L"3. Cubase's settings for Cubase-Sixty: you see the changes first and say yes or no.\n"
                L"4. Start with Windows is switched on.\n\nGo on?";
            if (MessageBoxW(nullptr, ask, L"Cubase-Sixty: use the controllers again", MB_OKCANCEL | MB_ICONQUESTION | MB_SETFOREGROUND) != IDOK) break;
            if (closeSsl360()) Sleep(1000);   // (it lets go of the controllers)
            setAutostart(true);
            g_handover = Handover::ToSixty;
            g_paused = true;
            stopBridge();
            updateIcon();
            runDriverScript(false);
            break;
        }
        case kCmdQuit:
            trayLog(L"quit asked");
            g_quitting = true;
            stopBridge();
            Shell_NotifyIconW(NIM_DELETE, &g_nid);
            PostQuitMessage(0);
            break;
        }
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// Files the installer moved aside because a copy stuck while exiting still held them ("<name>.old"; 20.11.2026):
// removed once nothing holds them any more.
void removeSetAside()
{
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(g_exeDir, ec)) {
        if (e.path().extension() != L".old") continue;
        std::error_code rm;
        fs::remove(e.path(), rm);
        const std::wstring name = e.path().filename().wstring();
        trayLog(rm ? L"could not remove " + name + L" (error " + std::to_wstring(rm.value()) + L"); tried again at the next start"
                   : L"removed " + name);
    }
}

} // namespace

// The running copy's window: a hidden top-level window since 23.11.2026 (message-only before, which Windows does not
// tell about shutting down; a copy from before is still found).
HWND findRunning()
{
    if (HWND w = FindWindowW(L"CubaseSixtyTray", nullptr)) return w;
    return FindWindowExW(HWND_MESSAGE, nullptr, L"CubaseSixtyTray", nullptr);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int)
{
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    g_exeDir = fs::path(self).parent_path();
    g_logsDir = logsDirFor(g_exeDir);
    cs::crashLogInit(g_logsDir, L"tray");
    // --quit (the installer, before replacing or removing files): asks the running copy to quit, as its menu's Quit
    // does (the bridge stops and blanks the surfaces), and waits until it has (10 s at most).
    if (cmdLine && wcsstr(cmdLine, L"--quit")) {
        if (HWND running = findRunning()) {
            DWORD pid = 0;
            GetWindowThreadProcessId(running, &pid);
            HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
            trayLog(L"--quit: asking " + std::to_wstring(pid) + L" to quit");
            PostMessageW(running, WM_COMMAND, kCmdQuit, 0);
            if (proc) {
                const DWORD r = WaitForSingleObject(proc, 10000);
                CloseHandle(proc);
                trayLog(r == WAIT_OBJECT_0 ? L"--quit: " + std::to_wstring(pid) + L" has ended"
                                           : L"--quit: " + std::to_wstring(pid) + L" still running after 10 s");
            }
        } else {
            trayLog(L"--quit: no running copy found");
        }
        return 0;
    }
    // --restart (dev-restart.ps1 -BridgeOnly): asks the running copy to restart the bridge, as its menu does; the
    // ports stay.
    if (cmdLine && wcsstr(cmdLine, L"--restart")) {
        if (HWND running = findRunning())
            PostMessageW(running, WM_COMMAND, kCmdRestart, 0);
        return 0;
    }
    // --setup-cubase (the installer's "Set up Cubase" task, 19.11.2026): shows what it would change in Cubase's
    // preferences and changes it only on Yes (with Cubase closed). Nothing to change: says nothing.
    if (cmdLine && wcsstr(cmdLine, L"--setup-cubase")) { setupCubaseInteractive(false); return 0; }
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\CubaseSixtyTray");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;   // already running

    g_bridgeExe = g_exeDir / L"cubase_sixty_bridge.exe";
    trayLog(L"started");
    removeSetAside();
    // Arguments are passed on to the bridge (e.g. --loopmidi, --trace).
    if (cmdLine && *cmdLine) g_bridgeArgs = std::wstring(L" ") + cmdLine;
    g_loopMidi = g_bridgeArgs.find(L"--loopmidi") != std::wstring::npos;
    endLeftoverBridges();
    // The ports, before the bridge (they outlive it); the bridge then opens them as ordinary ports.
    if (!g_loopMidi && makePorts()) {
        g_bridgeArgs += L" --loopmidi";
        g_loopMidi = true;
        // Up to 10 s for Windows to list them (the bridge also waits for each one it opens).
        for (int i = 0; i < 50 && !portsVisible(); ++i) Sleep(200);
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"CubaseSixtyTray";
    RegisterClassW(&wc);
    // A hidden top-level window (never shown; a tool window, so no taskbar button), not a message-only one: only
    // top-level windows are told that Windows is shutting down (WM_QUERYENDSESSION / WM_ENDSESSION).
    g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"Cubase-Sixty", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);

    g_icons[0] = makeIcon(RGB(220, 50, 47));
    g_icons[1] = makeIcon(RGB(240, 180, 30));
    g_icons[2] = makeIcon(RGB(60, 190, 80));
    g_nid.cbSize = sizeof g_nid;
    g_nid.hWnd = g_wnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    g_nid.uCallbackMessage = kTrayMsg;
    g_nid.hIcon = g_icons[0];
    wcsncpy_s(g_nid.szTip, L"Cubase-Sixty", _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    g_nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &g_nid);

    if (!fs::exists(g_bridgeExe)) {
        notify(L"Cubase-Sixty", L"The bridge was not found next to this program: " + g_bridgeExe.wstring());
    } else if (!startBridge()) {
        notify(L"Cubase-Sixty", L"The bridge could not be started.");
    }
    SetTimer(g_wnd, kTimerId, kTimerMs, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    // Quitting, step by step in tray.log (20.11.2026: a copy whose window was gone kept running and held the program
    // folder, so the installer could not replace its files). Whatever hangs is cut short after 8 s.
    trayLog(L"quitting: stopping the bridge");
    std::thread([] {
        Sleep(8000);
        trayLog(L"quitting took longer than 8 s: ended");
        ExitProcess(0);
    }).detach();
    stopBridge();
    trayLog(L"quitting: closing the MIDI ports");
    closePorts();   // (Cubase loses them now: the tray app is quitting)
    for (HICON i : g_icons) DestroyIcon(i);
    if (single) CloseHandle(single);
    trayLog(L"quit");
    ExitProcess(0);   // (not waiting for any thread left)
}
