# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Telegram bot for queue-based RAR archive distribution. Users request archives via inline buttons, and the bot serves them FIFO from a JSON-backed queue populated automatically from a Telegram storage chat. All UI text is in Russian.

## Running

```bash
pip install python-telegram-bot python-dotenv
python "main (2).py"
```

**Required environment variables** (via `.env` or system env):
- `BOT_TOKEN` — Telegram bot API token (required, no default)
- `STORAGE_CHAT_ID` — Telegram chat ID for the archive warehouse (defaults to `-1003757765958`)

## Runtime Data Files

- `archives.json` — FIFO queue of pending archives (JSON with `{"archives": [...]}`)
- `chat_ids.txt` — authorized user IDs, one per line (supports `#` comments)
- `archive_log.txt` — distribution log in format: `NUMBER | DATE | FILENAME | USER`

## Architecture

Single-file application (`main (2).py`, ~420 lines) with these layers:

1. **Config & constants** (top) — env vars, file paths, Russian UI strings
2. **Queue storage** — JSON file-backed FIFO with `threading.Lock` for atomicity. Archives are identified by minimum ID. `get_first_archive()` atomically pops the oldest entry.
3. **Distribution logging** — appends to `archive_log.txt` with auto-incrementing issue numbers
4. **Handlers**:
   - `/start` — auth check + "Get Archive" inline button
   - `callback_handler` — serves archive via `copy_message`, deletes original from storage, logs distribution, offers "Get More" button. Loops to skip deleted/inaccessible archives.
   - `storage_message_handler` — silently auto-queues any `.rar` file posted to `STORAGE_CHAT_ID`
   - `/count` — shows queue size (storage chat only)
5. **Main** — registers handlers, starts polling

**Key design decisions**:
- Archives are distributed via Telegram `copy_message` (not file download/upload), then the original is deleted from storage
- Authorization is file-based (`chat_ids.txt`), reloaded on every request
- Thread-safe queue prevents duplicate distribution under concurrent requests
- Deleted/inaccessible archives are silently skipped (not returned to queue)
