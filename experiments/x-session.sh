#!/usr/bin/env bash
# Run a command on the X display xvfb-run made, and drive the display by a
# schedule, for milestone 4's application runs (run-guest-up.sh,
# AROS_HOSTEDSMP_XSCHED). Schedule lines, times in seconds from the start:
#   T shot NAME        capture the whole display to RUN/shot-NAME.png
#   T click X Y        move the pointer to X,Y and press button 1
#   T dclick X Y       the same with a double click (opens an icon)
#   T key KEYSYM       press a key (xdotool key syntax)
#   T type TEXT        type the rest of the line, then Return
# Lines starting with # are ignored. The command's exit status is returned;
# the schedule stops when the command ends.
#   x-session.sh RUN SCHEDULE COMMAND [ARGS...]
set -uo pipefail
run=$1 schedule=$2
shift 2
"$@" &
pid=$!
start=$(date +%s.%N)
while read -r at action a b; do
    # type keeps the rest of the line in a and b
    [[ -z $at || $at == \#* ]] && continue
    while kill -0 "$pid" 2>/dev/null; do
        now=$(date +%s.%N)
        awk -v n="$now" -v s="$start" -v t="$at" 'BEGIN { exit !(n - s >= t) }' && break
        sleep 0.2
    done
    kill -0 "$pid" 2>/dev/null || break
    case $action in
        shot) import -window root "$run/shot-$a.png" 2>>"$run/x-session.log" ;;
        click) xdotool mousemove "$a" "$b" click 1 2>>"$run/x-session.log" ;;
        dclick) xdotool mousemove "$a" "$b" click --repeat 2 --delay 120 1 2>>"$run/x-session.log" ;;
        key) xdotool key "$a" 2>>"$run/x-session.log" ;;
        type)
            # Without a window manager nothing gives the AROS window the
            # keyboard focus: give it, then type
            w=$(xdotool getmouselocation --shell 2>/dev/null | sed -n 's/^WINDOW=//p')
            [[ -n $w ]] && xdotool windowfocus --sync "$w" 2>>"$run/x-session.log"
            xdotool type --delay 60 "$a${b:+ $b}" key Return 2>>"$run/x-session.log" ;;
    esac
    printf '%s %s %s %s %s\n' "$(date +%T.%N)" "$at" "$action" "$a" "${b:-}" >> "$run/x-session.log"
done < "$schedule"
wait "$pid"
