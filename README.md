# VitaPlay: wireless CarPlay on a PS Vita

!!! For any files needed, any infos or any problems send me a friend request on discord : jedeclaremesrevenues !!!

Your hacked PS Vita becomes a wireless CarPlay screen. No router, no computer, no extra box: the Vita creates
its own Wi-Fi network and calls your iPhone by itself.

[![Watch the installation video](docs/images/video.png)](https://zonar0.github.io/vitaplay-carplay/)

**[Download VitaPlay.vpk](https://github.com/Zonar0/vitaplay-carplay/releases/download/v1.0-beta/VitaPlay.vpk)** · **[Install it, step by step](docs/INSTALL.md)** · **[Watch the video](https://zonar0.github.io/vitaplay-carplay/)** · [All downloads](../../releases)

This is a modified version of [VitaPlay by ironmanx75](https://github.com/ironmanx75/vitaplay-release), based
on [GonzaloCardona's router-free fork](https://github.com/GonzaloCardona/vitaplay-release-ap). They did the hard
part. This version makes it reconnect by itself and explains what is going on.

![VitaPlay waiting for the iPhone](docs/images/2-connect-iphone.png)

## What this version changes

- **It reconnects by itself.** The Vita calls the iPhone as soon as VitaPlay opens, and again when the link
  drops. If the iPhone has forgotten the Vita, the old pairing is deleted for you.
- **Bluetooth no longer freezes.** When an iPhone refused the connection, the original plugin kept the
  Bluetooth lock and only a restart helped.
- **VitaPlay can be closed and opened again.** The network that is already on is used again. Before, the
  second start waited forever.
- **New screens.** Four steps, the one that is stuck, why, and what to do about it.

The full list, with the reasons, is in [CHANGES.md](CHANGES.md).

## What works

| | |
|---|---|
| CarPlay picture | Yes |
| Touchscreen, buttons, Siri | Yes according to upstream. Not checked one by one for this version |
| Vita as Wi-Fi access point (WPA2), no router | Yes |
| Automatic Bluetooth reconnection | Yes |
| **Sound through the Vita** | **No.** Send it from the iPhone to a Bluetooth speaker or to the car stereo ([how](docs/INSTALL.md#step-9-get-the-sound)) |

**How much it was tested.** On one console, a PS Vita 1000 on firmware 3.65, with one iPhone. That console runs
the same source code with French screens. The English app is checked on a computer, **but has not been run on a
console yet**. The two plugins in the download are exactly the ones running on that console.

**Known problem.** The Wi-Fi chip can stop responding after several starts in a row. VitaPlay says so, and
turning the Vita off and on fixes it.

## What you need

- A PS Vita or PS TV on firmware **3.65**, with HENkaku, Ensō and VitaShell
- An iPhone
- [VitaControl](https://github.com/Hydr8gon/VitaControl/releases), so that the Vita agrees to pair with a phone
- Your own **MFi accessory identity** (`identity.pk8` and `certificate.p7b`). It is **not included**, and it
  must never be committed or shared

Then follow the [step-by-step guide](docs/INSTALL.md).

Set everything up before you drive, and keep your eyes on the road.

## Build it yourself

With [VitaSDK](https://vitasdk.org) in `~/vitasdk`, plus `vdpm install mbedtls libsodium opus libvita2d`:

```sh
cd vitaplay
make              # VitaPlay.vpk, in English, with both plugins inside
make LANGUE=fr    # the same app in French
```

## Tests

These run on a Mac, without a Vita:

```sh
cd vitaplay/tests/mac
./run-screens.sh ecrans out     # draws the 39 situations and checks the message of each one
./run-bluetooth.sh              # the real Bluetooth plugin against a simulated iPhone
```

The Bluetooth test also runs the original plugin in the same situations, to compare.

## What is where

| Folder | Content |
|---|---|
| [`docs/`](docs/) | Installation guide, video, pictures |
| [`vitaplay/`](vitaplay/) | The app, and the Bluetooth plugin in `btplugin/` |
| [`vitauap/`](vitauap/) | The Wi-Fi access point plugin, with the fix in `plugin/patch/` |
| [`vitabt/`](vitabt/) | Upstream's reusable Bluetooth library, unchanged |
| [`FINDINGS.md`](FINDINGS.md) | Upstream's write-up of how all this was discovered |

Some file and function names are in French, the comments are in English.

## Credits and license

- [ironmanx75](https://github.com/ironmanx75/vitaplay-release): VitaPlay, the Bluetooth bootstrap, the findings
- [GonzaloCardona](https://github.com/GonzaloCardona/vitaplay-release-ap): the working access point
- [PlayPort](https://github.com/youcci/playport), [DiPlay](https://github.com/shihabal3amri/DiPlay) and
  [xcertplay](https://github.com/shilapi/xcertplay): the CarPlay protocol code VitaPlay is ported from
- [Hydr8gon](https://github.com/Hydr8gon/VitaControl): VitaControl

GPL-3.0, like the projects it comes from: see [LICENSE](LICENSE). Provided as is, without any warranty. The
changes in this version were written with the help of Claude, an AI assistant.

Not affiliated with or endorsed by Apple or Sony. CarPlay and iPhone are trademarks of Apple Inc. PS Vita is a
trademark of Sony Interactive Entertainment.

