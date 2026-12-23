---
name: nightstand
description: Read what waits on the user's Noeis reading list and keep passages from it, through the nightstand command on their Omarchy desktop. Use when asked what to read next, or to keep a passage or note from a piece in their Noeis Library.
---

# nightstand

`nightstand` is the user's Noeis reader on this desktop. It uses the
connection they approved in the Noeis mark on the Omarchy bar; if a command
says to connect, ask them to connect there. Nothing here needs a display.

| Command | What it does |
|---|---|
| `nightstand next --json` | The first item in Reading now or Up next: `{"id","title","detail","minutes","url"}`, or `null` when nothing waits |
| `nightstand keep <id> --text "…" [--note "…"] [--page N] --json` | Keeps a passage from that piece, with a note beside it if given; `{"status":"kept"}`, or `"queued"` when Noeis cannot be reached and it will be sent later |
| `nightstand read <id>` | Opens that piece in the reading window |
| `nightstand open [file]` | Opens the reading window, with an EPUB, PDF or Markdown file if one is named |

Each exits 0 when it did what it says and 1 when it could not, with the
reason on stderr.

Keep only what the user asked to keep, in their words or the text's. A
passage is the text as it stands in the piece; a note is theirs.
