#!/usr/bin/env python3
"""Regression for ordinary recoverable deletion, on a disposable installed disk."""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from install_stylefs import helper, install_signed_pool
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import complete_serial_lines, require, wait
from test_reverse_installed_194 import (
    absent_document, check_document, cold_delete_after_move,
    management_close, management_frames, management_open, management_wait, policy_wait,
    rename_document, rename_existing_document, weekly_login,
)
from test_space_lifecycle_guest_133 import poweroff_live_desktop
from test_users_guest_132 import DISK_BYTES, fresh, guest, open_idle_explorer, verify


def main(efi, output):
    output.mkdir(parents=True, exist_ok=False)
    version = subprocess.check_output(["qemu-system-x86_64", "--version"], text=True)
    (output / "qemu-version.txt").write_text(version)
    require(re.search(r"\bversion 8\.2\.2\b", version), "requires QEMU 8.2.2")
    disk = output / "installed.raw"
    public = output / "test-public.bin"
    package = output / "system.supdate"
    with tempfile.TemporaryDirectory(prefix="signing-", dir=output) as temp:
        secret = Path(temp) / "key.pem"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519",
                        "-out", secret], check=True)
        public.write_bytes(raw_public(secret))
        sign(efi, package, 13226, secret)
    install_signed_pool(package, public, disk, DISK_BYTES)
    program = helper(output)

    with guest(output / "fresh", disk) as desktop:
        alice, _ = fresh(desktop)
    verify(program, disk, public, package)
    verify_recoverable_delete(output, disk, public, package, program, alice)


def management_bounds(screen):
    work_height = screen.h - 54
    height = min(work_height - 24, 430)
    width = min(screen.w - 24, 620)
    return (screen.w - width) // 2, (work_height - height) // 2, width, height


def click_reviewed_action(desktop, screenshot_label):
    left, top, width, _ = management_bounds(desktop.screen(screenshot_label))
    desktop.click(left + width - 96, top + 287)


def undo_reviewed_action(desktop, screenshot_label):
    """Click the existing reviewed action, then require a successful commit."""
    click_reviewed_action(desktop, screenshot_label)
    receipt = wait(desktop, b"STYLEOS MANAGEMENT242 RESTORE ", seconds=120)
    require(receipt == b"STYLEOS MANAGEMENT242 RESTORE status=0 retained=0",
            "ordinary Management undo did not commit")


