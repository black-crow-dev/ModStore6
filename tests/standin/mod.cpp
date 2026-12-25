#include <windows.h>
extern "C" __declspec(dllexport) int number() { return 7; }
BOOL WINAPI DllMain(HINSTANCE, DWORD, void*) { return TRUE; }
