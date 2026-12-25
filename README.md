# Noeis for Omarchy

Keep what you read, and find it again from any app.

![A line is typed in an editor and highlighted. One key brings back a passage from Seneca, and Enter puts it in the text with its source.](docs/demo.webp)

Highlight some words anywhere and press **Super+Alt+M**. What you once kept about
them comes back: from your Kindle, Readwise, your notes, or something you read last
week. Enter puts it where you were, with its source. It answers from your own
desktop, offline, with no account and in your theme.

## Install

On [Omarchy](https://omarchy.org), Intel, AMD or ARM:

```sh
git clone https://github.com/atsokolas/nightstand && nightstand/bin/install
```

It builds the package here, tests it, and hands it to pacman, which asks before it
installs. To remove it: `sudo pacman -Rns nightstand`, and `~/.local/share/nightstand`
if you want what you kept gone too.

## Your first minute

1. Open **Noeis** from the launcher and press **Set this key**.
2. Bring in what you already keep. It finds your Obsidian folders, a Kindle that is
   plugged in and exports in Downloads; or drop a `My Clippings.txt`, a Readwise CSV
   or a folder of Markdown on the window.
3. Nothing yet? **Borrow a shelf of old books**: Thoreau, Seneca, Austen, Douglass and
   friends. Highlight the line it shows you, press the key, and see who answers. Give
   the shelf back whenever you like.

And for your terminal, in `~/.bashrc`, one passage by chance each time you open it:

```sh
nightstand fortune
```

## In the small window

| Key | |
|---|---|
| Type | Ask something else |
| `Enter` | Paste the passage where you were, with its source, over the words you highlighted |
| `Ctrl+Enter` | Open what it is from |
| `Ctrl+P` | Copy it as a picture in your theme, to post anywhere |
| `Tab` | Keep the highlighted words themselves, with a line on why |

## More than a key

It is also a reader. Books and documents open a paragraph at a time, and with a
[Noeis](https://www.noeis.io) account so does your reading list, with every room of
noeis.io along the top.

- **Start with no account.** All you keep or bring in is held on this desktop, and
  noeis.io is not loaded until you open a room. Bringing something in again adds only
  what is new.
- **Connect later.** Once you connect Noeis on the bar, the window reopens and
  sends the passages you kept to your Library. Folders of notes stay on this
  desktop, at most 20,000 paragraphs of each, and a borrowed shelf goes back.

It is Noeis in the launcher and `nightstand` on the command line, where `noeis`
is the Noeis CLI. With an account it uses the connection you approve in the Noeis mark on the
Omarchy bar (the [Noeis plugin](https://github.com/atsokolas/omarchy-noeis)). It reads
the token from `~/.config/noeis/omarchy.json` and never writes it; connect or
sign out there and the window closes. Reopen it for the new connection.

- **With an account it opens on Home.** A piece opens in noeis.io's own reader, with all it
  has. Books and documents from this desktop open in the window's own reader,
  and so does a piece when noeis.io cannot be reached; Esc goes back to the room
  as you left it. `Ctrl+0` turns to that reader at any time.
- **Every room.** Home, Library, Books, Think, Wiki, Editions, Judgment, Museum and
  Work open in this window, from the bar or by number. They are noeis.io itself:
  sign in once, the first time one is opened. That sign-in is this app's own;
  the reading list goes on using the desktop's connection, and works without it.
  The Omarchy panel uses these same numbers to open a room in the existing window.
  Links to other sites open in your browser.
- **Five minutes in the evening.** `nightstand evening` puts one passage you
  kept long ago before you, the one nearest what you keep now: still true, or
  not any more? Then up to three connections your reading made, each kept or
  struck with a key. Each is met once, and then it ends. `nightstand gather`
  makes it ready, since Noeis takes a while to read for connections; the timer
  below does that and offers it.
- **A desk for one question.** `Ctrl+\` in Think or the Wiki holds that page on
  the left, and what you read goes on beside it; a source opened from the page
  opens on the right. `F6` crosses over. `Ctrl+\` again puts it away, and from
  anywhere else brings both sides back, as does `nightstand desk`. While it is
  laid, `nightstand recall` leans to its question.
- **Undisturbed.** F11, or `nightstand quiet` from a key: full screen, with
  notifications silenced and the screen warmed, on the next piece unless you
  are in one. Leaving puts back only what it changed.
- **A question about your views.** Keep a passage that touches a view you hold
  and it asks whether it supports it or argues against it. Your answer is the
  connection, kept on that view's page.
- **Where you stopped is remembered**, here and on Noeis, so the web and the
  iPad open at the same paragraph, and this opens where you stopped on them.
- **Your wall.** What you hang on the wall at noeis.io (Settings > Appearance)
  hangs here too: a painting, or a painted sky that follows your hour. A plain
  wall is your Omarchy background, and follows it when you change it. The words
  always sit on paper. A painted sky is the one outside: its light by the sun
  where you are, and rain or snow when it falls. That comes from wttr.in, which
  Omarchy's own weather asks, for the place set there or, without one, the place
  your address suggests. It is asked only while a painted sky hangs.
- **Set for reading.** Text is set in a book face (Noto Serif), or your desktop's
  own, at the size and width you choose; it stays as you leave it.
- **An ending.** After the last paragraph, what the piece added: the passages it
  echoes or argues with, the questions it answers, the pages it belongs on. Each
  is in pencil until you ink it, which keeps the connection, or strike it, and
  it is never offered again. Nothing connected is nothing shown.
- **Reading opens offline.** Each piece on it is fetched once in the
  background and kept on this desktop.
- **Offline sync.** A passage, a note, what you inked or struck,
  or where you stopped goes into an outbox first and is sent when Noeis can be
  reached, oldest first.
- **Books from this machine**: EPUB, PDF and Markdown open in the same window
  (Ctrl+O, the launcher, `nightstand open <file>`, or dropped on the window) and
  are brought into your Library, so what you keep from them lands there too. A
  passage from a PDF keeps its page.
- **In your language.** All fifty of Omarchy's languages, following Setup >
  Language as it changes; Arabic, Hebrew, Persian and Urdu read right to left.
- **One window.** Opening a file while nightstand is up hands it to the window
  that is already open. While you write a note, the latest request waits
  until you press Enter to keep the note or Esc to cancel it.

## Keys

| Key | |
|---|---|
| `j` `k` | Next and previous paragraph; the one you are on is marked in the margin |
| `n` `p` | Next and previous piece |
| `Space` `Shift+Space` | Next and previous page |
| `/` | Find in this piece; Enter and `Shift+Enter` for the next and previous, Escape to finish |
| `s` | Pick a sentence, then the next; or select any words within a paragraph with the mouse |
| `h` | Keep what is picked, or this paragraph |
| `a` | Keep it with a note (Enter keeps, Escape lets it go) |
| `i` `x` | At the end: ink what it added, or strike it |
| `v` | After keeping: ask about a view you hold, then the next; `+` it supports it, `-` it argues against it, or read on |
| `o` | Open the piece, or the connection you are on, in its room |
| `Esc` | Back to the room you came from |
| `+` `-` | Larger and smaller type |
| `[` `]` | Narrower and wider page |
| `f` | Book or desktop typeface |
| `Ctrl+O` | Open a book or document, in the desktop's own file chooser |
| `1`–`9` | Home, Library, Books, Think, Wiki, Editions, Judgment, Museum, Work |
| `Ctrl` + a number | The same from inside a room; `Ctrl+0` returns to the piece you are reading |
| `F11` | Read undisturbed, and back |
| `Ctrl+\` | Hold this page beside what you read, put it away, or bring it back |
| `F6` | To the other side of the desk |
| `q` | Quit |
| `?` | These keys |

A dot in the margin marks every paragraph that holds a passage you keep, whether
you kept it here or anywhere else, and the passage itself is inked. The line on
the right shows how far through you are and the minutes left, with a tick for
each passage; pull its handle to move. Links open in your browser, and so does a
picture when you click it. Video, audio and posts from X are not drawn here: `o`
opens the piece in its room, which has them.

## Without a window

For a terminal, or an agent. Each exits 0 when it did what it says and 1 when
it could not, with the reason on stderr.

```sh
nightstand next --json
nightstand keep <article-id> --text "The passage." --note "Why." --json
nightstand open [file]
nightstand room <0-9>  # 0 returns to the piece you are reading, 1–9 select a room
nightstand read <article-id> [passage-id]
nightstand recall [words]  # what you keep about them, or about what is highlighted
nightstand recall --json <words>  # the same, answered as {"passages": [...]}
nightstand fortune         # one passage you keep, by chance
nightstand import [path]   # a Kindle, Readwise or Markdown export; no path lists what is here
nightstand quiet           # the next piece, undisturbed; again to come back
nightstand desk            # the page you held last, and what was beside it
nightstand gather          # makes the evening ready; exits 1 when there is nothing
nightstand evening         # five minutes with what you keep
nightstand skill install   # teaches Claude these commands
```

`keep` answers `{"status":"kept"}`, or `{"status":"queued"}` when Noeis cannot
be reached and the passage will be sent later.

Keys for these go in `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + ALT + M", "What you keep", "nightstand recall")
o.bind("SUPER + ALT + U", "Read undisturbed", "nightstand quiet")
o.bind("SUPER + ALT + D", "Desk", "nightstand desk")
o.bind("SUPER + ALT + E", "Five minutes with what you keep", "nightstand evening")
```

`systemctl --user enable --now nightstand-evening.timer` offers the evening at
half past eight, and only when there is something in it.

## Build

Omarchy brings everything it needs: Qt 6 (with Qt PDF, from `qt6-webengine`),
Noto Serif (`noto-fonts`), `bsdtar` for EPUBs, `wl-copy` to paste, `xdg-open` for noeis.io, and
xdg-desktop-portal for the file chooser.

```sh
bin/build      # build/nightstand
bin/test       # the tests, offscreen
bin/install    # makepkg -fsi: the binary, launcher entry and icon
```

The borrowed shelf is `src/shelf.csv`: passages long out of copyright, each from its
Project Gutenberg edition, with only a first capital or a last full stop added.

## What it keeps on this desktop

Each connection has its own private `~/.local/share/nightstand/<scope>/library.sqlite`
with offline copies, places, file links and the outbox. The scope is a digest of
the server and desktop token, or `local` for signed-out places. What you keep
with no account, and what you bring in, is in `held.sqlite` beside those folders. Sync before signing
out. A new connection starts with a fresh cache. Older databases, including
the previous unscoped `library.sqlite`, stay on disk and are never replayed
under a new connection. If the connection changes while a note is open, the
unfinished text stays in a private `unsent-note-*.txt` beside that connection’s
database. It is never sent automatically. Type settings live in `~/.config/nightstand/page.ini`.

Requests go to Noeis's API over https only, with a deadline, and an answer
past 16 MB is dropped unread. `NOEIS_API_URL` and `NOEIS_APP_URL` point it at
another Noeis server, as long as it speaks https. Everything the server sends
is drawn as text, clipped, with control and direction-override characters
removed; of a piece's own markup only links and emphasis are kept. Its pictures
are fetched over https, without cookies, and kept in `~/.cache/nightstand`, at
most 200 MB.

## License

ISC. See `LICENSE`.