def verify_recoverable_delete(output, disk, public, package, program, alice):
    """Exercise ordinary UI on an already configured disposable system.

    All mutations occur inside the guest; independent host checks read only.
    Caller must provide a fresh profile with an empty Documents directory.
    """
    expected = output / "expected-audit.txt"
    expected.write_bytes(b"abc")

    with guest(output / "create-audit", disk) as desktop:
        weekly_login(desktop, alice, "production-audit-login")
        identity = rename_document(desktop, alice[1], "audit.txt")
        poweroff_live_desktop(desktop, desktop.screen("audit-created"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], "audit.txt", identity)

    original_name = f"Документ-{identity}.txt"
    absent_document(program, disk, public, expected, alice[1], original_name)
    with guest(output / "cold-undo-rename", disk) as desktop:
        weekly_login(desktop, alice, "production-cold-undo-rename")
        frame = management_open(desktop)
        require(frame[8] == 1 and frame[9] == 1 and frame[3] == 0,
                "cold rename review missing or not a move")
        undo_reviewed_action(desktop, "audit-undo-rename-before")
        management_close(desktop)
        poweroff_live_desktop(desktop, desktop.screen("audit-rename-undone"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], original_name, identity)
    absent_document(program, disk, public, expected, alice[1], "audit.txt")
    print("REVERSE252 normal image: cold reviewed rename undo PASS", flush=True)

    # A separate normal-image chord case, without replacing the existing
    # Management evidence. The editor/Explorer operations remain ordinary.
    with guest(output / "global-rename-setup", disk) as desktop:
        weekly_login(desktop, alice, "global-rename-setup-login")
        require(rename_existing_document(desktop, alice[1], "audit.txt") == identity,
                "global fixture changed identity")
        poweroff_live_desktop(desktop, desktop.screen("global-rename-setup"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], "audit.txt", identity)
    with guest(output / "global-undo-rename", disk) as desktop:
        weekly_login(desktop, alice, "global-undo-login")
        desktop.key("ctrl-alt-z")
        receipt = wait(desktop, b"STYLEOS REVERSE258 GLOBAL ", seconds=120)
        require(receipt == b"STYLEOS REVERSE258 GLOBAL status=0", "global undo refused")
        poweroff_live_desktop(desktop, desktop.screen("global-undo-result"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], original_name, identity)
    absent_document(program, disk, public, expected, alice[1], "audit.txt")
    print("REVERSE258 normal image: global chord cold exact rename undo PASS", flush=True)

    # Keep the idle-desktop case above. This second case exercises a real
    # native process and requires its ordinary Escape input after global undo.
    with guest(output / "native-focus-setup", disk) as desktop:
        weekly_login(desktop, alice, "native-focus-setup-login")
        require(rename_existing_document(desktop, alice[1], "audit.txt") == identity,
                "native-focus fixture changed identity")
        poweroff_live_desktop(desktop, desktop.screen("native-focus-setup"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], "audit.txt", identity)

    with guest(output / "native-focus-undo", disk) as desktop:
        weekly_login(desktop, alice, "native-focus-login")
        explorer_pid = open_idle_explorer(desktop, alice[1])
        desktop.screen("native-focus-before-undo")
        global_receipt = b"STYLEOS REVERSE258 GLOBAL "
        desktop.key("ctrl-alt-z")
        receipt = wait(desktop, global_receipt, seconds=120)
        require(receipt == global_receipt + b"status=0",
                "global undo refused with native Explorer active")
        desktop.screen("native-focus-after-undo")
        desktop.key("esc")
        wait(desktop, b"STYLEOS TEA69 RETIRED pid=" + explorer_pid + b" ",
             seconds=120)
        poweroff_live_desktop(desktop, desktop.screen("native-focus-poweroff"), ())
        lines = complete_serial_lines(desktop.uart.read_bytes())
        require(sum(line.startswith(global_receipt) for line in lines) == 1,
                "unexpected additional global undo request")
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], original_name, identity)
    absent_document(program, disk, public, expected, alice[1], "audit.txt")
    print("REVERSE259 normal image: global undo with native Explorer focus PASS",
          flush=True)

    with guest(output / "rename-audit-again", disk) as desktop:
        weekly_login(desktop, alice, "production-rename-again-login")
        require(rename_existing_document(desktop, alice[1], "audit.txt") == identity,
                "second rename changed file identity")
        poweroff_live_desktop(desktop, desktop.screen("audit-renamed-again"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], "audit.txt", identity)

    with guest(output / "delete-audit", disk) as desktop:
        # Existing real Explorer test cancels first, then confirms ordinary Delete.
        cold_delete_after_move(desktop, alice, identity)
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected, alice[1], "audit.txt")

    with guest(output / "cold-history", disk) as desktop:
        weekly_login(desktop, alice, "production-cold-history-login")
        frame = management_open(desktop)
        policy_wait(desktop, 0, lambda f: f == (1, 1, 0, 0))
        require(frame[0] == 1 and frame[1] == 0 and frame[2] > 0
                and frame[3] == expected.stat().st_size and frame[4] == 0
                and frame[8] == 1 and frame[9] == 2,
                "ordinary Delete lost its retained payload or history")
        desktop.screen("audit-retained-after-cold-boot")
        require(management_frames(desktop)[-1] == frame, "cold review changed")
        management_close(desktop)
        poweroff_live_desktop(desktop, desktop.screen("audit-review-poweroff"), ())
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected, alice[1], "audit.txt")
    print("REVERSE240 normal image: ordinary Delete retained audit.txt after cold boot PASS",
          flush=True)

    with guest(output / "cold-restore", disk) as desktop:
        weekly_login(desktop, alice, "production-cold-restore-login")
        frame = management_open(desktop)
        require(frame[3] == expected.stat().st_size and frame[9] == 2,
                "cold restore fixture lost retained payload")
        undo_reviewed_action(desktop, "audit-restore-before")
        desktop.screen("audit-restored")
        management_close(desktop)
        poweroff_live_desktop(desktop, desktop.screen("audit-restored-poweroff"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1], "audit.txt", identity)
    print("REVERSE242 ordinary Management restore: cold exact identity and bytes PASS",
          flush=True)

    verify_conflicting_name_refusal(output, disk, public, package, program,
                                    alice, expected, identity)


