#!/usr/bin/env python3
"""Disposable installed Reverse candidate, not a shipping image or full acceptance."""

import argparse
from datetime import datetime, timedelta, timezone
from functools import partial
from pathlib import Path
import re
import subprocess
import tempfile
import time

from install_stylefs import helper, install_signed_pool, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_stylefs_guest import complete_serial_lines, require, wait
from test_space_lifecycle_guest_133 import poweroff_live_desktop
from test_users_guest_132 import (
    DISK_BYTES, SESSION, fresh, guest as installed_guest, initial_welcome, keys, private_file,
    open_idle_explorer, session, verify, welcome_ordinal,
)

# The UTC convention belongs to this disposable test, not to arbitrary PCs.
guest = partial(installed_guest, rtc_utc=True)

BARRIER = b"STYLEOS REVERSE194 BARRIER"
EDIT = b"STYLEOS SYSTEM EXPLORER RECEIPT"


def assert_barrier_receipts(lines, expected_profiles):
    """Prove successful protected publication preceded each native receipt."""
    barriers = []
    successful_creates = []
    for index, line in enumerate(lines):
        if line.startswith(BARRIER):
            fields = re.fullmatch(
                BARRIER + rb" pid=0x([0-9a-f]+) profile=0x([0-9a-f]+)"
                rb" session=0x([0-9a-f]+) before=0x([0-9a-f]+)"
                rb" after=0x([0-9a-f]+)", line,
            )
            require(fields, "malformed barrier evidence")
            pid, profile, sid, before, after = (
                int(value, 16) for value in fields.groups()
            )
            require(pid and profile and sid and before < after,
                    "no durable history advance")
            barriers.append((index, pid, profile))
        elif line.startswith(EDIT):
            fields = re.fullmatch(
                EDIT + rb" pid=0x([0-9a-f]+) op=0x0*5"
                rb" status=0x0+ directory=0x([0-9a-f]+)", line,
            )
            if fields:
                successful_creates.append(
                    (index, int(fields[1], 16), int(fields[2], 16))
                )
    require([entry[2] for entry in barriers] == expected_profiles,
            "wrong profile or number of protected boundaries")
    require(len(successful_creates) == len(barriers),
            "missing or unprotected native create")
    for barrier, receipt in zip(barriers, successful_creates):
        require(barrier[0] < receipt[0] and barrier[1:] == receipt[1:],
                "create receipt did not follow its own boundary")


def rename_document(desktop, profile, name="reverse195.txt", *, text="abc"):
    """Use the native editor and Explorer, then check the exact move receipt.

    This candidate does not yet record native editor saves. The editor
    creates the input before the tracked rename; no undo is invoked here.
    """
    close = b"STYLEOS DESKTOP WINDOW CLOSE"
    lines = complete_serial_lines(desktop.uart.read_bytes())
    closed = sum(line.startswith(close) for line in lines)
    require(re.fullmatch(r"[a-z]+", text), "unsupported editor fixture text")
    keys(desktop, "f3", "ctrl-n", *text, "ctrl-s")
    wait(desktop, b"SFS129 DOCUMENT SAVE PASS", seconds=180)
    keys(desktop, "alt-f4")
    wait(desktop, close, seconds=120, occurrence=closed + 1)
    return rename_existing_document(desktop, profile, name)


def rename_existing_document(desktop, profile, name="reverse195.txt"):
    """Rename the sole Documents fixture through the ordinary Explorer."""
    pid = open_idle_explorer(desktop, profile)
    prefix = EDIT + b" pid=" + pid
    park = b"STYLEOS TEA70 PARK pid=" + pid + b" "

    def action(operation, *names):
        marker = prefix + f" op=0x{operation:016x} status=0x{0:016x}".encode()
        before = complete_serial_lines(desktop.uart.read_bytes())
        count = sum(line.startswith(marker) for line in before)
        keys(desktop, *names)
        receipt = wait(desktop, marker, seconds=120, occurrence=count + 1)
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            lines = complete_serial_lines(desktop.uart.read_bytes())
            if receipt in lines[len(before):]:
                index = max(i for i, line in enumerate(lines) if line == receipt)
                if any(line.startswith(park) for line in lines[index + 1:]):
                    return lines[len(before):], receipt
            if desktop.proc.poll() is not None:
                break
            time.sleep(.05)
        raise RuntimeError("Explorer did not park after native receipt")

    action(0xc, "ctrl-j")
    action(2, "1")
    desktop.screen("reverse-before-rename")
    lines, receipt = action(
        5, "home", "f2", "ctrl-a",
        *("dot" if letter == "." else letter for letter in name),
        "ret",
    )
    marker = b"STYLEOS REVERSE195 MOVE"
    moves = [(index, re.fullmatch(
        marker + rb" pid=0x([0-9a-f]+) profile=0x([0-9a-f]+)"
        rb" session=0x([0-9a-f]+) object=0x([0-9a-f]+)"
        rb" parent=0x([0-9a-f]+) before=0x([0-9a-f]+)"
        rb" after=0x([0-9a-f]+)", line,
    )) for index, line in enumerate(lines) if line.startswith(marker)]
    require(len(moves) == 1 and moves[0][1], "missing exact move evidence")
    index, match = moves[0]
    owner, actor, sid, object_id, parent, before, after = (
        int(value, 16) for value in match.groups()
    )
    require(owner == int(pid, 16) and actor == profile and sid and
            object_id and parent != profile and before < after,
            "wrong authenticated move evidence")
    require(index < lines.index(receipt) and
            receipt.endswith(f" directory=0x{parent:016x}".encode()),
            "native receipt did not follow its own move")
    require(not any(line.startswith(BARRIER) for line in lines),
            "tracked rename unexpectedly became a barrier")
    desktop.screen("reverse-after-rename")
    keys(desktop, "esc")
    wait(desktop, b"STYLEOS TEA69 RETIRED pid=" + pid + b" ", seconds=120)
    return object_id


def initialize_login_pointer(desktop, name):
    """Match the cursor origin established by normal session admission."""
    frame = desktop.screen(name)
    desktop.x, desktop.y = frame.w // 2, frame.h * 3 // 4


