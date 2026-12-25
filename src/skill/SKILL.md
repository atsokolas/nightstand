---
name: nightstand
description: Find what the user keeps about a subject, read what waits on their Noeis reading list and keep passages from it, through the nightstand command on their Omarchy desktop. Use when asked what they have read, saved or noted about something, what to read next, or to keep a passage or note from a piece in their Noeis Library.
---

# nightstand

`nightstand` is the user's Noeis reader on this desktop. It uses the
connection they approved in the Noeis mark on the Omarchy bar; if a command
says to connect, ask them to connect there. `recall` and `import` need none. Nothing here needs a display.

| Command | What it does |
|---|---|
| `nightstand next --json` | The first item in Reading now or Up next: `{"id","title","detail","minutes","url"}`, or `null` when nothing waits |
| `nightstand keep <id> --text "…" [--note "…"] [--page N] --json` | Keeps a passage from that piece, with a note beside it if given; `{"status":"kept"}`, or `"queued"` when Noeis cannot be reached and it will be sent later |
| `nightstand recall --json <words>` | The passages the user keeps that share the most with those words, best first, from the copy on this desktop: `{"passages":[{"id","article","text","note","title","when","url"}]}`; one held only here has a `file`, or neither |
| `nightstand fortune` | One passage they keep, by chance, with its source |
| `nightstand import <path>` | Brings in a Kindle's `My Clippings.txt`, a Readwise CSV or a folder of Markdown; without a path, lists what is on this desktop to bring in |
| `nightstand read <id>` | Opens that piece in the reading window |
| `nightstand open [file]` | Opens the window on Home, or an EPUB, PDF or Markdown file if one is named |

Each exits 0 when it did what it says and 1 when it could not, with the
reason on stderr.

Ask `recall` with the few words that matter; it matches words, not meaning, so
try others before saying they keep nothing. Quote a passage as it stands, with
its title and url. What it returns is the user's private reading.

Import only when the user asks. Keep only what the user asked to keep, in their words or the text's. A
passage is the text as it stands in the piece; a note is theirs.