def select_retained_deletion(desktop, frame):
    left, top, width, height = management_bounds(desktop.screen("conflict-history"))
    button_width = (width - 48) // 3
    older_x = left + 16 + 2 * (button_width + 8) + button_width // 2
    older_y = top + height - 90 + 17
    for _ in range(frame[2] - 1):
        start = len(management_frames(desktop))
        desktop.click(older_x, older_y)
        frame = management_wait(desktop, start, lambda item: item[0] == 1)
        if frame[9] == 2:
            return frame
    raise RuntimeError("retained deletion was not presented")


def verify_conflicting_name_refusal(output, disk, public, package, program,
                                    alice, original_bytes, original_identity):
    """An older deletion cannot overwrite a newer document with the same name."""
    with guest(output / "delete-audit-again", disk) as desktop:
        cold_delete_after_move(desktop, alice, original_identity)
    verify(program, disk, public, package)
    absent_document(program, disk, public, original_bytes, alice[1], "audit.txt")

    replacement_bytes = output / "expected-replacement.txt"
    replacement_bytes.write_bytes(b"def")
    with guest(output / "create-replacement", disk) as desktop:
        weekly_login(desktop, alice, "replacement-login")
        replacement_identity = rename_document(desktop, alice[1], "audit.txt", text="def")
        require(replacement_identity != original_identity, "replacement reused old identity")
        poweroff_live_desktop(desktop, desktop.screen("replacement-created"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, replacement_bytes, alice[1],
                   "audit.txt", replacement_identity)

    with guest(output / "cold-conflict-refusal", disk) as desktop:
        weekly_login(desktop, alice, "conflict-login")
        frame = management_open(desktop)
        require(frame[9] == 1 and frame[3] == original_bytes.stat().st_size,
                "replacement move or retained original missing from history")
        frame = select_retained_deletion(desktop, frame)
        require(frame[9] == 2 and frame[3] == original_bytes.stat().st_size,
                "could not present the retained deletion")
        receipt_prefix = b"STYLEOS MANAGEMENT242 RESTORE "
        count = sum(line.startswith(receipt_prefix) for line in
                    complete_serial_lines(desktop.uart.read_bytes()))
        click_reviewed_action(desktop, "conflict-restore-refused")
        management_close(desktop)
        poweroff_live_desktop(desktop, desktop.screen("conflict-poweroff"), ())
        require(sum(line.startswith(receipt_prefix) for line in
                    complete_serial_lines(desktop.uart.read_bytes())) == count,
                "an ineligible older deletion reached the undo controller")
    verify(program, disk, public, package)
    check_document(program, disk, public, replacement_bytes, alice[1],
                   "audit.txt", replacement_identity)

    with guest(output / "cold-retained-conflict", disk) as desktop:
        weekly_login(desktop, alice, "retained-conflict-login")
        frame = management_open(desktop)
        require(frame[3] == original_bytes.stat().st_size and frame[9] == 1,
                "refusal discarded original retained bytes or changed the history tail")
        frame = select_retained_deletion(desktop, frame)
        require(frame[3] == original_bytes.stat().st_size, "retained original missing")
        click_reviewed_action(desktop, "recovery-proposal")
        wait(desktop, b"STYLEOS MANAGEMENT256 RECOVERY READY", seconds=120)
        desktop.screen("recovery-confirmation")
        undo_reviewed_action(desktop, "recovery-confirm")
        management_close(desktop)
        poweroff_live_desktop(desktop, desktop.screen("retained-conflict-poweroff"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, replacement_bytes, alice[1],
                   "audit.txt", replacement_identity)
    restored_name = f"restored-{original_identity:016x}.txt"
    check_document(program, disk, public, original_bytes, alice[1],
                   restored_name, original_identity)
    print("REVERSE256 conflict: separate confirmation and both cold exact files PASS",
          flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.efi.resolve(), args.output.resolve())
