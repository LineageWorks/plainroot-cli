"""Exercise the staged Appearance transaction on a disposable Settingsd instance."""
from contextlib import contextmanager
import fcntl
from hashlib import sha256
import json
import os
from pathlib import Path
import struct
import subprocess as sp
import sys
import tempfile
import time
import zlib

from gi.repository import Gio, GLib


SETTINGS = "org.plainroot.Settingsd"
OBJECT = "/org/plainroot/Settingsd"
TARGET = "appearance-test-A"
OTHER = "appearance-test-B"
EXPORT_TARGETS = ("theme_bundle", "gtk_theme", "terminal_themes", "terminal_theme")


def wait_for(condition, description):
    deadline = time.monotonic() + 6
    while time.monotonic() < deadline:
        try:
            if result := condition():
                return result
        except (GLib.Error, FileNotFoundError):
            pass
        time.sleep(0.03)
    raise AssertionError(f"Timed out waiting for {description}")


def png(path):
    def chunk(kind, payload):
        return (struct.pack(">I", len(payload)) + kind + payload +
                struct.pack(">I", zlib.crc32(kind + payload)))
    header = struct.pack(">IIBBBBB", 32, 32, 8, 2, 0, 0, 0)
    rows = (b"\0" + bytes((41, 98, 172)) * 32) * 32
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                     chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


@contextmanager
def running(arguments, **kwargs):
    with sp.Popen(arguments, **kwargs) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except sp.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)