def cold_other_profile_refusal(desktop, alice, bob):
    """Bob's own boundary must not expose or undo Alice's latest move."""
    initial_welcome(desktop)
    keys(desktop, "down")
    welcome_ordinal(desktop, 2, 1)
    keys(desktop, "ret")
    actual = session(wait(desktop, SESSION, seconds=120))
    require(actual[:2] == bob[:2] and actual[0] != alice[0]
            and actual[1] != alice[1], "wrong distinct undo actor")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "reverse-other-profile-login")
    refuse_at_boundary(desktop, "reverse-other-profile-refused")
    print("REVERSE199 distinct cold profile, own boundary and no undo PASS",
          flush=True)


def request_checked_undo(desktop):
    """Compare the real guest calendar with the host's UTC interval."""
    before = int(time.time())
    keys(desktop, "ctrl-alt-z")
    refusal = wait(desktop, b"STYLEOS REVERSE235 CLOCK REFUSAL", seconds=120)
    require(refusal == b"STYLEOS REVERSE235 CLOCK REFUSAL",
            "installed adapter did not refuse missing clock authority")
    sample = wait(desktop, b"STYLEOS REVERSE236 CALENDAR", seconds=120)
    after = int(time.time())
    fields = re.fullmatch(rb"STYLEOS REVERSE236 CALENDAR utc=0x([0-9a-f]+)", sample)
    require(fields, "invalid or unavailable installed calendar")
    stamp = int(fields[1], 16)
    require(before - 2 <= stamp <= after + 2,
            f"guest UTC {stamp} outside host interval {before}..{after}")
    return stamp


def refuse_at_boundary(desktop, screenshot):
    """An authenticated profile with a boundary has no undoable latest."""
    request_checked_undo(desktop)
    summary = wait(desktop, b"STYLEOS REVERSE196 SUMMARY ", seconds=120)
    fields = re.fullmatch(
        rb"STYLEOS REVERSE196 SUMMARY latest=0x([0-9a-f]+)"
        rb" barrier=0x([0-9a-f]+) pending=0x([0-9a-f]+)"
        rb" profile=0x([0-9a-f]+) object=0x([0-9a-f]+)"
        rb" bytes=0x([0-9a-f]+)", summary,
    )
    require(fields, "malformed boundary history summary")
    latest, barrier, pending, profile, obj, size = (
        int(value, 16) for value in fields.groups()
    )
    require(barrier > 0 and (latest, pending, profile, obj, size) ==
            (0, 0, 0, 0, 0), "history exposed a record beyond its boundary")
    wait(desktop, b"STYLEOS REVERSE196 NO UNDO", seconds=120)
    poweroff_live_desktop(desktop, desktop.screen(screenshot), ())
    lines = complete_serial_lines(desktop.uart.read_bytes())
    require(not any(line.startswith((b"STYLEOS REVERSE196 UNDO ",
                                     b"STYLEOS REVERSE196 AFTER ",
                                     b"STYLEOS REVERSE196 SUMMARY FAILED",
                                     BARRIER, b"STYLEOS REVERSE195 MOVE",
                                     TEXT_BARRIER, TEXT_SAVE))
                    for line in lines), "unexpected mutation or failed history query")
    require(sum(line == b"STYLEOS REVERSE196 NO UNDO" for line in lines) == 1,
            "wrong boundary refusal count")


def cold_undo_document(desktop, alice, object_id, previous_id=0):
    """Cold login and exact protected undo; preserve an older reversible entry."""
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] ==
            alice[:2], "undo profile mismatch")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "reverse-undo-login")
    now = request_checked_undo(desktop)
    summary = wait(desktop, b"STYLEOS REVERSE196 SUMMARY ", seconds=120)
    fields = re.fullmatch(
        rb"STYLEOS REVERSE196 SUMMARY latest=0x([0-9a-f]+)"
        rb" barrier=0x([0-9a-f]+) pending=0x([0-9a-f]+)"
        rb" profile=0x([0-9a-f]+) object=0x([0-9a-f]+)"
        rb" bytes=0x([0-9a-f]+)", summary,
    )
    require(fields, "malformed cold history summary")
    latest, barrier, pending, profile, obj, size = (
        int(value, 16) for value in fields.groups()
    )
    require(latest > barrier > 0 and not pending and profile == alice[1]
            and obj == object_id and size == 3,
            "wrong cold durable history record")
    dated = wait(desktop, b"STYLEOS REVERSE237 DATED ", seconds=120)
    date_fields = re.fullmatch(
        rb"STYLEOS REVERSE237 DATED id=0x([0-9a-f]+) created=0x([0-9a-f]+)",
        dated,
    )
    require(date_fields, "malformed durable operation date")
    dated_id, created = (int(value, 16) for value in date_fields.groups())
    require(dated_id == latest and 0 < created <= now + 2,
            "missing or contradictory cold operation date")
    if previous_id is None:
        previous_id = latest - 1
        require(previous_id > barrier, "missing preceding tracked rename")
    undo = wait(desktop, b"STYLEOS REVERSE196 UNDO ", seconds=120)
    require(undo == f"STYLEOS REVERSE196 UNDO id=0x{latest:016x} status=0x{0:016x}".encode(),
            "undo did not commit the reviewed record")
    after = wait(desktop, b"STYLEOS REVERSE196 AFTER ", seconds=120)
    require(after == (
        f"STYLEOS REVERSE196 AFTER status=0x{0:016x}"
        f" latest=0x{previous_id:016x} barrier=0x{barrier:016x}"
        f" pending=0x{0:016x} last=0x{latest:016x}"
        f" same_volume=0x{1:016x}"
    ).encode(), "unexpected protected history after undo")
    if not previous_id:
        keys(desktop, "ctrl-alt-z")
        wait(desktop, b"STYLEOS REVERSE196 NO UNDO", seconds=120)
    lines = complete_serial_lines(desktop.uart.read_bytes())
    require(sum(line.startswith(b"STYLEOS REVERSE196 UNDO ") for line in lines) == 1,
            "undo unexpectedly replayed")
    desktop.screen("reverse-cold-undo")


def cold_restore_deleted_document(desktop, alice, object_id):
    cold_undo_document(desktop, alice, object_id, previous_id=None)


