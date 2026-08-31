#ifndef _MAIN_H_
#define _MAIN_H_

#define EPSILON ((F32)(0.00001F))
#define QOI_IMPLEMENTATION

#include "base/base_inc.h"
#include "third_party/qoi.h"
#include "w32_app.h"

#undef UNICODE
#include <windows.h>
#include <windowsx.h>



function void EntryPoint(CmdLine *pCmdLine);

#endif