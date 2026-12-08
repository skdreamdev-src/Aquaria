# Claude Code sessions

AQUARIA is built with Claude Code. This folder holds the transcripts of its sessions, published with the source as the owner asked (`Docs/DEVELOPMENT_LOG.md`, 2026-12-08).

- **Format.** Each `<session id>.jsonl` is one session, as Claude Code records it: one JSON object per line (the prompts, the replies, the tool calls and their results). A session's `subagents/` folder holds the transcripts of the agents it started.
- **Large sessions** are cut into `<session id>.partNNN.jsonl` files of at most 40 MB, at line ends (GitHub refuses files over 100 MB). Joined in order, the parts are the whole transcript.
- **Masked.** Before export these are replaced with `[redacted…]`:
  - e-mail addresses, other than Anthropic's no-reply address and the owner's GitHub no-reply address;
  - GitHub and Anthropic tokens and AWS access key IDs;
  - PEM and PGP private keys;
  - 32-digit hexadecimal secrets;
  - the owner's private names and terms.

  A transcript can therefore differ from what was said in those places.
- **How they get here.** `Scripts/Sync/export_claude_sessions.py` copies and masks them; `Scripts/Sync/Sync-GitHub.ps1` checks them and pushes. Do not edit these files by hand: the next export writes over them.
