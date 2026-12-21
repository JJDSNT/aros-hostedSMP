#!/usr/bin/env bash
# Compare what the ordinary (uniprocessor) linux-x86_64 build compiles with
# the upstream base: every C source or header the series changes, with
# AROS_LINUX_HOSTED_IPI and __AROSEXEC_SMP__ undefined (unifdef), blank
# lines ignored. Prints differing line counts; 0 means identical.
#   check-up-equivalence.sh AROS_WORKTREE [BASE]
set -euo pipefail
tree=$1 base=${2:-4bdb4827f9d4103be334f62381a2b6b618a5a711}
cd "$tree"
strip() { unifdef -UAROS_LINUX_HOSTED_IPI -U__AROSEXEC_SMP__ 2>/dev/null | grep -v '^[[:space:]]*$' || true; }
git diff --name-only "$base" -- '*.c' '*.h' '*.inc' | while read -r f; do
    if ! git cat-file -e "$base:$f" 2>/dev/null; then
        n=$(strip < "$f" | wc -l); printf '%5s new  %s\n' "$n" "$f"; continue
    fi
    [[ -e $f ]] || { printf '%5s gone %s\n' - "$f"; continue; }
    n=$(diff <(git show "$base:$f" | strip) <(strip < "$f") | grep -c '^[<>]' || true)
    printf '%5s      %s\n' "$n" "$f"
done
