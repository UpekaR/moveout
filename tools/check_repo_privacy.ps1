<#
.SYNOPSIS
  Checks the repository (working tree and full Git history) for your own identifiers and for common secrets
  before you publish it. Prints only categories, file names and commit hashes - never the matching text.

.DESCRIPTION
  Run from anywhere inside the repository:
    powershell -ExecutionPolicy Bypass -File tools\check_repo_privacy.ps1 -Address you@example.com [-Phone "+371 2000 0000"]

  The values you pass are used only in memory for matching. They are not printed, logged or written anywhere,
  and error messages never contain them. The script writes no files and changes nothing.

  What is searched:
    - tracked files and untracked files that are not ignored (they could be committed next)
    - every line added or removed in any commit on any branch (git log -p --all), and every commit message
    - author and committer email addresses of every commit (reported separately: they become public on push)
    - file names that should never be tracked (.env, mailbox exports, SMS backups, reports, PDFs outside docs/)

  Categories:
    address        your email address (case-insensitive)
    phone          your phone number: its digits with optional spaces, dots, dashes or brackets in between;
                   also its last 8 digits when the number is longer (catches the national form)
    private-key    a PEM private key header
    app-password   a quoted value of 16 lower-case letters in four groups of four, separated by spaces (Google
                   style) or dashes (Apple style), or 16 such letters assigned to a password-like name.
                   Alphabet placeholders (consecutive letters starting with a, as used by the synthetic test
                   fixtures) are listed separately as information and do not fail the check
    hex32          a 32-character hexadecimal string (API-key-like; also matches some hashes)
    hibp-key       a line in .env style that assigns a value to the HIBP key variable
    smtp-pass      a line in .env style that assigns a value to the SMTP password variable
    env-file       a tracked .env file (other than .env.example)
    sensitive-file a tracked mailbox export, SMS backup, report or PDF outside docs/

  False positives (reported, harmless after a look): 32-hex test vectors or hashes; a quoted phrase of four
  four-letter words; documentation lines in .env style with a made-up value (obvious placeholders such as
  <key>, your-key, xxx or ... and code such as settings.X or os.environ are skipped); a last-8-digit match
  inside an unrelated number.
  False negatives (not detected): secrets in binary files or files over 5 MB; an app password written without
  quotes or assignment, or in upper case; a key assigned in code rather than in .env style; an address or number written in
  another form (obfuscated, URL-encoded, split across lines, a different country prefix with fewer than 8 final
  digits in common); secrets in other formats (cloud keys with other lengths, OAuth tokens); ignored files (not
  pushed, so not checked); content of other repositories or forks.

  Exit codes: 0 nothing found, 1 something found, 2 the check could not run.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Address,
    [string]$Phone = ""
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2

function Write-Safe([string]$Text) { Write-Host $Text }