def cold_create_after_move(desktop, alice, object_id):
    """A later ordinary create fences a previously undoable rename."""
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] ==
            alice[:2], "wrong boundary-test owner")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "reverse-boundary-login")
    require(rename_existing_document(desktop, alice[1]) == object_id,
            "boundary test moved the wrong document")
    start = len(complete_serial_lines(desktop.uart.read_bytes()))
    private_file(desktop, alice[1], False, "reverse200-create",
                 name="reverse200.txt")
    assert_barrier_receipts(
        complete_serial_lines(desktop.uart.read_bytes())[start:], [alice[1]]
    )
    poweroff_live_desktop(desktop, desktop.screen("reverse-boundary-poweroff"), ())
    print("REVERSE200 later create published a durable boundary PASS", flush=True)


def cold_delete_after_move(desktop, alice, object_id, *, permanent=False):
    """Delete the sole document through the requested Explorer confirmation."""
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] ==
            alice[:2], "wrong deletion-test owner")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "reverse-delete-login")

    pid = open_idle_explorer(desktop, alice[1])
    prefix = EDIT + b" pid=" + pid
    park = b"STYLEOS TEA70 PARK pid=" + pid + b" "

    def action(operation, *names):
        marker = prefix + f" op=0x{operation:016x} status=0x{0:016x}".encode()
        before = complete_serial_lines(desktop.uart.read_bytes())
        count = sum(line.startswith(marker) for line in before)
        keys(desktop, *names)
        receipt = wait(desktop, marker, seconds=120, occurrence=count + 1)
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            lines = complete_serial_lines(desktop.uart.read_bytes())[len(before):]
            if receipt in lines:
                index = lines.index(receipt)
                if any(line.startswith(park) for line in lines[index + 1:]):
                    return lines, receipt
            if desktop.proc.poll() is not None:
                break
            time.sleep(.05)
        raise RuntimeError("Explorer did not park after deletion-test receipt")

    action(0xc, "ctrl-j")
    _, entered = action(2, "1")
    directory = re.search(rb" directory=0x([0-9a-f]+)$", entered)
    require(directory and int(directory[1], 16) != alice[1],
            "deletion test did not enter Documents")

    # The disposable profile has exactly one document at this point.
    # Cancel the requested confirmation before allowing the actual mutation.
    delete_key = "shift-delete" if permanent else "delete"
    start = len(complete_serial_lines(desktop.uart.read_bytes()))

    def input_and_park(name):
        before = complete_serial_lines(desktop.uart.read_bytes())
        count = sum(line.startswith(park) for line in before)
        keys(desktop, name)
        wait(desktop, park, seconds=120, occurrence=count + 1)

    input_and_park("home")
    input_and_park(delete_key)
    desktop.screen("reverse-delete-confirmation")
    input_and_park("esc")
    cancelled = complete_serial_lines(desktop.uart.read_bytes())[start:]
    require(not any(line.startswith((BARRIER,
                                     prefix + b" op=0x0000000000000005",
                                     b"STYLEOS REVERSE195 MOVE",
                                     b"STYLEOS REVERSE208 DELETE"))
                    for line in cancelled),
            "cancelled confirmation published a mutation or history")
    desktop.screen("reverse-delete-cancelled")
    lines, receipt = action(5, delete_key, "ret")
    if permanent:
        boundaries = [(index, re.fullmatch(
            BARRIER + rb" pid=0x([0-9a-f]+) profile=0x([0-9a-f]+)"
            rb" session=0x([0-9a-f]+) before=0x([0-9a-f]+)"
            rb" after=0x([0-9a-f]+)", line,
        )) for index, line in enumerate(lines) if line.startswith(BARRIER)]
        require(len(boundaries) == 1 and boundaries[0][1],
                "missing or duplicate permanent deletion boundary")
        index, match = boundaries[0]
        owner, profile, sid, before, after = (
            int(value, 16) for value in match.groups()
        )
        require(owner == int(pid, 16) and profile == alice[1] and sid
                and before < after, "wrong permanent deletion boundary")
        require(index < lines.index(receipt)
                and receipt.endswith(b" directory=0x" + directory[1]),
                "permanent deletion receipt preceded its boundary")
        require(sum(line.startswith(prefix + b" op=0x0000000000000005")
                    for line in lines) == 1, "duplicate permanent edit receipt")
        require(not any(line.startswith((b"STYLEOS REVERSE208 DELETE",
                                         b"STYLEOS REVERSE195 MOVE"))
                        for line in lines),
                "permanent deletion used a reversible provider")
        desktop.screen("reverse-after-permanent-delete")
        keys(desktop, "esc")
        wait(desktop, b"STYLEOS TEA69 RETIRED pid=" + pid + b" ", seconds=120)
        poweroff_live_desktop(
            desktop, desktop.screen("reverse-permanent-delete-poweroff"), ()
        )
        return

    marker = b"STYLEOS REVERSE208 DELETE"
    retained = [(index, re.fullmatch(
        marker + rb" pid=0x([0-9a-f]+) profile=0x([0-9a-f]+)"
        rb" session=0x([0-9a-f]+) object=0x([0-9a-f]+)"
        rb" parent=0x([0-9a-f]+) before=0x([0-9a-f]+)"
        rb" after=0x([0-9a-f]+)", line,
    )) for index, line in enumerate(lines) if line.startswith(marker)]
    require(len(retained) == 1 and retained[0][1],
            "missing or duplicate retained-file receipt")
    index, match = retained[0]
    owner, profile, sid, obj, parent, before, after = (
        int(value, 16) for value in match.groups()
    )
    require(owner == int(pid, 16) and profile == alice[1] and sid and
            obj == object_id and parent == int(directory[1], 16) and before < after,
            "wrong retained-file identity")
    require(index < lines.index(receipt) and
            receipt.endswith(b" directory=0x" + directory[1]),
            "native deletion receipt did not follow protected retention")
    require(sum(line.startswith(prefix + b" op=0x0000000000000005")
                for line in lines) == 1, "duplicate native edit receipt")
    require(not any(line.startswith((BARRIER, b"STYLEOS REVERSE195 MOVE"))
                    for line in lines), "retention became an ordinary boundary")
    desktop.screen("reverse-after-delete")
    keys(desktop, "esc")
    wait(desktop, b"STYLEOS TEA69 RETIRED pid=" + pid + b" ", seconds=120)
    poweroff_live_desktop(desktop, desktop.screen("reverse-delete-poweroff"), ())


