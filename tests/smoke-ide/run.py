"""Run the core workflow against a temporary copy of an installation or release archive."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def check_tools(executable):
    suffix = ".exe" if sys.platform == "win32" else ""
    for name in ("gocode", "gotools", "gomodifytags"):
        tool = executable.with_name(name + suffix)
        if tool.exists() or tool.is_symlink():
            raise SystemExit(f"Unexpected bundled tool: {tool.name}")
    for name in ("liteide-go", "gopls"):
        tool = executable.with_name(name + suffix)
        if not tool.is_file() or not os.access(tool, os.X_OK):
            raise SystemExit(f"Archive is missing an executable Go tool: {tool.name}")


def check_plugins(plugins, resources):
    retired = (
        "liteide_smoke", "golangcode", "golangpresent", "bookmarks", "fakevimedit", "filebrowser", "golangpackage", "golangtool",
        "golangplay", "golanglint", "rustedit", "liteenv", "gdbdebugger", "makefileproject", "profileproject", "qsqleditor",
    )
    names = {name + suffix for name in retired for suffix in ("", "d", "_debug")}
    found = []
    for plugin in plugins.iterdir():
        name = plugin.name.lower().split(".", 1)[0]
        if name.startswith("lib"):
            name = name[3:]
        if name in names:
            found.append(plugin.name)
    if found:
        raise SystemExit("Retired LiteIDE plugins in the archive: " + ", ".join(sorted(found)))
    if any((resources / "liteapp" / "qrc" / theme / "bookmarks").exists() for theme in ("default", "gray")):
        raise SystemExit("Archive includes retired bookmark icons")
    for retired_file in ("liteapp/mimetype/qsqleditor.xml", "packages/go/godoc/finddoc.html", "liteapp/config/go-tools.ini",
                         "liteapp/template/goslide", "liteapp/template/goarticle"):
        if (resources / retired_file).exists():
            raise SystemExit(f"Archive includes retired resource: {retired_file}")
    present_assets = resources / "packages" / "gopresent"
    present_icons = (resources / "liteapp" / "qrc" / theme / "golangpresent" for theme in ("default", "gray"))
    if present_assets.exists() or any(path.exists() for path in present_icons):
        raise SystemExit("Archive includes retired presentation resources")


def unpack(archive, directory):
    if archive.suffix.lower() == ".appimage":
        if not sys.platform.startswith("linux"):
            raise SystemExit("AppImage smoke tests require Linux")
        with archive.open("rb") as image:
            header = image.read(11)
        if header[:4] != b"\x7fELF" or header[8:11] != b"AI\x02":
            raise SystemExit("Expected a Type 2 AppImage with an ELF runtime")
        # Inspect the archive and stage the smoke-test plugin outside the read-only image.
        subprocess.run([str(archive), "--appimage-extract"], cwd=directory, check=True, timeout=120)
        appdir = directory / "squashfs-root"
        launcher = appdir / "AppRun"
        if not launcher.is_file() or not os.access(launcher, os.X_OK):
            raise SystemExit("AppImage is missing an executable AppRun launcher")
        root = appdir / "usr"
        return root / "bin" / "liteide", root / "lib" / "liteide" / "plugins", root / "share" / "liteide", launcher

    if archive.is_dir():
        root = directory / "installation"
        shutil.copytree(archive, root, symlinks=True)
        if sys.platform == "darwin":
            contents = root / "LiteIDE.app" / "Contents"
            executable = contents / "MacOS" / "LiteIDE"
            return executable, contents / "PlugIns", contents / "Resources", executable
        executable = root / "bin" / ("liteide.exe" if sys.platform == "win32" else "liteide")
        return executable, root / "lib" / "liteide" / "plugins", root / "share" / "liteide", executable

    if sys.platform == "darwin":
        subprocess.run(["ditto", "-x", "-k", str(archive), str(directory)], check=True)
        contents = directory / "package" / "LiteIDE.app" / "Contents"
        executable = contents / "MacOS" / "LiteIDE"
        return executable, contents / "PlugIns", contents / "Resources", executable

    shutil.unpack_archive(str(archive), str(directory))
    if sys.platform == "win32":
        root = directory
        executable = root / "bin" / "liteide.exe"
    else:
        [root] = directory.iterdir()
        executable = root / "bin" / "liteide"
    return executable, root / "lib" / "liteide" / "plugins", root / "share" / "liteide", executable


def create_fixture(directory):
    project = directory / "Go project"
    project.mkdir()
    for name, marker in (("library", "old dependency"), ("replacement", "Go workflow")):
        library = directory / name
        library.mkdir()
        (library / "go.mod").write_text("module smoke.test/library\n\ngo 1.23\n", encoding="utf-8")
        (library / "library.go").write_text(
            f'package library\nvar _ = "😀e\u0301"; func Définition中文() string {{ return "{marker}" }}\n',
            encoding="utf-8",
        )
    (project / "go.mod").write_text(
        "module smoke.test/project\n\ngo 1.23\n\n"
        "require smoke.test/library v0.0.0\nreplace smoke.test/library => ../library\n",
        encoding="utf-8",
    )
    (project / "main.go").write_text(
        'package main\nimport "os"\nimport "smoke.test/library"\nfunc main(){\n'
        'if err := os.WriteFile("run result 🚀.txt", []byte(value()+library.Définition中文()), 0600);'
        ' err != nil { panic(err) }\n}\n',
        encoding="utf-8",
    )
    (project / "value.go").write_text(
        'package main\nfunc value() string { return "core " }\n', encoding="utf-8"
    )
    (project / "notes.txt").write_text("Keep a text editor open without gopls.\n", encoding="utf-8")

    (project / "selected_test.go").write_text(
        'package main\nimport "testing"\nfunc TestSelected(t *testing.T) { recordTest("selected") }\n',
        encoding="utf-8",
    )
    (project / "other_test.go").write_text(
        'package main\nimport ("os"; "testing"; "strings")\nvar ran []string\n'
        'func recordTest(name string) { ran = append(ran, name) }\n'
        'func TestOther(t *testing.T) { recordTest("other") }\n'
        'func TestMain(m *testing.M) { code := m.Run(); '
        'if err := os.WriteFile("file-test-result", []byte(strings.Join(ran, ",")), 0600); '
        'err != nil { panic(err) }; os.Exit(code) }\n',
        encoding="utf-8",
    )

    tagged = directory / "Tagged command"
    command = tagged / "cmd" / "app"
    command.mkdir(parents=True)
    (tagged / "go.mod").write_text("module smoke.test/tagged\n\ngo 1.23\n", encoding="utf-8")
    (command / "main.go").write_text(
        '//go:build liteide_smoke\n\npackage main\nimport "os"\n'
        'func main() { if err := os.WriteFile("run result 🚀.txt", []byte("tagged command"), 0600);'
        ' err != nil { panic(err) } }\n',
        encoding="utf-8",
    )
    return project


def check_terminal_helper(executable, project):
    suffix = ".exe" if sys.platform == "win32" else ""
    helper = executable.with_name(f"liteide-go{suffix}")
    marker = "terminal probe: "
    program = (
        "import json, os, sys\n"
        f"print({marker!r} + json.dumps([os.getcwd(), sys.argv[1:], input()]))\n"
        "sys.exit(23)\n"
    )
    arguments = ['space and "quotes"', "", "literal & |"]
    result = subprocess.run(
        [str(helper), "run-terminal", sys.executable, "-c", program, *arguments],
        cwd=project,
        input="test input\n\n",
        capture_output=True,
        encoding="utf-8",
        errors="replace",
        timeout=30,
    )
    probe = next((line.removeprefix(marker) for line in result.stdout.splitlines() if line.startswith(marker)), None)
    if result.returncode != 23 or probe is None:
        raise SystemExit(f"Packaged terminal helper did not run the program correctly:\n{result.stdout}{result.stderr}")
    work_dir, received, stdin = json.loads(probe)
    if not project.samefile(work_dir) or received != arguments or stdin != "test input":
        raise SystemExit(f"Packaged terminal helper changed the working directory, arguments, or standard input: {probe}")


def run_ide(launcher, settings_scope, project, report, env, label, expect_gopls):
    result = subprocess.run(
        [str(launcher), settings_scope, str(project / "main.go")],
        env=env | {
            "LITEIDE_SMOKE_RESULT": str(report),
            "LITEIDE_SMOKE_GOPLS": str(expect_gopls).lower(),
        },
        cwd=project,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=180,
        text=True,
        errors="replace",
    )
    status = report.read_text(encoding="utf-8").strip() if report.exists() else "smoke plugin did not report"
    if result.returncode or status != "passed":
        if result.stdout:
            print(result.stdout, file=sys.stderr)
        raise SystemExit(f"LiteIDE smoke test failed for {label} (exit {result.returncode}): {status}")


def run(archive, plugin, directory):
    installation = directory / "LiteIDE installation"
    installation.mkdir()
    executable, plugins, resources, launcher = unpack(archive, installation)
    is_appimage = launcher != executable
    check_tools(executable)
    check_plugins(plugins, resources)
    # In the test copy, wrap the welcome component so the production registry
    # and every shipped component are exercised by the ordinary launcher.
    welcome = plugins / plugin.name.replace("liteide_smoke", "welcome")
    original_welcome = plugins / plugin.name.replace("liteide_smoke", "smoke_original_welcome")
    welcome.rename(original_welcome)
    shutil.copy2(plugin, welcome)

    config = resources / "liteapp" / "config"
    config.mkdir(parents=True, exist_ok=True)
    settings = (
        "[%General]\nLanguage=en_US\nWelcomePageVisible=false\n"
        "[LiteApp]\nAutoLoadLastSession=false\nStartupReloadFiles=false\n"
    )
    settings += "[liteapp]\nplugin\\litebuild_load=false\nplugin\\golangedit_load=false\nplugin\\liteenv_load=false\n"
    settings += "[liteide]\nenvironment=LITEIDE_SMOKE_OLD_ENV=unused\n"
    settings += "[golangfmt]\ngoimportsstyle=true\n"

    env = os.environ.copy()
    for name in ("LITEIDE_PLUGIN_PATH", "LITEIDE_RES_PATH", "LITEIDE_TOOL_PATH"):
        env.pop(name, None)
    env.update(
        LITEIDE_SMOKE_WELCOME=str(original_welcome),
        GOPROXY="off",
        GOSUMDB="off",
        GOTOOLCHAIN="local",
        GOENV="off",
        GOPATH=str(directory / "gopath"),
        GOMODCACHE=str(directory / "go-mod-cache"),
        GOPLSCACHE=str(directory / "gopls-cache"),
        GOWORK="off",
        GOTELEMETRY="off",
        GOFLAGS="-buildvcs=false",
    )
    env.setdefault("GOCACHE", str(directory / "go-build-cache"))
    if sys.platform.startswith("linux"):
        env["XDG_DATA_HOME"] = str(directory / "ide-data")
        if not env.get("DISPLAY"):
            env.setdefault("QT_QPA_PLATFORM", "offscreen")
    cases = [("fresh installation", True), ("existing preference", False)]
    if is_appimage:
        cases.append(("AppImage runtime", True))
    for label, expect_gopls in cases:
        print(f"Testing {archive.name} ({label})", flush=True)
        case = directory / label
        case.mkdir()
        project = create_fixture(case)
        case_settings = settings
        if label == "existing preference":
            case_settings += f"[gopls]\nusefeatures={str(expect_gopls).lower()}\n"
        case_env = env.copy()
        case_env["LITEIDE_SMOKE_GOPLS_RECOVERY"] = "1" if label == "fresh installation" else ""
        case_launcher = launcher
        settings_scope = "--local-setting"
        settings_dir = config
        if label == "AppImage runtime":
            # The runtime launches an independent read-only image. Its settings
            # and smoke-test plugin live in the temporary test directories.
            for name in ("APPDIR", "APPIMAGE", "OWD"):
                case_env.pop(name, None)
            user_config = case / "config"
            case_env.update(
                APPIMAGE_EXTRACT_AND_RUN="1",
                LITEIDE_PLUGIN_PATH=str(plugins),
                TMPDIR=str(case),
                XDG_CONFIG_HOME=str(user_config),
            )
            case_launcher = archive
            settings_scope = "--user-setting"
            settings_dir = user_config / "liteide"
            settings_dir.mkdir(parents=True)
        elif is_appimage:
            case_env.update(APPDIR=str(launcher.parent), APPIMAGE=str(archive), OWD=str(project))
        (settings_dir / "liteide.ini").write_text(case_settings, encoding="utf-8")
        run_ide(case_launcher, settings_scope, project, case / "smoke result.txt", case_env, label, expect_gopls)
        if label == "fresh installation":
            check_terminal_helper(executable, project)
    print("Packaged LiteIDE passed Go editing, Build and Run, language service preferences, and the terminal helper")
    print("LiteIDE passed gopls recovery, including cross-module completion and navigation")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("plugin", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="liteide-smoke-") as path:
        run(args.archive.resolve(), args.plugin.resolve(), Path(path))
