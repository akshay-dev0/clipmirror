# Normal-user test plan

Run both agents with `-v` during testing. A successful copy prints a local text
change on the source and an applied remote text message on the receiver.

## Preconditions

1. Both machines build successfully.
2. Ubuntu reports `x11` from `echo "$XDG_SESSION_TYPE"`.
3. Both use the same 64-character key.
4. Each machine's `--peer` points to the other machine's reachable IP and port.
5. The firewall permits the selected TCP port only between these machines.

## Functional tests

| Test | Action | Expected result |
|---|---|---|
| ASCII Mac→Linux | Copy `alpha-123` on Mac, paste on Linux | Exact text |
| ASCII Linux→Mac | Copy `beta-456` on Linux, paste on Mac | Exact text |
| Unicode | Copy `नमस्ते café 日本語 🚀` | Exact text |
| Multiline | Copy three lines including blank line | Lines preserved |
| Menu copy | Use application Edit → Copy | Synchronizes without a special shortcut |
| Duplicate | Copy identical text repeatedly | No network loop or repeated logs |
| Image | Copy an image with no text representation | Ignored; agent stays running |
| Offline | Stop Mac agent, copy on Linux, restart Mac | Old copy is not replayed |
| Reconnect | After Mac restarts, copy new Linux text | New text synchronizes |
| Wrong key | Start one side with a different key | Frame rejected; clipboard unchanged |
| Oversize | Copy text larger than 4 MiB | Ignored; agent stays running |

## Loop test

1. Run both agents with verbose logging.
2. Copy one string on the Mac.
3. Wait five seconds without copying anything else.
4. Each side must remain responsive and must not continuously print events.

## Process checks

On Ubuntu:

```bash
pgrep -a clipmirror
ss -ltnp | grep 45900
```

On macOS:

```bash
pgrep -fl clipmirror
lsof -nP -iTCP:45900 -sTCP:LISTEN
```

Stop a foreground test with `Ctrl+C`.

