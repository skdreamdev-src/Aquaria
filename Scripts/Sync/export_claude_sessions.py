"""Copies this project's Claude Code session transcripts into ClaudeSessions/, with private data masked, and checks
what the sync would publish.

The owner asked for the source and the Claude sessions to be published on GitHub (skdreamdev-src/Aquaria,
public; DEVELOPMENT_LOG.md, 2026-12-08). Before anything is written into the repository, these are replaced:
  * e-mail addresses -> [redacted-email], except Anthropic's no-reply address and the owner's GitHub no-reply
    address (another account's no-reply address is masked: its number identifies the account);
  * GitHub tokens (ghp_/gho_/ghu_/ghs_/ghr_/github_pat_), Anthropic API keys and AWS access key IDs ->
    [redacted-token];
  * Unreal AndroidFileServer SecurityToken values -> SecurityToken=[redacted]; any other standalone 32-digit
    hex string, upper or lower case (Unreal logs its machine and login ids in lower case) -> [redacted-hex32];
  * PEM and PGP private keys -> [redacted-private-key];
  * private terms, in any case -> [redacted]:
      - the signed-in Claude account's e-mail and its user name (~/.claude.json);
      - the names and descriptions of the owner's private GitHub repositories, read from GitHub at each run as
        skdreamdev-src (a long description also by its first DESCRIPTION_PREFIX characters, in case it was
        printed cut short);
      - the other GitHub accounts signed in to the GitHub CLI;
      - every line of ~/.meridian-sync/redact-terms.txt and ~/.aquaria-sync/redact-terms.txt;
      - every term masked before (~/.aquaria-sync/remembered-terms.json), so a renamed or deleted private
        repository, a signed-out account or an unreadable ~/.claude.json never unmasks a term.
    These files are kept outside the repository, so the terms themselves are never published. A term is also
    matched as it reads escaped once or twice in JSON and, if it is not ASCII, as Windows code pages garble it.
    A term shorter than SHORT_TERM characters is matched as a whole word only. A JSON key that is exactly a term
    (a word of Claude Code's own format, such as "content") is left, so the transcript keeps its structure.
  * a number and a '+' left just before a mask (a no-reply address's account number) are dropped.
The checks look for the same things; in a binary file (a NUL in its first 8000 bytes, as git decides) they leave
out e-mail addresses that are not private terms, since random bytes read as addresses there.
If the private repositories cannot be read, nothing is exported or checked (exit 1): the mask would be incomplete.
When a term is added, every transcript is masked again, those whose source Claude Code has since deleted
included; commits already published keep the term.

A transcript larger than PART_BYTES is written as numbered parts (<name>.part001.jsonl, ...), cut at line ends:
GitHub refuses files over 100 MB. Transcripts only grow at their end, so each export masks only the lines added
since the last one (the offsets are kept in .git/aquaria-sync-state.json, outside the published tree), and a
finished part never changes. A transcript that shrank or whose first 64 KB changed, or whose outputs are not as
recorded, is exported again whole. Every raw pattern stays within a line, and a line that was valid JSON and is
not after masking is masked again on its decoded strings, so each exported line stays valid JSON.

Usage: python -I Scripts/Sync/export_claude_sessions.py [--source DIR] [--dest DIR]
       python -I Scripts/Sync/export_claude_sessions.py --verify [--dest DIR]   (every exported transcript)
       python -I Scripts/Sync/export_claude_sessions.py --verify-changed       (the transcripts git sees changed)
       python -I Scripts/Sync/export_claude_sessions.py --verify-tree          (the other files git would commit)
       python -I Scripts/Sync/export_claude_sessions.py --verify-outgoing --base <ref|none> [--tags v1,v2]
                                       (every object, path and message a push of HEAD and those tags would send)
       python -I Scripts/Sync/export_claude_sessions.py --self-test
"""

from __future__ import annotations

import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CLAUDE_PROJECTS = Path.home() / ".claude" / "projects"
DEFAULT_DEST = REPO_ROOT / "ClaudeSessions"
STATE_FILE = REPO_ROOT / ".git" / "aquaria-sync-state.json"
OWNER = "skdreamdev-src"
SYNC_HOME = Path.home() / ".aquaria-sync"
TERMS_FILES = (Path.home() / ".meridian-sync" / "redact-terms.txt", SYNC_HOME / "redact-terms.txt")
REMEMBERED_TERMS = SYNC_HOME / "remembered-terms.json"
CLAUDE_CONFIG = Path.home() / ".claude.json"
PART_BYTES = 40 * 1024 * 1024
BLOCK_BYTES = 8 * 1024 * 1024
HEAD_BYTES = 64 * 1024
MIN_TERM = 3
SHORT_TERM = 5
DESCRIPTION_PREFIX = 30
RULES_VERSION = 6  # Raise when the masking rules change: every transcript is then exported again.

