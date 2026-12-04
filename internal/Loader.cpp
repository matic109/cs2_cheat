// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Common.h"
#include "DllLoader.h"
#include <tlhelp32.h>

namespace {
using namespace cs2::loader;
bool quiet{};
void message(const std::wstring& text, bool error = false) {
    if (quiet) { std::fwprintf(error ? stderr : stdout,L"%ls\n",text.c_str()); return; }
    if (!error) return;
    MessageBoxW(nullptr,text.c_str(),L"Matictf",MB_OK|MB_ICONERROR);
}
DWORD findGame() {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    if (!snapshot) return 0;
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot.value,&entry)) return 0;
    do { if (_wcsicmp(entry.szExeFile,L"cs2.exe") == 0) return entry.th32ProcessID; }
    while (Process32NextW(snapshot.value,&entry));
    return 0;
}
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR arguments,int) {
    using namespace cs2::loader;
    const std::wstring options = arguments ? arguments : L"";
    quiet = options.find(L"--quiet") != std::wstring::npos;
    const bool unload = options.find(L"--unload") != std::wstring::npos;
    std::array<wchar_t,32768> path{};
    const auto length = GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    std::wstring root(path.data(),length);
    root.resize(root.find_last_of(L"\\/")+1);
    Handle singleton(CreateMutexW(nullptr,FALSE,L"Local\\CS2Internal.Olivia.Loader"));
    if (!singleton || GetLastError() == ERROR_ALREADY_EXISTS) { message(L"The Matictf launcher is already running.",true); return 1; }
    const std::wstring dll = root+L"CS2Internal.dll";
    const DWORD pid = findGame();
    if (!pid) { message(L"Start CS2 with Direct3D 11, then open Matictf.exe again.",true); return 1; }
    if (unload) {
        Handle stop(OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName(L"Stop",pid).c_str()));
        if (!stop || !SetEvent(stop.value)) { message(L"No internal instance is available to unload.",true); return 1; }
        message(L"Unload requested. The DLL detaches after active rendering finishes.");
        return 0;
    }
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) { message(L"Keep CS2Internal.dll next to this EXE.",true); return 1; }
    if (module(pid,L"CS2Internal.dll")) {
        if (!module(pid,L"CS2Internal.dll",&dll)) {
            message(L"An older internal build is loaded. Press End in CS2 to unload it, then click Start helper again.",true); return 1;
        }
        Handle stopped(OpenEventW(SYNCHRONIZE,FALSE,eventName(L"Stop",pid).c_str()));
        if (stopped && WaitForSingleObject(stopped.value,0) == WAIT_OBJECT_0) {
            message(L"The previous helper is still detaching or was retained after an unload failure. If it remains loaded, restart CS2 before starting again.",true); return 1;
        }
        Handle menu(OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName(L"Menu",pid).c_str()));
        if (!menu || !SetEvent(menu.value)) {
            message(L"An older helper is loaded. Press End in CS2 to unload it, then open Matictf.exe again.",true); return 1;
        }
        message(L"Matictf is running. Insert opens or hides its menu inside CS2."); return 0;
    }
    if (!module(pid,L"rendersystemdx11.dll")) {
        message(L"This build requires CS2's Direct3D 11 renderer. Remove -vulkan or launch CS2 with -dx11.",true); return 1;
    }
    Handle ready(CreateEventW(nullptr,TRUE,FALSE,eventName(L"Ready",pid).c_str()));
    Handle failed(CreateEventW(nullptr,TRUE,FALSE,eventName(L"Failed",pid).c_str()));
    if (!ready || !failed) { message(L"The startup handshake could not be created.",true); return 1; }
    ResetEvent(ready.value); ResetEvent(failed.value);
    std::wstring error;
    if (!load(pid,dll,error)) { message(error,true); return 1; }
    HANDLE events[] = {ready.value,failed.value};
    const DWORD status = WaitForMultipleObjects(2,events,FALSE,20000);
    if (status == WAIT_OBJECT_0) {
        message(L"Matictf loaded. Its menu draws inside CS2. Insert: show/hide. End: unload.");
        return 0;
    }
    message(status == WAIT_OBJECT_0+1 ? L"Internal startup failed. See internal.log next to the EXE." :
        L"Startup was not acknowledged within 20 seconds. Check internal.log before retrying.",true);
    return 1;
}