def exercise(prefix, root, evidence, bus, bus_address):
    config, data, runtime, home = [root / path for path in ("config", "data", "runtime", "home")]
    for directory in (config, data, runtime, home):
        directory.mkdir(mode=0o700)
    env = dict(os.environ, XDG_RUNTIME_DIR=str(runtime), XDG_CONFIG_HOME=str(config),
               XDG_DATA_HOME=str(data), XDG_CACHE_HOME=str(root / "cache"),
               XDG_STATE_HOME=str(root / "state"), HOME=str(home), GSETTINGS_BACKEND="keyfile",
               LD_LIBRARY_PATH=str(prefix / "lib"), XDG_DATA_DIRS=f"{prefix}/share:/usr/share",
               LC_ALL="C.UTF-8", DBUS_SESSION_BUS_ADDRESS=bus_address)
    for key in ("WAYLAND_DISPLAY", "WAYLAND_SOCKET", "DISPLAY", "HYPRLAND_INSTANCE_SIGNATURE",
                "STARSHIP_CONFIG", "LANGUAGE"):
        env.pop(key, None)

    def settings(method, signature, args):
        return bus.call_sync(SETTINGS, OBJECT, SETTINGS, method,
                             GLib.Variant(signature, args), None,
                             Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()

    def snapshot(output=TARGET):
        return settings("GetAppearanceSnapshot", "(s)", (output,))

    def wallpaper(output):
        return settings("GetWallpaperState", "(s)", (output,))

    def set_solid(output, color):
        current = wallpaper(output)
        settings("ApplyWallpaperState", "(stubdss)",
                 (output, current[0], 2, current[2], current[3], "", color))

    def command(action, arguments):
        return [prefix / "bin/plainroot-ctl", "--json", "appearance", action, *arguments]

    def reply(label, result):
        answer = json.loads(result.stdout if result.stdout.strip() else result.stderr)
        (evidence / f"{label}.json").write_text(json.dumps(answer, indent=2) + "\n")
        return result.returncode, answer

    def cli(label, action, *args):
        result = sp.run(command(action, args), env=env, text=True, capture_output=True, timeout=30)
        return reply(label, result)

    def collect(label, process):
        stdout, stderr = process.communicate(timeout=30)
        return reply(label, sp.CompletedProcess(process.args, process.returncode, stdout, stderr))

    def wait_for_lock(process, lock):
        def reached_lock():
            assert process.poll() is None, f"apply stopped before opening {lock}"
            for fd in (Path("/proc") / str(process.pid) / "fd").iterdir():
                try:
                    if os.readlink(fd) == str(lock):
                        return True
                except FileNotFoundError:
                    continue
            return False
        wait_for(reached_lock, "appearance transaction queued after its first snapshot")

    def outcomes(answer):
        return {entry["target"]: entry["status"] for entry in answer["outcomes"]}

    def assert_preflight_conflict(code, answer):
        assert code and answer["error"]["code"] == "conflict", answer
        status = outcomes(answer)
        assert status["settings"] == "failed", status
        assert all(status[key] == "not_attempted" for key in EXPORT_TARGETS), status

    def artifact_hashes():
        roots = (data / "plainroot/appearance", data / "themes", data / "icons",
                 home / ".vim", home / ".bashrc.d", config / "wezterm")
        return {str(file.relative_to(root)): sha256(file.read_bytes()).hexdigest()
                for directory in roots for file in directory.rglob("*")
                if file.is_file() and file.name != ".apply.lock"}

    with (evidence / "settingsd.log").open("wb") as output, running(
            [prefix / "bin/plainroot-settingsd"], env=env,
            stdout=output, stderr=sp.STDOUT) as service:
        wait_for(snapshot, "private Settingsd")
        assert service.poll() is None
        set_solid(OTHER, "#6f2d30")
        unaffected = wallpaper(OTHER)
        code, initial = cli("initial", "apply", "--source", "nord", "--variant", "light")
        assert code == 0 and outcomes(initial)["settings"] == "succeeded", initial
        lock = data / "plainroot/appearance/.apply.lock"
        left = ("--source", "solarized", "--variant", "dark")
        right = ("--source", "nord", "--profile", "modern", "--variant", "dark")
        preview_ids = {}
        for name, args in (("solarized", left), ("nord", right)):
            code, preview = cli(f"preview-{name}", "preview", *args)
            assert code == 0, preview
            preview_ids[name] = preview["theme_id"]
        with lock.open("a+b") as gate:
            fcntl.flock(gate, fcntl.LOCK_EX)
            with running(command("apply", left), env=env, text=True, stdout=sp.PIPE,
                         stderr=sp.PIPE) as first, running(
                    command("apply", right), env=env, text=True, stdout=sp.PIPE,
                    stderr=sp.PIPE) as second:
                wait_for_lock(first, lock)
                wait_for_lock(second, lock)
                fcntl.flock(gate, fcntl.LOCK_UN)
                results = {name: collect(f"overlap-{name}", process)
                           for name, process in (("solarized", first), ("nord", second))}
        winners = [name for name, (code, _) in results.items() if code == 0]
        assert len(winners) == 1, results
        winner = winners[0]
        loser = next(name for name in results if name != winner)
        assert_preflight_conflict(*results[loser])
        assert snapshot()[0] == preview_ids[winner]
        assert not (data / "plainroot/appearance/themes" / f"{preview_ids[loser]}.json").exists()
        assert wallpaper(OTHER) == unaffected
        print("PASS overlapping applies yield one winner before the stale request exports files", flush=True)

        set_solid(TARGET, "#235375")
        image = root / "fixture.png"
        png(image)
        args = ("--source", "wallpaper", "--wallpaper", image, "--output", TARGET)
        files_before = artifact_hashes()
        with lock.open("a+b") as gate:
            fcntl.flock(gate, fcntl.LOCK_EX)
            with running(command("apply", args), env=env, text=True, stdout=sp.PIPE,
                         stderr=sp.PIPE) as stale:
                wait_for_lock(stale, lock)
                set_solid(TARGET, "#78532a")
                external = wallpaper(TARGET)
                current = snapshot()
                fcntl.flock(gate, fcntl.LOCK_UN)
                code, answer = collect("stale-wallpaper", stale)
        print(f"competing solid-color change: CLI exit {code}; final wallpaper = {wallpaper(TARGET)}",
              flush=True)
        assert_preflight_conflict(code, answer)
        assert snapshot() == current and wallpaper(TARGET) == external
        assert wallpaper(OTHER) == unaffected and artifact_hashes() == files_before
        print("PASS stale image apply preserves the newer solid color and writes no artifacts", flush=True)
        code, retried = cli("retry-wallpaper", "apply", *args)
        assert code == 0 and outcomes(retried)["wallpaper"] == "succeeded", retried
        assert wallpaper(TARGET)[4] == str(image) and wallpaper(OTHER) == unaffected
        print("PASS explicit retry uses the current wallpaper revision and preserves the other output", flush=True)

        old_state = wallpaper(TARGET)
        old_selection = settings("GetAppearanceSnapshotV2", "(s)", (TARGET,))
        assert old_selection[-1] == old_state[0]
        settings("ApplyWallpaperState", "(stubdss)",
                 (TARGET, old_state[0], old_state[1], True, 1.5, old_state[4], old_state[5]))
        new_state = wallpaper(TARGET)
        assert new_state[4] == old_state[4] and new_state[0] > old_state[0]
        assert settings("GetAppearanceSnapshotV2", "(s)", (TARGET,))[:3] == old_selection[:3]

        try:
            settings("ApplyAppearanceV2", "(ssstsssss)",
                     (*old_selection, *old_selection[:3], TARGET, str(image)))
        except GLib.Error as error:
            assert Gio.DBusError.get_remote_error(error) == "org.plainroot.Settingsd.Error.Conflict", error
        else:
            raise AssertionError("Settingsd accepted an outdated wallpaper state revision")
        assert wallpaper(TARGET) == new_state and wallpaper(OTHER) == unaffected
        print("PASS Settingsd rejects a stale effect revision even when the image path is unchanged", flush=True)

        legacy = snapshot("")
        assert legacy == (*old_selection[:3], "")
        settings("ApplyAppearance", "(sssssssss)", (*legacy, *legacy[:3], "", ""))
        legacy_target = snapshot(TARGET)
        assert legacy_target == (*old_selection[:3], str(image))
        settings("ApplyAppearance", "(sssssssss)",
                 (*legacy_target, *legacy_target[:3], TARGET, str(image)))
        assert wallpaper(TARGET) == new_state and wallpaper(OTHER) == unaffected
        print("PASS the original D-Bus snapshot and apply signatures still work", flush=True)

        wezterm_export = config / "wezterm/plainroot-appearance-colors.lua"
        wezterm_export.unlink()
        wezterm_export.mkdir()
        current = snapshot()
        code, blocked = cli("blocked-export", "apply", *left)
        assert code and blocked["error"]["code"] == "io_error", blocked
        assert str(wezterm_export) in blocked["error"]["message"], blocked
        assert outcomes(blocked)["terminal_theme"] == "failed", blocked
        assert outcomes(blocked)["settings"] == "not_attempted", blocked
        text = sp.run([prefix / "bin/plainroot-ctl", "appearance", "apply", *left],
                      env=env, text=True, capture_output=True, timeout=30)
        assert text.returncode and not text.stdout and str(wezterm_export) in text.stderr, text
        assert snapshot() == current and wallpaper(OTHER) == unaffected
        print("PASS Appearance reports the failed export path in JSON and text", flush=True)


def main():
    if len(sys.argv) != 3:
        raise SystemExit("Usage: appearance_concurrency_test.py STAGED_PREFIX EVIDENCE_DIR")
    prefix = Path(sys.argv[1]).resolve()
    evidence = Path(sys.argv[2]).resolve()
    evidence.mkdir(parents=True, exist_ok=True)

    test_bus = Gio.TestDBus.new(Gio.TestDBusFlags.NONE)
    test_bus.up()
    try:
        address = test_bus.get_bus_address()
        flags = (Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                 Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION)
        connection = Gio.DBusConnection.new_for_address_sync(address, flags, None, None)
        try:
            with tempfile.TemporaryDirectory(prefix="plainroot-appearance-transaction-") as directory:
                exercise(prefix, Path(directory), evidence, connection, address)
        finally:
            connection.close_sync(None)
    finally:
        test_bus.down()


if __name__ == "__main__":
    main()
