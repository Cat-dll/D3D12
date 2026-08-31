#include "w32_app.h"

////////////////////////////////////
// ~~ Win32 Constants

CONST CHAR WIN32_CLASS_NAME[] = "CATDLL-GAME";
CONST DWORD  WIN32_WINDOW_STYLE = (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);

/// ////////////////////////////////

typedef U32(*WIN32_TIMEBEGINPERIOD_PROC)(UINT);

internal LRESULT CALLBACK W32_WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg)
	{
		case WM_CLOSE:
		case WM_QUIT:
		case WM_DESTROY:
			w32_app->is_close = TRUE;
			break;

		case WM_SIZE:
		{
			if (wParam == SIZE_RESTORED)
			{
				w32_app->window_size.x = GET_X_LPARAM(lParam);
				w32_app->window_size.y = GET_Y_LPARAM(lParam);
			}
			break;
		}
		
		case WM_KEYDOWN:
		case WM_KEYUP:
		{
			B8 is_down = !(lParam & (1ULL << 31));
			B8 was_down = !!(lParam & (1ULL << 32));

			if (wParam < ArrayCount(w32_app->keydown))
			{
				w32_app->keydown[wParam] = is_down;
				w32_app->keypress[wParam] = is_down && !was_down;
			}
			break;
		}

		case WM_MOUSEMOVE:
			w32_app->mouse_pos.x = GET_X_LPARAM(lParam);
			w32_app->mouse_pos.y = GET_Y_LPARAM(lParam);
			break;

		default: return DefWindowProcA(hWnd, uMsg, wParam, lParam);
	}

	return 0;
}

internal String8 W32_App_AllocExecutableDirectory(Arena* pArena)
{
	U8* buffer = PushArrayNoZero(pArena, U8, Kilobytes(2));
	String8 str = Str8(buffer, GetModuleFileNameA(NULL, buffer, Kilobytes(2)) + 1);
	
	str = Str8PathChopPastLastSlash(str);
	str.str[str.size] = '\0';

	return str;
}

internal String8 W32_App_AllocWorkingDirectory(Arena* pArena)
{
	DWORD cwd_size = GetCurrentDirectoryA(0, NULL);
	U8* buffer = PushArrayNoZero(pArena, U8, cwd_size);

	GetCurrentDirectoryA(cwd_size, buffer);
	return Str8(buffer, cwd_size);
}

internal void W32_App_InitWindow(W32_App_Config* pConfig)
{
	WNDCLASSEXA window_class =
	{
		.cbSize = sizeof(WNDCLASSEX),
		.hCursor = LoadCursor(NULL, IDC_ARROW),
		.hIcon = LoadIcon(NULL, IDI_APPLICATION),
		.hInstance = w32_instance,
		.lpfnWndProc = W32_WndProc,
		.lpszClassName = WIN32_CLASS_NAME,
		.style = CS_HREDRAW | CS_VREDRAW,
	};
	RegisterClassExA(&window_class);
	

	RECT window_rect = { 0, 0, pConfig->width, pConfig->height };
	{
		AdjustWindowRect(&window_rect, WIN32_WINDOW_STYLE, FALSE);

		window_rect.right -= window_rect.left;
		window_rect.bottom -= window_rect.top;

		window_rect.left = GetSystemMetrics(SM_CXSCREEN) / 2 - window_rect.right / 2;
		window_rect.top = GetSystemMetrics(SM_CYSCREEN) / 2 - window_rect.bottom / 2;
	}

	w32_app->window_handle = CreateWindowExA(0, WIN32_CLASS_NAME, pConfig->title.str, WIN32_WINDOW_STYLE, window_rect.left, window_rect.top, window_rect.right, window_rect.bottom, FALSE, FALSE, w32_instance, NULL);

	UpdateWindow(w32_app->window_handle);
	ShowWindow(w32_app->window_handle, pConfig->is_shown ? SW_SHOW : SW_HIDE);
}

function W32_App_InitReceipt W32_App_Init(W32_App_Config pConfig)
{
	W32_App_InitReceipt receipt = { 0 };

	if (!IsMainThread() && w32_app == NULL)
		return receipt;

	w32_instance = GetModuleHandleA(NULL);
	
	Arena* arena = ArenaAlloc(Megabytes(1));
	w32_app = PushStruct(arena, W32_App);
	{
		w32_app->arena = arena;
		GetSystemInfo(&w32_app->system_info);
		QueryPerformanceFrequency(&w32_app->timer_frequency);
	
		w32_app->executable_directory = W32_App_AllocExecutableDirectory(arena);
		w32_app->working_directory = W32_App_AllocWorkingDirectory(arena);

		w32_app->mouse_device.usUsagePage = 0x01;          // HID_USAGE_PAGE_GENERIC
		w32_app->mouse_device.usUsage = 0x02;              // HID_USAGE_GENERIC_MOUSE
		w32_app->mouse_device.dwFlags = 0;   
		w32_app->mouse_device.hwndTarget = 0;              // everywhere
		RegisterRawInputDevices(&w32_app->mouse_device, 1, sizeof(RAWINPUTDEVICE));

		{
			HMODULE winmm = LoadLibraryA("Winmm.dll");
			WIN32_TIMEBEGINPERIOD_PROC timeBeginPeriod_func = (WIN32_TIMEBEGINPERIOD_PROC)GetProcAddress(winmm, "timeBeginPeriod");
			
			timeBeginPeriod_func(1);

			FreeLibrary(winmm);
		}

		W32_App_InitWindow(&pConfig);

		w32_app->is_console_open = FALSE;
	}

	return receipt;
}