def cold_owner_boundary_refusal(desktop, alice):
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] ==
            alice[:2], "wrong cold boundary-test owner")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "reverse-cold-boundary-login")
    refuse_at_boundary(desktop, "reverse-cold-boundary-refused")


TEXT_BARRIER = b"STYLEOS REVERSE201 TEXT BARRIER "
TEXT_SAVE = b"STYLEOS REVERSE201 TEXT SAVE "


def assert_text_saves(lines, profile):
    """Match each durable boundary to its exact subsequent text commit."""
    barriers, saves = [], []
    for index, line in enumerate(lines):
        if line.startswith(TEXT_BARRIER):
            fields = re.fullmatch(
                TEXT_BARRIER + rb"profile=0x([0-9a-f]+) session=0x([0-9a-f]+)"
                rb" before=0x([0-9a-f]+) after=0x([0-9a-f]+)", line,
            )
            require(fields, "malformed text boundary")
            owner, sid, before, after = (int(value, 16) for value in fields.groups())
            require(owner == profile and sid and before < after,
                    "invalid text boundary identity or sequence")
            barriers.append(index)
        elif line.startswith(TEXT_SAVE):
            fields = re.fullmatch(
                TEXT_SAVE + rb"created=0x([0-9a-f]+) object=0x([0-9a-f]+)"
                rb" revision=0x([0-9a-f]+) bytes=0x([0-9a-f]+)", line,
            )
            require(fields, "malformed text commit")
            saves.append((index, tuple(int(value, 16) for value in fields.groups())))
    require(len(barriers) == len(saves), "unpaired text commit or boundary")
    for ordinal, (index, _) in enumerate(saves):
        require(barriers[ordinal] < index and
                (ordinal == 0 or saves[ordinal - 1][0] < barriers[ordinal]),
                "text commit preceded its own boundary")
    return [values for _, values in saves]


def cold_text_save_contract(desktop, alice, original_object):
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] ==
            alice[:2], "wrong text-save owner")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "reverse-text-login")
    require(rename_existing_document(desktop, alice[1], "reverse202.txt") ==
            original_object, "text boundary test moved the wrong document")
    fixtures = []
    for shortcut, prefix, letters, marker in (
        ("f3", "Документ-", "abcd", b"SFS129 DOCUMENT SAVE PASS"),
        ("f5", "Заметка-", "efgh", b"SFS129 NOTE SAVE PASS"),
    ):
        start = len(complete_serial_lines(desktop.uart.read_bytes()))
        keys(desktop, shortcut, "ctrl-n", *letters[:3], "ctrl-s")
        wait(desktop, marker, seconds=180)
        keys(desktop, letters[3], "ctrl-s")
        wait(desktop, marker, seconds=180, occurrence=2)
        keys(desktop, "ctrl-s")  # Clean save must not append a boundary.
        close = b"STYLEOS DESKTOP WINDOW CLOSE"
        closed = sum(line.startswith(close)
                     for line in complete_serial_lines(desktop.uart.read_bytes()))
        keys(desktop, "alt-f4")
        wait(desktop, close, seconds=120, occurrence=closed + 1)
        records = assert_text_saves(
            complete_serial_lines(desktop.uart.read_bytes())[start:], alice[1])
        require(len(records) == 2, "wrong number of text commits")
        object_id = records[0][1]
        require(object_id and records == [(1, object_id, 1, 3),
                                         (0, object_id, 2, 4)],
                "wrong text create or overwrite identity")
        fixtures.append((prefix + str(object_id) + ".txt",
                         object_id, letters.encode()))
    poweroff_live_desktop(desktop, desktop.screen("reverse-text-poweroff"), ())
    return fixtures


def cold_interleaved_text_saves(desktop, alice):
    """Save both live drafts in turn; neither draft may be discarded."""
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] ==
            alice[:2], "wrong interleaved-save owner")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "reverse-interleaved-login")
    document_saved = b"SFS129 DOCUMENT SAVE PASS"
    note_saved = b"SFS129 NOTE SAVE PASS"

    # Both drafts are dirty before the first protected remount.
    keys(desktop, "f3", "ctrl-n", "a", "b", "c",
         "f5", "ctrl-n", "d", "e", "f", "f3", "ctrl-s")
    wait(desktop, document_saved, seconds=180)
    keys(desktop, "f5", "ctrl-s")
    wait(desktop, note_saved, seconds=180)

    # Both existing files now have open identities and dirty buffers.
    keys(desktop, "f3", "g", "f5", "h", "f3", "ctrl-s")
    wait(desktop, document_saved, seconds=180, occurrence=2)
    keys(desktop, "ctrl-s", "f5", "ctrl-s")
    wait(desktop, note_saved, seconds=180, occurrence=2)
    keys(desktop, "ctrl-s")

    close = b"STYLEOS DESKTOP WINDOW CLOSE"
    count = sum(line.startswith(close)
                for line in complete_serial_lines(desktop.uart.read_bytes()))
    keys(desktop, "alt-f4")
    wait(desktop, close, seconds=120, occurrence=count + 1)
    keys(desktop, "f3", "alt-f4")
    wait(desktop, close, seconds=120, occurrence=count + 2)
    records = assert_text_saves(
        complete_serial_lines(desktop.uart.read_bytes()), alice[1])
    require(len(records) == 4, "wrong interleaved save count")
    editor_id, note_id = records[0][1], records[1][1]
    require(editor_id and note_id and editor_id != note_id and
            records == [(1, editor_id, 1, 3), (1, note_id, 1, 3),
                        (0, editor_id, 2, 4), (0, note_id, 2, 4)],
            "interleaved save identity or revision changed")
    poweroff_live_desktop(desktop, desktop.screen("reverse-interleaved-poweroff"), ())
    return [(f"Документ-{editor_id}.txt", editor_id, b"abcg"),
            (f"Заметка-{note_id}.txt", note_id, b"defh")]


