#!/usr/bin/env python3
"""Run the shared CP/M Docker image against this checkout."""

from __future__ import annotations

import argparse
from contextlib import contextmanager
import hashlib
import importlib.util
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request
import uuid

sys.path.insert(0, str(Path(__file__).resolve().parent))
import z80_host_fixtures

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from src.disks import save_session_disk

CONTAINER = ROOT / "external/z80-cpm-container"
SESSION = ROOT / "build/cpm-session-docker"
DOCKERFILE = ROOT / "scripts/z80-docker.Dockerfile"
DOCKERIGNORE = ROOT / "scripts/z80-docker.Dockerfile.dockerignore"
TEST_DOCKERFILE = ROOT / "scripts/z80-tests.Dockerfile"
MAIN_IMAGE = "z80-cpm:local"
DISKS = (
    ("drive_a_cpm63k-z80.img", "drive_a_cpm63k.img"),
    ("drive_b_bdsc.img", "drive_b_bdsc.img"),
    ("drive_c_escape.img", "drive_c_escape.img"),
    ("drive_d_blank.img", "drive_d_blank.img"),
)


def command(*args: str) -> None:
    print("+", " ".join(args), flush=True)
    subprocess.run(args, cwd=ROOT, check=True)


def require_docker() -> None:
    if not (CONTAINER / "docker/Dockerfile").is_file() or not DOCKERFILE.is_file():
        raise SystemExit("Initialize the container: git submodule update --init --recursive")
    if shutil.which("docker") is None:
        raise SystemExit("Docker CLI not found; install and start Docker")
    result = subprocess.run(["docker", "info", "--format", "{{.ServerVersion}}"],
                            cwd=ROOT, capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(f"Docker is not available: {result.stderr.strip()}")
    if "," in str(ROOT):
        raise SystemExit("The workspace path cannot contain commas")


@contextmanager
def session_lock():
    SESSION.mkdir(parents=True, exist_ok=True)
    with (SESSION / ".lock").open("a+b") as lock:
        if lock.tell() == 0:
            lock.write(b"\0")
            lock.flush()
        lock.seek(0)
        if os.name == "nt":
            import msvcrt
            try:
                msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            except OSError:
                raise SystemExit("The Docker CP/M emulator session is already in use.")
        else:
            import fcntl
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                raise SystemExit("The Docker CP/M emulator session is already in use.")
        try:
            yield
        finally:
            if os.name == "nt":
                lock.seek(0)
                msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)


def build_main_image() -> None:
    command("docker", "build", "-f", str(DOCKERFILE), "-t", MAIN_IMAGE, str(ROOT))


def sound_executable() -> Path:
    build = CONTAINER / "build/sound"
    candidates = (
        build / "Release/altair-sound.exe",
        build / "altair-sound.exe",
        build / "altair-sound",
    )
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    raise RuntimeError(f"Host sound shim was not produced in {build}")


def build_sound_shim() -> Path:
    command("cmake", "-S", str(CONTAINER / "docker/sound_shim"),
            "-B", str(CONTAINER / "build/sound"))
    command("cmake", "--build", str(CONTAINER / "build/sound"), "--config", "Release")
    return sound_executable()


def prepare() -> None:
    require_docker()
    build_main_image()
    SESSION.mkdir(parents=True, exist_ok=True)
    command(
        "docker", "run", "--rm",
        "--mount", f"type=bind,source={ROOT},target=/workspace,readonly",
        "--mount", f"type=bind,source={SESSION},target=/output",
        "--entrypoint", "python3", MAIN_IMAGE,
        "/workspace/src/cpm/build_images.py", "--output-dir", "/output",
    )
    shutil.copyfile(SESSION / DISKS[0][0], SESSION / DISKS[0][1])


def validate_session_disks(staging: Path) -> None:
    command(
        "docker", "run", "--rm",
        "--mount", f"type=bind,source={ROOT},target=/workspace,readonly",
        "--mount", f"type=bind,source={staging},target=/disks,readonly",
        "--workdir", "/workspace",
        "--entrypoint", "python3", MAIN_IMAGE, "-c",
        "from pathlib import Path; from src.cpm.build_images import validate_disk_filesystems; "
        "validate_disk_filesystems({p.name: p.read_bytes() for p in Path('/disks').glob('*.img')})",
    )


def docker_state(name: str) -> str:
    result = subprocess.run(
        ["docker", "inspect", "--format", "{{.State.Status}}", name],
        cwd=ROOT, capture_output=True, text=True, check=True,
    )
    return result.stdout.strip()


