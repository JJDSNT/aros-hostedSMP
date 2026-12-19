# H2 shared AROS IPI queue under a Linux test port

[run-ipi-queue.sh](../../../experiments/run-ipi-queue.sh) extracts the
original `rom/kernel/kernel_ipicall.c` and its header at AROS revision
`4bdb4827f9d4103be334f62381a2b6b618a5a711`. It builds that code with a
[minimal Linux test port](../../../experiments/aros-ipi-test-port.h),
then applies the [optional admission patch](../../../patches/aros/0002-kernel-ipi-target-admission.patch)
and rebuilds. The harness uses Linux threads and the original shared AROS
queue algorithm. The normal target compiler and guest runtime are covered
separately.

```bash
rtk proxy bash experiments/run-ipi-queue.sh ~/AROS-base-linux-x86_64-codex
```

Linux 6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39, GCC 13.3.0.
The steady test runs before the patch and after it with optional admission
disabled. With admission enabled, the target is initially parked and the
harness repeats both shutdown interleavings 100 times.

```text
mode=0 hooks=1 wakes=1 sync=1
mode=0 hooks=1 wakes=1 sync=1
100 mode=1 hooks=1 wakes=1 sync=1
100 mode=2 hooks=64 wakes=1 sync=0
```

- Mode 1 pauses a synchronous call after admission and before publication.
  Closing admission rejects a new request bit. The existing publisher
  finishes, the target drains it, and the original caller returns.
- Mode 2 fills the CPU's 64-entry sending pool and starts a synchronous
  call while all entries are outstanding. Closing admission lets that
  caller return without waiting for an entry, and the target drains all
  64 previously admitted calls from a single wake.

Both modes also reject a synchronous call after joining the target.
