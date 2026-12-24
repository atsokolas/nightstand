# Reading undisturbed: notifications wait and the screen warms. What was
# already so is left so, and coming back undoes only what this did; the marks
# it leaves outlive a crash, so the next start can finish coming back.
marks=${XDG_STATE_HOME:-$HOME/.local/state}/nightstand/quiet
mkdir -p "$marks"
exec 9>"$marks/.lock"
flock 9

silenced() { [[ $(omarchy-shell notifications isDnd 2>/dev/null) == on ]]; }
silence() { omarchy-shell notifications setDnd "$1" >/dev/null 2>&1; omarchy-shell -q omarchy.indicators refresh; }
warm() { omarchy-toggle-nightlight --status 2>/dev/null | grep -q '"enabled":true'; }

if [[ $1 == on ]]; then
  silenced || { touch "$marks/silenced"; silence on; }
  warm || { touch "$marks/warmed"; omarchy-toggle-nightlight 9>&-; }
else
  [[ -e $marks/silenced ]] && { silence off; rm "$marks/silenced"; }
  [[ -e $marks/warmed ]] && { warm && omarchy-toggle-nightlight 9>&-; rm "$marks/warmed"; }
fi
exit 0
