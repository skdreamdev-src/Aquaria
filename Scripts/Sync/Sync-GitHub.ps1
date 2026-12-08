<#
.SYNOPSIS
  Publishes the repository to GitHub (skdreamdev-src/Aquaria, public): exports the masked Claude session
  transcripts into ClaudeSessions\, checks nothing private is left, commits what is pending and pushes main and
  the new release tags (Git LFS included).

.DESCRIPTION
  The owner's standing order (DEVELOPMENT_LOG.md, 2026-12-08). Runs from three places:
    - the daily Windows scheduled task "Aquaria GitHub sync" (-Reason daily);
    - the Claude Code UserPromptSubmit hook in .claude\settings.local.json (-Reason prompt);
    - after each milestone or release commit (-Reason milestone).
  Safe to run at any time: one at a time (.git\aquaria-sync.lock), nothing to do when nothing changed.
  Uncommitted work is committed as "Auto-sync" (it may be work in progress).
  It does nothing (and says so in the log) when:
    - the hold file .git\aquaria-sync.hold is younger than 12 hours: a release puts it there between packaging
      and ReleaseCheck.ps1, which needs HEAD unchanged and no uncommitted change (RELEASE_CHECKLIST.md);
    - the checkout is not on main, or a merge, rebase, cherry-pick or revert is under way.
  The checks, each of which stops the run when it fails (export_claude_sessions.py):
    - before committing: the transcripts (every one on the daily run, those git sees changed otherwise) and
      every other file git would commit, binary files included (Git LFS publishes them);
    - before pushing: everything the push would send that GitHub does not have yet: each new commit's message,
      each new file version and its path, each new tag's message. Work committed by hand is checked here too.
  An export masks only the lines added since the last one (seconds); a first export, or one after the private
  terms changed, takes about 3 minutes. Only the skdreamdev-src account is used: its token goes to git through
  the environment and a repo-local credential helper, never to disk or the log. Git never prompts (the task and
  the hook have no console to answer in). Log (UTF-8): Saved\Logs\github_sync.log.

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\Sync\Sync-GitHub.ps1 -Reason manual
#>
param(
    [string]$Reason = 'manual'
)

$ErrorActionPreference = 'Continue'
$Repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$GitDir = Join-Path $Repo '.git'
$LogDir = Join-Path $Repo 'Saved\Logs'
New-Item -ItemType Directory -Force $LogDir | Out-Null
$Log = Join-Path $LogDir 'github_sync.log'
$Owner = 'skdreamdev-src'
$RepoName = 'Aquaria'
$HoldHours = 12
$env:GIT_TERMINAL_PROMPT = '0'
$env:GCM_INTERACTIVE = 'never'

function Write-SyncLog([string]$Message) {
    $Line = "{0} [{1}] {2}" -f (Get-Date -Format 's'), $Reason, $Message
    Add-Content -Path $Log -Value $Line -Encoding utf8
    Write-Host $Line
}

# Runs a native command, logs its combined output and returns its exit code. A command that cannot be started
# returns 1 (on Windows PowerShell 5.1 it would otherwise leave the previous command's exit code behind).
function Invoke-Logged([string]$Exe, [string[]]$Arguments) {
    $global:LASTEXITCODE = 1
    try {
        $Output = & $Exe @Arguments 2>&1 | ForEach-Object { "$_" }
        $Code = $LASTEXITCODE
    } catch {
        $Output = "could not run ${Exe}: $_"
        $Code = 1
    }
    if ($Output) { Add-Content -Path $Log -Value ($Output -join [Environment]::NewLine) -Encoding utf8 }
    return $Code
}

# A release in progress: leave HEAD and the working tree alone.
$Hold = Join-Path $GitDir 'aquaria-sync.hold'
if (Test-Path $Hold) {
    $Age = (Get-Date) - (Get-Item $Hold).LastWriteTime
    if ($Age.TotalHours -lt $HoldHours) {
        Write-SyncLog ("held by .git\aquaria-sync.hold ({0:N1} h old); skipped" -f $Age.TotalHours)
        exit 0
    }
    Write-SyncLog ("ignoring a hold older than {0} h; remove .git\aquaria-sync.hold when the release is over" -f $HoldHours)
}

