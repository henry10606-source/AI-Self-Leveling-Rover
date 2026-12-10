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
".venv\Scripts\python.exe" -m uvicorn backend.app:app --host 0.0.0.0 --port 5000
:fail
pause
