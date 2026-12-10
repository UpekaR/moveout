"""MoveOut settings: one place for configuration.

Paths are resolved from PROJECT_ROOT, never from the current working directory.
The limits mirror engine/include/moveout/request.hpp (RequestParser); tests/test_engine_integration.py
fails if the numbers drift apart.
"""
import json
import os
import secrets
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent  # backend/ lives in the project root


def load_env(path: Path) -> None:
    """Tiny .env reader so no extra package is needed. Existing environment variables win."""
    if not path.exists():
        return
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, val = line.split("=", 1)
        os.environ.setdefault(key.strip(), val.strip().strip('"').strip("'"))


load_env(PROJECT_ROOT / ".env")


def _path_setting(env_name: str, default: Path) -> Path:
    raw = os.environ.get(env_name, "").strip()
    if not raw:
        return default
    p = Path(raw)
    return p if p.is_absolute() else PROJECT_ROOT / p


# --- secrets and external services (behaviour unchanged from v0.1) ---
SECRET_FROM_ENV = bool(os.environ.get("MOVEOUT_SECRET"))
SECRET = (os.environ.get("MOVEOUT_SECRET") or secrets.token_hex(32)).encode()
SMTP_HOST = os.environ.get("SMTP_HOST", "")
SMTP_PORT = int(os.environ.get("SMTP_PORT", "587"))
SMTP_USER = os.environ.get("SMTP_USER", "")
SMTP_PASS = os.environ.get("SMTP_PASS", "")
SMTP_FROM = os.environ.get("SMTP_FROM", SMTP_USER)
HIBP_KEY = os.environ.get("HIBP_API_KEY", "")
DEV = not SMTP_HOST  # no mail server configured -> simulated verification, code printed in the terminal

# --- OTP, sessions, scan ---
CODE_TTL = 10 * 60        # code valid for 10 minutes
SESSION_TTL = 30 * 60     # access valid for 30 minutes after verifying
MAX_TRIES = 5             # wrong guesses before the code is burned
INBOX_LIMIT = int(os.environ.get("INBOX_LIMIT", "5000"))  # newest messages to read

# --- engine bridge ---
_EXE = "moveout_engine.exe" if sys.platform == "win32" else "moveout_engine"
ENGINE_PATH = _path_setting("MOVEOUT_ENGINE", PROJECT_ROOT / "build" / _EXE)
CONFIG_DIR = _path_setting("MOVEOUT_CONFIG_DIR", PROJECT_ROOT / "config")
ENGINE_TIMEOUT_S = float(os.environ.get("MOVEOUT_ENGINE_TIMEOUT", "10"))

# Mirrors RequestParser in engine/include/moveout/request.hpp.
MAX_REQUEST_BYTES = 5 * 1024 * 1024
MAX_RESPONSE_BYTES = 10 * 1024 * 1024
MAX_EVIDENCE_ITEMS = 20000
MAX_TEXT = 300
MAX_CLASSES = 100
MAX_STATE_KEY = 100
MAX_USER_STATES = 20000

# --- analysis store (CLAUDE.md 2a item 7) ---
ANALYSIS_TTL = 30 * 60
ANALYSES_PER_OWNER = 3
ANALYSES_TOTAL = 200


# Rate limits per client IP: (requests, window in seconds).
RATE_LIMITS = {
    "inbox": (10, 600), "breaches": (20, 600), "analyze": (20, 600), "plan": (60, 600),
    "settings": (60, 600), "states": (120, 600), "report": (30, 600), "demo": (30, 600),
    "demo_breaches": (30, 600),
}

# MOVEOUT_DEMO=1 (environment or .env) opens the page in demo mode, for presentations (tools/start_demo.ps1).
DEMO_DEFAULT = os.environ.get("MOVEOUT_DEMO", "").strip() == "1"

# Used only if config/services.json cannot be read (CLAUDE.md section 10). Failing closed matters here:
# without a list, people's display names would be treated as service names.
_DEFAULT_PERSONAL = ("gmail.com", "googlemail.com", "icloud.com", "me.com", "mac.com", "outlook.com",
                     "hotmail.com", "live.com", "msn.com", "yahoo.com", "inbox.lv", "proton.me",
                     "protonmail.com", "gmx.*")


def load_personal_domains(config_dir: Path = CONFIG_DIR) -> tuple:
    """The free-mail list lives in config/services.json ("personal_domains"), shared with the engine."""
    try:
        data = json.loads((config_dir / "services.json").read_text(encoding="utf-8"))
        found = tuple(str(d).strip().lower() for d in data.get("personal_domains", []) if str(d).strip())
        return found or _DEFAULT_PERSONAL
    except (OSError, ValueError):
        return _DEFAULT_PERSONAL


PERSONAL_DOMAINS = load_personal_domains()
