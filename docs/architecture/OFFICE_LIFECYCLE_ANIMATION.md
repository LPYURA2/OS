# StyleOS Office — lifecycle animation (planned)

Owner requirement (2026-12-10), following the concept discussed 2026-11-13 and 2026-11-22. This is the animated office world, not the productivity suite. Implement after Deep Drop, Style Capsule, Style Space, Style Reverse, Style Link and Style Shield. This document does not claim implementation.

- First boot: full office scene; alarm wakes a character, the others arrive at their computers, Enter transitions to setup/login.
- Routine boot: abbreviated scene; immediately yield to login/desktop readiness.
- Update: boxes arrive, workers unpack/install/check; stage and completion reflect the actual verified update service state (including failures), not a fictitious timer.
- Shutdown: employees finish work, switch off their computers and lights. Never delay poweroff for the animation.
- Desktop and applications remain ordinary StyleOS. The concept originated for mobile and is adapted to the PC.
- Settings must allow completely disabling every animation. Keep normal boot/update status and standard shutdown screens, including the existing accepted graphitic/amber boot fallback. Do not silently change the approved boot screen design.
- Presentation is optional, nonblocking and subordinate to real lifecycle readiness. No dependency in kernel initialization, authentication, update transactions, or shutdown. Do not postpone readiness, obscure diagnostics, add a minimum display time, or hold shutdown on an animation. If graphics or assets are unavailable, fall back immediately to standard status. Audio is not required.
- Acceptance: compare enabled/disabled boot-to-ready, update throughput and shutdown-to-poweroff under identical workloads; report measured overhead rather than asserting zero. Test skip, graphical failure, error, and persisted preference. No implementation in block 133.8.
