@echo off
rem Training area server: creates .venv on first run, then starts uvicorn on port 8090 (override: run_server.bat 9090)
setlocal
cd /d "%~dp0"
rem Defaults. The port is also in area_settings.py, Tools\geosync_paths.py and the game's AreaServerUrl.
set DEFAULT_PORT=8090
set BIND=0.0.0.0
set APP=main:app
set VENV_PYTHON=.venv\Scripts\python.exe
set WHEELS=wheels
set REQUIREMENTS=requirements.txt

set PORT=%1
if "%PORT%"=="" set PORT=%DEFAULT_PORT%

if not exist "%VENV_PYTHON%" (
    echo [setup] creating .venv
    python -m venv .venv || exit /b 1
    rem Closed network: put wheels from "pip download -r requirements.txt -d wheels" in .\wheels first
    if exist "%WHEELS%" (
        %VENV_PYTHON% -m pip install --no-index --find-links %WHEELS% -r %REQUIREMENTS% || exit /b 1
    ) else (
        %VENV_PYTHON% -m pip install -r %REQUIREMENTS% || exit /b 1
    )
)

echo Swagger UI: http://localhost:%PORT%/docs
%VENV_PYTHON% -m uvicorn %APP% --host %BIND% --port %PORT%