# The start of a word, or just after a JSON escape such as \n (whose letter would otherwise hide the start).
WORD_START = r"(?:(?<![A-Za-z0-9])|(?<=\\[nrtbf]))"
EMAIL_RE = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
OWNER_NOREPLY_RE = re.compile(r"(?:[0-9]+\+)?" + re.escape(OWNER) + r"@users\.noreply\.github\.com", re.IGNORECASE)
ALLOWED_EMAILS = {"noreply@anthropic.com"}
NOREPLY_ID_LEFT_RE = re.compile(r"[0-9]+\+\[redacted")  # a no-reply address whose account was masked, not its number
TOKEN_RE = re.compile(r"gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|sk-ant-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16}")
AFS_TOKEN_RE = re.compile(r"(SecurityToken=)[0-9A-Fa-f]{16,}")
HEX32_RE = re.compile(WORD_START + r"(?:[0-9A-F]{32}|[0-9a-f]{32})(?![0-9A-Za-z])")
KEY_HEAD = r"-----BEGIN [A-Z ]*PRIVATE KEY(?: BLOCK)?-----"
KEY_TAIL = r"-----END [A-Z ]*PRIVATE KEY(?: BLOCK)?-----"
# In a JSONL line: from the BEGIN marker to its END marker within the same JSON string, or, with no END there, to the
# string's end. An escape (\" or \\ or \n) is taken whole, so a match never ends inside one or leaves its string.
JSON_STRING_CHAR = r'(?:[^\n"\\]|\\.)'
PRIVATE_KEY_RE = re.compile(KEY_HEAD + "(?:" + JSON_STRING_CHAR + "*?" + KEY_TAIL + "|" + JSON_STRING_CHAR + "*)")
# In a decoded string, where a key's lines are real lines.
PRIVATE_KEY_TEXT_RE = re.compile(KEY_HEAD + "(?:.*?" + KEY_TAIL + "|.*)", re.DOTALL)
PRIVATE_KEY_MARK_RE = re.compile(KEY_HEAD)


class TermsError(RuntimeError):
    pass


def default_source() -> Path:
    """Claude Code's folder for this checkout: the repository's path with every character other than a letter or
    digit made a '-' (the drive letter's case may differ)."""
    name = re.sub(r"[^A-Za-z0-9]", "-", str(REPO_ROOT))
    if CLAUDE_PROJECTS.is_dir():
        for folder in CLAUDE_PROJECTS.iterdir():
            if folder.name.lower() == name.lower():
                return folder
    return CLAUDE_PROJECTS / name


def github_terms() -> list[str]:
    """The owner's private repositories (names and descriptions) and the other GitHub CLI accounts."""
    terms: list[str] = []
    status = subprocess.run(["gh", "auth", "status", "-h", "github.com"], capture_output=True, text=True,
                            encoding="utf-8", errors="replace")
    for account in re.findall(r"account (\S+)", status.stdout + status.stderr):
        if account.lower() != OWNER.lower():
            terms.append(account)
    token = subprocess.run(["gh", "auth", "token", "-h", "github.com", "-u", OWNER], capture_output=True, text=True)
    if token.returncode != 0 or not token.stdout.strip():
        raise TermsError(f"{OWNER} is not signed in to the GitHub CLI")
    listing = subprocess.run(["gh", "repo", "list", OWNER, "--visibility", "private", "--limit", "1000", "--json", "name,description"],
                             capture_output=True, text=True, encoding="utf-8", errors="replace",
                             env={**os.environ, "GH_TOKEN": token.stdout.strip()})
    if listing.returncode != 0:
        raise TermsError(f"could not list {OWNER}'s private repositories: {listing.stderr.strip()[:200]}")
    for repo in json.loads(listing.stdout):
        terms.append(repo["name"])
        description = (repo.get("description") or "").strip()
        if description:
            terms.append(description)
            if len(description) > DESCRIPTION_PREFIX + 10:
                terms.append(description[:DESCRIPTION_PREFIX])
    return terms


def remember_terms(current: list[str], path: Path = REMEMBERED_TERMS) -> list[str]:
    """current with every term remembered before; the file is updated when a term is new. An unreadable file stops
    the run rather than forget what it held."""
    try:
        known = json.loads(path.read_text(encoding="utf-8"))
        if not isinstance(known, list) or not all(isinstance(t, str) for t in known):
            raise ValueError("not a list of strings")
    except FileNotFoundError:
        known = []
    except (OSError, ValueError) as error:
        raise TermsError(f"the remembered terms ({path}) cannot be read: {error}") from error
    union = sorted(set(known) | set(current))
    if union != sorted(set(known)):
        path.parent.mkdir(parents=True, exist_ok=True)
        temporary = path.with_name(path.name + ".tmp")
        temporary.write_text(json.dumps(union, ensure_ascii=False, indent=0), encoding="utf-8")
        os.replace(temporary, path)
    return union


def load_private_terms() -> list[str]:
    terms: list[str] = []
    try:
        account = json.loads(CLAUDE_CONFIG.read_text(encoding="utf-8")).get("oauthAccount") or {}
        email = account.get("emailAddress") or ""
        if email:
            terms += [email, email.split("@", 1)[0]]
    except (OSError, ValueError):
        pass  # Claude Code rewrites the file now and then; the remembered terms still hold the address.
    for terms_file in TERMS_FILES:
        if terms_file.is_file():
            terms += [line.strip() for line in terms_file.read_text(encoding="utf-8").splitlines()
                      if line.strip() and not line.strip().startswith("#")]
    terms += github_terms()
    # This repository's own name and owner are public; never mask them.
    public = {OWNER.lower(), "aquaria"}
    current = [t for t in terms if len(t) >= MIN_TERM and t.lower() not in public]
    return [t for t in remember_terms(current) if t.lower() not in public]


