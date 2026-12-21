"""Run the core workflow against a temporary copy of an installation or release archive."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def check_build_profiles(resources):
    def actions(profile):
        path = resources / "litebuild" / (profile + ".xml")
        result = {}
        for node in ET.parse(path).findall(".//{*}action"):
            key = (node.attrib["id"], node.get("os"))
            if key in result:
                raise SystemExit(f"Duplicate action {key} in {path}")
            result[key] = node.attrib
        return result

    source, module = actions("gosrc"), actions("gomod")
    if set(source) - set(module) != {("FileRun", None), ("FileTest", None)} or set(module) - set(source):
        raise SystemExit("Unexpected difference between Go source and module actions")
    for key, action in module.items():
        # The source profile permits an explicit target/debug working directory.
        other = source[key].copy()
        if key[0] in {"Run", "RunTerm", "runDebug", "runDebugTest"}:
            other.pop("work", None)
        if action != other:
            raise SystemExit(f"Inconsistent shared Go command {key}")


def check_tools(executable):
    suffix = ".exe" if sys.platform == "win32" else ""
    for name in ("gocode", "gotools", "gomodifytags", "gopls", "dlv"):
        tool = executable.with_name(name + suffix)
        if tool.exists() or tool.is_symlink():
            raise SystemExit(f"Unexpected bundled tool: {tool.name}")
    helper = executable.with_name("liteide-go" + suffix)
    if not helper.is_file() or not os.access(helper, os.X_OK):
        raise SystemExit(f"Archive is missing an executable helper: {helper.name}")


def check_plugins(plugins, resources):
    repo = Path(__file__).resolve().parents[2]
    manifest = repo / "liteide" / "src" / "plugins" / "components.list"
    prefix = "" if sys.platform == "win32" else "lib"
    suffix = {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")
    components = manifest.read_text(encoding="utf-8").split()
    if not components:
        raise SystemExit("The LiteIDE component list is empty")
    expected = {prefix + name + suffix for name in components}
    packaged = {plugin.name for plugin in plugins.iterdir() if plugin.is_file() and plugin.suffix.lower() == suffix}
    if expected - packaged:
        raise SystemExit("Missing LiteIDE components in the archive: " + ", ".join(sorted(expected - packaged)))
    if packaged - expected:
        raise SystemExit("Unexpected LiteIDE components in the archive: " + ", ".join(sorted(packaged - expected)))
    retired = repo / "scripts" / "retired-resources.list"
    for name in retired.read_text(encoding="utf-8").splitlines():
        if not name:
            continue
        path = resources / name
        if path.exists() or path.is_symlink():
            raise SystemExit(f"Archive includes retired resource: {name}")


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


def verify_macos_bundle(executable):
    bundle = executable.parents[2]
    subprocess.run(["codesign", "--verify", "--deep", "--strict", "--verbose=2", str(bundle)], check=True, timeout=60)
    for binary in sorted(executable.parent.iterdir()):
        arch = subprocess.check_output(["lipo", "-archs", str(binary)], text=True, timeout=30).strip()
        if arch != "arm64":
            raise SystemExit(f"Expected an arm64 executable in the macOS ZIP, found {arch}: {binary.name}")


def stage_smoke_plugin(plugin, plugins):
    # Wrap a shipped component so the normal launcher still loads every component.
    component = plugins / plugin.name.replace("liteide_smoke", "imageeditor")
    original = component.with_stem(component.stem + "_smoke_original")
    component.rename(original)
    shutil.copy2(plugin, component)
    return original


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
        'package main\nimport ("os"; "time")\nimport "smoke.test/library"\nfunc main(){\n'
        'if os.Remove("pause next run") == nil {'
        ' if err := os.WriteFile("run paused", nil, 0600); err != nil { panic(err) }; println("active-run-marker"); time.Sleep(30*time.Second) };'
        'if err := os.WriteFile("run result 🚀.txt", []byte(value()+library.Définition中文()), 0600);'
        ' err != nil { panic(err) }\n}\n',
        encoding="utf-8",
    )
    (project / "value.go").write_text(
        'package main\n\nconst _ = "left\u00a0right"\n\nfunc value() string { return "core " }\n', encoding="utf-8"
    )
    example = directory / "Example 文件"
    example.mkdir()
    (example / "hello world.go").write_text(
        'package main\nimport "os"\nfunc main() { os.WriteFile("result.txt", []byte("ok"), 0600) }\n',
        encoding="utf-8",
    )
    (project / "notes.md").write_text("Example heading\n", encoding="utf-8")
    (project / "notes.txt").write_bytes(b"Keep a text editor open without gopls.\r\n")
    (project / "matches.txt").write_text("foo.bar fooXbar café\n", encoding="utf-8")
    encoding_text = "这是一个用于验证文件编码的中文测试。编辑器应当读取文字，并保留原有编码和换行。\r\n"
    for filename, encoding, bom in (
        ("utf8-bom.txt", "utf-8", b"\xef\xbb\xbf"),
        ("utf16-be.txt", "utf-16-be", b"\xfe\xff"),
        ("gb18030.txt", "gb18030", b""),
    ):
        (project / filename).write_bytes(bom + encoding_text.encode(encoding))
    japanese = '<meta charset="Shift_JIS">\r\n<p>日本語のテスト</p>\r\n'.encode("shift_jis")
    (project / "shift-jis.html").write_bytes(japanese)
    (project / "truncated.txt").write_bytes(b"\xef\xbb\xbftruncated: \xe3\x81")
    (project / "latin1.html").write_bytes(
        b'<meta http-equiv="Content-Type" content="text/html; charset=ISO-8859-1">\r\n<p>caf\xe9</p>\r\n'
    )

    (project / "selected_test.go").write_text(
        'package main\nimport "testing"\nfunc TestSelected(t *testing.T) { recordTest("selected") }\n',
        encoding="utf-8",
    )
    (project / "bench_test.go").write_text(
        'package main\nimport "testing"\nfunc BenchmarkSmoke(b *testing.B) { recordTest("benchmark") }\n',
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

    target = directory / "Build target"
    target.mkdir()
    (target / "go.mod").write_text("module smoke.test/myapp\n\ngo 1.23\n", encoding="utf-8")
    (target / "main.go").write_text(
        'package main\nimport "os"\nfunc main() { os.WriteFile("run result 🚀.txt", []byte("first"), 0600) }\n',
        encoding="utf-8",
    )

    nested = target / "nested command"
    nested.mkdir()
    (nested / "go.mod").write_text("module smoke.test/nested\n\ngo 1.23\n", encoding="utf-8")
    (nested / "main.go").write_text('package main\nfunc main() { println("nested-command-marker") }\n',
                                    encoding="utf-8")

    tagged = directory / "Tagged command"
    if sys.platform.startswith("linux") or sys.platform == "darwin":
        # Match macOS installations whose temporary directory is reached through /var.
        physical = directory / "Tagged command source"
        physical.mkdir()
        tagged.symlink_to(physical, target_is_directory=True)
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


def run_ide(launcher, settings_scope, project, report, env, label, expect_gopls, *, use_short_path=False):
    project_arg = project
    if sys.platform == "win32" and expect_gopls:
        project = project.resolve()
        project_arg = project
        env = env | {"LITEIDE_SMOKE_LONG_PROJECT": project.as_posix()}
        if use_short_path:
            # Exercise the same 8.3 paths that Windows runners expose via TEMP.
            from ctypes import create_unicode_buffer, windll
            from ctypes.wintypes import DWORD, LPCWSTR, LPWSTR

            short_path = windll.kernel32.GetShortPathNameW
            short_path.argtypes = (LPCWSTR, LPWSTR, DWORD)
            short_path.restype = DWORD
            size = short_path(str(project), None, 0)
            if size:
                buffer = create_unicode_buffer(size)
                if 0 < short_path(str(project), buffer, size) < size:
                    project_arg = Path(buffer.value)
            if project_arg == project:
                print("Skipping Windows 8.3 path smoke test: no distinct short name available", flush=True)
                return False
        print(f"Opening the Windows Go fixture via its {'short' if use_short_path else 'long'} path", flush=True)
    result = subprocess.run(
        [str(launcher), settings_scope, *(["--reset-setting"] if "LITEIDE_SMOKE_PROFILE" in env else []),
         str(project_arg / "main.go")],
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
    return True


def run(archive, plugin, directory, *, verify_release=False):
    external_gopls = os.environ.get("LITEIDE_TEST_GOPLS") or shutil.which("gopls")
    if not external_gopls or not Path(external_gopls).is_file():
        raise SystemExit("Set LITEIDE_TEST_GOPLS to an external gopls executable or add gopls to PATH")
    installation = directory / "LiteIDE installation"
    installation.mkdir()
    executable, plugins, resources, launcher = unpack(archive, installation)
    is_appimage = launcher != executable
    check_tools(executable)
    check_plugins(plugins, resources)
    check_build_profiles(resources)
    if verify_release and sys.platform == "darwin":
        # Verify the extracted bundle before inserting the smoke plugin or settings.
        verify_macos_bundle(executable)
    original_component = stage_smoke_plugin(plugin, plugins)

    if sys.platform == "darwin":
        # Keep portable fixtures outside the signed application bundle.
        resources = Path(shutil.copytree(resources, directory / "test resources"))
    config = resources / "liteapp" / "config"
    config.mkdir(parents=True, exist_ok=True)
    settings = "[liteapp]\nplugin\\litebuild_load=false\nplugin\\golangedit_load=false\nplugin\\liteenv_load=false\n"
    settings += "[liteide]\nenvironment=LITEIDE_SMOKE_OLD_ENV=unused\n"
    settings += "[golangfmt]\ngoimportsstyle=true\n"

    env = os.environ.copy()
    for name in ("LITEIDE_PLUGIN_PATH", "LITEIDE_RES_PATH", "LITEIDE_TOOL_PATH", "LITEIDE_SMOKE_VERIFY_RELEASE"):
        env.pop(name, None)
    if sys.platform == "darwin":
        env["LITEIDE_RES_PATH"] = str(resources)
    env.pop("LITEIDE_SMOKE_PROFILE", None)
    env.pop("LITEIDE_SMOKE_SDK", None)
    if verify_release:
        env["LITEIDE_SMOKE_VERIFY_RELEASE"] = "1"
    env.update(
        LITEIDE_SMOKE_ORIGINAL_COMPONENT=str(original_component),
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
    if sys.platform == "win32":
        # A runner's Qt SDK can mask missing dependencies in the extracted ZIP.
        qt_roots = [env.pop(name, "") for name in ("QT_ROOT_DIR", "QTDIR")]
        sdk_bins = {Path(root) / "bin" for root in qt_roots if root}
        if sdk_bins:
            env["PATH"] = os.pathsep.join(
                entry for entry in env.get("PATH", "").split(os.pathsep)
                if Path(entry.strip('"')) not in sdk_bins
            )
        env.pop("QT_PLUGIN_PATH", None)
    elif sys.platform.startswith("linux"):
        if verify_release:
            # The CI Qt SDK takes precedence over the archive's ELF RUNPATH.
            for name in ("LD_LIBRARY_PATH", "QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH"):
                env.pop(name, None)
        # Let Run in Terminal start the packaged helper without opening a desktop terminal.
        env.update(LITEIDE_EXEC="/usr/bin/env", LITEIDE_EXECOPT="--")
        env["XDG_DATA_HOME"] = str(directory / "ide-data")
        if not env.get("DISPLAY"):
            env.setdefault("QT_QPA_PLATFORM", "offscreen")
    cases = [("fresh installation", True), ("existing preference", False)]
    if sys.platform.startswith("linux"):
        cases.append(("unavailable local settings", False))
        cases.append(("blocked config directory", False))
    if is_appimage:
        cases.append(("AppImage runtime", True))
    if sys.platform == "win32":
        cases.append(("Windows 8.3 path", True))
    for label, expect_gopls in cases:
        print(f"Testing {archive.name} ({label})", flush=True)
        case = directory / label
        case.mkdir()
        project = create_fixture(case)
        case_settings = "[%General]\nLanguage=en_US\n"
        if not expect_gopls:
            case_settings += "WelcomePageVisible=true\n[gopls]\nusefeatures=false\n"
        case_settings += "[LiteApp]\nAutoLoadLastSession=false\nStartupReloadFiles=false\n"
        if not expect_gopls:
            case_settings += (
                "SplashVisible=true\n"
                "FolderSplitMode=true\nBoxFolderSplitter=old\n"
                "AutoIdleSaveDocuments=true\nAutoIdelSaveDocumentsTime=1\nAutoIdelSaveDocumentsEmitMessage=true\n"
                "CustomeIcon=true\nCustomeIconPath=gray\n"
                "[keybord_shortcuts]\nDecreaseFontSize=Ctrl+Alt+6\nQuickOpenEditor=Ctrl+Alt+Y\n"
                "ToolWindow_SearchResult=Ctrl+Shift+2\nDefinition=Ctrl+Alt+8\nFormat=Ctrl+Alt+7\nGoImports=Ctrl+Alt+9\n"
                "[Recent1]\nsession=default, dir:example\n"
                "[markdown]\n"
                "batch_css=1\nbatch_usecss=true\nbatch_oupath=exports\n"
                "batch_hr=true\nbatch_page-break=true\n"
            )
        case_settings += settings
        case_env = env.copy()
        tool_dir = case / "Go tools"
        tool_dir.mkdir()
        gopls = tool_dir / ("gopls.exe" if sys.platform == "win32" else "gopls")
        shutil.copy2(external_gopls, gopls)
        case_env["GOBIN"] = str(tool_dir)
        case_env["LITEIDE_SMOKE_GOPLS_PATH"] = str(gopls)
        case_env["LITEIDE_SMOKE_GOPLS_RECOVERY"] = "1" if label == "fresh installation" else ""
        if label == "existing preference":
            # Exercise a debugger startup failure without launching or attaching to a debuggee.
            stub = tool_dir / "debug.go"
            stub.write_text(
                'package main\nimport ("os"; "strings"; "time")\nfunc main() {'
                ' for i, arg := range os.Args { if arg == "exec" {'
                ' os.WriteFile("debug-args", []byte(strings.Join(os.Args[i+1:], "\\n")), 0600); break } };'
                ' time.Sleep(300*time.Millisecond); os.Exit(1) }\n', encoding="utf-8"
            )
            debugger = tool_dir / ("test dlv.exe" if sys.platform == "win32" else "test dlv")
            subprocess.run(["go", "build", "-o", debugger, stub], env=case_env, check=True, timeout=120)
            case_env["LITEIDE_SMOKE_DLV"] = str(debugger)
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
            settings_dir = user_config / "liteide-y"
            settings_dir.mkdir(parents=True)
        elif is_appimage:
            case_env.update(APPDIR=str(launcher.parent), APPIMAGE=str(archive), OWD=str(project))
        migrate = sys.platform.startswith("linux") and label == "existing preference"
        blocked_directory = label == "blocked config directory"
        fallback = label == "unavailable local settings" or blocked_directory
        if migrate or fallback:
            user_config = directory / "user config"
            case_env["XDG_CONFIG_HOME"] = str(user_config)
            legacy = user_config / "liteide" / "liteide.ini"
            settings_dir = user_config / "liteide-y"
            if migrate:
                settings_scope = "--user-setting"
                legacy.parent.mkdir(parents=True)
                legacy.write_text(case_settings, encoding="utf-8")
            else:
                # Make the local path unusable even under root. A reset must not
                # clear the migrated user profile, or copy the changed legacy file.
                if blocked_directory:
                    config.rename(case / "saved config")
                    config.write_text("not a directory", encoding="utf-8")
                    # Only attempt protected writes inside this temporary SDK.
                    sdk = project / "SDK"
                    sdk.mkdir()
                    shutil.copy2(project / "matches.txt", sdk)
                    # Discover GOROOT through go env so a failed refresh has no environment fallback.
                    (sdk / "env.json").write_text(json.dumps({"GOROOT": str(sdk)}), encoding="utf-8")
                    go = tool_dir / "go"
                    go.write_text('#!/bin/sh\ncat "$LITEIDE_SMOKE_SDK/env.json"\n', encoding="utf-8")
                    go.chmod(0o755)
                    case_env.pop("GOROOT", None)
                    case_env.update(PATH=str(tool_dir) + os.pathsep + case_env["PATH"], LITEIDE_SMOKE_SDK=str(sdk))
                else:
                    (config / "liteide.ini").unlink()
                    (config / "liteide.ini").mkdir()
                case_env["LITEIDE_SMOKE_PROFILE"] = str(settings_dir / "liteide.ini")
                legacy.write_text("[gopls]\nusefeatures=true\n", encoding="utf-8")
        settings_file = settings_dir / "liteide.ini"
        if not (migrate or fallback):
            settings_file.write_text(case_settings, encoding="utf-8")
        short_path_case = label == "Windows 8.3 path"
        ran = run_ide(case_launcher, settings_scope, project, case / "smoke result.txt", case_env, label, expect_gopls,
                      use_short_path=short_path_case)
        if migrate and (legacy.read_text(encoding="utf-8") != case_settings or not settings_file.exists()):
            raise SystemExit("Settings migration failed or modified the upstream profile")
        if blocked_directory:
            config.unlink()
            (case / "saved config").rename(config)
        elif fallback:
            (config / "liteide.ini").rmdir()
        if not expect_gopls:
            retired = {"WelcomePageVisible", "SplashVisible", "session", "batch_css", "batch_usecss", "batch_oupath",
                       "batch_hr", "batch_page-break", "FolderSplitMode", "BoxFolderSplitter",
                       "AutoIdleSaveDocuments", "AutoIdelSaveDocumentsTime", "AutoIdelSaveDocumentsEmitMessage",
                       "CustomeIcon", "CustomeIconPath", "Definition", "Format", "GoImports"}
            remaining = dict(line.split("=", 1) for line in
                             settings_file.read_text(encoding="utf-8").splitlines() if "=" in line)
            found = retired.intersection(remaining)
            if found:
                raise SystemExit("Retired preferences still present: " + ", ".join(sorted(found)))
            if "Ctrl+Alt+7" not in remaining.get("Gofmt", "") or "Ctrl+Alt+9" not in remaining.get("OrganizeImports", ""):
                raise SystemExit("Custom shortcuts for Go formatting or imports did not migrate")
        if verify_release and short_path_case and (summary_path := os.environ.get("GITHUB_STEP_SUMMARY")):
            outcome = "passed" if ran else "skipped (no distinct short name available)"
            with Path(summary_path).open("a", encoding="utf-8") as summary:
                print(f"- Windows 8.3 path smoke test {outcome}.", file=summary)
        if label == "fresh installation":
            check_terminal_helper(executable, project)
            # Reopen the same local profile with Terminal selected at shutdown.
            settings_file.write_text(case_settings + "[gopls]\nusefeatures=false\n", encoding="utf-8")
            for step in ("open", "restore"):
                run_ide(case_launcher, settings_scope, project, case / f"terminal-{step}.txt",
                        case_env | {"LITEIDE_SMOKE_TERMINAL": step}, f"terminal {step}", False)
    if verify_release:
        print("The archived IDE loaded QtCore from the package")
    print("Packaged LiteIDE passed Go editing, Build and Run, language service preferences, and the terminal helper")
    print("LiteIDE passed gopls recovery, including cross-module completion and navigation")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("--verify-release", action="store_true", help="require bundled Qt and verify the macOS signature and architecture")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="liteide-smoke-") as path:
        run(args.archive.resolve(), args.plugin.resolve(), Path(path), verify_release=args.verify_release)
