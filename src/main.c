__declspec(dllexport) extern const unsigned int D3D12SDKVersion = 614;
__declspec(dllexport) extern const char* D3D12SDKPath = ".\\D3D12\\";

#include "main.h"

INT WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, INT nCmdShow)
{
	BaseMainThreadEntry(EntryPoint, __argc, &lpCmdLine);
	return EXIT_SUCCESS;
}

#include "base/base_inc.c"
#include "w32_app.c"
#include "game.c"