def check_document(program, disk, public, expected, profile, name, object_id,
                   revision=1):
    """Cold read-only verification of the exact document, identity and bytes."""
    with disk.open("rb") as image:
        result = subprocess.run(
            [program, "check-pool-profile-document", str(image.fileno()),
             public, expected, str(profile), name],
            pass_fds=(image.fileno(),), capture_output=True, text=True,
        )
    print(result.stdout, end="", flush=True)
    require(result.returncode == 0, "document check failed: " + result.stderr)
    require(re.search(
        rf"^FILE object={object_id} revision={revision} bytes={expected.stat().st_size}$",
        result.stdout, re.M
    ), "document identity, revision or length changed")


def absent_document(program, disk, public, expected, profile, name):
    with disk.open("rb") as image:
        run_image(program, "absent-pool-profile-document", image, public,
                  str(expected), str(profile), name)


MANAGEMENT_FRAME = b"STYLEOS MANAGEMENT221 FRAME"


def management_frames(desktop):
    """Only numeric evidence from completed, foreground Management frames."""
    result = []
    for line in complete_serial_lines(desktop.uart.read_bytes()):
        if not line.startswith(MANAGEMENT_FRAME + b" "):
            continue
        match = re.fullmatch(
            MANAGEMENT_FRAME + rb" valid=(\d+) status=(\d+) history=(\d+)"
            rb" retained=(\d+) remaining=(\d+) clear=(\d+) confirm=(\d+)"
            rb" cleaning=(\d+) entry=(\d+) kind=(\d+)", line,
        )
        require(match, "malformed Management frame")
        result.append(tuple(int(value) for value in match.groups()))
    return result


def management_wait(desktop, start, predicate):
    deadline = time.monotonic() + 180
    while time.monotonic() < deadline:
        for frame in management_frames(desktop)[start:]:
            if predicate(frame):
                return frame
        if desktop.proc.poll() is not None:
            break
        time.sleep(.05)
    raise RuntimeError("expected Management frame not presented")


def management_open(desktop):
    start = len(management_frames(desktop))
    frame = desktop.screen("management-before-open")
    desktop.click(60, frame.h - 28)
    wait(desktop, b"STYLEOS USER VIEW132 START", seconds=120)
    # The existing Start menu row 5 is Management; keep the same layout.
    desktop.click(100, frame.h - 188)
    return management_wait(desktop, start, lambda f: f[0] == 1)


POLICY_FRAME = b"STYLEOS MANAGEMENT231 POLICY"


def policy_frames(desktop):
    result = []
    for line in complete_serial_lines(desktop.uart.read_bytes()):
        if not line.startswith(POLICY_FRAME + b" "):
            continue
        match = re.fullmatch(
            POLICY_FRAME + rb" valid=(\d+) mode=(\d+) confirm=(\d+) desired=(\d+)",
            line,
        )
        require(match, "malformed Management policy frame")
        result.append(tuple(int(value) for value in match.groups()))
    return result


def policy_wait(desktop, start, predicate):
    deadline = time.monotonic() + 180
    while time.monotonic() < deadline:
        for frame in policy_frames(desktop)[start:]:
            if predicate(frame):
                return frame
        if desktop.proc.poll() is not None:
            break
        time.sleep(.05)
    raise RuntimeError("expected Management policy frame not presented")


def management_policy_choose(desktop, current, desired, confirm, *, expect_expiry=False):
    """Use the ordinary rendered controls; no test-only policy setter."""
    frame = desktop.screen("management-policy-selection")
    work = frame.h - 54
    height = min(work - 24, 430)
    width = min(frame.w - 24, 620)
    top = (work - height) // 2
    left = (frame.w - width) // 2
    button_width = (width - 166 - 12) // 3
    x = left + 150 + (desired - 1) * (button_width + 6) + button_width // 2
    start = len(policy_frames(desktop))
    desktop.click(x, top + 61)
    policy_wait(desktop, start, lambda f: f == (1, current, 1, desired))
    start = len(policy_frames(desktop))
    weekly_marker = b"STYLEOS REVERSE238 WEEKLY IDLE"
    weekly_count = sum(line.startswith(weekly_marker) for line in
                       complete_serial_lines(desktop.uart.read_bytes()))
    keys(desktop, "ret" if confirm else "esc")
    mode = desired if confirm else current
    policy_wait(desktop, start, lambda f: f == (1, mode, 0, 0))
    if expect_expiry:
        require(confirm and mode == 2, "expiry requires confirmed WEEK")
        return weekly_step_receipt(desktop, 1)
    if confirm and 2 in (current, desired):
        receipt = wait(desktop, weekly_marker, seconds=120,
                       occurrence=weekly_count + 1)
        fields = re.fullmatch(
            weekly_marker + rb" mode=0x([0-9a-f]+) status=0x([0-9a-f]+)"
            rb" before=0x([0-9a-f]+) after=0x([0-9a-f]+)", receipt)
        require(fields, "malformed weekly maintenance receipt")
        actual, status, before, after = (int(value, 16) for value in fields.groups())
        require(actual == mode and status == (10 if mode == 2 else 2)
                and before == after, "weekly maintenance changed fresh history")
    elif not confirm:
        require(sum(line.startswith(weekly_marker) for line in
                    complete_serial_lines(desktop.uart.read_bytes())) == weekly_count,
                "cancelled policy invoked weekly maintenance")


