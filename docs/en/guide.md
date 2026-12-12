# LiteIDE user guide

Open **File → Settings** on Linux and Windows, or **LiteIDE → Settings** on macOS.

## Workbench

The default layout puts folders on the left, the AI assistant on the right, and output below the editor. Click an active panel tab or its collapse button to hide the panel. Click the tab again to reopen it.

Right-click a panel title or tab to move it to the left, right, or bottom. Panels in the same area share tabs. LiteIDE restores their positions, sizes and collapsed state on restart. Choose **View → Restore Default Layout** to reset the arrangement.

## Edit and navigate

Use the [shortcut reference](shortcuts.html) for file and symbol navigation. **View → Command Palette** searches commands by name or ID. Advanced edit and build actions are available there.

Use **Find → File Search** to search or replace text across files. To read Go package documentation, place the cursor on an import path and choose **Find → Go Navigation → View Package Documentation**, or use the same command from a Go package folder’s context menu.

Use **Format Code** to format the current Go file with gofmt and **Organize Imports** to organize its imports with gopls. Under **Editor → Editing and Saving**, configure formatting on save and select goimports if installed. Open **Editor → Code Assistance** to install gopls for completion, definition jumps, references and rename. If an installed gopls fails to start, use **Retry gopls** there.

## Go environment and builds

**Settings → Environment Variables → Go** lists common keys and their detected values, including `GOROOT`, `GOPATH` and `GOPROXY`. Edit a row to override its value, or add a custom key. Removing an override restores the inherited value or the Go default. The adjacent **LiteIDE** page shows the settings for running a built program in an external terminal. To cross-compile, set `GOOS` and `GOARCH` on the **Go** page.

Overrides are stored under `liteide/environmentVariables` in `liteide-y/liteide.ini` in your user configuration directory. On first launch, if this file is missing, LiteIDE Y copies the settings from `liteide/liteide.ini`. The two versions then save settings independently.

With `--local-setting`, LiteIDE uses `liteapp/config/liteide.ini` in the installation's resource directory. If that directory is read-only or inside a macOS app bundle, LiteIDE reports the fallback in the event log and uses your user settings. In that case, `--reset-setting` leaves your user settings intact.

Open a Go file in a runnable package and choose **Build → Build and Run**. When a module has multiple entry points, open a file in the package you want to run or specify the build target in **Build → Build Configuration**. For a standalone example, search for **Run Current File** in the command palette while a Go source file is open.

The build toolbar lets you lock the target, build and run, build a package, or test it. Use the command palette for **Test Current File**, **Run Benchmarks** and **Tidy Dependencies**. These commands have no default shortcuts.

Right-click a folder or file tab and choose **Open in Integrated Terminal** to run commands such as `go generate`, `go mod graph` or `go test -cover ./...`. For tasks like bulk struct tag edits or Markdown formatting, you can also ask the AI assistant. Check the working directory and scope of changes first.

**Build Configuration** sets the target, executable name, arguments, build flags and other project options. Use **Settings → Build and Run → Build and Output** for output wrapping, clearing and line limits. Choose **Debug → Start Debugging** to begin a session. If LiteIDE cannot find Delve, it opens the **Debug** settings so you can select an executable or install it.

## AI assistant

Install Codex CLI, then open **View → AI Assistant**. If the entry is missing, select the executable or detect it again in **Settings → AI Assistant**. Choose **ChatGPT** to sign in or **DeepSeek** to use an API key from settings or `DEEPSEEK_API_KEY`. **Remember this key** saves the key to the system credential store. Otherwise, a key entered in settings lasts for the current LiteIDE session.

The project selector pins the local working directory independently of the active editor tab. Use the history button to resume a local Codex chat for that directory and provider. Changing providers starts a new conversation and preserves the default settings of the standalone Codex CLI.

Use the model control to choose a model and reasoning effort. Fast mode is available for supported ChatGPT models. DeepSeek offers Flash and Pro. Choose **Ask me**, **Auto-review** when available, or **No approval prompts** to run within the existing permissions.

Click **+** to attach source files, logs or images. To include selected code, right-click the prompt and choose **Insert editor selection**. Press **Shift+Enter** to send the message. Expand a command or file change in the transcript to see its output or diff.

## Command-line options

- `liteide [files or folders]` opens the given paths.
- `--local-setting` selects settings alongside the installation.
- `--user-setting` selects settings for the current user.
- `--reset-setting` clears the selected settings.
