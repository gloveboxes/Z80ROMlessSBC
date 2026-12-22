from __future__ import annotations

import argparse
from contextlib import redirect_stderr, redirect_stdout
import io
import json
from pathlib import Path
import shlex
import subprocess
import struct
import tempfile
import unittest
from unittest.mock import MagicMock, patch

import pico_flash as flash
import pico_disk_task as disk_task
from pico_supervisor import FlashError


REPO_ROOT = Path(__file__).resolve().parents[1]
IMAGE_BYTES = flash.cpm_images.DISK_IMAGE_BYTES


class DiskFlashTaskTests(unittest.TestCase):
    def test_system_task_builds_matching_pair_before_flashing(self) -> None:
        tasks = json.loads((REPO_ROOT / ".vscode/tasks.json").read_text())["tasks"]
        task = next(t for t in tasks if t["label"] ==
                    "03 - Build and flash Pico - CP/M system and Drive A")
        stages = [shlex.split(stage.strip()) for stage in task["command"].split("&&")]
        self.assertEqual(stages[-2], [
            "python", "scripts/z80_docker.py", "images",
            "--output-dir", "build/cpm-system-update",
        ])
        self.assertEqual(stages[-1], [
            "python", "scripts/pico_flash.py", "system", "--boot-package",
            "build/cpm-system-update/z80boot.pkg", "--drive-a",
            "build/cpm-system-update/drive_a_cpm63k-z80.img", "--power-confirmed", "--force",
        ])

    def test_disk_task_uses_current_source_disks(self) -> None:
        configuration = json.loads((REPO_ROOT / ".vscode/tasks.json").read_text())
        tasks = configuration["tasks"]
        disk_tasks = [
            task for task in tasks if " - Flash Pico - " in task["label"]
        ]
        self.assertEqual([task["label"] for task in disk_tasks],
                         ["04 - Flash Pico - CP/M disks"])
        task = disk_tasks[0]
        self.assertEqual(task["args"], [
            "scripts/pico_disk_task.py", "--selection", "${input:picoDiskDrive}",
            "--confirmation", "${input:picoDiskFlashSafety}",
        ])
        self.assertEqual(task["windows"]["args"], [
            "scripts\\pico_disk_task.py", "--selection", "${input:picoDiskDrive}",
            "--confirmation", "${input:picoDiskFlashSafety}",
        ])
        inputs = {item["id"]: item for item in configuration["inputs"]}
        self.assertEqual(inputs["picoDiskDrive"]["options"], [
            "A", "B", "C", "D",
            {"label": "All drives (A-D)", "value": "ALL"},
        ])

        source_images = {
            "A": "build/cpm-disk-update/drive_a_cpm63k-z80.img",
            "B": "build/cpm-disk-update/drive_b_bdsc.img",
            "C": "build/cpm-disk-update/drive_c_escape.img",
            "D": "build/cpm-disk-update/drive_d_blank.img",
        }
        for selection in (*"ABCD", "ALL"):
            with self.subTest(selection=selection):
                arguments = disk_task.flash_arguments(selection)
                assignments = [
                    arguments[index + 1]
                    for index, argument in enumerate(arguments) if argument == "--drive"
                ]
                drives = "ABCD" if selection == "ALL" else selection
                self.assertEqual(
                    assignments, [f"{drive}={source_images[drive]}" for drive in drives]
                )
                if selection == "ALL":
                    self.assertEqual(
                        arguments[arguments.index("--boot-package") + 1],
                        "build/cpm-disk-update/z80boot.pkg",
                    )
                else:
                    self.assertNotIn("--boot-package", arguments)
                self.assertEqual(arguments[-2:], ["--power-confirmed", "--force"])

    def test_disk_task_builds_then_flashes_once(self) -> None:
        with patch.object(disk_task.subprocess, "run") as run:
            self.assertEqual(
                disk_task.run("C", disk_task.CONFIRMATION),
                0,
            )
        self.assertEqual(run.call_count, 2)
        self.assertEqual(run.call_args_list[0].args[0], [
            disk_task.sys.executable,
            "scripts/z80_docker.py",
            "images",
            "--output-dir",
            "build/cpm-disk-update",
        ])
        self.assertEqual(
            run.call_args_list[1].args[0],
            disk_task.flash_arguments("C"),
        )
        self.assertTrue(all(call.kwargs == {
            "cwd": REPO_ROOT,
            "check": True,
        } for call in run.call_args_list))

    def test_build_and_flash_task_uses_one_selection_on_both_platforms(self) -> None:
        tasks = json.loads((REPO_ROOT / ".vscode/tasks.json").read_text())["tasks"]
        task = next(t for t in tasks if t["label"] ==
                    "07 - Build and flash Pico - CP/M application disks")
        for args in (task["args"], task["windows"]["args"]):
            self.assertEqual(args[1:], [
                "--selection", "${input:picoDiskDrive}",
                "--confirmation", "${input:picoDiskFlashSafety}", "--build-apps",
            ])
        self.assertEqual(task["dependsOn"], "Setup Pico flash environment")

    def test_build_and_flash_uses_selected_drive_for_each_step(self) -> None:
        for selection in ("C", "ALL"):
            with self.subTest(selection=selection), \
                    patch.object(disk_task.subprocess, "run") as run:
                self.assertEqual(disk_task.run(selection, disk_task.CONFIRMATION, True), 0)
                self.assertEqual(run.call_count, 3)
                self.assertEqual(run.call_args_list[0].args[0], [
                    disk_task.sys.executable, "scripts/z80_docker.py", "apps",
                    "-d", str(REPO_ROOT / "src/disks/native"), "--drive", selection,
                ])
                self.assertEqual(run.call_args_list[1].args[0], [
                    disk_task.sys.executable, "scripts/z80_docker.py", "images",
                    "--output-dir", "build/cpm-disk-update",
                ])
                self.assertEqual(run.call_args_list[2].args[0],
                                 disk_task.flash_arguments(selection))
                self.assertTrue(all(call.kwargs == {
                    "cwd": REPO_ROOT, "check": True,
                } for call in run.call_args_list))

    def test_build_and_flash_stops_on_build_failure(self) -> None:
        for failed_step in (0, 1):
            with self.subTest(failed_step=failed_step), \
                    patch.object(disk_task.subprocess, "run") as run:
                run.side_effect = [None] * failed_step + [
                    subprocess.CalledProcessError(1, "build")
                ]
                with self.assertRaises(subprocess.CalledProcessError):
                    disk_task.run("C", disk_task.CONFIRMATION, True)
                self.assertEqual(run.call_count, failed_step + 1)

    def test_command_failures_report_cleanly_and_stop(self) -> None:
        for failed_step in (0, 1, 2):
            with self.subTest(failed_step=failed_step):
                stderr = io.StringIO()
                with patch.object(disk_task.sys, "argv", [
                    "pico_disk_task.py", "--selection", "C", "--confirmation",
                    disk_task.CONFIRMATION, "--build-apps",
                ]), patch.object(disk_task.subprocess, "run") as run, \
                        redirect_stderr(stderr):
                    run.side_effect = [None] * failed_step + [
                        subprocess.CalledProcessError(2, "command")
                    ]
                    self.assertEqual(disk_task.main(), 2)
                self.assertEqual(run.call_count, failed_step + 1)
                self.assertEqual(stderr.getvalue(),
                                 "Disk task failed (exit code 2); see output above.\n")

    def test_disk_task_cancellation_does_not_run_commands(self) -> None:
        with redirect_stdout(io.StringIO()), \
                patch.object(disk_task.subprocess, "run") as run:
            self.assertEqual(disk_task.run("ALL", "Cancel"), 1)
            self.assertEqual(disk_task.run("ALL", "Cancel", True), 1)
        run.assert_not_called()

    def test_full_provision_builds_firmware_natively_then_images_in_container(self) -> None:
        tasks = json.loads((REPO_ROOT / ".vscode/tasks.json").read_text())["tasks"]
        task = next(t for t in tasks if t["label"] ==
                    "17 - Build and flash Pico - Phase 10 20 MHz firmware and disks (Breadboard)")
        command = task["command"]
        stages = [shlex.split(stage.strip()) for stage in command.split("&&")]
        self.assertIn("${input:picoProvisionSafety}", command)
        self.assertEqual(stages[2], [
            "python", "scripts/pico_build.py", "--build-dir", "build", "--target",
            "z80_stage10_websocket_terminal",
        ])
        self.assertEqual(stages[3], [
            "python", "scripts/z80_docker.py", "images",
            "--output-dir", "build/cpm-layout-upgrade", "--firmware",
            "build/src/stage10_websocket_terminal/z80_stage10_websocket_terminal.bin",
        ])
        self.assertEqual(stages[5][:2], ["picotool", "load"])


