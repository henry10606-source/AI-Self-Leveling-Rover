@echo off
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
  py -3.11 -m venv .venv
  if errorlevel 1 goto fail
)
".venv\Scripts\python.exe" -m pip install -r requirements.txt
if errorlevel 1 goto fail
echo Dashboard: http://127.0.0.1:5000
echo Start Ollama separately, run ollama pull gemma4:e2b before inference.
set "DESKPILOT_BIND=127.0.0.1"
if /i "%DESKPILOT_MODE%"=="hardware" set "DESKPILOT_BIND=0.0.0.0"
".venv\Scripts\python.exe" -m uvicorn backend.app:app --host %DESKPILOT_BIND% --port 5000
:fail
pause
