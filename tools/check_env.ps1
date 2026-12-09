# MoveOut - Windows environment check (Phase 0)
# Run from the project folder in the VS Code terminal (PowerShell):
#   powershell -ExecutionPolicy Bypass -File tools\check_env.ps1
# It only reads versions; it changes nothing.

$ok = $true
function Show($label, $value, $good) {
    $mark = if ($good) { "OK  " } else { "FAIL" }
    Write-Host ("[{0}] {1,-22} {2}" -f $mark, $label, $value)
}

# Python 3.10+
try {
    $py = (python --version) 2>&1
    $v = [version](($py -replace '[^\d\.]', '').Trim())
    Show "Python" $py ($v -ge [version]"3.10"); if ($v -lt [version]"3.10") { $ok = $false }
} catch { Show "Python" "not found" $false; $ok = $false }

# Virtual environment active?
$venv = if ($env:VIRTUAL_ENV) { $env:VIRTUAL_ENV } else { "not active (run .venv\Scripts\Activate.ps1)" }
Show "Virtual env" $venv ([bool]$env:VIRTUAL_ENV)

# Python packages
$pkgs = python -c "import importlib.util as u;print(' '.join(n+('=ok' if u.find_spec(n) else '=MISSING') for n in ['fastapi','uvicorn','pydantic','httpx','pytest']))" 2>&1
Show "Python packages" $pkgs (-not ($pkgs -match "MISSING"))

# C++ compiler: g++ (MSYS2/MinGW) or cl (Visual Studio)
$gpp = Get-Command g++ -ErrorAction SilentlyContinue
$cl  = Get-Command cl  -ErrorAction SilentlyContinue
if ($gpp) {
    $gv = (g++ --version | Select-Object -First 1)
    Show "C++ compiler (g++)" $gv $true
    $tmp = Join-Path $env:TEMP "moveout_c17.cpp"
    'int main(){return __cplusplus>=201703L?0:1;}' | Set-Content -Encoding ascii $tmp
    $exe = Join-Path $env:TEMP "moveout_c17.exe"
    g++ -std=c++17 $tmp -o $exe 2>&1 | Out-Null
    if (Test-Path $exe) { & $exe; Show "C++17 compile + run" ($(if ($LASTEXITCODE -eq 0) {"works"} else {"compiled but C++17 missing"})) ($LASTEXITCODE -eq 0) }
    else { Show "C++17 compile + run" "compile failed" $false; $ok = $false }
} elseif ($cl) {
    Show "C++ compiler (MSVC)" $cl.Source $true
} else {
    Show "C++ compiler" "not found - install MSYS2 g++ (see docs) or VS Build Tools" $false; $ok = $false
}

# CMake (optional) and Git
$cm = Get-Command cmake -ErrorAction SilentlyContinue
Show "CMake (optional)" ($(if ($cm) { (cmake --version | Select-Object -First 1) } else { "not found (build.bat works without it)" })) $true
$git = Get-Command git -ErrorAction SilentlyContinue
Show "Git" ($(if ($git) { git --version } else { "not found" })) ([bool]$git); if (-not $git) { $ok = $false }

# Repository state
if ($git -and (Test-Path .git)) {
    $tag = git tag --list v0.1
    Show "Git tag v0.1" ($(if ($tag) {"present"} else {"missing"})) ([bool]$tag)
    $envTracked = git ls-files .env
    Show ".env not tracked" ($(if ($envTracked) {"TRACKED - remove it!"} else {"good"})) (-not $envTracked)
}

Write-Host ""
if ($ok) { Write-Host "Environment ready for Phase 1." } else { Write-Host "Fix the FAIL lines before Phase 1." }
