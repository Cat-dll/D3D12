#ifndef _W32_APP_H_
#define _W32_APP_H_

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include "base/base_inc.h"

typedef struct w32_app_init_receipt_t W32_App_InitReceipt;
struct w32_app_init_receipt_t
{
	U64 v[1];
};

typedef struct w32_handle_t W32_Handle;
struct w32_handle_t
{
	U64 v[1];
};

typedef struct w32_app_config_t W32_App_Config;
struct w32_app_config_t
{
	U32 width;
	U32 height;
	String8 title;

	B8 is_shown;
};

typedef struct w32_app_t W32_App;
struct w32_app_t
{
	Arena* arena;
	
	SYSTEM_INFO system_info;
	String8 working_directory;
	String8 executable_directory;

	HWND window_handle;
	Vec2S32 window_size;
	B8 is_close;
	B8 is_console_open;

	LARGE_INTEGER timer_frequency;

	RAWINPUTDEVICE mouse_device;
	Vec2F32 mouse_pos;
	Vec2F32 mouse_delta;
	
	B8 keydown[256];
	B8 keypress[256];
};

global HINSTANCE w32_instance = NULL;
global W32_App *w32_app = NULL;


//////////////////////////////////////////
// ~~ cat: Main API

function W32_App_InitReceipt W32_App_Init(W32_App_Config pConfig);
function void W32_App_Tick(void);
function void W32_App_Destroy(void);


//////////////////////////////////////////
// ~~ cat: Window

function void* W32_App_GetWindowHandle(void);
function Vec2S32 W32_App_GetWindowSize(void);
function B32 W32_App_IsFocused(void);
function B32 W32_App_IsMaximized(void);
function B32 W32_App_IsClose(void);


//////////////////////////////////////////
// ~~ cat: Console

function void W32_App_AttachConsole(String8 pTitle);
function U32 W32_App_WriteToConsole(String8 pMessage);


//////////////////////////////////////////
// ~~ cat: Input

function B32 W32_App_IsKeydown(U8 pKey);
function B32 W32_App_IsKeypress(U8 pKey);
function Vec2F32 W32_App_GetMouseDelta(void);
function Vec2F32 W32_App_GetMousePos(void);
function void W32_App_SetMousePos(Vec2S32 pos);

function String8 W32_App_GetWorkingDirectory(Arena* pArena);
function String8 W32_App_GetExecutableDirectory(Arena* pArena);


//////////////////////////////////////////
// ~~ cat: File IO

function String8 W32_ReadWholeFile(String8 pFileName, Arena *pArena);


//////////////////////////////////////////
// ~~ cat: Time

function U64 W32_App_GetElapsedNanoseconds(void);

//////////////////////////////////////////
// ~~ cat: Memory

function void W32_PageCommit(void* pMemory, U64 size);
function void* W32_PageReserve(U64 size);
function void W32_PageDecommit(void* pMemory, U64 pSize);
function void W32_PageRelease(void* pMemory);

function U64 W32_PageSize(void);

#define ArenaImpl_Reserve W32_PageReserve
#define ArenaImpl_Release W32_PageRelease
#define ArenaImpl_Commit  W32_PageCommit
#define ArenaImpl_Decommit W32_PageDecommit

#endif