def management_clear_button(desktop):
    frame = desktop.screen("management-panel")
    # Same centered ordinary window and button bounds as initial_windows.
    work = frame.h - 54
    height = min(work - 24, 430)
    top = (work - height) // 2
    desktop.click(frame.w // 2, top + height - 32)


def management_close(desktop):
    prefix = b"STYLEOS DESKTOP WINDOW CLOSE"
    count = sum(line.startswith(prefix) for line in
                complete_serial_lines(desktop.uart.read_bytes()))
    keys(desktop, "alt-f4")
    wait(desktop, prefix, seconds=120, occurrence=count + 1)


WEEKLY_STEP = b"STYLEOS REVERSE239 WEEKLY STEP"


def weekly_step_receipt(desktop, occurrence):
    receipt = wait(desktop, WEEKLY_STEP, seconds=120, occurrence=occurrence)
    fields = re.fullmatch(
        WEEKLY_STEP + rb" through=0x([0-9a-f]+) bytes=0x([0-9a-f]+)"
        rb" published=0x([0-9a-f]+) before=0x([0-9a-f]+)"
        rb" after=0x([0-9a-f]+)", receipt)
    require(fields, "malformed weekly step receipt")
    through, released, published, before, after = (
        int(value, 16) for value in fields.groups())
    require(through and published in (0, 1) and before < after,
            "weekly step did not advance durable storage")
    return through, released, published


def weekly_storage_free(desktop):
    lines = complete_serial_lines(desktop.uart.read_bytes())
    prefix = b"STYLEOS MANAGEMENT239 STORAGE"
    matches = [re.fullmatch(prefix + rb" valid=1 free=(\d+)", line)
               for line in lines if line.startswith(prefix)]
    require(matches and matches[-1], "missing completed storage frame")
    return int(matches[-1][1])


def weekly_refresh(desktop, frame_start, remaining):
    frame = desktop.screen("weekly-refresh")
    work = frame.h - 54
    height = min(work - 24, 430)
    width = min(frame.w - 24, 620)
    top = (work - height) // 2
    left = (frame.w - width) // 2
    desktop.click(left + 16 + (width - 48) // 6, top + height - 73)
    return management_wait(desktop, frame_start,
                           lambda f: f[0] == 1 and f[4] == remaining)


def weekly_login(desktop, alice, label):
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] == alice[:2],
            "wrong weekly fixture owner")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, label)


def installed_weekly_expiry(output, disk, program, public, package, expected, alice):
    """Cold expiry on a disposable disk copy, never the main regression image."""
    with tempfile.TemporaryDirectory(prefix="weekly-disk-", dir=output) as temp:
        copy = Path(temp) / "weekly.raw"
        subprocess.run(["cp", "--reflink=auto", "--sparse=always", disk, copy],
                       check=True)
        def future_base():
            return (datetime.now(timezone.utc) + timedelta(days=8)).strftime(
                "%Y-%m-%dT%H:%M:%S")

        with guest(output / "weekly-publish", copy, rtc_base=future_base()) as desktop:
            weekly_login(desktop, alice, "weekly-publish-login")
            fresh_object = rename_document(desktop, alice[1], "reverse239.txt")
            initial = management_open(desktop)
            require(initial[3] == 3 and initial[4] == 0,
                    "weekly fixture must retain exactly three old bytes")
            through, released, published = management_policy_choose(
                desktop, 1, 2, True, expect_expiry=True)
            retired = management_frames(desktop)[-1]
            require(published == 1 and released == 0 and
                    retired[5] == through and retired[4] > 0 and
                    retired[3] == 3 and retired[2] > 0,
                    "expiry must retire the old prefix before any reclamation")
            management_close(desktop)
            poweroff_live_desktop(desktop, desktop.screen("weekly-publish-poweroff"), ())
        verify(program, copy, public, package)
        check_document(program, copy, public, expected, alice[1],
                       "reverse239.txt", fresh_object)

        with guest(output / "weekly-reclaim", copy, rtc_base=future_base()) as desktop:
            weekly_login(desktop, alice, "weekly-reclaim-login")
            cold = management_open(desktop)
            require(cold == retired, "published expiry did not survive cold boot")
            free_before = weekly_storage_free(desktop)
            released_total = 0
            remaining = cold[4]
            for occurrence in range(1, remaining + 1):
                start = len(management_frames(desktop))
                current = weekly_refresh(desktop, start, remaining - occurrence)
                target, released, published = weekly_step_receipt(desktop, occurrence)
                require(target == through and published == 0,
                        "cleanup changed the published expiry boundary")
                released_total += released
            require(released_total == 3 and current[3] == 0 and
                    current[2] == cold[2] and current[5] == through,
                    "weekly cleanup did not reclaim exactly the retained payload")
            start = len(management_frames(desktop))
            current = weekly_refresh(desktop, start, 0)
            idle = wait(desktop, b"STYLEOS REVERSE238 WEEKLY IDLE", seconds=120)
            fields = re.fullmatch(
                rb"STYLEOS REVERSE238 WEEKLY IDLE mode=0x([0-9a-f]+)"
                rb" status=0x([0-9a-f]+) before=0x([0-9a-f]+)"
                rb" after=0x([0-9a-f]+)", idle)
            require(fields and int(fields[1], 16) == 2 and
                    int(fields[2], 16) == 10 and fields[3] == fields[4] and
                    current[3] == 0 and current[5] == through,
                    "weekly worker was not idle after cleanup")
            print(f"REVERSE239 free sectors before={free_before} "
                  f"after={weekly_storage_free(desktop)}", flush=True)
            management_close(desktop)
            poweroff_live_desktop(desktop, desktop.screen("weekly-reclaim-poweroff"), ())
        verify(program, copy, public, package)
        check_document(program, copy, public, expected, alice[1],
                       "reverse239.txt", fresh_object)
        absent_document(program, copy, public, expected, alice[1], "reverse195.txt")
        print("REVERSE239 installed expiry, cold bounded reclaim, "
              "three retained bytes and live document verification PASS", flush=True)


def cold_management_cancel(desktop, alice):
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] == alice[:2],
            "wrong Management review profile")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "management-retained-login")
    initial = management_open(desktop)
    require(initial[2] > 0 and initial[3] == 3 and initial[8] == 1
            and initial[9] == 2, "retained deletion not shown")
    start = len(management_frames(desktop))
    management_clear_button(desktop)
    management_wait(desktop, start, lambda f: f[6] == 1)
    desktop.screen("management-clear-confirmation")
    start = len(management_frames(desktop))
    keys(desktop, "esc")
    cancelled = management_wait(desktop, start, lambda f: f[0] == 1 and not f[6])
    require(cancelled == initial, "cancel changed review or storage totals")
    management_policy_choose(desktop, 1, 2, False)
    management_policy_choose(desktop, 1, 2, True)
    require(management_frames(desktop)[-1] == initial,
            "weekly maintenance modified fresh retained data")
    management_policy_choose(desktop, 2, 1, True)
    print("REVERSE238 installed weekly worker: fresh data preserved, unlimited refused PASS",
          flush=True)
    require(management_frames(desktop)[-1] == initial,
            "changing retention preference altered retained history")
    management_close(desktop)
    poweroff_live_desktop(desktop, desktop.screen("management-cancel-poweroff"), ())


