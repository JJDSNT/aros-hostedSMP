#!/bin/bash
# Bisectability check of an AROS commit series (X-2), proportional:
#   - every commit: the ordinary (UP) build of the hosted kernel, bootstrap
#     and drivers succeeds, and series-up-objects.sh lists its objects, so
#     consecutive lists show exactly what each commit changes on UP;
#   - the commits that add SMP-only code (given with -s): the SMP build dir,
#     configured with the final configure, compiles the kernel, exec and
#     task kobjs of that commit (compile-only: the variant is not offered
#     until the configure commit);
#   - the last commit: the SMP kernel and bootstrap link.
# The worktree is left on RESTORE_BRANCH. Builds run one at a time.
#
# usage: series-bisect.sh WORKTREE UP_BUILD SMP_BUILD OUTDIR RESTORE_BRANCH \
#            "C1 C2 ..." "SMP_C1 SMP_C2 ..."
set -u
wt=$1 up=$2 smp=$3 out=$4 restore=$5
commits=$(echo $6) smpcommits=$(echo $7)   # trims the lists
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
git=/usr/bin/git
last=${commits##* }
[ -n "$last" ] || { echo "empty commit list"; exit 2; }
status=0
for c in $commits; do
    $git -C "$wt" checkout -q "$c" || { echo "$c checkout FAIL"; status=1; break; }
    if JOBS=6 bash "$here/series-up-objects.sh" "$up" "$out/up-$c.txt" > "$out/up-$c.log" 2>&1; then
        echo "$c UP build PASS"
    else
        echo "$c UP build FAIL ($out/up-$c.log)"; status=1
    fi
    case " $smpcommits $last " in *" $c "*)
        # The final configure stays in effect: do not reconfigure from the
        # commit's own configure, which does not offer the variant yet.
        touch "$smp/config.status"
        targets="kernel-kernel-kobj kernel-exec-kobj kernel-task-kobj"
        [ "$c" = "$last" ] && targets="kernel-link-unix kernel-bootstrap-hosted"
        ok=1
        for t in $targets; do
            (cd "$smp" && make -j6 "$t") >> "$out/smp-$c.log" 2>&1 || { ok=0; break; }
        done
        if [ $ok = 1 ]; then echo "$c SMP $targets PASS"
        else echo "$c SMP FAIL at $t ($out/smp-$c.log)"; status=1; fi
        ;;
    esac
done
$git -C "$wt" checkout -q "$restore"
touch "$smp/config.status"
exit $status