function void W32_App_Tick(void)
{
	local_persist Vec2F32 old_mouse_pos = { 0 };

	old_mouse_pos = w32_app->mouse_pos;

	if (!IsMainThread()) // NOTE: Can't update on other than main thread
		return;

	MSG msg;

	while (PeekMessage(&msg, w32_app->window_handle, 0, 0, PM_REMOVE))
	{
		DispatchMessage(&msg);
		TranslateMessage(&msg);
	}

	//MemoryZeroArray(w32_app->keypress);
	w32_app->mouse_delta.x = w32_app->mouse_pos.x - old_mouse_pos.x;
	w32_app->mouse_delta.y = w32_app->mouse_pos.y - old_mouse_pos.y;
}

function void W32_App_Destroy(void)
{
	if (w32_app)
	{
		DestroyWindow(w32_app->window_handle);
		UnregisterClass(WIN32_CLASS_NAME, w32_instance);
	}
}

function U64 W32_App_GetElapsedNanoseconds(void)
{
	LARGE_INTEGER ticks = { 0 };
	QueryPerformanceCounter(&ticks);

	return ticks.QuadPart * NanosecondPerSecond / w32_app->timer_frequency.QuadPart;
}

function void W32_App_AttachConsole(String8 pTitle)
{
	if (w32_app->is_console_open)
		return;
	AllocConsole();
	SetConsoleTitleA((LPCSTR)pTitle.str);

	w32_app->is_console_open = TRUE;
}

function U32 W32_App_WriteToConsole(String8 pMessage)
{
	DWORD written = 0;
	if (!w32_app->is_console_open)
		return written;
		
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), pMessage.str, (DWORD)pMessage.size, &written, NULL);

	return written;
}

//////////////////////////////////////////
// ~~ cat: Window

function void* W32_App_GetWindowHandle(void)
{
	return (void*)w32_app->window_handle;
}

function Vec2S32 W32_App_GetWindowSize(void)
{
	return w32_app->window_size;
}

function B32 W32_App_IsFocused(void)
{
	return GetForegroundWindow() == w32_app->window_handle;
}

function B32 W32_App_IsMaximized(void)
{
	return IsZoomed(w32_app->window_handle);
}

function B32 W32_App_IsShown(void)
{
	return IsWindowVisible(w32_app->window_handle);
}

function B32 W32_App_IsClose(void)
{
	return w32_app->is_close;
}

///////////////////////////////////////////
// ~~ cat: File IO

function String8 W32_ReadWholeFile(String8 pFileName, Arena *pArena)
{
	String8 result = { 0 };

	HANDLE file_handle = INVALID_HANDLE_VALUE;

	file_handle = CreateFile(pFileName.str, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file_handle == NULL)
		return result;
	
	result.size = GetFileSize(file_handle, NULL);
	result.str = (LPBYTE)ArenaPushNoZero(pArena, result.size + 1);
	
	if (result.str)
	{
		result.str[result.size] = '\0';
		ReadFile(file_handle, result.str, (DWORD)result.size, (LPDWORD)&result.size, NULL);
	}

	--result.size;	
	return result;
}

//////////////////////////////////////////
// ~~ cat: Input

function B32 W32_App_IsKeydown(U8 pKey)
{
	return w32_app->keydown[pKey];
}

function B32 W32_App_IsKeypress(U8 pKey)
{
	return w32_app->keypress[pKey];
}

function Vec2F32 W32_App_GetMouseDelta(void)
{
	return w32_app->mouse_delta;
}

function Vec2F32 W32_App_GetMousePos(void)
{
	return w32_app->mouse_pos;
}

function void W32_App_SetMousePos(Vec2S32 pos)
{
	POINT point = { pos.x, pos.y };
	ClientToScreen(w32_app->window_handle, &point);
	SetCursorPos(point.x, point.y);

	w32_app->mouse_pos.x = pos.x;
	w32_app->mouse_pos.y = pos.y;
}

function String8 W32_App_GetWorkingDirectory(Arena* pArena)
{
	return PushStr8Copy(pArena, w32_app->working_directory);
}

function String8 W32_App_GetExecutableDirectory(Arena* pArena)
{
	return PushStr8Copy(pArena, w32_app->executable_directory);
}

function void W32_PageCommit(void* pMemory, U64 size)
{
	if (pMemory)
		VirtualAlloc(pMemory, size, MEM_COMMIT, PAGE_READWRITE);
}

function void* W32_PageReserve(U64 size)
{
	return VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
}

function void W32_PageDecommit(void* pMemory, U64 pSize)
{
	VirtualFree(pMemory, pSize, MEM_DECOMMIT);
}
function void W32_PageRelease(void* pMemory)
{
	if (pMemory)
		VirtualFree(pMemory, 0, MEM_RELEASE);
}

function U64 W32_PageSize(void)
{
	return w32_app->system_info.dwPageSize;
}