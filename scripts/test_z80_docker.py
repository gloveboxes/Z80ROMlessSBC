import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock


MODULE_PATH = Path(__file__).with_name("z80_docker.py")
SPEC = importlib.util.spec_from_file_location("z80_docker", MODULE_PATH)
assert SPEC is not None and SPEC.loader is not None
launcher = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(launcher)


class DockerLauncherTest(unittest.TestCase):
    def test_docker_emulator_task_is_cross_platform_default(self):
        configuration = json.loads(
            (launcher.ROOT / ".vscode/tasks.json").read_text())
        task = next(task for task in configuration["tasks"]
                    if task["label"] == "09 - Run interactive CP/M emulator (Docker)")
        self.assertEqual(task["command"], "python3")
        self.assertEqual(task["args"], ["scripts/z80_docker.py", "start"])
        self.assertEqual(task["windows"]["command"], "py")
        self.assertEqual(task["windows"]["args"],
                         ["-3", "scripts/z80_docker.py", "start"])

    def test_firmware_task_uses_docker_cmake_backend_on_all_hosts(self):
        cmake = (launcher.ROOT / "src/common/z80_assembler.cmake").read_text()
        self.assertIn('scripts/z80_docker.py', cmake)
        self.assertNotIn('scripts/z80_container.py', cmake)
        self.assertNotIn("CMAKE_HOST_SYSTEM_NAME", cmake)
        self.assertNotIn("Z80_HOST_ASSEMBLER", cmake)
        root_cmake = (launcher.ROOT / "src/CMakeLists.txt").read_text()
        self.assertIn(
            'set(image_command "${Python3_EXECUTABLE}" '
            '"${Z80_CONTAINER_LAUNCHER}" images)', root_cmake)
        self.assertNotIn("--assembler", root_cmake)

        configuration = json.loads(
            (launcher.ROOT / ".vscode/tasks.json").read_text())
        task = next(task for task in configuration["tasks"]
                    if task["label"].startswith("01 - Build and flash Pico"))
        self.assertIn("Docker-provided Z80 tools", task["detail"])
        self.assertIn("scripts\\pico_build.py", task["windows"]["command"])
        setup = next(task for task in configuration["tasks"]
                     if task["label"] == "Setup Pico flash environment")
        self.assertIn(".venv-flash\\Scripts\\python.exe",
                      setup["windows"]["command"])

    def test_only_apple_task_uses_apple_launcher(self):
        configuration = json.loads(
            (launcher.ROOT / ".vscode/tasks.json").read_text())
        apple_tasks = [
            task["label"] for task in configuration["tasks"]
            if "z80_container.py" in str(task.get("command", ""))
            or "z80_container.py" in str(task.get("args", ""))
            or "container system" in str(task.get("command", ""))
        ]
        self.assertEqual(apple_tasks, [
            "10 - Run interactive CP/M emulator (Apple Container, macOS)"
        ])

    def test_app_task_uses_docker_install_worker(self):
        configuration = json.loads(
            (launcher.ROOT / ".vscode/tasks.json").read_text())
        task = next(task for task in configuration["tasks"]
                    if task["label"].startswith("12 - Build CP/M application disks"))
        self.assertEqual(task["args"][:2], ["scripts/z80_docker.py", "apps"])
        self.assertEqual(task["windows"]["args"][:3],
                         ["-3", "scripts/z80_docker.py", "apps"])

    def test_app_install_worker_mounts_apps_disks_and_toolchain(self):
        workspace = Path("/tmp/z80-app-workspace")
        with mock.patch.object(launcher, "build_main_image") as build, \
             mock.patch.object(launcher, "command") as command:
            launcher.install_apps_in_docker(workspace)
        build.assert_called_once_with()
        invocation = command.call_args.args
        self.assertEqual(invocation[:3], ("docker", "run", "--rm"))
        self.assertIn(
            f"type=bind,source={launcher.ROOT / 'Apps'},target=/apps,readonly",
            invocation)
        self.assertIn(
            f"type=bind,source={launcher.CONTAINER},target=/toolchain,readonly",
            invocation)
        self.assertIn(
            f"type=bind,source={workspace},target=/build", invocation)
        self.assertEqual(invocation[-3:],
                         ("/apps/install-cpm-apps.py", "/build", "--worker"))

    def test_app_install_stages_and_publishes_disk_around_worker(self):
        installer = launcher.ROOT / "Apps/install-cpm-apps.py"
        spec = importlib.util.spec_from_file_location("test_app_installer", installer)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            workspace = root / "workspace"
            workspace.mkdir()
            destination = root / "drive.img"
            original = bytes(524288)
            destination.write_bytes(original)

            def worker(path):
                staged = path / "images/C.img"
                self.assertEqual(staged.read_bytes(), original)
                self.assertEqual(destination.read_bytes(), original)
                staged.write_bytes(b"X" + original[1:])

            module.build_disks(workspace, [destination], "C", worker=worker)
            self.assertEqual(destination.read_bytes(), b"X" + original[1:])

    def test_dockerfile_uses_submodule_sources_without_apple_cli(self):
        dockerfile = launcher.DOCKERFILE.read_text()
        self.assertIn("COPY external/z80-cpm-container/sbc/ sbc/", dockerfile)
        self.assertIn('ENTRYPOINT ["python3", "docker/server.py"]', dockerfile)
        self.assertNotIn("container ", dockerfile)

    def test_prepare_builds_docker_image_and_checkout_disks(self):
        with mock.patch.object(launcher, "require_docker"), \
             mock.patch.object(launcher, "build_main_image") as build, \
             mock.patch.object(launcher, "command") as command, \
             mock.patch.object(Path, "mkdir"), \
             mock.patch.object(launcher.shutil, "copyfile") as copy:
            launcher.prepare()
        build.assert_called_once_with()
        invocation = command.call_args.args
        self.assertEqual(invocation[:2], ("docker", "run"))
        self.assertIn(f"type=bind,source={launcher.ROOT},target=/workspace,readonly",
                      invocation)
        copy.assert_called_once_with(launcher.SESSION / "drive_a_cpm63k-z80.img",
                                     launcher.SESSION / "drive_a_cpm63k.img")

    def test_test_image_cache_uses_docker_inspect(self):
        cached = subprocess.CompletedProcess([], 0)
        with mock.patch.object(launcher, "build_main_image") as build, \
             mock.patch.object(launcher, "test_image_tag", return_value="test:image"), \
             mock.patch.object(launcher.subprocess, "run", return_value=cached) as run, \
             mock.patch.object(launcher, "command") as command:
            self.assertEqual(launcher.ensure_test_image(), "test:image")
        build.assert_called_once_with()
        run.assert_called_once_with(
            ["docker", "image", "inspect", "test:image"],
            cwd=launcher.ROOT, capture_output=True, text=True,
        )
        command.assert_not_called()

    def test_missing_test_image_is_built_from_dockerfile(self):
        missing = subprocess.CompletedProcess([], 1)
        with mock.patch.object(launcher, "build_main_image"), \
             mock.patch.object(launcher, "test_image_tag", return_value="test:image"), \
             mock.patch.object(launcher.subprocess, "run", return_value=missing), \
             mock.patch.object(launcher, "command") as command:
            launcher.ensure_test_image()
        command.assert_called_once_with(
            "docker", "build", "-f", str(launcher.TEST_DOCKERFILE),
            "-t", "test:image", str(launcher.ROOT),
        )

    def test_image_key_tracks_dockerfile_and_submodule(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            scripts = root / "scripts"
            container = root / "container"
            scripts.mkdir()
            container.mkdir()
            dockerfile = scripts / "z80-docker.Dockerfile"
            dockerignore = scripts / "z80-docker.Dockerfile.dockerignore"
            tests = scripts / "z80-tests.Dockerfile"
            dockerfile.write_text("FROM example\n")
            dockerignore.write_text("*\n")
            tests.write_text("FROM z80-cpm:local\n")
            (container / "Dockerfile").write_text("FROM base\n")
            with mock.patch.object(launcher, "ROOT", root), \
                 mock.patch.object(launcher, "CONTAINER", container), \
                 mock.patch.object(launcher, "DOCKERFILE", dockerfile), \
                 mock.patch.object(launcher, "DOCKERIGNORE", dockerignore), \
                 mock.patch.object(launcher, "TEST_DOCKERFILE", tests):
                first = launcher.test_image_tag()
                dockerfile.write_text("FROM changed\n")
                second = launcher.test_image_tag()
                self.assertNotEqual(first, second)
                dockerignore.write_text("!external/\n")
                third = launcher.test_image_tag()
                self.assertNotEqual(second, third)
                (container / "Dockerfile").write_text("FROM base-changed\n")
                self.assertNotEqual(third, launcher.test_image_tag())

    def test_docker_emulator_mounts_live_checkout_and_session_disks(self):
        with tempfile.TemporaryDirectory() as temporary:
            disks = Path(temporary)
            for _, name in launcher.DISKS:
                (disks / name).write_bytes(bytes(524288))
            executable = Path(temporary) / "altair-sound"
            executable.write_bytes(b"")
            with mock.patch.object(launcher, "build_sound_shim",
                                   return_value=executable), \
                 mock.patch.object(launcher, "command") as command, \
                 mock.patch.object(launcher, "docker_state",
                                   return_value="running"), \
                 mock.patch.object(launcher.urllib.request, "urlopen") as urlopen, \
                 mock.patch.object(launcher.socket, "create_connection") as connect, \
                 mock.patch.object(launcher, "run_console_posix"), \
                 mock.patch.object(launcher.subprocess, "Popen") as popen, \
                 mock.patch.object(launcher, "docker_cleanup", return_value=[]):
                urlopen.return_value.__enter__.return_value.status = 200
                popen.return_value.poll.return_value = None
                connect.return_value.__enter__.return_value = mock.Mock()
                launcher.run_emulator(["--disk-dir", str(disks)])
        invocation = command.call_args_list[0].args
        self.assertIn("--entrypoint", invocation)
        self.assertIn(f"type=bind,source={launcher.ROOT},target=/opt/sbc-source,readonly",
                      invocation)
        self.assertIn(f"type=bind,source={disks.resolve()},target=/opt/altair/disks",
                      invocation)

    def test_docker_start_dispatches_without_touching_apple_launcher(self):
        with mock.patch.object(launcher, "require_docker"), \
             mock.patch.object(launcher, "session_lock") as lock, \
             mock.patch.object(launcher, "start") as start, \
             mock.patch("sys.argv", ["z80_docker.py", "start", "--web-port", "9000"]):
            lock.return_value.__enter__ = mock.Mock()
            lock.return_value.__exit__ = mock.Mock(return_value=False)
            launcher.main()
        start.assert_called_once_with(["--web-port", "9000"])


if __name__ == "__main__":
    unittest.main()