def docker_cleanup(name: str, started: bool) -> list[str]:
    errors = []
    if not started:
        result = subprocess.run(["docker", "inspect", name],
                                cwd=ROOT, capture_output=True, text=True)
        started = result.returncode == 0
    if started:
        for action in ("stop", "rm"):
            result = subprocess.run(["docker", action, name], cwd=ROOT,
                                    capture_output=True, text=True)
            if result.returncode:
                errors.append(f"docker {action} {name}: {result.stderr.strip()}")
    return errors


def run_console_posix(client: socket.socket, shim: subprocess.Popen[bytes], name: str) -> None:
    import select
    import termios
    import tty

    input_fd = sys.stdin.fileno()
    output_fd = sys.stdout.fileno()
    saved = termios.tcgetattr(input_fd) if os.isatty(input_fd) else None
    watching_input = True
    try:
        if saved is not None:
            tty.setraw(input_fd)
        next_check = time.monotonic() + 2
        while True:
            readable, _, _ = select.select(
                [client, input_fd] if watching_input else [client], [], [], 0.2)
            if client in readable:
                data = client.recv(4096)
                if not data:
                    raise RuntimeError("Docker console disconnected")
                os.write(output_fd, data)
            if watching_input and input_fd in readable:
                data = os.read(input_fd, 4096)
                if data:
                    data, escape, _ = data.partition(b"\x1d")
                    if data:
                        client.sendall(data)
                    if escape:
                        return
                else:
                    watching_input = False
            if shim.poll() is not None:
                raise RuntimeError(f"sound shim exited with status {shim.returncode}")
            if time.monotonic() >= next_check:
                state = docker_state(name)
                if state != "running":
                    command("docker", "logs", name)
                    raise RuntimeError(f"container stopped (state: {state})")
                next_check = time.monotonic() + 2
    finally:
        if saved is not None:
            termios.tcsetattr(input_fd, termios.TCSADRAIN, saved)


def run_console_windows(client: socket.socket, shim: subprocess.Popen[bytes], name: str) -> None:
    import msvcrt

    client.settimeout(0.2)
    next_check = time.monotonic() + 2
    while True:
        try:
            data = client.recv(4096)
            if not data:
                raise RuntimeError("Docker console disconnected")
            os.write(sys.stdout.fileno(), data)
        except socket.timeout:
            pass
        while msvcrt.kbhit():
            character = msvcrt.getwch()
            if character == "\x1d":
                return
            if character:
                client.sendall(character.encode("utf-8"))
        if shim.poll() is not None:
            raise RuntimeError(f"sound shim exited with status {shim.returncode}")
        if time.monotonic() >= next_check:
            state = docker_state(name)
            if state != "running":
                command("docker", "logs", name)
                raise RuntimeError(f"container stopped (state: {state})")
            next_check = time.monotonic() + 2


