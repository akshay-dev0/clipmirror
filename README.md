# ClipMirror 0.1

ClipMirror is a small, text-only, real-time clipboard mirror for macOS and
Linux/X11. Copy normally on one computer and paste normally on the other.
There is no history, database, cloud service, special copy shortcut, or GUI.

## Version 0.1 behavior

- Mirrors only the current non-empty Unicode text clipboard.
- Converts platform text to UTF-8 on the wire.
- Authenticates and encrypts frames with libsodium `crypto_secretbox` and a
  shared 256-bit key.
- Reconnects outbound peer links automatically.
- Listens directly on IPv4 (`0.0.0.0`) for predictable Mac/Linux LAN behavior.
- Rejects invalid UTF-8 and text larger than 4 MiB.
- Suppresses duplicate copies and remote-write echo loops.
- Does not queue clipboard history while a peer is offline.

Linux 0.1 supports an X11 desktop session. Native Wayland background clipboard
monitoring varies by compositor and is deliberately not claimed by this release.
On Ubuntu's login screen, select **Ubuntu on Xorg** for this version.

## Required tools

### Ubuntu 22.04/24.04

```bash
sudo apt update
sudo apt install build-essential cmake pkg-config libsodium-dev libx11-dev
```

Confirm the session type:

```bash
echo "$XDG_SESSION_TYPE"
```

It must print `x11` for ClipMirror 0.1.

### macOS 13 or newer

1. Install Apple's Command Line Tools:

   ```bash
   xcode-select --install
   ```

2. Install Homebrew from <https://brew.sh> if it is not installed.
3. Install dependencies:

   ```bash
   brew install cmake pkg-config libsodium
   ```

## Build

The same commands work on both systems:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

After updating an existing source checkout, use a clean configure so cached
compiler definitions cannot survive from an older build:

```bash
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The executable is `build/clipmirror`.

Optional installation:

```bash
sudo cmake --install build --prefix /usr/local
```

## First manual test

Assume:

- Ubuntu address: `192.168.1.20`
- Mac address: `192.168.1.30`
- TCP port: `45900`

Both machines must be on a trusted LAN. Generate one key on either machine:

```bash
./build/clipmirror --generate-key
```

Copy the printed 64-character key securely to the other machine. Do not commit
it to Git or paste it into an issue.

On Ubuntu:

```bash
./build/clipmirror --listen 45900 --peer 192.168.1.30:45900 --key YOUR_KEY -v
```

On macOS:

```bash
./build/clipmirror --listen 45900 --peer 192.168.1.20:45900 --key YOUR_KEY -v
```

Allow incoming connections if the macOS firewall asks. On Ubuntu with UFW:

```bash
sudo ufw allow from 192.168.1.30 to any port 45900 proto tcp
```

Test Mac to Ubuntu:

1. Copy `mac-to-ubuntu-✓` on the Mac using `Command+C`.
2. Open a text editor on Ubuntu.
3. Press `Ctrl+V`.
4. Confirm the exact Unicode text appears.

Test Ubuntu to Mac:

1. Copy `ubuntu-to-mac-नमस्ते` on Ubuntu using `Ctrl+C`.
2. Open TextEdit on the Mac.
3. Press `Command+V`.
4. Confirm the exact text appears.

Additional normal-user tests are in [docs/TESTING.md](docs/TESTING.md).

## Start automatically after login

First complete the foreground test. Then install the built binary and edit the
example for the correct peer IP and shared key.

Ubuntu/X11:

```bash
mkdir -p ~/.config/systemd/user
cp packaging/linux/clipmirror.service.example ~/.config/systemd/user/clipmirror.service
nano ~/.config/systemd/user/clipmirror.service
systemctl --user daemon-reload
systemctl --user enable --now clipmirror.service
systemctl --user status clipmirror.service
```

macOS:

```bash
cp packaging/macos/com.clipmirror.agent.plist.example ~/Library/LaunchAgents/com.clipmirror.agent.plist
nano ~/Library/LaunchAgents/com.clipmirror.agent.plist
launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/com.clipmirror.agent.plist
launchctl print gui/$(id -u)/com.clipmirror.agent
```

The agent intentionally runs in the logged-in graphical session, not as root.
Clipboard APIs are session-scoped.

## Security boundary

Every peer configured with the same key is trusted and can read and replace the
current text clipboard. Version 0.1 has no device-specific authorization,
forward secrecy, clipboard history, or secret detection. Use it on systems you
control. Never expose port 45900 directly to the public internet. Across the
internet, place it behind an SSH/VPN tunnel or wait for a future mutually
authenticated transport.

## Source layout

- `src/app.c`: text state, hashing, duplicate and echo suppression
- `src/network.c`: listener, peer reconnection and encrypted wire frames
- `src/platform_macos.m`: native `NSPasteboard` adapter
- `src/platform_x11.c`: X11 `CLIPBOARD` selection adapter
- `src/utf8.c`: strict UTF-8 validator
- `docs/PROTOCOL.md`: wire format and runtime behavior

## Known limitations

- Linux Wayland is not supported in 0.1.
- Empty text is ignored rather than clearing remote clipboards.
- Text copied before a peer reconnects is not replayed.
- A single pre-shared key authenticates the group, not individual devices.
- X11 ownership is held by the process; exiting ClipMirror after a remote write
  can remove that remote clipboard value if no desktop clipboard manager saves it.

## License

GPL-3.0-or-later. See `LICENSE`.
