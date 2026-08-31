@ECHO OFF


SET WORKING_DIR=%~dp0
SET BUILD_DIR=%WORKING_DIR%\bin
SET SOURCE_DIR=%WORKING_DIR%\src

ECHO Working directory: %WORKING_DIR%
ECHO Building directory: %BUILD_DIR%


IF "%1"=="debug" (
    IF NOT EXIST "%BUILD_DIR%\debug\" (
        MKDIR %BUILD_DIR%\debug\
    )

    IF NOT EXIST %BUILD_DIR%\debug\d3d12 (
        MKDIR %BUILD_DIR%\debug\d3d12
        XCOPY %SOURCE_DIR%\third_party\d3d12\bin\x64\*.dll %BUILD_DIR%\debug\d3d12\ /i 
    )

    cl.exe "%SOURCE_DIR%\main.c" /GA /std:c17 /Zf /Zi /D_DEBUG /MTd /c /TC /I %SOURCE_DIR% /W3 /Fd:"%BUILD_DIR%\debug\game.pdb" /Fo:"%BUILD_DIR%\debug\game.obj"
    IF NOT EXIST %BUILD_DIR%\debug\game.obj (
        ECHO Cannot build the game
        EXIT /B 1
    )
    link.exe %BUILD_DIR%\debug\game.obj /NOLOGO /INCREMENTAL /MACHINE:X64 /DEBUG /SUBSYSTEM:WINDOWS /ILK:"%BUILD_DIR%\debug\game.ilk" /OUT:"%BUILD_DIR%\debug\game.exe" kernel32.lib user32.lib d3d12.lib dxguid.lib dxgi.lib
)

IF "%1"=="release" (
    IF NOT EXIST "%BUILD_DIR%\release\" (
        MKDIR %BUILD_DIR%\release\
    )

    IF NOT EXIST %BUILD_DIR%\release\d3d12 (
        MKDIR %BUILD_DIR%\release\d3d12
        XCOPY %SOURCE_DIR%\third_party\d3d12\bin\x64\*.dll %BUILD_DIR%\release\d3d12\ /i 
    )
    
    cl.exe "%SOURCE_DIR%\main.c" /EHa- /EHs- /GA /Qpar /O2 /std:c17 /MT /c /TC /W1 /sdl- /I "%SOURCE_DIR%" /Fd:"%BUILD_DIR%\release\game.pdb" /Fo:"%BUILD_DIR%\release\game.obj"
    IF NOT EXIST %BUILD_DIR%\release\game.obj (
        ECHO Cannot build the game
        EXIT /B 1
    )
    link.exe %BUILD_DIR%\release\game.obj /NOLOGO /INCREMENTAL /MACHINE:X64 /OPT:REF /SUBSYSTEM:WINDOWS /ILK:"%BUILD_DIR%\release\game.ilk" /OUT:"%BUILD_DIR%\release\game.exe" kernel32.lib user32.lib d3d12.lib dxguid.lib dxgi.lib
)


@ECHO ON