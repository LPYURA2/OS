# ISO installation — blocking path and acceptance (133.244)

## Actual state
- tools/make_desktop_iso.py writes the desktop EFI to a FAT El Torito boot image and ISO tree. It is not a standalone installation payload.
- tools/install_stylefs.py:install_signed_pool builds the signed-loader ESP, GPT control partition and paged StyleFS pool on a host-created image. Host-side provisioning is useful for developer tests but is not installation from ISO.
- boot/x86_64/desktop_preflight_850.c calls s132_login on the clean installed desktop profile. boot/x86_64/stylefs_paged_guest_34.inc refuses if s132_configured is false; the reported 132-signed-user-pool-required is a correct admission failure, not a reason to admit an unsigned root.
- A separate ISO blank-media regression records the actual startup boundary. It is deliberately red until a real installer exists, and must not be reinterpreted as passing install acceptance.

## Required implementation, not yet present
1. Distinct signed installation media build: verify signed generation against an explicitly supplied trusted public key, package the signed generation and exact compatible installed loader. No secret key in media, Git or logs. Never treat a key provided by the generation itself as a trust anchor. Test signing uses a disposable key and never produces a public release.
2. Dedicated pre-desktop installer path: enumerate candidate block devices using admitted firmware interfaces, identify the read-only installation source, validate stable identity and exact geometry, show target capacity/identity and explicit install/destructive confirmation. Reject source, ambiguous, unsupported and nonblank disks until the corresponding reviewed install policies exist. No autoformat merely on boot.
3. Reuse the validated single-pool geometry, GPT/ESP, control and generation publication contracts. Port only the needed host provisioning operations to a bounded real guest storage provider; no fixed 20 GB template, no host-prepared target, no fake install screen. Verify every written structure and generation, preserve publication ordering so interrupted installs cannot admit an unsigned or half-published system. Do not change accepted StyleFS format or weaken loader/guard checks.
4. Actual completion only after durable verification. Power off normally. Detach the ISO and boot the same disk alone with a fresh OVMF variable store (avoid accidental fallback to ISO or stale boot entry). Complete the existing first-run locale/account setup; verify login, native file save/readback and subsequent cold entry.
5. Tests: blank disk successful path, cancel before writes, read-only media, wrong signature/trust key, ambiguous/wrong target, insufficient space, interrupted publication and cold verification. QEMU 8.2.2, disposable disk images only. Keep the existing ordinary installed regression and all prior tests. Physical hardware is a separate acceptance.

## Acceptance
No successful claim until the test drives actual user-visible installer confirmation with an initially blank disk; guest itself writes and verifies the signed system; ISO is physically absent from the next QEMU command; first setup succeeds on disk-only boot; an independent cold check verifies the signed installed pool. No use of install_signed_pool on the target disk in this end-to-end test.

## 133.245 — standalone provisioning core (candidate)

The new installer/install_core.c implements the portable storage transaction; include/styleos/installer_245.h defines the private provider contract. It requires a real stable exclusive target and trusted read-only media, checks the entire disk is blank, verifies the signed generation and expected ESP digest before writes, creates real pool roots and generation, reopens and compares bytes, publishes redundant GPT and initializes the existing CONTROL journal. The firmware adapter and ISO medium still need to be implemented. The host test exercises only regular disposable files; do not treat it as an ISO or hardware result. See CURRENT for exact state.

## 133.246 — first UEFI installer ISO candidate

The standalone installer/uefi_install.c calls the 245 core. The signed media build embeds an authenticated ESP-only payload and generation into an independent EFI application, not an already installed target. It accepts a unique fixed 512-byte target only, requires read-only source and explicit confirmation, generates fresh random identities, and does not boot the target in the installer session. Actual acceptance is tools/test_install_iso_246.py: cancel, install, poweroff, detach ISO, run normal OOBE from disk with new firmware variables, cold entry. Full CI is required; temporary UEFI console is functional, not a final visual design. RDRAND, compatible read-only UEFI BlockIO and existing El Torito payload capacity are current candidate constraints. No claim for arbitrary hardware or Secure Boot.
