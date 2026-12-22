#!/usr/bin/env bash
# Build the UP targets a hosted SMP series commit can touch, and list the
# sha256 of every object and binary they produce.
#
#   series-up-objects.sh UP_BUILD_DIR OUT_FILE
#
# The build directory must be configured for linux-x86_64 (no variant) from
# the worktree whose checkout is being checked. Two lists from two checkouts
# are compared with diff: an object that differs is a change visible to the
# ordinary uniprocessor build.
set -euo pipefail
build=$1 out=$2
targets="kernel-link-unix kernel-bootstrap-hosted workbench-devs-tap-unix workbench-devs-eth-unix"
log=$out.log
: > "$log"
# A commit can change configure: configure again with the same options.
src=$(sed -n 's/^ *\$ \(.*\)\/configure .*/\1/p' "$build/config.log" | head -1)
if [[ -n $src && $src/configure -nt $build/config.status ]]; then
    (cd "$build" && ./config.status --recheck && ./config.status) >> "$log" 2>&1 \
        || { echo "configure failed, see $log" >&2; exit 1; }
fi
# Moving between checkouts leaves dependency files that name sources or
# headers the checkout no longer has; drop them and their objects.
find "$build/bin" -type f -name '*.d' -print0 2>/dev/null | while IFS= read -r -d '' d; do
    for f in $(tr -d '\\:' < "$d" | tr ' ' '\n' | grep "^${src:-/nonexistent}/"); do
        if [[ ! -e $f ]]; then
            echo "stale $d ($f)" >> "$log"
            rm -f "$d" "${d%.d}.o"
            break
        fi
    done
done
# One target at a time: top-level targets made in parallel run several
# mmake instances that regenerate the same makefiles at once.
for t in $targets; do
    (cd "$build" && make -j"${JOBS:-4}" "$t") >> "$log" 2>&1 || { echo "build of $t failed, see $log" >&2; exit 1; }
done
bin=$build/bin/linux-x86_64
{
    # Module objects (rom/ and arch/ copies, kickstart objects)
    find "$bin/gen/rom/kernel" "$bin/gen/rom/exec" "$bin/gen/rom/task" \
         "$bin/gen/arch/all-unix" "$bin/gen/rom/timer" \
         -name '*.o' 2>/dev/null
    # What a user gets
    find "$bin/AROS/boot/linux" -maxdepth 1 -type f \( -name kernel -o -name AROSBootstrap \)
    find "$bin/AROS" -path '*/Networks/*' \( -name 'tap.device' -o -name 'eth.device' \)
    find "$bin/AROS/boot/linux" -name 'unixio.hidd' -o -name 'timer.device'
} | sort | while read -r f; do
    printf '%s  %s\n' "$(sha256sum < "$f" | cut -c1-64)" "${f#$bin/}"
done > "$out"
echo "$(wc -l < "$out") files listed in $out"
