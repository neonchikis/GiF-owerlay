# GIF-Overlay 1.1.3
Read in Russian: `README_RU.md`.
An application for Windows 10/11 x64: it places looping GIFs over windows, keeps a click counter, and runs in the system tray.

## Installation and management

1. Run `GIF-Overlay-Setup-1.1.3.exe`.
2. After launch, the application remains in the system tray next to the clock.
3. Click the GIF-Overlay icon to open the settings; right‑click to open the action menu.
4. The tray menu allows you to add a GIF, open the settings or library, show/hide all GIFs, and close the application.
5. `Alt+Shift+M` opens or hides the settings; `Alt+Shift+O` shows or hides a GIF.
6. The X in the settings or library window hides the window without closing the application. To fully close the application, select **Exit** in the tray menu.

The light or dark interface theme automatically follows the Windows settings.

## Counter and panel

- The panel displays the total in numbers: mouse clicks + keystrokes.
- The size of the numbers is based on the system font in Windows and does not change when the panel is scaled. Scaling changes the dimensions of the panel itself and its margins.
- The mouse and keyboard counters are visible separately in the settings. The values are saved between launches.
- Resetting is available in **Settings → Reset counters…** and requires confirmation.
- The panel offers scale, fill and stroke colors, as well as presets for “Black,” “White,” and “Pastel Pink.”

## GIF on screen

- Add a GIF via the tray menu or settings.
- An unfixed GIF can be dragged; the **Lock GIF** checkbox disables movement for the selected file.
- If the cursor remains over the GIF for longer than the specified delay, it becomes semi‑transparent and allows clicks to pass through to the window behind. By default, the delay is 3 seconds, and the transparency is 50%; these values can be changed in the settings.
- In click skip mode, hold down `Ctrl` and drag an unfixed GIF to move it.
- The GIF scale, panel scale, colors, and fixation are configured separately for each GIF.

## Launch and library

- The **Autostart** option in the settings enables or disables launching with Windows for the current user.
- The shared library allows you to view and download presets. To publish a GIF, you will need an API token with the `presets.write` permission from your One-BiT personal account.
- The token is stored in encrypted form using Windows DPAPI.
- The maximum GIF size for publishing is 8 MB, and the frame size is 2048 × 2048 pixels. Publish only files for which you have distribution rights.
- Deleting the app preserves the GIF, parameters, API token, and counters in the user’s profile.

## Data and build

- Settings and counters: `%APPDATA%\Neonchiki\GIF Overlay\settings.ini`
- Downloaded presets: `%APPDATA%\Neonchiki\GIF Overlay\Presets\`
- Data 1.1.x is intentionally saved for updates without losing settings.
- Library: `https://one-bit.bond/api/overlay_presets.php`
- The source code is in `source/`; the API and SQL migrations are in `source/server/`. To build on Debian/Ubuntu, you need `g++-mingw-w64-x86-64-posix`, Python 3, and NSIS; run `./build.sh`.
- The application uses Win32, GDI+, WinHTTP, and DPAPI and does not require a separate .NET or Visual C++ runtime.

© 2026 B1T-soft.
