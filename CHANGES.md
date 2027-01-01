# Changes from upstream

Starting point: [GonzaloCardona/vitaplay-release-ap](https://github.com/GonzaloCardona/vitaplay-release-ap),
commit `c2981c6` (10 December 2026). Changed on 31 December 2026 and 1 January 2027.

## Bluetooth plugin (`vitaplay/btplugin/`)

- **The Vita calls the iPhone** (`reco.h`). In this console's logs, connections started by the Vita worked at
  the first try. Those started by the iPhone just after the Vita was turned on often hung for about 30 seconds,
  then dropped. While VitaPlay is open, the plugin now calls the iPhone, hangs up links that lead nowhere, and
  tries again.
- **Forgotten pairings are repaired.** After three refusals in a row, the old pairing is deleted on the Vita. A
  new one is made as soon as the iPhone's Bluetooth page is open.
- **The Bluetooth lock is released** when a connection fails. It was not, which froze the whole Bluetooth stack
  until a restart.
- **A dead channel is not kept.** When the iPhone closes the channel or the link drops, the next connection
  opens a new one.
- Pairing codes are only confirmed for the iPhone that is already known, or for the first one. Any other device
  has to be accepted in the Vita's settings.
- New system call, `vpbt_keep`, in its own library: the app says whether it wants the iPhone connected. Nothing
  is called while the app is closed.

## Wi-Fi access point plugin (`vitauap/plugin/`)

`softap.c` is unchanged. The fixes are in `patch/fix.s` and are applied to the compiled plugin by
`patch/apply_fix.py`. This gives, byte for byte, the plugin that was tested on the console.

- The access point is stopped before it is configured again.
- A new request is handled at once. Before, the plugin ignored the app for 10 minutes after creating the network.
- It no longer falls back to an open network once the WPA2 one has worked.
- The patch on outgoing frames restores a register the Wi-Fi driver needs (`r3 = 0xfffe`).
- `softap.log` is kept instead of being erased each time, so the app can tell what happened since the Vita
  started.

## App (`vitaplay/src/`)

- New screens (`ecran.c`), drawn with the system fonts, in English or French (`langue.h`).
- A diagnosis (`diag.c`) that reads the app's state and both plugins' logs (`journaux.c`) and works out the
  current step, the reason it is stuck and what to do.
- A network left on by the previous start is used again instead of being created again.
- `main.c` and `apmode.c` start the network in the background, so the screen never freezes.

## Tests (`vitaplay/tests/mac/`)

New. They draw every screen, and run the real Bluetooth plugin against a simulated iPhone.

## Removed

Upstream's ready-made `VitaPlay.vpk`, `vitaplaybt.skprx` and `vitauap.skprx`, which used to be at the root. The
current ones are on the Releases page.