try {
    $root = (& git rev-parse --show-toplevel 2>$null)
    if ($LASTEXITCODE -ne 0 -or -not $root) { Write-Safe "Not inside a Git repository."; exit 2 }
    $root = $root.Trim()
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
    $opts = [System.Text.RegularExpressions.RegexOptions]::Compiled

    # ---- patterns (built here so this file never matches itself) ------------------------------------------
    $patterns = [ordered]@{}
    $addr = $Address.Trim()
    if ($addr -notmatch '^[^@\s]+@[^@\s]+\.[^@\s]+$') { Write-Safe "The -Address value does not look like an email address."; exit 2 }
    $patterns["address"] = New-Object System.Text.RegularExpressions.Regex ([regex]::Escape($addr)),
        ($opts -bor [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
    $digits = ($Phone -replace '\D', '')
    if ($Phone -and $digits.Length -lt 6) { Write-Safe "The -Phone value needs at least 6 digits."; exit 2 }
    if ($digits) {
        $sep = '[\s.\-()]*'
        $forms = @($digits)
        if ($digits.Length -gt 8) { $forms += $digits.Substring($digits.Length - 8) }
        $alts = $forms | ForEach-Object { '(?<!\d)' + (($_.ToCharArray() | ForEach-Object { [regex]::Escape([string]$_) }) -join $sep) + '(?!\d)' }
        $patterns["phone"] = New-Object System.Text.RegularExpressions.Regex (($alts -join '|')), $opts
    }
    $patterns["private-key"] = New-Object System.Text.RegularExpressions.Regex ('-{5}BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-{5}'), $opts
    $patterns["app-password"] = New-Object System.Text.RegularExpressions.Regex (
        '(["''])(?<v>[a-z]{4}([ -])[a-z]{4}\3[a-z]{4}\3[a-z]{4})\1|(?i:pass(?:word)?|pwd)\w*["'']?\s*[:=]\s*["'']?(?<v>[a-z]{4}[ -]?[a-z]{4}[ -]?[a-z]{4}[ -]?[a-z]{4})(?![A-Za-z])'), $opts
    $patterns["hex32"] = New-Object System.Text.RegularExpressions.Regex ('(?<![0-9A-Fa-f])[0-9a-f]{32}(?![0-9A-Fa-f])|(?<![0-9A-Fa-f])[0-9A-F]{32}(?![0-9A-Fa-f])'), $opts
    # .env style only: the variable at the start of a line (after a diff marker), a value that is neither an
    # obvious placeholder nor code (settings.X, os.environ...).
    $placeholder = '(?![<"''`]|your|xxx|\.\.\.|changeme|example|none\b|\$|[A-Za-z_]\w*[.(])'
    $envLine = '^[+\- \t]*(?:export[ \t]+)?'
    $patterns["hibp-key"] = New-Object System.Text.RegularExpressions.Regex ($envLine + 'HIBP' + '_API_KEY[ \t]*=[ \t]*' + $placeholder + '[^\s#"''`]+'), ($opts -bor [System.Text.RegularExpressions.RegexOptions]::Multiline)
    $patterns["smtp-pass"] = New-Object System.Text.RegularExpressions.Regex ($envLine + 'SMTP' + '_PASS[ \t]*=[ \t]*' + $placeholder + '[^\s#"''`]+'), ($opts -bor [System.Text.RegularExpressions.RegexOptions]::Multiline)

    $findings = New-Object 'System.Collections.Generic.SortedSet[string]'
    $placeholders = New-Object 'System.Collections.Generic.SortedSet[string]'
    function Test-AlphabetRun([string]$Value) {
        $l = ($Value -replace '[^a-z]', '')
        if ($l.Length -lt 16 -or $l[0] -ne 'a') { return $false }
        for ($i = 1; $i -lt $l.Length; $i++) { if ([int][char]$l[$i] - [int][char]$l[$i - 1] -ne 1) { return $false } }
        return $true
    }
    function Test-Text([string]$Text, [string]$Where) {
        foreach ($k in $patterns.Keys) {
            foreach ($m in $patterns[$k].Matches($Text)) {
                if ($k -eq "app-password" -and (Test-AlphabetRun $m.Groups['v'].Value)) { [void]$placeholders.Add($Where); continue }
                [void]$findings.Add("$k`t$Where")
                break
            }
        }
    }

    $sensitiveName = '(^|/)\.env(\.(?!example$)[^/]+)?$|\.(mbox|mbx|eml|emlx|pst|ost|msg)$|(^|/)(sms|calls)[-_][^/]*\.xml$|backup[^/]*\.xml$|(^|/)(MoveOut-report-|SYNTHETIC-MoveOut-|moveout-report)[^/]*$|(^|/)report\.(html|md)$|^(?!docs/).*\.pdf$'

    # ---- 1. working tree --------------------------------------------------------------------------------
    $files = @(& git -C $root ls-files --cached --others --exclude-standard)
    $scanned = 0; $skipped = 0
    foreach ($rel in $files) {
        if (-not $rel) { continue }
        if ($rel -match $sensitiveName) {
            if ($rel -match '(^|/)\.env') { [void]$findings.Add("env-file`tworking tree: $rel") }
            else { [void]$findings.Add("sensitive-file`tworking tree: $rel") }
        }
        $full = Join-Path $root $rel
        if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { continue }
        $info = Get-Item -LiteralPath $full
        if ($info.Length -gt 5MB) { $skipped++; continue }
        $bytes = [System.IO.File]::ReadAllBytes($full)
        $probe = [Math]::Min($bytes.Length, 8000)
        $binary = $false
        for ($i = 0; $i -lt $probe; $i++) { if ($bytes[$i] -eq 0) { $binary = $true; break } }
        if ($binary) { $skipped++; continue }
        Test-Text ([System.Text.Encoding]::UTF8.GetString($bytes)) "working tree: $rel"
        $scanned++
    }

    # ---- 2. history: every added or removed line, and commit messages ------------------------------------
    $commit = ""; $file = "(commit message)"; $lines = 0
    $log = & git -C $root -c core.quotepath=off log -p --all --no-color --no-ext-diff --format="commit %H%n%B"
    foreach ($line in $log) {
        $lines++
        if ($line -match '^commit ([0-9a-f]{40})$') { $commit = $Matches[1].Substring(0, 10); $file = "(commit message)"; continue }
        if ($line.StartsWith('diff --git ')) {
            $idx = $line.LastIndexOf(' b/')
            if ($idx -ge 0) { $file = $line.Substring($idx + 3) } else { $file = "(unknown file)" }
            if ($file -match $sensitiveName) {
                if ($file -match '(^|/)\.env') { [void]$findings.Add("env-file`tcommit ${commit}: $file") }
                else { [void]$findings.Add("sensitive-file`tcommit ${commit}: $file") }
            }
            continue
        }
        if ($line.StartsWith('+++ ') -or $line.StartsWith('--- ') -or $line.StartsWith('index ') -or $line.StartsWith('@@')) { continue }
        if ($file -ne "(commit message)" -and -not ($line.StartsWith('+') -or $line.StartsWith('-'))) { continue }
        Test-Text $line "commit ${commit}: $file"
    }

    # ---- 3. commit metadata (author / committer email) ----------------------------------------------------
    $meta = @(& git -C $root log --all --format="%H %ae %ce")
    $metaHits = @($meta | Where-Object { $_ -and $patterns["address"].IsMatch($_) } | ForEach-Object { $_.Substring(0, 10) })

    # ---- report (names and hashes only) -----------------------------------------------------------------
    Write-Safe "MoveOut repository privacy check"
    Write-Safe ("Values checked: address" + $(if ($digits) { ", phone number" } else { "" }) + " (not shown), plus generic secret patterns")
    Write-Safe "Working tree: $scanned text files scanned, $skipped skipped (binary or over 5 MB)"
    Write-Safe "History: $($meta.Count) commits on all branches, $lines log lines scanned"
    if ($findings.Count -eq 0) {
        Write-Safe "Content: nothing found."
    } else {
        Write-Safe "Content: $($findings.Count) finding(s) - category, then where (the matching text is never shown):"
        foreach ($f in $findings) { Write-Safe ("  " + ($f -replace "`t", "  ")) }
    }
    if ($placeholders.Count -gt 0) {
        Write-Safe "Information: alphabet-placeholder app passwords (synthetic test values, not secrets) in $($placeholders.Count) place(s):"
        foreach ($p in $placeholders) { Write-Safe "  $p" }
    }
    if ($metaHits.Count -gt 0) {
        Write-Safe "Commit metadata: your address is the author or committer email of $($metaHits.Count) commit(s), e.g. $(($metaHits | Select-Object -First 5) -join ', ')."
        Write-Safe "  It becomes public when you push. Consider a no-reply address (git config user.email) before publishing."
    } else {
        Write-Safe "Commit metadata: your address is not used as an author or committer email."
    }
    if ($findings.Count -gt 0 -or $metaHits.Count -gt 0) { exit 1 }
    exit 0
} catch {
    # Never echo the exception text: it could contain a value being matched.
    Write-Safe ("The privacy check could not complete (" + $_.Exception.GetType().Name + ").")
    exit 2
}
