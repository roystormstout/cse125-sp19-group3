@echo off
setlocal
cd /d "%~dp0rendering\CSE125G3" || exit /b 1
if exist "..\x64\Release\CSE125G3.exe" goto play
set "MSBUILD="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\**\Bin\MSBuild.exe`) do set "MSBUILD=%%i"
if not defined MSBUILD (
    echo Install Visual Studio with Desktop development with C++.
    goto failed
)
"%MSBUILD%" ..\CSE125G3.sln -restore -p:RestorePackagesConfig=true -p:Configuration=Release -p:Platform=x64 -verbosity:minimal || goto failed

:play
if exist "..\x64\Release\libgallium_wgl.dll" set "GALLIUM_DRIVER=llvmpipe"
set "MODE=menu"
if /i "%~1"=="local" set "MODE=local"
if /i "%~1"=="solo" set "MODE=local"
if /i "%~1"=="practice" set "MODE=practice"
if /i "%~1"=="spectate" set "MODE=spectate"
if /i "%~1"=="host" set "MODE=host"
if /i "%~1"=="join" set "MODE=join"
if /i "%~1"=="server" set "MODE=server"
set "KILLSTREAK_LAUNCHER=1"
if "%MODE%"=="host" goto online
if "%MODE%"=="join" goto online
if "%MODE%"=="server" goto online
set "REPLAY="
:match
"..\x64\Release\CSE125G3.exe" %MODE% %REPLAY%
set "RESULT=%ERRORLEVEL%"
if "%RESULT%"=="40" (
    set "REPLAY="
    goto match
)
if %RESULT% geq 41 if %RESULT% leq 44 (
    set /a REPLAY=RESULT-40
    goto match
)
if not "%RESULT%"=="0" goto failed
exit /b 0

:online
"..\x64\Release\CSE125G3.exe" %MODE% "%~2"
goto onlineResult

:newAddress
"..\x64\Release\CSE125G3.exe" join
:onlineResult
if "%ERRORLEVEL%"=="45" goto newAddress
if errorlevel 1 goto failed
exit /b 0

:failed
pause
exit /b 1