class DiskFlashTests(unittest.TestCase):
    def setUp(self) -> None:
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.directory = Path(directory.name)
        self.output = io.StringIO()
        stdout = redirect_stdout(self.output)
        stdout.__enter__()
        self.addCleanup(stdout.__exit__, None, None, None)
        self.source = self.directory / "native.img"
        self.data = b"\xe5" * IMAGE_BYTES
        self.source.write_bytes(self.data)

    def arguments(self, **overrides: object) -> argparse.Namespace:
        values = dict(
            drive=[("B", self.source)], serial="TEST", port=None,
            stopped=False, power_confirmed=True, bootsel=False,
            no_disconnect=False, no_reboot=False, timeout=1,
        )
        values.update(overrides)
        return argparse.Namespace(**values)

    def boot_package(self) -> tuple[bytes, bytes]:
        system = bytes(index & 255 for index in range(flash.cpm_images.CPM_SYSTEM_BYTES))
        system = (
            system[:flash.cpm_images.BIOS_DIRECTORY_BUFFER - flash.cpm_images.CCP_BASE]
            + bytes(128)
        )
        bios = bytearray(flash.cpm_images.Z80_IMAGE_BYTES - flash.cpm_images.BIOS_BASE)
        bios[:3] = b"\xc3\x00\xfd"
        for drive in range(4):
            struct.pack_into("<8H", bios, 0x20 + drive * 16,
                             0, 0, 0, 0, flash.cpm_images.BIOS_DIRECTORY_BUFFER,
                             flash.cpm_images.BIOS_BASE + 0x60, 0,
                             flash.cpm_images.BIOS_BASE + 0x80 + drive * 32)
        struct.pack_into("<HBBBHHBBHH", bios, 0x60,
                         32, 4, 15, 0, 251, 63, 0x80, 0, 0, 2)
        code = flash.cpm_images.banked_transfer_code()
        offset = flash.cpm_images.BANKED_CODE_ADDRESS - flash.cpm_images.BIOS_BASE
        bios[offset:offset + len(code)] = code
        bios = bytes(bios)
        memory = flash.cpm_images.build_z80_image(system, bios)
        package = flash.cpm_images.build_boot_package(memory)
        native = flash.cpm_images.build_native_drive(self.data, system, bios)
        return package, native

    def test_disks_with_boot_package_validate_and_snapshot_before_device_access(self) -> None:
        package, native = self.boot_package()
        boot = self.directory / "boot.pkg"
        boot.write_bytes(package)
        self.source.write_bytes(native)
        args = self.arguments(drive=[(drive, self.source) for drive in "ABCD"], boot_package=boot)
        writes = []

        def prepare(args):
            boot.write_bytes(b"changed")
            self.source.write_bytes(b"changed")
            return "TEST"

        def tool(arguments, device):
            if arguments[0] == "load":
                writes.append((int(arguments[6], 16), Path(arguments[2]).read_bytes()))

        with (patch.object(flash, "prepare_storage", side_effect=prepare),
              patch.object(flash, "check_drive_a") as installed_check,
              patch.object(flash, "picotool", side_effect=tool)):
            flash.flash_disks(args)
        self.assertEqual(writes, [(0x101E0000, package)] +
                         [(flash.DISK_ADDRESSES[d], native) for d in "ABCD"])
        installed_check.assert_not_called()

    def test_disks_reject_invalid_boot_pair_before_device_access(self) -> None:
        package, native = self.boot_package()
        boot = self.directory / "boot.pkg"
        boot.write_bytes(package)
        for drives in ([('B', self.source)], [('A', self.source)]):
            with (patch.object(flash, "prepare_storage") as prepare,
                  patch.object(flash, "picotool") as run):
                with self.assertRaises(FlashError):
                    flash.flash_disks(self.arguments(drive=drives, boot_package=boot))
                prepare.assert_not_called()
                run.assert_not_called()

    def test_force_skips_firmware_handshake_but_checks_journal(self) -> None:
        with (
            patch.object(flash, "pico_ports", return_value=[MagicMock()]),
            patch.object(flash, "resolve_device", return_value=("PORT", "TEST")),
            patch.object(flash, "disconnect_picocom"),
            patch.object(flash, "require_free_port"),
            patch.object(flash, "open_supervisor") as connection,
            patch.object(flash, "picotool", return_value=flash.STORAGE_LAYOUT_FEATURE) as picotool,
            patch.object(flash, "check_journal") as journal,
        ):
            self.assertEqual(flash.prepare_storage(self.arguments(force=True)), "TEST")
        connection.assert_not_called()
        picotool.assert_called_once_with(["info", "-F"], "TEST")
        journal.assert_called_once_with("TEST")

    def test_every_selected_drive_rejects_unknown_or_old_firmware_layout(self) -> None:
        for drive in "ABCD":
            for info in ("features: USB stdin / stdout", "z80sbc-storage:old",
                         flash.STORAGE_LAYOUT_FEATURE + ":extra", "wrong-" + flash.STORAGE_LAYOUT_FEATURE):
                with (
                    self.subTest(drive=drive, info=info),
                    patch.object(flash, "prepare_target", return_value="TEST"),
                    patch.object(flash, "picotool", return_value=info) as tool,
                    patch.object(flash, "check_journal") as journal,
                ):
                    with self.assertRaisesRegex(FlashError, "no storage writes"):
                        flash.flash_disks(self.arguments(drive=[(drive, self.source)], force=True))
                self.assertEqual([call.args[0][0] for call in tool.call_args_list], ["info"])
                journal.assert_not_called()

    def test_system_update_rejects_old_firmware_before_any_storage_write(self) -> None:
        args = self.system_arguments()
        with (
            patch.object(flash, "prepare_target", return_value="TEST"),
            patch.object(flash, "picotool", return_value="old firmware") as tool,
            patch.object(flash, "check_journal") as journal,
        ):
            with self.assertRaisesRegex(FlashError, "no storage writes"):
                flash.flash_system(args)
        tool.assert_called_once_with(["info", "-F"], "TEST")
        journal.assert_not_called()

    def test_old_geometry_and_overlapping_allocation_maps_are_rejected(self) -> None:
        package, native = self.boot_package()
        offset = flash.cpm_images.BOOT_PAYLOAD_OFFSET
        bios = flash.cpm_images.BIOS_BASE
        for fault in ("old-dsm", "old-reservation", "overlap", "undersized", "unreferenced-dpb"):
            for target in ("package", "drive"):
                with self.subTest(fault=fault, target=target):
                    memory = bytearray(package[offset:])
                    drive = bytearray(native)
                    buffer = memory if target == "package" else drive
                    base = bios if target == "package" else flash.cpm_images.CPM_SYSTEM_BYTES
                    if fault == "old-dsm":
                        struct.pack_into("<H", buffer, base + 0x65, 155)
                    elif fault == "old-reservation":
                        buffer[base + 0x69] = 0xc0
                    elif fault == "overlap":
                        struct.pack_into("<H", buffer, base + 0x20 + 16 + 14, bios + 0x80)
                    elif fault == "undersized":
                        struct.pack_into("<H", buffer, base + 0x20 + 3 * 16 + 14, 0xFFF0)
                    else:
                        struct.pack_into("<H", buffer, base + 0x20 + 10, 0xFD50)
                    changed_package = flash.cpm_images.build_boot_package(bytes(memory))
                    with self.assertRaisesRegex(FlashError, "geometry/allocation maps"):
                        flash.validate_boot_pair(changed_package, bytes(drive))

    def system_arguments(self, **overrides: object) -> argparse.Namespace:
        package, native = self.boot_package()
        boot = self.directory / "z80boot.pkg"
        boot.write_bytes(package)
        self.source.write_bytes(native)
        return self.arguments(boot_package=boot, drive_a=self.source, **overrides)

    def test_system_update_writes_only_matching_boot_and_drive_a_snapshots(self) -> None:
        args = self.system_arguments()
        expected = [args.boot_package.read_bytes(), self.source.read_bytes()]
        writes = []

        def prepare(args: argparse.Namespace) -> str:
            args.boot_package.write_bytes(b"changed")
            args.drive_a.write_bytes(b"changed")
            return "TEST"

        def tool(arguments: list[str], device: str) -> None:
            if arguments[0] == "load":
                self.assertEqual(arguments[1], "-v")
                writes.append((int(arguments[6], 16), Path(arguments[2]).read_bytes()))

        with (
            patch.object(flash, "prepare_storage", side_effect=prepare),
            patch.object(flash, "picotool", side_effect=tool) as run,
        ):
            flash.flash_system(args)
        self.assertEqual(writes, list(zip((0x101E0000, 0x10200000), expected)))
        self.assertLess(writes[0][0] + len(writes[0][1]),
                        flash.FLASH_BASE + flash.cpm_images.FLASH_ENV_OFFSET)
        self.assertEqual(run.call_args.args, (["reboot"], "TEST"))

    def test_system_rejects_damaged_or_mismatched_inputs_before_device_access(self) -> None:
        for damage in ("header", "payload", "size", "drive"):
            with self.subTest(damage=damage):
                args = self.system_arguments()
                package = bytearray(args.boot_package.read_bytes())
                if damage == "header":
                    package[0] ^= 1
                elif damage == "payload":
                    package[-1] ^= 1
                elif damage == "size":
                    package = package[:-1]
                else:
                    args.drive_a.write_bytes(self.data)
                args.boot_package.write_bytes(package)
                with (
                    patch.object(flash, "prepare_storage") as prepare,
                    patch.object(flash, "picotool") as run,
                ):
                    with self.assertRaises(FlashError):
                        flash.flash_system(args)
                prepare.assert_not_called()
                run.assert_not_called()

    def test_system_pending_journal_prevents_writes(self) -> None:
        args = self.system_arguments()
        with (
            patch.object(flash, "prepare_target", return_value="TEST"),
            patch.object(flash, "check_journal", side_effect=FlashError("pending journal")),
            patch.object(flash, "picotool", return_value=flash.STORAGE_LAYOUT_FEATURE) as run,
        ):
            with self.assertRaises(FlashError):
                flash.flash_system(args)
        run.assert_called_once_with(["info", "-F"], "TEST")

    def test_system_write_failure_prevents_further_writes_and_reboot(self) -> None:
        for fail_at in (1, 2):
            args = self.system_arguments()
            calls = []

            def tool(arguments: list[str], device: str) -> None:
                self.assertEqual(arguments[0], "load")
                calls.append(arguments)
                if len(calls) == fail_at:
                    raise FlashError("verification failed")

            with (
                self.subTest(fail_at=fail_at),
                patch.object(flash, "prepare_storage", return_value="TEST"),
                patch.object(flash, "picotool", side_effect=tool),
            ):
                with self.assertRaises(FlashError):
                    flash.flash_system(args)
            self.assertEqual(len(calls), fail_at)

    def test_system_cli_dispatch_and_no_reboot(self) -> None:
        args = self.system_arguments(no_reboot=True)
        with (
            patch.object(flash, "prepare_storage", return_value="TEST"),
            patch.object(flash, "picotool") as run,
        ):
            flash.flash_system(args)
        self.assertEqual([c.args[0][0] for c in run.call_args_list], ["load", "load"])
        with (
            patch.object(flash.sys, "argv", [
                "pico_flash.py", "system", "--boot-package", str(args.boot_package),
                "--drive-a", str(args.drive_a), "--power-confirmed",
            ]),
            patch.object(flash, "flash_system") as system,
        ):
            self.assertEqual(flash.main(), 0)
        self.assertFalse(system.call_args.args[0].force)

    def test_drive_mapping_parser(self) -> None:
        self.assertEqual(flash.drive_image("b=some path/disk=1.dsk"), (
            "B", Path("some path/disk=1.dsk"),
        ))
        for value in ("", "B", "B=", "=disk.img", "E=disk.img", "AB=disk.img"):
            with self.subTest(value=value), self.assertRaises(argparse.ArgumentTypeError):
                flash.drive_image(value)

    def test_native_exact_geometry_not_extension(self) -> None:
        source = self.directory / "native.dsk"
        source.write_bytes(self.data)
        self.assertEqual(flash.load_disk_image("B", source), self.data)
        for size in (0, IMAGE_BYTES - 1, IMAGE_BYTES + 1, 4 * 1024 * 1024):
            source.write_bytes(bytes(size))
            with self.subTest(size=size), self.assertRaises(FlashError):
                flash.load_disk_image("B", source)

    def test_checked_in_native_disks_load_unchanged(self) -> None:
        for name in flash.cpm_images.SOURCE_DISK_NAMES:
            with self.subTest(image=name):
                source = REPO_ROOT / "src/disks/native" / name
                drive = "ABCD"[flash.cpm_images.SOURCE_DISK_NAMES.index(name)]
                self.assertEqual(flash.load_disk_image(drive, source), source.read_bytes())

    def test_all_inputs_validated_before_disconnect_or_stop(self) -> None:
        bad = self.directory / "bad.img"
        bad.write_bytes(b"bad")
        for mappings in (
            [], [("E", self.source)], [("B", self.source), ("B", self.source)],
            [("B", self.source), ("C", bad)],
        ):
            with (
                self.subTest(mappings=mappings),
                patch.object(flash, "prepare_storage") as prepare,
                patch.object(flash, "picotool") as tool,
            ):
                with self.assertRaises(FlashError):
                    flash.flash_disks(self.arguments(drive=mappings))
            prepare.assert_not_called()
            tool.assert_not_called()

    def test_selected_writes_journal_first_no_backups_and_one_reboot(self) -> None:
        events: list[str] = []
        reads: list[tuple[int, int]] = []
        writes: list[tuple[int, bytes]] = []
        paths: list[Path] = []

        def tool(arguments: list[str], device: str) -> None:
            self.assertEqual(device, "TEST")
            events.append(arguments[0])
            if arguments[0] == "info":
                return flash.STORAGE_LAYOUT_FEATURE
            if arguments[0] == "save":
                start, end = int(arguments[2], 16), int(arguments[3], 16)
                reads.append((start, end))
                Path(arguments[4]).write_bytes(b"\xff" * (end - start))
            elif arguments[0] == "load":
                self.assertEqual(arguments[1], "-v")
                self.assertEqual(arguments[3:6], ["-t", "bin", "-o"])
                self.assertNotIn("-F", arguments)
                path = Path(arguments[2])
                paths.append(path)
                writes.append((int(arguments[6], 16), path.read_bytes()))

        with (
            patch.object(flash, "prepare_target", return_value="TEST") as prepare,
            patch.object(flash, "picotool", side_effect=tool),
        ):
            args = self.arguments(drive=[("B", self.source), ("C", self.source)])
            flash.flash_disks(args)
        prepare.assert_called_once_with(args)
        self.assertEqual(events, ["info", "save", "load", "load", "reboot"])
        self.assertEqual(reads, [(flash.JOURNAL_BASE, flash.JOURNAL_BASE + 4096)])
        self.assertEqual(writes, [(0x10280000, self.data), (0x10300000, self.data)])
        self.assertTrue(all(not path.exists() for path in paths))
        self.assertEqual(self.source.read_bytes(), self.data)
        self.assertIn("No backups", self.output.getvalue())

    def test_all_four_slot_ranges_are_exact(self) -> None:
        writes: list[tuple[int, int]] = []

        def tool(arguments: list[str], device: str) -> None:
            if arguments[0] == "load":
                writes.append((int(arguments[6], 16), Path(arguments[2]).stat().st_size))

        with (
            patch.object(flash, "prepare_storage", return_value="TEST"),
            patch.object(flash, "check_drive_a") as check_a,
            patch.object(flash, "picotool", side_effect=tool),
        ):
            flash.flash_disks(self.arguments(drive=[(drive, self.source) for drive in "ABCD"]))
        check_a.assert_called_once()
        self.assertEqual(writes, [
            (0x10200000, IMAGE_BYTES), (0x10280000, IMAGE_BYTES),
            (0x10300000, IMAGE_BYTES), (0x10380000, IMAGE_BYTES),
        ])
        self.assertEqual(writes[-1][0] + writes[-1][1], 0x10400000)
        for offset in flash.cpm_images.FLASH_DISK_OFFSETS:
            self.assertIn(flash.FLASH_BASE + offset, flash.DISK_ADDRESSES.values())

    def test_snapshots_prevent_source_changes_during_programming(self) -> None:
        def prepare(args: argparse.Namespace) -> str:
            self.source.write_bytes(bytes(IMAGE_BYTES))
            return "TEST"

        def tool(arguments: list[str], device: str) -> None:
            if arguments[0] == "load":
                self.assertEqual(Path(arguments[2]).read_bytes(), self.data)

        with (
            patch.object(flash, "prepare_storage", side_effect=prepare),
            patch.object(flash, "picotool", side_effect=tool),
        ):
            flash.flash_disks(self.arguments())

    def test_pending_journal_prevents_every_write(self) -> None:
        with (
            patch.object(flash, "prepare_target", return_value="TEST"),
            patch.object(flash, "check_journal", side_effect=FlashError("pending journal")),
            patch.object(flash, "picotool", return_value=flash.STORAGE_LAYOUT_FEATURE) as tool,
        ):
            with self.assertRaises(FlashError):
                flash.flash_disks(self.arguments())
        tool.assert_called_once_with(["info", "-F"], "TEST")

    def test_drive_a_compatibility_checked_before_any_selected_write(self) -> None:
        with (
            patch.object(flash, "prepare_storage", return_value="TEST"),
            patch.object(flash, "check_drive_a", side_effect=FlashError("incompatible")),
            patch.object(flash, "picotool") as tool,
        ):
            with self.assertRaises(FlashError):
                flash.flash_disks(self.arguments(drive=[("B", self.source), ("A", self.source)]))
        tool.assert_not_called()

    def test_write_failure_does_not_continue_or_reboot(self) -> None:
        for fail_at in (1, 2):
            paths: list[Path] = []

            def tool(arguments: list[str], device: str) -> None:
                self.assertEqual(arguments[0], "load")
                paths.append(Path(arguments[2]))
                if len(paths) == fail_at:
                    raise FlashError("write/verification failed")

            with (
                self.subTest(fail_at=fail_at),
                patch.object(flash, "prepare_storage", return_value="TEST"),
                patch.object(flash, "picotool", side_effect=tool) as run,
            ):
                with self.assertRaises(FlashError):
                    flash.flash_disks(
                        self.arguments(drive=[(drive, self.source) for drive in "BCD"])
                    )
            self.assertEqual(run.call_count, fail_at)
            self.assertTrue(all(not path.exists() for path in paths))

    def test_no_reboot_keeps_bootsel(self) -> None:
        with (
            patch.object(flash, "prepare_storage", return_value="TEST"),
            patch.object(flash, "picotool") as tool,
        ):
            flash.flash_disks(self.arguments(no_reboot=True))
        self.assertEqual([call.args[0][0] for call in tool.call_args_list], ["load"])
        self.assertIn("Device left in BOOTSEL", self.output.getvalue())

    def test_drive_a_matches_installed_warm_boot_records(self) -> None:
        package, native = self.boot_package()

        def read(arguments: list[str], device: str) -> None:
            self.assertEqual(arguments[0], "save")
            self.assertEqual(device, "TEST")
            self.assertEqual(int(arguments[3], 16) - int(arguments[2], 16), len(package))
            Path(arguments[4]).write_bytes(package)

        with patch.object(flash, "picotool", side_effect=read):
            flash.check_drive_a(native, "TEST", self.directory)
            with self.assertRaisesRegex(FlashError, "warm-boot records"):
                flash.check_drive_a(self.data, "TEST", self.directory)

    def test_drive_a_rejects_invalid_installed_boot_package(self) -> None:
        package, native = self.boot_package()
        corrupt_header = bytearray(package)
        corrupt_header[0] ^= 1
        corrupt_payload = bytearray(package)
        corrupt_payload[-1] ^= 1
        for damaged in (package[:-1], bytes(corrupt_header), bytes(corrupt_payload)):
            def read(arguments: list[str], device: str) -> None:
                Path(arguments[4]).write_bytes(damaged)

            with (
                self.subTest(size=len(damaged)),
                patch.object(flash, "picotool", side_effect=read),
            ):
                with self.assertRaises(FlashError):
                    flash.check_drive_a(native, "TEST", self.directory)

    def test_cli_multiple_disks_uses_safe_defaults(self) -> None:
        with (
            patch.object(flash.sys, "argv", [
                "pico_flash.py", "disks", "--drive", f"b={self.source}",
                "--drive", f"C={self.source}", "--power-confirmed",
            ]),
            patch.object(flash, "flash_disks") as disks,
        ):
            self.assertEqual(flash.main(), 0)
        args = disks.call_args.args[0]
        self.assertEqual(args.drive, [("B", self.source), ("C", self.source)])
        self.assertFalse(args.no_disconnect)
        self.assertFalse(args.stopped)
        self.assertFalse(args.no_reboot)
        self.assertIsNone(args.serial)
        self.assertIsNone(args.port)

    def test_cli_missing_drive_is_rejected(self) -> None:
        with (
            patch.object(flash.sys, "argv", ["pico_flash.py", "disks", "--power-confirmed"]),
            patch.object(flash, "prepare_target") as prepare,
            patch("sys.stderr", new=io.StringIO()),
        ):
            with self.assertRaises(SystemExit) as error:
                flash.main()
        self.assertEqual(error.exception.code, 2)
        prepare.assert_not_called()

    def test_picotool_serial_selection_applies_to_disk_load(self) -> None:
        with patch.object(
            flash.subprocess, "run",
            return_value=subprocess.CompletedProcess([], 0, "OK\n", ""),
        ) as run:
            flash.picotool(["load", "-v", "disk.img", "-t", "bin", "-o", "0x10280000"], "BOARD")
        self.assertEqual(run.call_args.args[0], [
            "picotool", "load", "-v", "disk.img", "-t", "bin", "-o", "0x10280000",
            "--ser", "BOARD",
        ])


if __name__ == "__main__":
    unittest.main()