def term_variants(term: str) -> set[str]:
    """term as it may read in a transcript: as is, escaped once or twice in JSON (with and without \\u escapes)
    and, when it is not ASCII, as UTF-8 bytes read in a Windows code page."""
    once = {term, json.dumps(term, ensure_ascii=False)[1:-1], json.dumps(term)[1:-1]}
    variants = once | {json.dumps(v, ensure_ascii=False)[1:-1] for v in once}
    if not term.isascii():
        for codec in ("cp1252", "cp850", "cp437"):
            try:
                variants.add(term.encode("utf-8").decode(codec))
            except UnicodeDecodeError:
                pass
    return {v for v in variants if v}


def email_allowed(match: re.Match[str]) -> tuple[bool, str]:
    """Whether the address matched may stay, and the escape letter it took from a JSON escape (\\n...) if any."""
    address, lead = match.group(0), ""
    if match.start() > 0 and match.string[match.start() - 1] == "\\" and address[0] in "nrtbf":
        lead, address = address[0], address[1:]
    return address.lower() in ALLOWED_EMAILS or OWNER_NOREPLY_RE.fullmatch(address) is not None, lead


class Masker:
    """Masks the private terms and the private patterns. A text is first scanned for each term with a plain
    search, and only the terms found are matched as a pattern: one pattern of every term costs ~0.8 s a MB."""

    def __init__(self, terms: list[str]):
        variants = {v for t in terms for v in term_variants(t)}
        unique = sorted({v.lower(): v for v in variants}.values(), key=len, reverse=True)
        self.terms = [(t, t.lower()) for t in unique]
        self.lowered = {lowered for _, lowered in self.terms}
        self.digest = hashlib.sha256(json.dumps([RULES_VERSION, sorted(self.lowered)]).encode()).hexdigest()

    def pattern(self, text: str) -> re.Pattern[str] | None:
        lowered = text.lower()
        found = [t for t, l in self.terms if l in lowered]  # Longest first: an e-mail before its user name.
        if not found:
            return None
        bodies = [WORD_START + re.escape(t) + "(?![A-Za-z0-9])" if len(t) < SHORT_TERM else re.escape(t) for t in found]
        term = "(?:" + "|".join(bodies) + ")"
        # Any match but a whole JSON key ("term": ...).
        return re.compile(r'(?<!")' + term + "|" + term + r'(?!"\s*:)', re.IGNORECASE)

    def redact(self, text: str, json_lines: bool = True) -> str:
        """Masks text: JSONL (json_lines) or a decoded string. See redact_jsonl, which keeps every line valid JSON."""
        text = (PRIVATE_KEY_RE if json_lines else PRIVATE_KEY_TEXT_RE).sub("[redacted-private-key]", text)
        text = TOKEN_RE.sub("[redacted-token]", text)
        text = AFS_TOKEN_RE.sub(r"\1[redacted]", text)
        text = HEX32_RE.sub("[redacted-hex32]", text)

        def replace_email(match: re.Match[str]) -> str:
            allowed, lead = email_allowed(match)
            return match.group(0) if allowed else lead + "[redacted-email]"

        # Addresses before terms: a masked account name would leave its no-reply address's number behind.
        text = EMAIL_RE.sub(replace_email, text)
        pattern = self.pattern(text)
        if pattern is not None:
            text = pattern.sub("[redacted]", text)
        # A number still in front of a mask (an address split across an escape, or one quoted in a test): drop it.
        return NOREPLY_ID_LEFT_RE.sub("[redacted", text)

    def redact_value(self, value):
        """A parsed JSON value with every string in it masked (a key, unless it is exactly a term)."""
        if isinstance(value, str):
            return self.redact(value, json_lines=False)
        if isinstance(value, list):
            return [self.redact_value(item) for item in value]
        if isinstance(value, dict):
            return {(key if key.lower() in self.lowered else self.redact(key, json_lines=False)): self.redact_value(item)
                    for key, item in value.items()}
        return value

    def redact_jsonl(self, text: str) -> str:
        """Masks JSONL text (whole lines). A pattern matched in the raw text can split a JSON escape, so a line that
        was valid JSON and no longer is gets masked again on its decoded strings and written back as JSON."""
        masked = self.redact(text)
        if masked == text:
            return masked
        before, after = text.split("\n"), masked.split("\n")
        if len(before) != len(after):  # Every raw pattern is meant to stay within a line.
            raise RuntimeError("masking changed the number of lines")
        for index, (original, line) in enumerate(zip(before, after)):
            if line != original and not is_json(line) and is_json(original):
                # ASCII escapes: a lone surrogate, which json accepts, could not be written as UTF-8.
                after[index] = json.dumps(self.redact_value(json.loads(original)), separators=(",", ":"))
        return "\n".join(after)

    def problems(self, text: str, transcript: bool, emails: bool = True) -> int:
        """The private matches in text. emails=False leaves out addresses other than the private terms (in a binary
        file random bytes read as addresses; the owner's address is a private term, so it is still found)."""
        pattern = self.pattern(text)
        found = len(pattern.findall(text)) if pattern is not None else 0
        if emails:
            found += sum(1 for m in EMAIL_RE.finditer(text) if not email_allowed(m)[0])
        found += len(TOKEN_RE.findall(text)) + len(PRIVATE_KEY_MARK_RE.findall(text)) + len(AFS_TOKEN_RE.findall(text))
        found += len(NOREPLY_ID_LEFT_RE.findall(text))
        if transcript:
            found += len(HEX32_RE.findall(text))
        return found


def is_json(line: str) -> bool:
    try:
        json.loads(line)
        return True
    except ValueError:
        return False