def run_emulator(arguments: list[str]) -> None:
    parser = argparse.ArgumentParser(description="Run CP/M with Docker")
    parser.add_argument("--disk-dir", type=Path)
    parser.add_argument("--web-port", type=int, default=8080)
    parser.add_argument("--sound-port", type=int, default=8766)
    parser.add_argument("--console-port", type=int, default=8767)
    args = parser.parse_args(arguments)
    ports = (args.web_port, args.sound_port, args.console_port)
    if any(not 1 <= port <= 65535 for port in ports):
        parser.error("ports must be in the range 1-65535")
    if len(set(ports)) != len(ports):
        parser.error("web, sound and console ports must differ")
    disks = args.disk_dir.expanduser().resolve(strict=True) if args.disk_dir else SESSION
    if not disks.is_dir():
        parser.error("--disk-dir must name a directory")
    for filename in (entry[1] for entry in DISKS):
        path = disks / filename
        if not path.is_file() or path.stat().st_size != 524288:
            parser.error(f"{path} must be a 512 KiB image")
    if not os.access(disks, os.W_OK):
        parser.error(f"{disks} must be writable")
    if "," in str(disks):
        parser.error("disk directory path cannot contain commas")

    executable = build_sound_shim()
    launch_id = uuid.uuid4().hex
    name = f"altair-sbc-{launch_id}"
    options = [
        "docker", "run", "-d", "--name", name,
        "--label", f"com.altair.launch-id={launch_id}",
        "-p", f"127.0.0.1:{args.web_port}:8080",
        "-p", f"127.0.0.1:{args.sound_port}:8766",
        "-p", f"127.0.0.1:{args.console_port}:8767",
        "--mount", f"type=bind,source={disks},target=/opt/altair/disks",
        "--mount", f"type=bind,source={CONTAINER},target=/opt/altair-live,readonly",
        "--mount", f"type=bind,source={ROOT},target=/opt/sbc-source,readonly",
        "--env", "ALTAIR_DISKS_DIR=/opt/altair/disks",
        "--env", "Z80_CPM_SBC_ROOT=/opt/sbc-source",
        "--env", "ALTAIR_SBC_BUILD_DIR=/opt/altair/build-live",
        "--entrypoint", "python3", MAIN_IMAGE, "/opt/altair-live/docker/server.py",
    ]
    shim = None
    started = False
    try:
        command(*options)
        started = True
        url = f"http://127.0.0.1:{args.web_port}/"
        deadline = time.monotonic() + 120
        while True:
            if docker_state(name) != "running":
                command("docker", "logs", name)
                raise RuntimeError("container stopped during startup")
            try:
                with urllib.request.urlopen(url, timeout=1) as response:
                    if response.status == 200:
                        break
            except OSError:
                if time.monotonic() >= deadline:
                    command("docker", "logs", name)
                    raise RuntimeError(f"container did not become ready at {url}")
                time.sleep(0.2)
        command("docker", "logs", name)
        shim = subprocess.Popen([str(executable), str(args.sound_port)], cwd=ROOT)
        time.sleep(0.5)
        if shim.poll() is not None:
            raise RuntimeError(f"sound shim exited with status {shim.returncode}")
        print(f"Terminal: {url} (Ctrl+] stops the container and sound shim; "
              "Ctrl+C goes to CP/M)", flush=True)
        with socket.create_connection(("127.0.0.1", args.console_port), timeout=10) as client:
            if os.name == "nt":
                run_console_windows(client, shim, name)
            else:
                run_console_posix(client, shim, name)
    except KeyboardInterrupt:
        pass
    finally:
        cleanup_errors = []
        if shim and shim.poll() is None:
            shim.terminate()
            try:
                shim.wait(timeout=10)
            except subprocess.TimeoutExpired:
                shim.kill()
                shim.wait()
                cleanup_errors.append("sound shim did not terminate gracefully")
        cleanup_errors.extend(docker_cleanup(name, started))
        if cleanup_errors:
            for error in cleanup_errors:
                print(f"cleanup error: {error}", file=sys.stderr)
            if sys.exc_info()[0] is None:
                raise RuntimeError("Docker cleanup failed")


def start(arguments: list[str]) -> None:
    native = save_session_disk.NATIVE
    originals = save_session_disk.read_disks(native)
    prepare()
    initial = save_session_disk.read_disks(SESSION)
    try:
        run_emulator(arguments)
        updated = save_session_disk.read_disks(SESSION)
        save_session_disk.publish_disks(
            native, originals,
            {drive: data for drive, data in updated.items() if data != initial[drive]},
            validate=validate_session_disks,
        )
    except (KeyboardInterrupt, OSError, RuntimeError, ValueError,
            subprocess.SubprocessError):
        print(f"Session did not finish saving. Check {SESSION} before restarting.",
              file=sys.stderr)
        raise


def test_image_tag() -> str:
    digest = hashlib.sha256()

    def add_file(path: Path, name: str) -> None:
        digest.update(name.encode("utf-8") + b"\0")
        if path.is_symlink():
            digest.update(b"link\0" + os.readlink(path).encode("utf-8") + b"\0")
        else:
            stat = path.stat()
            digest.update(f"{stat.st_mode & 0o777}:{stat.st_size}\0".encode("ascii"))
            with path.open("rb") as source:
                for block in iter(lambda: source.read(1024 * 1024), b""):
                    digest.update(block)
            digest.update(b"\0")

    add_file(DOCKERFILE, "docker.Dockerfile")
    add_file(DOCKERIGNORE, "docker.Dockerfile.dockerignore")
    add_file(TEST_DOCKERFILE, "test.Dockerfile")
    for directory, dirs, files in os.walk(CONTAINER, followlinks=False):
        relative = Path(directory).relative_to(CONTAINER)
        dirs[:] = sorted(name for name in dirs
                         if name not in {".git", "__pycache__"}
                         and not (relative == Path(".") and name == "build"))
        digest.update(f"directory:{relative}\0".encode("utf-8"))
        for name in sorted(files + [name for name in dirs if (Path(directory) / name).is_symlink()]):
            path = Path(directory) / name
            if name == ".DS_Store" or relative / name == Path("runtime/altair_env.txt"):
                continue
            add_file(path, str(relative / name))
    return f"z80-cpm-tests:{digest.hexdigest()}"


