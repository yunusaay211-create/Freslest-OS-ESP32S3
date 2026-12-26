@echo off
setlocal EnableExtensions DisableDelayedExpansion

if not exist "%~dp0tools\video_donustur_gui.py" (
    echo Donusturucu bulunamadi. ZIP dosyasinin tamamini bir klasore cikar.
    goto :failed
)

where py.exe >nul 2>&1
if errorlevel 1 goto :try_python
py.exe -3 -c "import tkinter" >nul 2>&1
if errorlevel 1 goto :try_python
py.exe -3 "%~dp0tools\video_donustur_gui.py" -- "%~1"
set "VIDEO_RESULT=%ERRORLEVEL%"
goto :finish

:try_python
where python.exe >nul 2>&1
if errorlevel 1 goto :missing_python
python.exe -c "import tkinter" >nul 2>&1
if errorlevel 1 goto :missing_python
python.exe "%~dp0tools\video_donustur_gui.py" -- "%~1"
set "VIDEO_RESULT=%ERRORLEVEL%"
goto :finish

:missing_python
echo Pencere icin Tcl/Tk destekli Python 3 gerekiyor.
echo Gerekirse python.org kurucusundan Tcl/Tk ozelligini ekle.
:failed
set "VIDEO_RESULT=1"

:finish
if "%VIDEO_RESULT%"=="0" exit /b 0
echo.
echo Pencere acilamadi. Hata mesaji yukarida.
pause
exit /b %VIDEO_RESULT%
