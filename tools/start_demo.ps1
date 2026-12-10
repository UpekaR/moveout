# Starts MoveOut in demo mode for presentations: synthetic data only, bound to this computer.
# Usage (from the project root):  powershell -ExecutionPolicy Bypass -File tools\start_demo.ps1 [-Port 8000]
# Works with the network unplugged. Open http://127.0.0.1:<Port> afterwards. Stop with Ctrl+C.
param([int]$Port = 8000)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$python = Join-Path $root ".venv\Scripts\python.exe"
if (-not (Test-Path $python)) { $python = "python" }
if (-not (Test-Path (Join-Path $root "build\moveout_engine.exe"))) {
    Write-Host "The analysis engine is not built. Run engine\build.bat first." -ForegroundColor Red
    exit 1
}

$env:MOVEOUT_DEMO = "1"   # the page opens in demo mode (/api/config -> demo_default)
Write-Host "MoveOut demo mode: synthetic data only. Open http://127.0.0.1:$Port" -ForegroundColor Yellow
& $python -m uvicorn backend.server:app --host 127.0.0.1 --port $Port