def is_binary(data: bytes) -> bool:
    """git's own test: a NUL in the first 8000 bytes."""
    return b"\x00" in data[:8000]


def file_problems(path: str, data: bytes, masker: Masker) -> int:
    """The private matches in a file (not a transcript) and its path."""
    return masker.problems(path, transcript=False) + masker.problems(as_text(data), transcript=False, emails=not is_binary(data))


def as_text(data: bytes) -> str:
    """A file's bytes as text to search: UTF-8, and also UTF-16 when the bytes hold NULs (a UTF-16 file, or a
    binary asset with UTF-16 strings in it)."""
    text = data.decode("utf-8", errors="ignore")
    if b"\x00" in data:
        text += "\n" + data.decode("utf-16-le", errors="ignore") + "\n" + data[1:].decode("utf-16-le", errors="ignore")
    return text


def line_blocks(data: bytes, size: int = BLOCK_BYTES):
    """data, which ends at a line end, in blocks of whole lines of about size bytes."""
    start = 0
    while start < len(data):
        end = start + size
        if end >= len(data):
            end = len(data)
        else:
            newline = data.rfind(b"\n", start, end)
            end = newline + 1 if newline >= 0 else (data.find(b"\n", end) + 1 or len(data))
        yield data[start:end]
        start = end


def transcript_problems(data: bytes, masker: Masker) -> int:
    return sum(masker.problems(block.decode("utf-8", errors="replace"), transcript=True) for block in line_blocks(data))


def part_path(target: Path, number: int) -> Path:
    return target.with_name(f"{target.stem}.part{number:03d}.jsonl")


def recorded_outputs(target: Path, entry: dict) -> list[Path]:
    return [part_path(target, i) for i in range(1, len(entry["sizes"]) + 1)] if entry["split"] else ([target] if entry["sizes"] else [])


def existing_outputs(target: Path) -> list[Path]:
    return ([target] if target.exists() else []) + sorted(target.parent.glob(f"{target.stem}.part[0-9][0-9][0-9].jsonl"))


class PartWriter:
    """Appends masked lines to a transcript's outputs: one file while the whole fits in limit bytes, then parts
    of at most limit bytes cut after a line (a line longer than limit is a part of its own). Each part is filled
    before the next is begun, so the result does not depend on how the lines arrived."""

    def __init__(self, target: Path, entry: dict, limit: int):
        self.target, self.entry, self.limit = target, entry, limit
        self.handle = None
        self.handle_path: Path | None = None

    def write(self, path: Path, line: bytes) -> None:
        if self.handle_path != path:
            self.close()
            self.handle, self.handle_path = open(path, "ab"), path
        self.handle.write(line)

    def add_block(self, block: bytes) -> None:
        start = 0
        while start < len(block):
            newline = block.find(b"\n", start)
            end = len(block) if newline < 0 else newline + 1
            self.add_line(block[start:end])
            start = end

    def add_line(self, line: bytes) -> None:
        entry, size = self.entry, len(line)
        if not entry["split"]:
            total = entry["sizes"][0] if entry["sizes"] else 0
            if total + size <= self.limit:
                self.write(self.target, line)
                entry["sizes"] = [total + size]
                return
            self.close()
            entry["split"] = True
            if total:
                os.replace(self.target, part_path(self.target, 1))
            else:
                entry["sizes"] = []
        sizes = entry["sizes"]
        if not sizes or sizes[-1] + size > self.limit:
            sizes.append(0)
        self.write(part_path(self.target, len(sizes)), line)
        sizes[-1] += size

    def close(self) -> None:
        if self.handle is not None:
            self.handle.close()
        self.handle, self.handle_path = None, None


def head_digest(path: Path, offset: int) -> str:
    with open(path, "rb") as handle:
        return hashlib.sha1(handle.read(min(offset, HEAD_BYTES))).hexdigest()


def load_state(path: Path, digest: str) -> dict:
    try:
        state = json.loads(path.read_text(encoding="utf-8"))
        if state.get("digest") == digest and isinstance(state.get("files"), dict):
            state.setdefault("orphans", {})
            return state
    except (OSError, ValueError):
        pass
    return {"digest": digest, "files": {}, "orphans": {}}


def save_state(path: Path, state: dict) -> None:
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_text(json.dumps(state), encoding="utf-8")
    os.replace(temporary, path)


def entry_still_valid(entry: dict, transcript: Path, size: int, target: Path) -> bool:
    if size < entry["offset"] or (entry["offset"] and head_digest(transcript, entry["offset"]) != entry["head"]):
        return False
    recorded = recorded_outputs(target, entry)
    if existing_outputs(target) != recorded:
        return False
    return all(path.stat().st_size == expected for path, expected in zip(recorded, entry["sizes"]))


def remask_file(path: Path, masker: Masker) -> None:
    """Masks an exported file again in place (its transcript is gone, and the terms have grown)."""
    data = path.read_bytes()
    masked = b"".join(masker.redact_jsonl(block.decode("utf-8", errors="replace")).encode("utf-8") for block in line_blocks(data))
    if masked != data:
        temporary = path.with_name(path.name + ".tmp")
        temporary.write_bytes(masked)
        os.replace(temporary, path)