def cold_management_clear(desktop, alice, expected_retained=0):
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] == alice[:2],
            "wrong Management clear profile")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "management-clear-login")
    initial = management_open(desktop)
    require(initial[2] > 0 and initial[4] == 0 and
            initial[3] == expected_retained, "wrong retained data or history to clear")
    start = len(management_frames(desktop))
    management_clear_button(desktop)
    reviewed = management_wait(desktop, start, lambda f: f[6] == 1)
    require(reviewed[:6] == initial[:6], "review mutated before confirmation")
    start = len(management_frames(desktop))
    keys(desktop, "ret")
    cleared = management_wait(desktop, start,
        lambda f: f[0] == 1 and not any(f[2:5]) and f[5] > initial[5]
        and not f[6] and not f[7] and not f[8])
    desktop.screen("management-cleared")
    management_policy_choose(desktop, 1, 3, True)
    require(management_frames(desktop)[-1] == cleared,
            "disabling empty history changed its durable boundary")
    management_close(desktop)
    poweroff_live_desktop(desktop, desktop.screen("management-cleared-poweroff"), ())
    return cleared[5]


def cold_management_verify(desktop, alice, clear_id):
    initial_welcome(desktop)
    keys(desktop, "ret")
    require(session(wait(desktop, SESSION, seconds=120))[:2] == alice[:2],
            "wrong cold Management profile")
    wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
    initialize_login_pointer(desktop, "management-cleared-cold-login")
    start = len(policy_frames(desktop))
    frame = management_open(desktop)
    policy_wait(desktop, start, lambda f: f == (1, 3, 0, 0))
    require(not any(frame[2:5]) and frame[5] == clear_id
            and not frame[8], "cleared history reappeared after cold boot")
    management_policy_choose(desktop, 3, 1, True)
    require(management_frames(desktop)[-1] == frame,
            "re-enabling history altered the cleared boundary")
    print("REVERSE231 Management: cold disabled preference and explicit re-enable PASS",
          flush=True)
    management_close(desktop)
    refuse_at_boundary(desktop, "management-cleared-no-undo")