# One sync at a time (the hook, the schedule and a milestone push can overlap).
$LockPath = Join-Path $GitDir 'aquaria-sync.lock'
try {
    $Lock = [System.IO.File]::Open($LockPath, 'OpenOrCreate', 'ReadWrite', 'None')
} catch {
    Write-SyncLog "could not take the lock (another sync running?): $($_.Exception.Message)"
    exit 0
}

try {
    foreach ($Tool in 'python', 'git', 'gh') {
        if (-not (Get-Command $Tool -ErrorAction SilentlyContinue)) { Write-SyncLog "$Tool not found; nothing committed or pushed"; exit 1 }
    }
    $Branch = (git -C $Repo symbolic-ref --quiet --short HEAD 2>$null)
    if ($Branch -ne 'main') { Write-SyncLog "the checkout is on '$Branch', not main; skipped"; exit 0 }
    foreach ($Busy in 'MERGE_HEAD', 'CHERRY_PICK_HEAD', 'REVERT_HEAD', 'rebase-merge', 'rebase-apply') {
        if (Test-Path (Join-Path $GitDir $Busy)) { Write-SyncLog "a git operation is under way ($Busy); skipped"; exit 0 }
    }

    $Exporter = Join-Path $PSScriptRoot 'export_claude_sessions.py'
    if ((Invoke-Logged 'python' @('-I', $Exporter)) -ne 0) { Write-SyncLog 'session export failed; nothing committed or pushed'; exit 1 }
    # The daily run checks every transcript (about 2 minutes); the others, the transcripts git sees changed.
    $Scope = if ($Reason -eq 'daily') { '--verify' } else { '--verify-changed' }
    if ((Invoke-Logged 'python' @('-I', $Exporter, $Scope)) -ne 0) { Write-SyncLog 'PRIVACY CHECK FAILED (transcripts); nothing committed or pushed'; exit 1 }
    if ((Invoke-Logged 'python' @('-I', $Exporter, '--verify-tree')) -ne 0) { Write-SyncLog 'PRIVACY CHECK FAILED (files to commit); nothing committed or pushed'; exit 1 }

    if ((Invoke-Logged 'git' @('-C', $Repo, 'add', '-A')) -ne 0) { Write-SyncLog 'git add failed; nothing committed or pushed'; exit 1 }
    $Pending = @(git -C $Repo diff --cached --name-only)
    if ($Pending.Count -gt 0) {
        $Message = "Auto-sync {0} ({1})" -f (Get-Date -Format 'yyyy-MM-dd HH:mm'), $Reason
        $Body = 'Automatic publish of the working tree and the masked Claude session transcripts (DEVELOPMENT_LOG.md, 2026-12-08). May include work in progress.'
        if ((Invoke-Logged 'git' @('-C', $Repo, 'commit', '-q', '-m', $Message, '-m', $Body)) -ne 0) { Write-SyncLog 'commit failed'; exit 1 }
        Write-SyncLog ("committed {0} changed path(s)" -f $Pending.Count)
    }

    $Token = (& gh auth token -h github.com -u $Owner 2>$null)
    if ($LASTEXITCODE -ne 0 -or -not $Token) {
        Write-SyncLog "GitHub account $Owner is not signed in to the GitHub CLI; committed locally only. Fix once with: gh auth login --hostname github.com --web (signing in as $Owner)"
        exit 1
    }
    $env:GH_TOKEN = $Token
    & gh repo view "$Owner/$RepoName" --json name 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) {
        $Created = Invoke-Logged 'gh' @('repo', 'create', "$Owner/$RepoName", '--public',
            '--description', 'AQUARIA - an aquarium management simulator for Windows, Unreal Engine 5.8, built with Claude Code (sessions in ClaudeSessions/).')
        if ($Created -ne 0) { Write-SyncLog "could not create $Owner/$RepoName"; exit 1 }
        Write-SyncLog "created public repository $Owner/$RepoName"
    }
    $Remote = "https://github.com/$Owner/$RepoName.git"
    if ((git -C $Repo remote) -notcontains 'origin') { git -C $Repo remote add origin $Remote }
    elseif ((git -C $Repo remote get-url origin) -ne $Remote) { git -C $Repo remote set-url origin $Remote }

    # Repo-local credential helpers for github.com: an empty one first (it clears the global helpers, so another
    # signed-in account of the credential manager is never asked or given the token), then one that answers with
    # this account's token from the environment. Rewritten only when they are not so, and checked after.
    $HelperKey = 'credential.https://github.com.helper'
    function Test-Helpers {
        $Current = @(git -C $Repo config --local --get-all $HelperKey)
        return ($Current.Count -eq 2) -and ($Current[0] -eq '') -and ($Current[1] -match "username=$Owner") -and ($Current[1] -match 'password=\$GH_TOKEN')
    }
    if (-not (Test-Helpers)) {
        git -C $Repo config --local --unset-all $HelperKey 2>$null
        git -C $Repo config --local --add $HelperKey '""'
        git -C $Repo config --local --add $HelperKey "!f() { test `"`$1`" = get && echo username=$Owner && echo password=`$GH_TOKEN; }; f"
        if (-not (Test-Helpers)) { Write-SyncLog 'could not set the credential helpers; nothing pushed'; exit 1 }
    }

    # What GitHub has already: its main (fetched) and its tags.
    $RemoteHeads = @(git -C $Repo ls-remote --heads origin main 2>$null)
    if ($LASTEXITCODE -ne 0) { Write-SyncLog 'could not reach GitHub; nothing pushed'; exit 1 }
    $Base = 'none'
    if ($RemoteHeads.Count -gt 0) {
        if ((Invoke-Logged 'git' @('-C', $Repo, 'fetch', '--quiet', '--no-tags', 'origin', '+refs/heads/main:refs/remotes/origin/main')) -ne 0) { Write-SyncLog 'fetch failed; nothing pushed'; exit 1 }
        $Base = 'refs/remotes/origin/main'
    }
    $RemoteTags = @(git -C $Repo ls-remote --tags --refs origin 2>$null | ForEach-Object { ($_ -split "`t")[1] -replace '^refs/tags/', '' })
    if ($LASTEXITCODE -ne 0) { Write-SyncLog 'could not list the tags on GitHub; nothing pushed'; exit 1 }
    $NewTags = @(git -C $Repo tag --list 'v*' | Where-Object { $RemoteTags -notcontains $_ })

    $Pushing = git -C $Repo rev-parse --short HEAD
    $OutgoingArgs = @('-I', $Exporter, '--verify-outgoing', '--base', $Base)
    if ($NewTags.Count -gt 0) { $OutgoingArgs += @('--tags', ($NewTags -join ',')) }
    if ((Invoke-Logged 'python' $OutgoingArgs) -ne 0) { Write-SyncLog "PRIVACY CHECK FAILED (what $Pushing would publish); committed locally, nothing pushed"; exit 1 }

    # Name the commit pushed, not HEAD afterwards (a commit made during the push would be logged as pushed).
    if ((Invoke-Logged 'git' @('-C', $Repo, 'push', 'origin', "$($Pushing):refs/heads/main")) -ne 0) { Write-SyncLog 'push failed'; exit 1 }
    if ($NewTags.Count -gt 0) {
        $TagRefs = $NewTags | ForEach-Object { "refs/tags/$($_):refs/tags/$_" }
        if ((Invoke-Logged 'git' (@('-C', $Repo, 'push', 'origin') + $TagRefs)) -ne 0) { Write-SyncLog 'tag push failed'; exit 1 }
    }
    Write-SyncLog ("pushed main at {0}{1}" -f $Pushing, $(if ($NewTags.Count) { " and tag(s) " + ($NewTags -join ', ') } else { '' }))
    exit 0
} finally {
    $Lock.Close()
}