def ensure_test_image(rebuild: bool = False) -> str:
    build_main_image()
    image = test_image_tag()
    result = subprocess.run(["docker", "image", "inspect", image],
                            cwd=ROOT, capture_output=True, text=True)
    if not rebuild and result.returncode == 0:
        print(f"Using cached test image {image}", flush=True)
        return image
    command("docker", "build", "-f", str(TEST_DOCKERFILE), "-t", image, str(ROOT))
    return image


def assemble(arguments: list[str]) -> None:
    parser = argparse.ArgumentParser(description="Assemble a checkout source in Docker")
    parser.add_argument("-I", dest="includes", type=Path, action="append", default=[])
    parser.add_argument("-o", dest="output", type=Path, required=True)
    parser.add_argument("source", type=Path)
    args = parser.parse_args(arguments)

    def workspace_path(path: Path, *, directory: bool = False) -> str:
        resolved = path.expanduser().resolve()
        if not (resolved.is_dir() if directory else resolved.is_file()):
            raise SystemExit(f"Assembly input not found: {resolved}")
        try:
            relative = resolved.relative_to(ROOT)
        except ValueError:
            raise SystemExit(f"Assembly input must be inside the checkout: {resolved}")
        return f"/workspace/{relative.as_posix()}"

    source = workspace_path(args.source)
    includes = [workspace_path(path, directory=True) for path in args.includes]
    output = args.output.expanduser().resolve()
    if "," in str(output.parent):
        raise SystemExit(f"Output path cannot contain commas: {output.parent}")
    output.parent.mkdir(parents=True, exist_ok=True)
    image = ensure_test_image()
    include_args = [item for path in includes for item in ("-I", path)]
    command("docker", "run", "--rm",
            "--mount", f"type=bind,source={ROOT},target=/workspace,readonly",
            "--mount", f"type=bind,source={output.parent},target=/output",
            "--entrypoint", "z80asm", image, *include_args,
            "-o", f"/output/{output.name}", source)


def build_images(arguments: list[str]) -> None:
    parser = argparse.ArgumentParser(description="Build CP/M images in Docker")
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--firmware", type=Path)
    args = parser.parse_args(arguments)
    output = args.output_dir.expanduser().resolve()
    if "," in str(output):
        raise SystemExit(f"Output path cannot contain commas: {output}")
    firmware_mount = []
    firmware_args = []
    if args.firmware is not None:
        firmware = args.firmware.expanduser().resolve()
        if not firmware.is_file() or "," in str(firmware.parent):
            raise SystemExit(f"Firmware not found or path contains commas: {firmware}")
        firmware_mount = ["--mount",
                          f"type=bind,source={firmware.parent},target=/firmware,readonly"]
        firmware_args = ["--firmware", f"/firmware/{firmware.name}"]
    output.mkdir(parents=True, exist_ok=True)
    image = ensure_test_image()
    command("docker", "run", "--rm",
            "--mount", f"type=bind,source={ROOT},target=/workspace,readonly",
            "--mount", f"type=bind,source={output},target=/output",
            *firmware_mount, "--entrypoint", "python3", image,
            "/workspace/src/cpm/build_images.py", "--output-dir", "/output",
            *firmware_args)


