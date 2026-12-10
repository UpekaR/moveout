# Windows setup

Tested on Windows 11 with Python 3.11.9, MinGW-w64 g++ 14.2 and Microsoft Edge. All commands run in PowerShell from
the project root (the folder that contains `README.md`).

## 1. Prerequisites

| Tool | Version | Get it |
|---|---|---|
| Python | 3.11 or newer | python.org installer; tick "Add python.exe to PATH" |
| C++ compiler | g++ 13 or newer (C++17) | MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-gcc`, then add `C:\msys64\ucrt64\bin` to PATH) or a standalone MinGW-w64 build (for example in `C:\Program Files\mingw64\bin`) |
| Git | any recent | git-scm.com |
| Microsoft Edge | preinstalled | only for `tools\check_print.py` and printing reports to PDF |

Check the toolchain:

```powershell
python --version
g++ --version
powershell -ExecutionPolicy Bypass -File tools\check_env.ps1
```

If `g++` is not found, add its `bin` folder to PATH for the current window:
`$env:PATH = "C:\Program Files\mingw64\bin;$env:PATH"`.

## 2. Install

```powershell
git clone <repository-url> moveout
cd moveout
python -m venv .venv
.venv\Scripts\Activate.ps1          # if blocked: Set-ExecutionPolicy -Scope CurrentUser RemoteSigned
pip install -r requirements.txt -r requirements-dev.txt
```

`requirements.txt` holds the runtime (FastAPI, Uvicorn). `requirements-dev.txt` adds pytest, httpx and pypdf (pypdf is
used only by the print check).

## 3. Build the engine and run the tests

```powershell
engine\build.bat                    # -> build\moveout_engine.exe and build\moveout_tests.exe, -Wall -Wextra
build\moveout_tests.exe             # C++ unit tests
python -m pytest -q                 # Python tests (use the real engine binary)
python tools\check_print.py         # HTML report -> PDF with Edge headless; checks that no text is lost
```

Optional CMake build: `cmake -S engine -B build -G "MinGW Makefiles"`, `cmake --build build`, `ctest --test-dir build`.

## 4. Run the offline demo

```powershell
powershell -ExecutionPolicy Bypass -File tools\start_demo.ps1        # add -Port 8001 to change the port
```

Open http://127.0.0.1:8000. The page starts the synthetic email demo by itself. No network, mail server, IMAP or
breach key is needed; you can unplug the network first. Stop with Ctrl+C.

## 5. Run live mode

```powershell
uvicorn backend.server:app --reload
```

Open http://localhost:8000.

- **Development mode** (no `SMTP_HOST` in `.env`): the 6-digit code is printed in this terminal, labelled
  `[SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK]`. It works only from this computer and does not prove ownership.
- **Real codes by email**: copy `.env.example` to `.env` and fill in `SMTP_HOST`, `SMTP_PORT`, `SMTP_USER`,
  `SMTP_PASS`, `SMTP_FROM`. Set `MOVEOUT_SECRET` to a long random value so anonymous sender keys stay stable.
  Optional: `HIBP_API_KEY` for the breach check (paid key from haveibeenpwned.com). Never commit `.env`.
- **Inbox scan**: needs an app password from your provider (the page shows the steps for Gmail, iCloud, Yahoo and
  inbox.lv; Outlook may refuse app passwords). It is used for one IMAP login and discarded.

## 6. Before publishing your copy

```powershell
powershell -ExecutionPolicy Bypass -File tools\check_repo_privacy.ps1 -Address you@example.com
```

It prints only file names and commit hashes. See [security.md](security.md).

## Linux and macOS

```bash
python3 -m venv .venv && source .venv/bin/activate
pip install -r requirements.txt -r requirements-dev.txt
bash engine/build.sh
./build/moveout_tests && python -m pytest -q
MOVEOUT_DEMO=1 uvicorn backend.server:app --host 127.0.0.1 --port 8000     # demo mode
```

`tools/check_print.py` looks for Edge (or `msedge` on PATH) and skips with a clear message when it is missing.

## Troubleshooting

| Symptom | Fix |
|---|---|
| Page says "The analysis engine is not built" (503) | Run `engine\build.bat`. |
| `pytest` fails with "Build the engine first" | Same: the Python tests use the real engine. |
| Garbled characters in a Markdown report redirected with `>` in Windows PowerShell 5.1 | Download the report from the page, or use the HTML format (pure ASCII). |
| `check_print.py` prints "SKIP: Microsoft Edge was not found" | Install Edge or run it on Windows. |
