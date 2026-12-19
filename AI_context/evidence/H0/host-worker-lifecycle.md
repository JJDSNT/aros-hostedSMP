# H0 Linux worker lifecycle — 2026-12-18

[host-worker-lifecycle.c](../../../experiments/host-worker-lifecycle.c)
models the boot thread and one secondary. The secondary allocates and
registers its alternate signal stack, initializes thread-local state,
publishes readiness, then parks until the boot thread requests shutdown.
Both paths join the secondary and verify that it disabled and freed its
alternate stack. The injected failure occurs after stack registration and
before the secondary can publish its online state.

Host: Linux 6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39,
GCC 13.3.0. Allowed CPUs 0–7, `cpu.max` of `max 100000`, no thread pinning.
Compiled and run as a Linux process with the host compiler.

```bash
set -e
dir=$(mktemp -d /tmp/aros-hostedsmp-h0-lifecycle.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror -pthread \
    experiments/host-worker-lifecycle.c -o "$dir/lifecycle"
for ((i=0; i<100; i++)); do
    rtk proxy timeout 5s "$dir/lifecycle"
    rtk proxy timeout 5s "$dir/lifecycle" --fail-startup
done > "$dir/lifecycle.log"
rtk proxy sort "$dir/lifecycle.log" | rtk proxy uniq -c
```

```text
    100 online and stop: PASS
    100 startup rollback: PASS
```

The test covers the initialization failure between acquiring resources and
publishing online. It does not inject a real allocation or pthread_create
failure, deliver a late signal, or exercise guest scheduling. Keeping the
worker parked allows H1 to validate startup independently of the IPI sender
lifetime and shutdown races addressed by H2.
