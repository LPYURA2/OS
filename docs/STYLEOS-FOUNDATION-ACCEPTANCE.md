# StyleOS foundation: strict release gate

Evaluate one exact installed-system commit. Component tests and the isolated SMP image cannot substitute for installed-system evidence.

| Criterion | Required evidence | 132.108 status |
|---|---|---|
| Boot and CPU discovery | Install and cold boot with 1/2/4/8 CPUs, topology and AP usage | BLOCKED: owned_low_trial_790.c still admits only one enabled CPU |
| Processes and threads | Real CPL3 apps on different CPUs, timer preemption, threads sharing a process, FP/SIMD isolation, CPU-local TSS/IST, faults | BLOCKED: native_executor_865.c and process_entry_847.S still use global trap/FP state; separate integer CPL3 candidate only |
| Memory and address spaces | Actual RAM utilization, fragmentation/OOM, page permissions, quiescence/TLB before reclaim and reuse | BLOCKED: physical_pool_132.c still uses PG_MAX_MAPS region limits; no integrated SMP retirement protocol |
| Users, IPC, files | Separate profiles, session switching, cross-user denial, concurrent app lifecycle, storage-fault integrity | BLOCKED: not proven with installed SMP |
| Storage and limits | System disk with user data, 500 GB and 1 TB, two disks, full capacity and clean exhaustion; classify and remove critical artificial limits | OPEN: prior guest scenarios useful but insufficient; remaining StyleFS limits and Explorer PIN_MAX=3, RECENT_MAX=5 |
| Build and regressions | EFI/ISO/RAW, matching source tree/hashes, all required CI jobs successful | PENDING: new guest evidence not yet available; cancelled/skipped jobs do not pass |
| Physical hardware | Separate device/driver matrix, no extrapolation from QEMU | NOT TESTED; not a gate for a narrowly scoped QEMU preview, but no universal compatibility claim |
| Kernel update | Signed compatibility check, protected boot replacement, reboot and profile/file preservation on interruption | OPEN: required future update-center capability, not implemented end-to-end |

Verdict: NOT ACCEPTED. Do not remove the installed one-CPU safety gate before the hardware path and shared services are ready. The current system is a developing x86-64/UEFI/QEMU preview, not a daily-ready multicore OS. After meeting the mandatory foundation gates, subsequent kernel improvements can ship as normal updates without blocking system feature development.
