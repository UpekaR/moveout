"""Bridge to the C++ engine (CLAUDE.md section 7).

Data goes through stdin only, never argv. Every request passes sanitize.assert_engine_safe first.
Logging: one line per call with exit code, duration and byte counts. Never stdin, stdout or stderr content.
"""
import json
import logging
import subprocess
import sys
import time
from pathlib import Path

from backend import settings
from backend.sanitize import assert_engine_safe

log = logging.getLogger("moveout.engine")

REQUIRED_KEYS = ("schema_version", "today", "scenario", "deadline", "identifier_type", "breach_check",
                 "verification", "synthetic", "summary", "accounts", "next_action", "identifier_note",
                 "disclaimer")

BUILD_HINT = "The analysis engine is not built. Run engine\\build.bat."


class EngineUnavailable(Exception):
    """Binary missing or not executable -> HTTP 503."""


class EngineInputError(Exception):
    """Exit 2: the engine rejected the request -> HTTP 400 (imports) or 500 (live scans)."""


class EngineFailure(Exception):
    """Exit 1 or 3, timeout, invalid or oversized output -> HTTP 500 with a generic message."""


class EngineClient:
    def __init__(self, command: list | None = None, config_dir: Path = settings.CONFIG_DIR,
                 timeout_s: float = settings.ENGINE_TIMEOUT_S):
        self.command = list(command) if command else [str(settings.ENGINE_PATH)]
        self.config_dir = Path(config_dir)
        self.timeout_s = timeout_s
        self._version: str | None = None

    def _run(self, args: list, payload: bytes | None, timeout: float) -> subprocess.CompletedProcess:
        kwargs = {}
        if sys.platform == "win32":
            kwargs["creationflags"] = subprocess.CREATE_NO_WINDOW
        try:
            return subprocess.run(self.command + args, input=payload, capture_output=True, timeout=timeout,
                                  cwd=str(settings.PROJECT_ROOT), check=False, **kwargs)
        except (FileNotFoundError, PermissionError, NotADirectoryError):
            raise EngineUnavailable(BUILD_HINT) from None
        except OSError:  # e.g. not a valid executable on this platform
            raise EngineUnavailable(BUILD_HINT) from None

    def version(self) -> str | None:
        """Runs --version once and caches the answer; None if the engine cannot run."""
        if self._version is not None:
            return self._version
        try:
            proc = self._run(["--version"], None, 5)
        except (EngineUnavailable, subprocess.TimeoutExpired):
            return None
        if proc.returncode != 0:
            return None
        out = proc.stdout.decode("utf-8", "replace").strip()
        self._version = out.split()[-1] if out else None
        return self._version

    def available(self) -> bool:
        return self.version() is not None

    def analyse(self, request: dict, identifier: str | None = None) -> dict:
        assert_engine_safe(request, identifier)  # raises PrivacyViolation before anything runs
        payload = json.dumps(request, ensure_ascii=False).encode("utf-8")
        if len(payload) > settings.MAX_REQUEST_BYTES:
            log.warning("engine request refused: %d bytes over the limit", len(payload))
            raise EngineFailure("Analysis failed.")
        start = time.perf_counter()
        try:
            proc = self._run(["--config-dir", str(self.config_dir)], payload, self.timeout_s)
        except EngineUnavailable:
            self._version = None  # the binary went away: /api/config must say so too
            raise
        except subprocess.TimeoutExpired:
            log.warning("engine timeout after %d ms, in=%dB", int((time.perf_counter() - start) * 1000),
                        len(payload))
            raise EngineFailure("Analysis failed.") from None
        ms = int((time.perf_counter() - start) * 1000)
        log.info("engine exit=%d ms=%d in=%dB out=%dB err=%dB", proc.returncode, ms, len(payload),
                 len(proc.stdout), len(proc.stderr))

        if len(proc.stdout) > settings.MAX_RESPONSE_BYTES:
            raise EngineFailure("Analysis failed.")
        try:
            data = json.loads(proc.stdout.decode("utf-8"))
        except (UnicodeDecodeError, ValueError):
            raise EngineFailure("Analysis failed.") from None

        if proc.returncode == 0:
            if not isinstance(data, dict) or data.get("schema_version") != 1 \
                    or any(k not in data for k in REQUIRED_KEYS):
                raise EngineFailure("Analysis failed.")
            wanted = request.get("reports", ["markdown"])  # the engine's default when the field is absent
            if any("report_" + f not in data for f in wanted):
                raise EngineFailure("Analysis failed.")
            return data
        if proc.returncode == 2:
            message = data.get("error") if isinstance(data, dict) else None
            raise EngineInputError(message if isinstance(message, str) and message else "Invalid request.")
        if proc.returncode == 3:
            raise EngineFailure("Engine configuration error — check config/.")
        raise EngineFailure("Analysis failed.")
