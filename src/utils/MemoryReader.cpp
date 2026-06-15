#include "MemoryReader.hpp"
#include <TlHelp32.h>
#include <Psapi.h>
#include <iostream>

#include <offsets.hpp>

namespace ezcs2 {

MemoryReader::MemoryReader() : processId_(0), processHandle_(nullptr), clientBase_(0) {}

MemoryReader::~MemoryReader() { detach(); }

bool MemoryReader::attach() {
#ifdef BUILD_DLL
    HMODULE hClient = GetModuleHandleW(L"client.dll");
    if (!hClient) return false;
    clientBase_ = reinterpret_cast<uintptr_t>(hClient);
    processId_ = GetCurrentProcessId();
    processHandle_ = GetCurrentProcess();
    return true;
#else
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    
    PROCESSENTRY32W pe32;
    pe32.dwSize = sizeof(PROCESSENTRY32W);
    
    if (Process32FirstW(snapshot, &pe32)) {
        do {
            if (_wcsicmp(pe32.szExeFile, L"cs2.exe") == 0) {
                processId_ = pe32.th32ProcessID;
                break;
            }
        } while (Process32NextW(snapshot, &pe32));
    }
    CloseHandle(snapshot);
    
    if (processId_ == 0) return false;
    
    processHandle_ = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, processId_);
    if (!processHandle_) return false;
    
    clientBase_ = getModuleBase(L"client.dll");
    
    std::cout << "Attached to CS2 (PID: " << processId_ << ")" << std::endl;
    return true;
#endif
}

void MemoryReader::detach() {
    if (processHandle_) {
        CloseHandle(processHandle_);
        processHandle_ = nullptr;
    }
    processId_ = 0;
    clientBase_ = 0;
}

bool MemoryReader::isAttached() const { return processHandle_ != nullptr; }

uintptr_t MemoryReader::getModuleBase(const std::wstring& moduleName) const {
#ifdef BUILD_DLL
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(moduleName.c_str()));
#else
    if (!processHandle_) return 0;
    
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, processId_);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    
    MODULEENTRY32W me32;
    me32.dwSize = sizeof(MODULEENTRY32W);
    uintptr_t baseAddress = 0;
    
    if (Module32FirstW(snapshot, &me32)) {
        do {
            if (_wcsicmp(me32.szModule, moduleName.c_str()) == 0) {
                baseAddress = reinterpret_cast<uintptr_t>(me32.modBaseAddr);
                break;
            }
        } while (Module32NextW(snapshot, &me32));
    }
    
    CloseHandle(snapshot);
    return baseAddress;
#endif
}

uintptr_t MemoryReader::getLocalPlayerPawn() const {
    if (!clientBase_) return 0;
    uintptr_t localPlayerPawn = 0;
    read(clientBase_ + cs2_dumper::offsets::client_dll::dwLocalPlayerPawn, localPlayerPawn);
    return localPlayerPawn;
}

uintptr_t MemoryReader::getLocalPlayerController() const {
    if (!clientBase_) return 0;
    uintptr_t localPlayerController = 0;
    read(clientBase_ + cs2_dumper::offsets::client_dll::dwLocalPlayerController, localPlayerController);
    return localPlayerController;
}

// getClientBase already defined in header

} // namespace ezcs2