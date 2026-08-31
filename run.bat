@ECHO OFF

SET CONFIGURATION=%1
SET WORKING_DIR=%~dp0

PUSHD %WORKING_DIR%

IF "%CONFIGURATION%"=="release" (
    START "" /B "%WORKING_DIR%\bin\release\game.exe"
) ELSE (
    START "" /B "%WORKING_DIR%\bin\debug\game.exe"
)

POPD

@ECHO ON