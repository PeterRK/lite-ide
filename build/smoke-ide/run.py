"""Run the core workflow against a temporary extraction of a release archive."""

import argparse
from configparser import ConfigParser
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def check_plugins(plugins, resources, profile):
    retired = (
        "fakevimedit", "filebrowser", "golangpackage", "golangtool",
        "golangplay", "golanglint", "rustedit",
    )
    names = {name + suffix for name in retired for suffix in ("", "d", "_debug")}
    found = []
    has_present_plugin = False
    for plugin in plugins.iterdir():
        name = plugin.name.lower().split(".", 1)[0]
        if name.startswith("lib"):
            name = name[3:]
        if name in names:
            found.append(plugin.name)
        if name in ("golangpresent", "golangpresentd", "golangpresent_debug"):
            has_present_plugin = True
    if found:
        raise SystemExit("Retired LiteIDE plugins in the archive: " + ", ".join(sorted(found)))
    present_assets = resources / "packages" / "gopresent"
    present_icons = (resources / "liteapp" / "qrc" / theme / "golangpresent" for theme in ("default", "gray"))
    if profile == "core" and (has_present_plugin or present_assets.exists() or any(path.exists() for path in present_icons)):
        raise SystemExit("Core archive includes compatibility-only Go presentation files")
    if profile == "compatibility" and not (has_present_plugin and present_assets.is_dir()):
        raise SystemExit("Compatibility archive is missing Go presentation files")


def unpack(archive, directory):
    if sys.platform == "darwin":
        subprocess.run(["ditto", "-x", "-k", str(archive), str(directory)], check=True)
        contents = directory / "package" / "LiteIDE.app" / "Contents"
        return contents / "MacOS" / "LiteIDE", contents / "PlugIns", contents / "Resources"

    shutil.unpack_archive(str(archive), str(directory))
    if sys.platform == "win32":
        root = directory
        executable = root / "bin" / "liteide.exe"
    else:
        [root] = directory.iterdir()
        executable = root / "bin" / "liteide"
    return executable, root / "lib" / "liteide" / "plugins", root / "share" / "liteide"


def create_fixture(directory):
    project = directory / "Go project"
    project.mkdir()
    for name, marker in (("library", "old dependency"), ("replacement", "Go workflow")):
        library = directory / name
        library.mkdir()
        (library / "go.mod").write_text("module smoke.test/library\n\ngo 1.23\n", encoding="utf-8")
        (library / "library.go").write_text(
            f'package library\nfunc CrossModuleMarker() string {{ return "{marker}" }}\n', encoding="utf-8"
        )
    (project / "go.mod").write_text(
        "module smoke.test/project\n\ngo 1.23\n\n"
        "require smoke.test/library v0.0.0\nreplace smoke.test/library => ../library\n",
        encoding="utf-8",
    )
    (project / "main.go").write_text(
        'package main\nimport "os"\nimport "smoke.test/library"\nfunc main(){\n'
        'if err := os.WriteFile("run result.txt", []byte(value()+library.CrossModuleMarker()), 0600);'
        ' err != nil { panic(err) }\n}\n',
        encoding="utf-8",
    )
    (project / "value.go").write_text(
        'package main\nfunc value() string { return "core " }\n', encoding="utf-8"
    )
    (project / "notes.txt").write_text("Keep a text editor open without gopls.\n", encoding="utf-8")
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


def run_ide(executable, project, report, env, label, expect_gopls):
    result = subprocess.run(
        [str(executable), "--local-setting", str(project / "main.go")],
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


def run(archive, plugin, profile, directory):
    installation = directory / "LiteIDE installation"
    installation.mkdir()
    executable, plugins, resources = unpack(archive, installation)
    check_plugins(plugins, resources, profile)
    shutil.copy2(plugin, plugins / plugin.name)

    config = resources / "liteapp" / "config"
    defaults = config / "go-tools.ini"
    package = ConfigParser()
    if not package.read(defaults, encoding="utf-8") or package.get("package", "profile", fallback="") != profile:
        raise SystemExit(f"Archive must include the {profile} Go package profile")
    if profile == "compatibility" and package.has_option("gopls", "usefeatures"):
        raise SystemExit("Compatibility archive unexpectedly includes a gopls default")
    config.mkdir(exist_ok=True)
    settings = (
        "[%General]\nLanguage=en_US\nWelcomePageVisible=false\n"
        "[LiteApp]\nAutoLoadLastSession=false\nStartupReloadFiles=false\n"
    )
    default_gopls = profile == "core"
    if default_gopls:
        settings += "[golangfmt]\ngoimportsstyle=true\n"

    env = os.environ.copy()
    for name in ("LITEIDE_PLUGIN_PATH", "LITEIDE_RES_PATH", "LITEIDE_TOOL_PATH"):
        env.pop(name, None)
    env.update(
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
    for label, expect_gopls in (("fresh installation", default_gopls), ("existing preference", not default_gopls)):
        case = directory / label
        case.mkdir()
        project = create_fixture(case)
        case_settings = settings
        if label == "existing preference":
            case_settings += f"[gopls]\nusefeatures={str(expect_gopls).lower()}\n"
        (config / "liteide.ini").write_text(case_settings, encoding="utf-8")
        run_ide(executable, project, case / "smoke result.txt", env, label, expect_gopls)
        if label == "fresh installation":
            check_terminal_helper(executable, project)
    print("Packaged LiteIDE passed Go editing, Build and Run, language service preferences, and the terminal helper")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("--profile", required=True, choices=("core", "compatibility"))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="liteide-smoke-") as path:
        run(args.archive.resolve(), args.plugin.resolve(), args.profile, Path(path))
