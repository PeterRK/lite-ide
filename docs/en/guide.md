# LiteIDE user guide

Open **File → Settings** on Linux and Windows, or **LiteIDE → Settings** on macOS.

## Workbench

The default layout puts folders on the left, the AI assistant on the right, and output below the editor. Click an active panel tab or its collapse button to hide the panel. Click the tab again to reopen it.

Right-click a panel title or tab to move it to the left, right, or bottom. Panels in the same area share tabs. LiteIDE restores their positions, sizes and collapsed state on restart. Choose **View → Restore Default Layout** to reset the arrangement.

## Edit and navigate

Choose **File → Quick Open File** (`Ctrl+P`) to find files by name. Type `~` to list only open documents, then enter part of a filename or path to narrow the list. **View → Command Palette** searches commands by name or ID. See the [keyboard shortcuts](shortcuts.html).

Use **Edit → Line Actions** to move, duplicate or delete lines. To join lines, cut or copy a line, copy lines up or down, or insert lines above or below, use the command palette or assign your own shortcuts.

Under **Text Conversion**, **Trim Trailing Whitespace** applies to the selected lines or to the entire file if nothing is selected. Converting tabs and spaces requires a selection. Line ending changes are written to disk when you save.

Use **Code Folding** to collapse or expand all blocks. For a single block, click the fold marker beside the line number or use the command palette.

Use **Find → Find in Files** to search or replace text across files. Search reads a snapshot of open files, including unsaved changes, without saving them. In the current file, use the find bar buttons or press `F3` and `Shift+F3` to go to the next and previous matches.

Press `Ctrl+J` (`⌘J` on macOS) to show completions. Press `Tab` or `Enter` to accept the selected suggestion.

While editing Go files, use **Find** to jump to a symbol in the current file, go to a definition, or find usages and implementations. Usage previews include unsaved changes in open files. Hover over a symbol or choose **View Expression Information** from the command palette. To read Go package documentation, place the cursor on an import path and choose **Find → View Package Documentation**, or use the same command from a Go package folder’s context menu.

Right-click in a Go file to rename a symbol or organize imports, or in a JSON file to verify or compact JSON. These commands are also available in the command palette.

Choose **Edit → Format Code** to format the current Go file with gofmt. Choose **Edit → Organize Imports** to update imports with gopls. Under **Editor → Editing and Saving**, configure formatting on save and select goimports if installed. Open **Editor → Code Assistance** to install gopls for completion, definition jumps, references and rename. If an installed gopls fails to start, use **Retry gopls** there.

## Go environment and builds

**Settings → Environment Variables → Go** lists common keys and their detected values, including `GOROOT`, `GOPATH` and `GOPROXY`. Edit a row to override its value, or add a custom key. Removing an override restores the inherited value or the Go default. The adjacent **LiteIDE** page shows the settings for running a built program in an external terminal. To cross-compile, set `GOOS` and `GOARCH` on the **Go** page.

Overrides are stored under `liteide/environmentVariables` in `liteide-y/liteide.ini` in your user configuration directory. On first launch, if this file is missing, LiteIDE Y copies the settings from `liteide/liteide.ini`. The two versions then save settings independently.

With `--local-setting`, LiteIDE uses `liteapp/config/liteide.ini` in the installation's resource directory. If that directory is read-only or inside a macOS app bundle, LiteIDE reports the fallback in the event log and uses your user settings. In that case, `--reset-setting` leaves your user settings intact.

Open a Go file in a runnable package and choose **Build → Build and Run**. When a module has multiple entry points, open a file in the package you want to run or specify the build target in **Build → Build Configuration**.

The build toolbar lets you lock the target or choose **Build and Run**, **Build**, or **Test**. **Build** and **Test** apply to the current package by default. Use the **Build** menu, the command palette, or [keyboard shortcuts](shortcuts.html) for other commands.

- The top level also lets you clean build outputs, run benchmarks, or test with coverage. Coverage appears in the build output. **Run Benchmarks** skips regular tests by default.
- **Run** lets you run an existing binary, run in a terminal, or run the current Go file.
- **Other Actions** lets you build or test all packages or test the current file. **Test Current File** runs tests, fuzz seeds and runnable examples from that file. If there are none, it reports that the file was skipped. You can also install a package, generate code, run `go vet`, tidy or verify dependencies, or view the module graph. Generating code executes the project's `//go:generate` directives.

For a single executable package, **Build** and **Build and Run** name the program after the build directory by default. Both run commands use that file even when the module name differs. To change the name, open **Build Configuration**. An explicit `-o file` in the build arguments takes precedence. Relative output paths start in the build directory. With `-C directory`, Build and Clean use the specified directory and resolve relative output paths there. Run still uses the configured working directory.

**Clean** runs `go clean`. For a custom output file inside the build directory, LiteIDE also checks the path and contents against the last successful build. It removes the file only if both match.

When you open `go.mod`, the two current-file commands are hidden. For custom commands, right-click a folder or file tab and choose **Open in Integrated Terminal**. For bulk struct tag edits or Markdown formatting, you can also ask the AI assistant. Check the working directory and scope of changes first.

**Build → Build Configuration** opens **Settings → Build and Run → Build Configuration**. The target, executable name, arguments and build flags are saved per build directory. You can also right-click a folder and choose **Build Path Configuration** to edit its settings.

Use **Settings → Build and Run → Output Display** for output wrapping, clearing and line limits. Choose **Debug → Start Debugging** to begin a session. If LiteIDE cannot find Delve, it opens the **Debugger** page so you can select an executable or install it.

## AI assistant

Install Codex CLI, then open **View → AI Assistant**. If the entry is missing, select the executable or detect it again in **Settings → AI Assistant**. Choose **ChatGPT** to sign in or **DeepSeek** to use an API key from settings or `DEEPSEEK_API_KEY`. **Remember this key** saves the key to the system credential store. Otherwise, a key entered in settings lasts for the current LiteIDE session.

The project selector pins the local working directory independently of the active editor tab. Use the history button to resume a local Codex chat for that directory and provider. Changing providers starts a new conversation and preserves the default settings of the standalone Codex CLI.

Use the model control to choose a model and reasoning effort. Fast mode is available for supported ChatGPT models. DeepSeek offers Flash and Pro. Choose **Ask me**, **Auto-review** when available, or **No approval prompts** to run within the existing permissions.

Click **+** to attach source files, logs or images. To include selected code, right-click the prompt and choose **Insert editor selection**. Press **Shift+Enter** to send the message. Expand a command or file change in the transcript to see its output or diff.

While a task is running, type additional instructions and click **↑** or press **Shift+Enter** to add them to the current turn. Only text is supported during a turn. If sending fails, your draft stays in the prompt. Click **■** to stop the task.

## Command-line options

- `liteide [files or folders]` opens the given paths.
- `--local-setting` selects settings alongside the installation.
- `--user-setting` selects settings for the current user.
- `--reset-setting` clears the selected settings.