def export(source: Path, dest: Path, masker: Masker, state_path: Path = STATE_FILE, limit: int = PART_BYTES) -> tuple[int, int]:
    """Exports every transcript under source (but the memory folder); returns (transcripts, transcripts updated).
    An exported file whose transcript is gone is masked again whenever the terms or rules change."""
    if not source.is_dir():
        return 0, 0
    dest.mkdir(parents=True, exist_ok=True)
    state = load_state(state_path, masker.digest)
    count = updated = 0
    owned: set[Path] = set()
    for transcript in sorted(source.rglob("*.jsonl")):
        relative = transcript.relative_to(source)
        if "memory" in relative.parts:
            continue
        count += 1
        key, target = relative.as_posix(), dest / relative
        size = transcript.stat().st_size
        entry = state["files"].get(key)
        if entry is None or not entry_still_valid(entry, transcript, size, target):
            for stale in existing_outputs(target):
                stale.unlink()
            entry = {"offset": 0, "head": "", "split": False, "sizes": []}
            state["files"][key] = entry
        if size > entry["offset"]:
            with open(transcript, "rb") as handle:
                handle.seek(entry["offset"])
                data = handle.read(size - entry["offset"])
            data = data[: data.rfind(b"\n") + 1]  # Only whole lines: the last one may still be being written.
            if data:
                target.parent.mkdir(parents=True, exist_ok=True)
                writer = PartWriter(target, entry, limit)
                try:
                    for block in line_blocks(data):
                        writer.add_block(masker.redact_jsonl(block.decode("utf-8", errors="replace")).encode("utf-8"))
                finally:
                    writer.close()
                entry["offset"] += len(data)
                entry["head"] = head_digest(transcript, entry["offset"])
                save_state(state_path, state)
                updated += 1
        owned.update(recorded_outputs(target, entry))
    for output in sorted(dest.rglob("*.jsonl")):
        name = output.relative_to(dest).as_posix()
        if output not in owned and state["orphans"].get(name) != masker.digest:
            remask_file(output, masker)
            state["orphans"][name] = masker.digest
            save_state(state_path, state)
    save_state(state_path, state)
    return count, updated