def run_tests(arguments: list[str]) -> None:
    parser = argparse.ArgumentParser(description="Run Docker Z80 regressions")
    parser.add_argument("--rebuild", action="store_true")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--test")
    selection.add_argument("--benchmark", choices=("sdk", "transfer", "services"))
    options = parser.parse_args(arguments)
    selected = options.test or (f"benchmark:{options.benchmark}" if options.benchmark else None)
    needs_dcc = selected is None or selected in {
        "banked_heap_z80_test.py", "allocperf_z80_test.py", "memperf_z80_test.py",
        "bank_sdk_z80_test.py", "bank1_bdos_z80_test.py",
        "bank1_system_boot_z80_test.py", "settings_z80_test.py", "led_api_z80_test.py",
        "benchmark:sdk",
    }
    ft_mount = []
    ft_argument = []
    if selected is None:
        ft = Path(os.environ.get(
            "Z80_FT_SOURCE",
            ROOT.parent / "esp32/esp32-altair-8800/Apps/disk-c-apps/FT/FT.ASM",
        )).expanduser().resolve()
        if not ft.is_file() or "," in str(ft.parent):
            raise SystemExit(f"FT source not found or path contains commas: {ft}; set Z80_FT_SOURCE")
        ft_mount = ["--mount", f"type=bind,source={ft.parent},target=/ft-source,readonly"]
        ft_argument = ["--ft-source", f"/ft-source/{ft.name}"]
    forwarded = [argument for argument in arguments if argument != "--rebuild"]
    dcc = None
    if needs_dcc:
        executable = shutil.which("dccmake")
        dcc = Path(os.environ.get("DCC_DIR", Path(executable).resolve().parent
                                  if executable else ROOT.parent / "dcc")).expanduser().resolve()
        missing = [name for name in ("dccmake", "dcc", "m80c", "l80c", "dccpeep",
                                     "dccrtlstrip", "DCCRTL.MAC")
                   if not (dcc / name).is_file()
                   and not (dcc / f"{name}.exe").is_file()]
        if missing:
            raise SystemExit(f"Host DCC tools missing in {dcc}: {', '.join(missing)}; set DCC_DIR")
    image = ensure_test_image(options.rebuild)
    with tempfile.TemporaryDirectory(prefix="z80-regressions-") as directory:
        workspace = Path(directory) / "workspace"
        workspace.mkdir()
        for folder in ("src", "scripts", "examples"):
            shutil.copytree(ROOT / folder, workspace / folder,
                            ignore=shutil.ignore_patterns("build", "__pycache__", ".DS_Store"))
        if dcc is not None:
            z80_host_fixtures.build(workspace, dcc, selected)
        if "," in str(workspace):
            raise SystemExit("The temporary workspace path cannot contain commas")
        command(
            "docker", "run", "--rm",
            "--mount", f"type=bind,source={workspace},target=/workspace",
            *ft_mount,
            "--entrypoint", "python3", image,
            "/workspace/scripts/z80_container_tests.py", *ft_argument,
            *forwarded,
        )


def install_apps_in_docker(workspace: Path) -> None:
    build_main_image()
    command(
        "docker", "run", "--rm",
        "--mount", f"type=bind,source={ROOT / 'Apps'},target=/apps,readonly",
        "--mount", f"type=bind,source={CONTAINER},target=/toolchain,readonly",
        "--mount", f"type=bind,source={workspace},target=/build",
        "--env", "Z80_CPM_CONTAINER=/toolchain",
        "--entrypoint", "python3", MAIN_IMAGE,
        "/apps/install-cpm-apps.py", "/build", "--worker",
    )


def build_apps(arguments: list[str]) -> None:
    apps_script = ROOT / "Apps/build-cpm-app-disks.py"
    installer = ROOT / "Apps/install-cpm-apps.py"
    if not apps_script.is_file() or not installer.is_file():
        raise SystemExit("Initialize the Apps submodule: git submodule update --init --recursive")
    spec = importlib.util.spec_from_file_location("z80_docker_apps", apps_script)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load application builder: {apps_script}")
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    installer_spec = importlib.util.spec_from_file_location("z80_docker_installer", installer)
    if installer_spec is None or installer_spec.loader is None:
        raise RuntimeError(f"Cannot load application installer: {installer}")
    installer_module = importlib.util.module_from_spec(installer_spec)
    installer_spec.loader.exec_module(installer_module)
    real_run = subprocess.run

    def docker_run(args, *run_args, **run_options):
        values = list(args)
        if len(values) >= 3 and Path(values[1]).resolve() == installer.resolve():
            workspace = Path(values[2]).resolve(strict=True)
            drives = "".join(sorted(path.name for path in (workspace / "files").iterdir()))
            installer_module.build_disks(workspace, [Path(path) for path in values[3:]],
                                         drives, worker=install_apps_in_docker)
            return subprocess.CompletedProcess(values, 0)
        return real_run(args, *run_args, **run_options)

    previous_argv = sys.argv
    subprocess.run = docker_run
    sys.argv = [str(apps_script), *arguments]
    try:
        module.main()
    finally:
        subprocess.run = real_run
        sys.argv = previous_argv


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "start", "test", "images",
                                           "assemble", "image", "apps"))
    parser.add_argument("arguments", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    require_docker()
    if args.action in ("prepare", "start"):
        if args.action == "prepare" and args.arguments:
            parser.error("prepare takes no arguments")
        with session_lock():
            if args.action == "prepare":
                prepare()
            else:
                start(args.arguments)
    elif args.action == "test":
        run_tests(args.arguments)
    elif args.action == "images":
        build_images(args.arguments)
    elif args.action == "assemble":
        assemble(args.arguments)
    elif args.action == "apps":
        build_apps(args.arguments)
    else:
        if args.arguments:
            parser.error("image takes no arguments")
        ensure_test_image()


if __name__ == "__main__":
    main()