def main(efi, output):
    output.mkdir(parents=True, exist_ok=False)
    version = subprocess.check_output(
        ["qemu-system-x86_64", "--version"], text=True
    )
    (output / "qemu-version.txt").write_text(version)
    require(re.search(r"\bversion 8\.2\.2\b", version),
            "acceptance requires QEMU 8.2.2")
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
        alice, bob = fresh(desktop)
        assert_barrier_receipts(
            complete_serial_lines(desktop.uart.read_bytes()),
            [alice[1], bob[1]],
        )
    verify(program, disk, public, package)

    # Separate cold boots prove that retained deletion restores the exact
    # original object and leaves the preceding rename in the history.
    expected_delete = output / "expected-delete-document.txt"
    expected_delete.write_bytes(b"abc")
    with guest(output / "cold-delete-prepare", disk) as desktop:
        initial_welcome(desktop)
        keys(desktop, "ret")
        require(session(wait(desktop, SESSION, seconds=120))[:2] ==
                alice[:2], "wrong deletion-fixture owner")
        wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
        initialize_login_pointer(desktop, "reverse-delete-prepare-login")
        deleted_object = rename_document(desktop, alice[1])
        poweroff_live_desktop(desktop, desktop.screen("reverse-delete-prepare-poweroff"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected_delete, alice[1],
                   "reverse195.txt", deleted_object)
    with guest(output / "cold-delete", disk) as desktop:
        cold_delete_after_move(desktop, alice, deleted_object)
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected_delete, alice[1], "reverse195.txt")
    absent_document(program, disk, public, expected_delete, alice[1],
                    f"Документ-{deleted_object}.txt")
    with guest(output / "cold-management-cancel", disk) as desktop:
        cold_management_cancel(desktop, alice)
    verify(program, disk, public, package)
    with guest(output / "cold-delete-undo", disk) as desktop:
        # The immediately preceding tracked rename is still available.
        # Its ID is the deletion's ID minus one, obtained from the live summary.
        cold_restore_deleted_document(desktop, alice, deleted_object)
        poweroff_live_desktop(desktop, desktop.screen("reverse-delete-restored-poweroff"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected_delete, alice[1],
                   "reverse195.txt", deleted_object)
    absent_document(program, disk, public, expected_delete, alice[1],
                    f"Документ-{deleted_object}.txt")
    # The restored file is now removed by the explicit permanent route.
    with guest(output / "cold-delete-cleanup", disk) as desktop:
        cold_delete_after_move(desktop, alice, deleted_object, permanent=True)
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected_delete, alice[1], "reverse195.txt")
    with guest(output / "cold-permanent-delete-refusal", disk) as desktop:
        cold_owner_boundary_refusal(desktop, alice)
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected_delete, alice[1], "reverse195.txt")
    absent_document(program, disk, public, expected_delete, alice[1],
                    f"Документ-{deleted_object}.txt")
    print("REVERSE208 installed retained delete and cold exact undo PASS", flush=True)
    print("REVERSE213 permanent delete, cold absence and undo refusal PASS", flush=True)

    # A new independent deletion fixture makes the confirmed clear exercise
    # actual retained file data, not merely the retirement of journal rows.
    with guest(output / "cold-management-retain-prepare", disk) as desktop:
        initial_welcome(desktop)
        keys(desktop, "ret")
        require(session(wait(desktop, SESSION, seconds=120))[:2] ==
                alice[:2], "wrong cleanup-fixture owner")
        wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
        initialize_login_pointer(desktop, "management-retain-prepare-login")
        retained_object = rename_document(desktop, alice[1])
        poweroff_live_desktop(desktop, desktop.screen("management-retain-prepare-poweroff"), ())
    verify(program, disk, public, package)
    check_document(program, disk, public, expected_delete, alice[1],
                   "reverse195.txt", retained_object)
    with guest(output / "cold-management-retain", disk) as desktop:
        cold_delete_after_move(desktop, alice, retained_object)
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected_delete, alice[1], "reverse195.txt")
    installed_weekly_expiry(output, disk, program, public, package, expected_delete, alice)
    with guest(output / "cold-management-retained-clear", disk) as desktop:
        retained_clear_id = cold_management_clear(desktop, alice, expected_retained=3)
    verify(program, disk, public, package)
    with guest(output / "cold-management-retained-verify", disk) as desktop:
        cold_management_verify(desktop, alice, retained_clear_id)
    verify(program, disk, public, package)
    absent_document(program, disk, public, expected_delete, alice[1], "reverse195.txt")
    absent_document(program, disk, public, expected_delete, alice[1],
                    f"Документ-{retained_object}.txt")
    print("REVERSE222 Management: real retained payload, explicit clear, cold absence and no undo PASS",
          flush=True)

    with guest(output / "cold", disk) as desktop:
        initial_welcome(desktop)
        keys(desktop, "ret")
        require(session(wait(desktop, SESSION, seconds=120))[:2] ==
                alice[:2], "cold profile mismatch")
        wait(desktop, b"STYLEOS DESKTOP READY", seconds=120)
        initialize_login_pointer(desktop, "reverse-rename-login")
        private_file(desktop, alice[1], True, "cold-duplicate")
        assert_barrier_receipts(
            complete_serial_lines(desktop.uart.read_bytes()), []
        )
        private_file(desktop, alice[1], False, "cold-new-file",
                     name="reverse194.txt")
        assert_barrier_receipts(
            complete_serial_lines(desktop.uart.read_bytes()), [alice[1]]
        )
        print("REVERSE194 installed candidate: two profiles, durable boundary "
              "before native create, cold duplicate refusal, new create PASS",
              flush=True)
        object_id = rename_document(desktop, alice[1])
        # The editor and Explorer have already retired. Exercise the normal
        # desktop power menu and require a clean guest exit before cold read.
        poweroff_live_desktop(desktop, desktop.screen("reverse-before-poweroff"), ())
        print("REVERSE197 normal guest poweroff after rename PASS", flush=True)
    verify(program, disk, public, package)
    expected = output / "expected-document.txt"
    expected.write_bytes(b"abc")
    original_name = f"Документ-{object_id}.txt"
    check_document(program, disk, public, expected, alice[1],
                   "reverse195.txt", object_id)
    absent_document(program, disk, public, expected, alice[1], original_name)
    print("REVERSE195 installed candidate: native rename receipt, "
          "independent cold document bytes PASS", flush=True)

    with guest(output / "cold-other-profile", disk) as desktop:
        cold_other_profile_refusal(desktop, alice, bob)
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1],
                   "reverse195.txt", object_id)
    absent_document(program, disk, public, expected, alice[1], original_name)
    print("REVERSE199 owner document unchanged after other-profile refusal PASS",
          flush=True)

    with guest(output / "cold-undo", disk) as desktop:
        cold_undo_document(desktop, alice, object_id)
        poweroff_live_desktop(desktop, desktop.screen("reverse-after-undo"), ())
        print("REVERSE197 normal guest poweroff after undo PASS", flush=True)
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1],
                   original_name, object_id)
    absent_document(program, disk, public, expected, alice[1], "reverse195.txt")
    print("REVERSE196 installed candidate: cold journal, exact undo, "
          "original document bytes and no replay PASS", flush=True)
    print("REVERSE197 clean shutdown, cold undo and durable restored document PASS",
          flush=True)
    print("REVERSE199 other-profile refusal followed by exact owner undo PASS",
          flush=True)

    with guest(output / "cold-move-create-boundary", disk) as desktop:
        cold_create_after_move(desktop, alice, object_id)
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1],
                   "reverse195.txt", object_id)
    absent_document(program, disk, public, expected, alice[1], original_name)
    with guest(output / "cold-owner-boundary-refusal", disk) as desktop:
        cold_owner_boundary_refusal(desktop, alice)
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1],
                   "reverse195.txt", object_id)
    absent_document(program, disk, public, expected, alice[1], original_name)
    print("REVERSE200 same-owner newer boundary prevents cold older undo PASS",
          flush=True)

    with guest(output / "cold-text-save", disk) as desktop:
        fixtures = cold_text_save_contract(desktop, alice, object_id)
    verify(program, disk, public, package)
    for name, identity, data in fixtures:
        expected_text = output / f"expected-text-{identity}.txt"
        expected_text.write_bytes(data)
        check_document(program, disk, public, expected_text, alice[1], name,
                       identity, revision=2)
    print("REVERSE201 document and note create, overwrite, clean save and cold bytes PASS",
          flush=True)
    check_document(program, disk, public, expected, alice[1],
                   "reverse202.txt", object_id)
    absent_document(program, disk, public, expected, alice[1], "reverse195.txt")
    with guest(output / "cold-text-boundary-refusal", disk) as desktop:
        cold_owner_boundary_refusal(desktop, alice)
    verify(program, disk, public, package)
    check_document(program, disk, public, expected, alice[1],
                   "reverse202.txt", object_id)
    absent_document(program, disk, public, expected, alice[1], "reverse195.txt")
    print("REVERSE202 newer text-save boundary prevents cold older undo PASS",
          flush=True)

    with guest(output / "cold-interleaved-text-saves", disk) as desktop:
        interleaved = cold_interleaved_text_saves(desktop, alice)
    verify(program, disk, public, package)
    for name, identity, data in fixtures + interleaved:
        expected_text = output / f"expected-text-{identity}.txt"
        expected_text.write_bytes(data)
        check_document(program, disk, public, expected_text, alice[1], name,
                       identity, revision=2)
    print("REVERSE202 interleaved dirty drafts and cold exact bytes PASS",
          flush=True)

    # Clear last, so earlier history/undo scenarios keep their fixtures.
    with guest(output / "cold-management-clear", disk) as desktop:
        clear_id = cold_management_clear(desktop, alice)
    verify(program, disk, public, package)
    with guest(output / "cold-management-verify", disk) as desktop:
        cold_management_verify(desktop, alice, clear_id)
    verify(program, disk, public, package)
    for name, identity, data in fixtures + interleaved:
        expected_text = output / f"expected-text-{identity}.txt"
        check_document(program, disk, public, expected_text, alice[1], name,
                       identity, revision=2)
    check_document(program, disk, public, expected, alice[1],
                   "reverse202.txt", object_id)
    print("REVERSE221 Management: rendered review, cancel, exact later undo, "
          "confirmed clear, cold empty history and preserved documents PASS",
          flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.efi.resolve(), args.output.resolve())
