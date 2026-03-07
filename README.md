# AppBooster

A lightweight Windows application that automatically manages process priorities. Define rules to match processes by executable name, window title, or file path, and AppBooster will set and enforce their priority levels — even if the system resets them.

## Features

- **Two-panel interface** — Browse running processes on the left, manage rules on the right. Double-click or right-click a process to create a rule directly from it.
- **Sortable columns** — Click column headers on the process list and activity log to sort by any field (name, PID, memory, priority, etc.) with ascending/descending toggle and sort arrow indicators.
- **Process visibility** — See memory usage (working set) for each process, helping distinguish between active applications and idle background watchers with the same name.
- **Rules-based priority management** — Match processes by exe name, window title, or file path using wildcard patterns (`*`, `?`). First matching rule wins; reorder rules to control precedence.
- **Automatic detection** — Uses WMI event subscription to detect new process launches within ~1 second.
- **Priority enforcement** — Configurable polling interval (2–60s) re-scans all running processes to ensure priorities haven't been reset.
- **Elevation handling** — Prompts to relaunch as administrator on startup for full process access. Optionally disable the prompt in settings.
- **Taskbar & tray** — Runs in the taskbar by default. Optionally minimize to system tray on close. Double-click the tray icon to reopen; right-click for quick monitoring toggle and exit.
- **Dark theme** — Three theme modes: Dark (green on black), Light, and System (follows Windows setting). Full dark mode support including title bars, ListViews, dialogs, and owner-drawn buttons.
- **DPI-aware** — Per-monitor DPI v2 with dynamic scaling on all controls.
- **Persistent settings** — Rules and preferences saved to `%APPDATA%\AppBooster\settings.json`.
- **Activity log** — Recent enforcement actions displayed with timestamps, process names, and results. Sortable by any column.
- **Bulk operations** — Select All / Deselect All buttons to quickly enable or disable all rules at once.
- **Profile export/import** — Export your settings and rules to a JSON file, then import on another machine (e.g., Windows Sandbox) for quick setup.
- **Responsive layout** — Button rows and panels dynamically size to fit the window width at any size or DPI.

## Priority Levels

| Level | Description |
|-------|-------------|
| Realtime | Highest priority (requires admin privileges) |
| High | For performance-critical applications |
| Above Normal | Slightly elevated priority |
| Normal | Default Windows priority |
| Below Normal | Reduced priority for background tasks |
| Low (Idle) | Lowest priority, runs only when system is idle |

## Usage

1. Launch `AppBooster.exe` — it appears in the taskbar (and system tray).
2. The left panel shows all running processes with name, PID, memory usage, current priority, and window title.
3. Select a process and click **Create Rule**, double-click it, or right-click for options to create a rule from that process.
4. Click **Add** on the right panel to create a rule manually:
   - **Name** — A descriptive name for the rule.
   - **Match Type** — Choose Exe Name, Window Title, or File Path.
   - **Pattern** — The pattern to match (supports `*` and `?` wildcards).
   - **Priority** — The priority level to assign.
5. Rules are evaluated top-to-bottom; use **Move Up** / **Move Down** to adjust order.
6. Toggle individual rules on/off with checkboxes, or use **All On** / **All Off** for bulk changes.
7. Click column headers on the process list or log to sort by that column.
8. Use **Export** / **Import** to save or load profiles (settings + rules) for quick setup on other machines.
9. Right-click the tray icon to enable/disable monitoring globally.

### Example Rules

| Name | Match Type | Pattern | Priority |
|------|-----------|---------|----------|
| Game Boost | Exe Name | `game*.exe` | High |
| Browser Background | Exe Name | `chrome.exe` | Below Normal |
| Razer Apps | Exe Name | `rz*.exe` | Below Normal |
| Dev Tools | File Path | `C:\Dev\*` | Above Normal |
| Media Player | Window Title | `*VLC*` | Above Normal |

## Settings

Available in the main window:

| Setting | Description |
|---------|-------------|
| Theme | Dark (Green), Light, or System |
| Start minimized | Launch without showing the main window |
| Notifications | Show balloon notifications when priorities change |
| Run at startup | Add to Windows startup via registry |
| Close to tray | Minimize to tray instead of taskbar on close |
| Skip elevation prompt | Don't prompt for admin relaunch (not recommended) |
| Poll interval | How often to re-scan processes (2–60 seconds) |

## Building from Source

### Requirements

- CMake 3.20+
- Visual Studio 2022 (MSVC with C++17 support)
- Windows 10 SDK

### Build

```bash
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

The executable will be at `build/Release/AppBooster.exe`. It uses static CRT linking, so the binary has zero external dependencies and runs on clean Windows installs (including Windows Sandbox).

## Configuration

Settings are stored in `%APPDATA%\AppBooster\settings.json`:

```json
{
  "version": 1,
  "startMinimized": false,
  "showNotifications": true,
  "runAtStartup": false,
  "closeToTray": false,
  "skipElevationCheck": false,
  "themeMode": 0,
  "pollIntervalSeconds": 5,
  "monitoringEnabled": true,
  "rules": [
    {
      "name": "Game Boost",
      "matchType": 0,
      "matchPattern": "game*.exe",
      "priorityClass": 128,
      "enabled": true
    }
  ]
}
```

### Match Types

| Value | Type | Description |
|-------|------|-------------|
| 0 | Exe Name | Matches the process executable filename |
| 1 | Window Title | Matches the window title text |
| 2 | File Path | Matches the full executable path |

## License

GNU General Public License v3 — see [LICENSE](LICENSE) for details.