def git(repo: Path, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run(["git", "-C", str(repo), *args], capture_output=True)


def changed_transcripts(dest: Path) -> list[Path]:
    """The transcripts under dest that git sees as changed or new."""
    status = git(REPO_ROOT, "status", "--porcelain=v1", "-z", "--untracked-files=all", "--", str(dest))
    if status.returncode != 0:
        raise TermsError(f"git status failed: {status.stderr.decode('utf-8', errors='replace').strip()[:200]}")
    changed = []
    for record in filter(None, status.stdout.decode("utf-8", errors="replace").split("\0")):
        code, name = record[:2], record[3:]
        if "D" not in code and name.endswith(".jsonl"):
            changed.append(REPO_ROOT / name)
    return changed


def verify(files: list[Path], masker: Masker) -> int:
    """The unmasked matches left in the transcripts given."""
    problems = 0
    for path in files:
        found = transcript_problems(path.read_bytes(), masker)
        if found:
            print(f"VERIFY FAIL: {path.name}: {found} unmasked match(es)")
            problems += found
    return problems


def is_transcript(name: str) -> bool:
    return name.startswith("ClaudeSessions/") and name.endswith(".jsonl")


def verify_tree(masker: Masker, repo: Path = REPO_ROOT) -> int:
    """The private matches in the files git would commit (tracked or new), other than the transcripts. Binary
    files are searched too: Git LFS publishes their contents."""
    listed = git(repo, "ls-files", "-z", "--cached", "--others", "--exclude-standard")
    if listed.returncode != 0:
        raise TermsError(f"git ls-files failed: {listed.stderr.decode('utf-8', errors='replace').strip()[:200]}")
    problems = 0
    for name in filter(None, listed.stdout.decode("utf-8", errors="replace").split("\0")):
        path = repo / name
        if is_transcript(name) or not path.is_file():
            continue
        found = file_problems(name, path.read_bytes(), masker)
        if found:
            print(f"VERIFY FAIL: {name}: {found} private match(es)")
            problems += found
    return problems


def verify_outgoing(masker: Masker, base: str | None, tags: list[str], repo: Path = REPO_ROOT) -> int:
    """The private matches in everything a push of HEAD and the tags given would send that base (the remote's
    main, None for an empty remote) does not have: each new commit's message and author, each new file version and
    its path, and each new tag's message. A file put in one commit and taken out in the next is found."""
    tips = ["HEAD"] + [f"refs/tags/{tag}" for tag in tags]
    listing = git(repo, "rev-list", "--objects", *tips, *(["--not", base] if base else []))
    if listing.returncode != 0:
        raise TermsError(f"git rev-list failed: {listing.stderr.decode('utf-8', errors='replace').strip()[:200]}")
    objects = []
    for line in listing.stdout.decode("utf-8", errors="replace").splitlines():
        sha, _, path = line.partition(" ")
        objects.append((sha, path))
    for tag in tags:
        tag_object = git(repo, "rev-parse", f"refs/tags/{tag}")
        if tag_object.returncode != 0:
            raise TermsError(f"no tag {tag}")
        objects.append((tag_object.stdout.decode().strip(), f"tag {tag}"))
    seen: set[str] = set()
    objects = [(sha, path) for sha, path in objects if not (sha in seen or seen.add(sha))]
    problems = 0
    reader = subprocess.Popen(["git", "-C", str(repo), "cat-file", "--batch"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    try:
        for sha, path in objects:
            reader.stdin.write(sha.encode() + b"\n")
            reader.stdin.flush()
            header = reader.stdout.readline().split()
            if len(header) != 3:
                raise TermsError(f"git cat-file could not read {sha}")
            kind, size = header[1].decode(), int(header[2])
            data = reader.stdout.read(size)
            reader.stdout.read(1)
            if kind == "tree":
                continue
            if kind == "blob" and is_transcript(path):
                found = transcript_problems(data, masker) + masker.problems(path, transcript=False)
            elif kind == "blob":
                found = file_problems(path, data, masker)
            else:  # A commit or a tag: its message, author and committer.
                found = masker.problems(path + "\n" + as_text(data), transcript=False)
            if found:
                print(f"VERIFY FAIL: {kind} {sha[:10]} {path}: {found} private match(es)")
                problems += found
    finally:
        reader.stdin.close()
        reader.wait()
    print(f"Checked {len(objects)} outgoing object(s).")
    return problems


def self_test() -> int:
    # The samples are joined from pieces so that this file itself holds no address, token or key.
    at, noreply = "@", "@users.noreply.github.com"
    other_email, private_email = "someone.name" + at + "gmail.com", "jane.doe42" + at + "example.org"
    afs_hex, bare_hex = "0123456789ABCDEF" * 2, "FEDCBA9876543210" * 2
    token = "ghp_" + "Z" * 36
    masker = Masker([private_email, "jane.doe42", "secret-client-repo", "A private description", "other-account"])
    sample = (f"mail {other_email} and {private_email}, bot noreply{at}anthropic.com, git 123+{OWNER}{noreply}, "
              "user Jane.Doe42, repo SECRET-client-repo PRIVATE | A private description, token gho_" + "a" * 36 + " pat github_pat_"
              + "B" * 30 + " key sk-ant-" + "c" * 30 + " SecurityToken" + f"={afs_hex} id {bare_hex} "
              "-----BEGIN RSA PRIVATE" + " KEY-----\\nabc\\n-----END RSA PRIVATE" + " KEY-----"
              f" other 456+other-account{noreply} plain other-account{noreply}")
    out = masker.redact(sample)
    checks = {
        "other e-mail masked": other_email not in out,
        "private e-mail masked whole": private_email not in out and "example.org" not in out,
        "user name masked, any case": "jane.doe42" not in out.lower(),
        "private repo name and description masked": "secret-client-repo" not in out.lower() and "a private description" not in out.lower(),
        "anthropic no-reply kept": f"noreply{at}anthropic.com" in out,
        "owner's no-reply kept": f"123+{OWNER}{noreply}" in out,
        "another account's no-reply masked with its number": "456+" not in out and "other-account" not in out,
        "tokens masked": "gho_aaaa" not in out and "github_pat_BBBB" not in out and "sk-ant-cccc" not in out,
        "AFS token masked": "SecurityToken=[redacted]" in out and afs_hex not in out,
        "bare 32-hex masked": bare_hex not in out,
        "a lower-case 32-hex id masked, a 40- or 64-digit hash kept": (
            "0123456789abcdef" * 2 not in masker.redact("MachineId=" + "0123456789abcdef" * 2 + ' loginid="' + "0123456789abcdef" * 2 + '"')
            and "0123456789" * 4 in masker.redact("commit " + "0123456789" * 4)
            and "0123456789abcdef" * 4 in masker.redact("sha " + "0123456789abcdef" * 4)),
        "private key masked": "abc" not in out,
        "verify finds nothing left": masker.problems(out, transcript=True) == 0,
        "verify finds the original": masker.problems(sample, transcript=True) > 0,
        "verify finds a no-reply number left": masker.problems("456+" + f"[redacted]{noreply}", transcript=True) > 0,
        "a number left in front of a mask is dropped": masker.redact("Author: 456+" + f"[redacted]{noreply}") == f"Author: [redacted]{noreply}",
        "a binary file's random 'address' is not counted, a term in it is": (
            file_problems("a.bin", b"\x00\x01" + ("zq" + at + "x9.Tj").encode(), masker) == 0
            and file_problems("a.bin", b"\x00\x01" + private_email.encode(), masker) > 0
            and file_problems("a.txt", ("zq" + at + "x9.Tj").encode(), masker) > 0
            and file_problems(f"{other_email}.bin", b"\x00", masker) > 0),
        "a text with no term needs no term pattern": masker.pattern("nothing private here") is None,
        "terms differing only in case are one term": len(Masker(["Secret-Thing", "secret-thing"]).terms) == 1,
    }
    escaped = masker.redact_jsonl(json.dumps({"t": f"a\n{token}\tb\n{bare_hex}\nAKIA" + "Q" * 16, "u": f"x\n{other_email}"}))
    checks["secrets just after an escape masked, JSON kept"] = (is_json(escaped) and token not in escaped and bare_hex not in escaped
                                                                and "AKIA" not in escaped and other_email not in escaped
                                                                and masker.problems(escaped, transcript=True) == 0)
    pgp = masker.redact_jsonl(json.dumps({"k": "-----BEGIN PGP PRIVATE" + " KEY BLOCK-----\nlQOYBF\n-----END PGP PRIVATE" + " KEY BLOCK-----"}))
    checks["PGP private key masked"] = "lQOYBF" not in pgp and is_json(pgp)
    short = Masker(["abc"])
    checks["a short term is masked as a whole word, after an escape too"] = (
        short.redact("x abc y\\nabc abcdef") == "x [redacted] y\\n[redacted] abcdef")
    generic = Masker(["content"])
    key_line = generic.redact_jsonl(json.dumps({"content": "content here", "x": {"content": 1}}))
    checks["a key that is exactly a term is kept, its value masked"] = (
        is_json(key_line) and json.loads(key_line)["content"] == "[redacted] here" and generic.problems(key_line, transcript=True) == 0)
    accented, quoted = "Jürgen-repo", 'say "hi" now'
    variants = Masker([accented, quoted])
    printed = json.dumps({"out": json.dumps({"name": accented, "q": quoted})})  # JSON printed inside JSON, \u-escaped
    garbled = accented.encode("utf-8").decode("cp1252")
    checks["a term escaped twice, \\u-escaped or garbled is masked"] = (
        variants.problems(variants.redact_jsonl(printed), transcript=True) == 0 and "rgen-repo" not in variants.redact_jsonl(printed)
        and "rgen-repo" not in variants.redact(f"x {garbled} y"))
    jsonl = ('{"a": "-----BEGIN RSA PRIVATE' + ' KEY-----\\nMIIabc"}\n{"b": "keep"}\n{"c": "-----END RSA PRIVATE' + ' KEY-----"}\n'
             '{"d": "x -----BEGIN EC PRIVATE' + ' KEY-----\\nMIIdef\\n-----END EC PRIVATE' + ' KEY----- y"}\n')
    masked_jsonl = masker.redact_jsonl(jsonl)
    checks["a key's markers on different lines join no lines"] = (masked_jsonl.count("\n") == 4 and "keep" in masked_jsonl
                                                                 and "MIIabc" not in masked_jsonl and "MIIdef" not in masked_jsonl
                                                                 and all(json.loads(line) for line in masked_jsonl.splitlines()))
    tricky = [
        {"t": 'print("-----BEGIN RSA PRIVATE' + ' KEY-----\nMIIabc", "after")'},
        {"a": "-----BEGIN RSA PRIVATE" + " KEY----- MIIabc", "b": "keep", "c": "-----END RSA PRIVATE" + " KEY-----"},
        {"t": "line\n" + other_email + "\tand\n" + private_email, "u": "é\n" + "u" + at + "x.com"},
        {"multi": "-----BEGIN EC PRIVATE" + " KEY-----\nMIIdef\nMIIghi\n-----END EC PRIVATE" + " KEY-----\ndone"},
    ]
    tricky_text = "".join(json.dumps(record, ensure_ascii=False, separators=(",", ":")) + "\n" for record in tricky)
    masked_tricky = masker.redact_jsonl(tricky_text).splitlines()
    parsed = [json.loads(line) if is_json(line) else None for line in masked_tricky]
    checks["masked JSON lines stay valid JSON with their fields"] = (
        len(parsed) == len(tricky) and all(p is not None and set(p) == set(r) for p, r in zip(parsed, tricky)))
    checks["masked JSON lines hold nothing private"] = (all(masker.problems(line, transcript=True) == 0 for line in masked_tricky)
                                                        and "MII" not in "".join(masked_tricky) and parsed[1]["b"] == "keep"
                                                        and parsed[3]["multi"] == "[redacted-private-key]\ndone")
    data = b"".join(b'{"n": %d}\n' % i for i in range(1000))
    checks["blocks are whole lines and rejoin exactly"] = (all(b.endswith(b"\n") for b in line_blocks(data, 100))
                                                           and b"".join(line_blocks(data, 100)) == data)
    checks["UTF-16 text is searched"] = masker.problems(as_text(("x " + private_email).encode("utf-16-le")), transcript=False) > 0

    def outputs(folder: Path) -> dict[str, bytes]:
        return {p.relative_to(folder).as_posix(): p.read_bytes() for p in sorted(folder.rglob("*.jsonl"))}

    with tempfile.TemporaryDirectory() as root_name:
        root = Path(root_name)
        # Remembered terms: a term dropped from the current ones is still returned; a broken file stops the run.
        remembered = root / "remembered.json"
        first = remember_terms(["alpha-term", "beta-term"], remembered)
        second = remember_terms(["alpha-term"], remembered)
        remembered.write_text("{broken", encoding="utf-8")
        try:
            remember_terms(["alpha-term"], remembered)
            broken_stops = False
        except TermsError:
            broken_stops = True
        checks["remembered terms never shrink; a broken file stops"] = first == second == ["alpha-term", "beta-term"] and broken_stops

        # Exports: appending in steps gives what one export of the whole gives; parts stay within the limit.
        source, stepped, whole = root / "source", root / "stepped", root / "whole"
        (source / "s1" / "subagents").mkdir(parents=True)
        (source / "memory").mkdir()
        (source / "memory" / "m.jsonl").write_text("{}\n")
        main, sub = source / "s1.jsonl", source / "s1" / "subagents" / "agent-a.jsonl"
        lines = [f'{{"n": {i}, "who": "{private_email if i % 7 == 0 else "x"}", "pad": "{"y" * (i % 40)}"}}\n' for i in range(120)]
        sub.write_text("".join(lines[:5]), encoding="utf-8", newline="")
        main.write_text("".join(lines[:3]), encoding="utf-8", newline="")
        steps = [export(source, stepped, masker, root / "state.json", limit=600)]
        for stop in (10, 11, 60, 120):
            main.write_text("".join(lines[:stop]), encoding="utf-8", newline="")
            steps.append(export(source, stepped, masker, root / "state.json", limit=600))
        with open(main, "a", encoding="utf-8", newline="") as handle:
            handle.write('{"n": "unfinished')  # a line still being written
        steps.append(export(source, stepped, masker, root / "state.json", limit=600))
        export(source, whole, masker, root / "whole-state.json", limit=600)
        stepped_files, whole_files = outputs(stepped), outputs(whole)
        checks["memory folder left out"] = not any(name.startswith("memory") for name in stepped_files)
        checks["stepped export equals whole export"] = stepped_files == whole_files and len(stepped_files) > 3
        checks["only changed transcripts updated"] = steps[1] == (2, 1) and steps[-1] == (2, 0)
        checks["parts within the limit"] = all(len(b) <= 600 for n, b in stepped_files.items() if ".part" in n)
        checks["parts rejoin to the masked transcript"] = (b"".join(b for n, b in sorted(stepped_files.items()) if n.startswith("s1.part"))
                                                           == masker.redact_jsonl("".join(lines)).encode("utf-8"))
        checks["exported parts hold nothing private"] = all(masker.problems(b.decode(), transcript=True) == 0 for b in stepped_files.values())
        # A transcript rewritten before its offset, and an output edited by hand, are exported again whole.
        main.write_text("".join(lines[50:70]), encoding="utf-8", newline="")
        (stepped / "s1" / "subagents" / "agent-a.jsonl").write_text("edited\n")
        export(source, stepped, masker, root / "state.json", limit=600)
        fresh = root / "fresh"
        export(source, fresh, masker, root / "fresh-state.json", limit=600)
        checks["rewritten transcript and edited output exported again"] = outputs(stepped) == outputs(fresh)
        # A new term masks every transcript again, one whose source is gone included.
        sub.unlink()
        changed = Masker([private_email, "jane.doe42", "x"])  # "x": the value of "who" in most lines
        export(source, stepped, changed, root / "state.json", limit=600)
        after_new_term = outputs(stepped)
        checks["new terms mask everything again, a deleted transcript's export too"] = (
            b'"x"' not in b"".join(after_new_term.values()) and b'"[redacted]"' in after_new_term.get("s1/subagents/agent-a.jsonl", b""))

        # The outgoing check: a private file added and removed again, and a private commit message, are found.
        repo = root / "repo"
        repo.mkdir()
        env = {**os.environ, "GIT_AUTHOR_NAME": OWNER, "GIT_AUTHOR_EMAIL": OWNER + noreply,
               "GIT_COMMITTER_NAME": OWNER, "GIT_COMMITTER_EMAIL": OWNER + noreply}

        def run_git(*args: str) -> str:
            return subprocess.run(["git", "-c", "commit.gpgsign=false", "-c", "core.hooksPath=" + str(root / "nohooks"), "-C", str(repo), *args],
                                  capture_output=True, text=True, env=env, check=True).stdout.strip()

        run_git("init", "-q")
        (repo / "a.txt").write_text("clean\n")
        run_git("add", "a.txt")
        run_git("commit", "-q", "-m", "first")
        base = run_git("rev-parse", "HEAD")
        clean_now = verify_outgoing(masker, base, [], repo) == 0
        (repo / "b.txt").write_text("contact " + private_email + "\n")
        run_git("add", "b.txt")
        run_git("commit", "-q", "-m", "second")
        run_git("rm", "-q", "b.txt")
        run_git("commit", "-q", "-m", "third")
        removed_found = verify_outgoing(masker, base, [], repo) > 0 and verify_tree(masker, repo) == 0
        run_git("tag", "-a", "v9", "-m", "release by jane.doe42")
        tag_found = verify_outgoing(masker, run_git("rev-parse", "HEAD"), ["v9"], repo) > 0
        checks["outgoing check finds a file removed again and a private tag message"] = clean_now and removed_found and tag_found

    for name, passed in checks.items():
        print(f"{'PASS' if passed else 'FAIL'}: {name}")
    return 0 if all(checks.values()) else 1


def argument(argv: list[str], name: str) -> str | None:
    return argv[argv.index(name) + 1] if name in argv and argv.index(name) + 1 < len(argv) else None


def main(argv: list[str]) -> int:
    if "--self-test" in argv:
        return self_test()
    try:
        masker = Masker(load_private_terms())
        print(f"Masking {len(masker.terms)} private term form(s).")
        dest = Path(argument(argv, "--dest") or DEFAULT_DEST)
        checks = {"--verify": ("all transcripts", lambda: verify(sorted(dest.rglob("*.jsonl")), masker)),
                  "--verify-changed": ("changed transcripts", lambda: verify(changed_transcripts(dest), masker)),
                  "--verify-tree": ("files to commit", lambda: verify_tree(masker)),
                  "--verify-outgoing": ("what a push would send", lambda: verify_outgoing(
                      masker, None if argument(argv, "--base") in (None, "none") else argument(argv, "--base"),
                      [t for t in (argument(argv, "--tags") or "").split(",") if t]))}
        for flag, (label, check) in checks.items():
            if flag in argv:
                problems = check()
                print(f"Verify ({label}): {'PASS' if problems == 0 else 'FAIL'}")
                return 0 if problems == 0 else 1
    except TermsError as error:
        print(f"Stopped ({error}); nothing exported or checked.")
        return 1
    source = Path(argument(argv, "--source") or default_source())
    if not source.is_dir():
        print(f"No session folder at {source}; nothing exported.")
        return 0
    count, updated = export(source, dest, masker)
    print(f"Exported {count} session transcript(s) to {dest.name} ({updated} updated)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
