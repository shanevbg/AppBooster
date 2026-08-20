#pragma once

#include <Windows.h>
#include <string>

// A snapshot of one running process, as shown in the process ListView.
struct ProcessEntry {
    DWORD pid = 0;
    std::wstring exeName;
    std::wstring exePath;
    std::wstring windowTitle;
    DWORD currentPriority = 0;
    SIZE_T memoryMB = 0;
};
