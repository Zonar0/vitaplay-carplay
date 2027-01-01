# Installing VitaPlay, step by step

Allow about 30 minutes the first time. You only do it once: after that, you start VitaPlay and the
Vita calls your iPhone by itself.

Prefer to watch? [Video walkthrough](vitaplay-tutorial.mp4?raw=true) (13 MB download), same steps, same order.

> **Before you start.** This installs two kernel plugins. A wrong line in the plugin list can stop your
> plugins from loading, so step 5 begins with a backup. Everything here can be undone: see
> [Uninstalling](#uninstalling).

## What you need

| | |
|---|---|
| **PS Vita or PS TV on firmware 3.65** | With HENkaku and Ensō. The plugins contain addresses that are only right for 3.65. **Do not install them on another firmware.** Only tried on a PS Vita 1000 (PCH-1000). |
| **VitaShell** | To install the app and copy files on the Vita. |
| **An iPhone with CarPlay** | Any cable is useless here: everything is wireless. |
| **VitaControl** | A separate plugin, by Hydr8gon. Without it the Vita refuses to pair with a phone. [Download `vitacontrol.zip`](https://github.com/Hydr8gon/VitaControl/releases). |
| **An MFi accessory identity** | Two files, `identity.pk8` and `certificate.p7b`. CarPlay refuses any accessory that does not have them. **They are not in this repository, you have to supply your own, and nobody may redistribute them.** Please don't ask for them in the issues. |
| **A computer** | Only to put files on the Vita, over USB or FTP. |

From this project's [Releases page](../../../releases), download:

- `VitaPlay.vpk`, the app (both plugins are inside)
- `config.txt`, its settings

## Step 1. Check the Vita

1. Open **Settings > System > System Information**. The system software must be **3.65** (it can be
   followed by something like 変革, added by HENkaku).
2. Open **Settings > HENkaku Settings** and turn on **Enable Unsafe Homebrew**.
3. In **Settings**, turn **Flight Mode off**. In **Settings > Network > Wi-Fi Settings**, turn **Wi-Fi on**.
4. In **Settings > Devices > Bluetooth Devices**, turn **Bluetooth on**.

## Step 2. Copy the files to the Vita

Open **VitaShell** and press **SELECT**. It starts either USB or FTP: press **START** to choose which one in
VitaShell's settings.

- **USB:** connect the Vita to the computer. Its memory card appears like a USB stick.
- **FTP:** VitaShell shows an address such as `ftp://192.168.1.20:1337`. Open it with an FTP program on a
  computer that is on the same Wi-Fi. The memory card is the `ux0:` folder.

Copy these files. Create the folders that don't exist yet:

| File | Where to put it on the memory card (`ux0:`) |
|---|---|
| `VitaPlay.vpk` | `ux0:` (anywhere, you delete it later) |
| `vitacontrol.skprx` (from the zip) | `ux0:` (anywhere) |
| `config.txt` | `ux0:data/VitaPlay/config.txt` |
| `identity.pk8` | `ux0:data/VitaPlay/offline-mfi/identity.pk8` |
| `certificate.p7b` | `ux0:data/VitaPlay/offline-mfi/certificate.p7b` |

Then open `config.txt` in a text editor and **change the Wi-Fi password** (8 to 63 characters):

```
ap_mode=1
wifi_pass=your-own-password
```

`ap_mode=1` is what makes the Vita create its own network, so you need no router.

## Step 3. Install the app

1. In VitaShell, go to `ux0:`, highlight **`VitaPlay.vpk`** and press **Cross**.
2. Accept the installation. VitaShell warns that the app asks for extended permissions: that is expected,
   accept again.
3. A **VitaPlay** bubble appears on the home screen. **Don't open it yet.**

Already have the original VitaPlay? This one replaces it (same title ID, `VPLY00001`). Your settings stay in
`ux0:data/VitaPlay/`.

## Step 4. Copy the plugins

The app brought two plugins with it. They go next to VitaControl, in the folder for plugins:

1. In VitaShell, go to **`ux0:app/VPLY00001/`**.
2. Mark **`vitaplaybt.skprx`** and **`vitauap.skprx`** with **Square**, press **Triangle**, choose **Copy**.
3. Go to **`ur0:tai/`** (note the **r**: this is the Vita's internal memory), press **Triangle**, choose
   **Paste**.
4. Do the same with **`vitacontrol.skprx`**, from where you put it in step 2 to **`ur0:tai/`**.

| Plugin | What it does |
|---|---|
| `vitacontrol.skprx` | Lets the Vita pair with a phone |
| `vitaplaybt.skprx` | Talks to the iPhone over Bluetooth, and calls it back when the link drops |
| `vitauap.skprx` | Turns the Vita's Wi-Fi into an access point |

## Step 5. Turn the plugins on

The list of plugins is a text file. **If `ux0:tai/config.txt` exists, that is the one the Vita reads.
Otherwise it is `ur0:tai/config.txt`.** Edit the one that applies to you.

1. **Make a backup first:** highlight `config.txt`, press **Triangle**, **Copy**, then paste it in another
   folder, for example `ux0:data/`.
2. Open `config.txt` with **Cross**.
3. Find the line **`*KERNEL`**. Add these three lines below it, after the ones that are already there and
   before the next line that starts with `*`:

   ```
   *KERNEL
   (keep the lines that are already here)
   ur0:tai/vitacontrol.skprx
   ur0:tai/vitaplaybt.skprx
   ur0:tai/vitauap.skprx
   ```

4. Save when you leave the file.

Don't add a second `*KERNEL` line, and don't put these lines under `*main` or `*ALL`.

## Step 6. Restart the Vita

Hold **POWER**, choose **Power Off**, then turn the Vita back on. Sleep mode is not enough.

> **Keep your finger off the L button while it starts.** Holding L starts the Vita without any plugin. If
> you use a microSD adapter, your apps then seem to have vanished. Nothing is lost: turn it off and on again
> without touching L.

## Step 7. First start

Open **VitaPlay**. The left side shows the four steps of a connection. The right side says what is going on
and what you have to do.

![VitaPlay is creating its Wi-Fi network](images/1-creating-wifi.png)

The Vita first creates its network, **VitaPlay-CP**. It usually takes about ten seconds, and up to 70.

![VitaPlay is waiting for the iPhone](images/2-connect-iphone.png)

When **Vita Wi-Fi** has a green tick, it is the iPhone's turn.

## Step 8. Pair the iPhone (only once)

1. On the iPhone, turn **Personal Hotspot off**, and **Wi-Fi** and **Bluetooth on**.
2. Keep VitaPlay open on the Vita.
3. On the iPhone, open **Settings > Bluetooth** and tap **PS Vita**.
4. Accept the pairing request. The Vita confirms the code by itself.
5. If the iPhone asks whether to use CarPlay, accept. If it offers **CarPlay Ultra**, decline it: VitaPlay
   only does regular CarPlay.
6. If it asks for a code, type **3939**.

Keep the iPhone unlocked until the picture appears. The green ticks fill up one after the other:

![CarPlay is starting](images/3-carplay-starting.png)

Then CarPlay takes over the whole screen.

If nothing happens once Bluetooth is connected, open **Settings > General > CarPlay** on the iPhone, tap
**VitaPlay** and choose **CarPlay**.

The iPhone may say that VitaPlay-CP has no Internet connection. That is normal: it keeps using mobile data.

## Step 9. Get the sound

**VitaPlay shows the picture but does not play the sound.** Send it somewhere else, straight from the
iPhone:

1. Pair the iPhone with a Bluetooth speaker, or a Bluetooth receiver plugged into the car stereo.
2. With CarPlay running, start some music.
3. On the iPhone, open **Control Center**, tap the audio output icon on the music tile, and choose the
   speaker.

This was checked with music on a Bluetooth speaker. Siri and navigation voices were not checked separately.

## Every day after that

1. Bluetooth and Wi-Fi on, Personal Hotspot off on the iPhone.
2. Open VitaPlay. **Leave the iPhone alone**: the Vita calls it.

![The Vita is calling the iPhone](images/4-calling-iphone.png)

To quit, press **START + SELECT**. While the Vita's network is on, don't open another app without
restarting the Vita: this can crash it. That comes from the system, which was never meant to work as an
access point.

## Controls

![List of controls](images/7-controls.png)

While CarPlay is running, **SELECT** shows this list, then the details, then the technical log. Before that, it
shows the details and the log. In the details, **Square** changes the Wi-Fi password.

## When something goes wrong

Start by reading the screen: VitaPlay names the step that is stuck and tells you what to do.

![A problem explained by VitaPlay](images/5-problem-explained.png)

| What you see | What to do |
|---|---|
| VitaPlay closes as soon as it opens | Unsafe Homebrew is off (step 1), or `vitaplaybt.skprx` did not load: check the three lines of step 5, then restart. |
| **The Wi-Fi module is not responding** | `vitauap.skprx` did not load. Check step 4 and step 5, then restart without touching L. |
| **The Wi-Fi chip stopped responding** | Turn the Vita off completely, then on. It can happen after starting VitaPlay several times in a row. |
| **The Vita's Wi-Fi seems to be off** | Turn Flight Mode off and Wi-Fi on, then open VitaPlay again. |
| The iPhone finds the Vita, but pairing is refused | VitaControl is not loaded. Check `ur0:tai/vitacontrol.skprx` and its line in step 5. |
| PS Vita is not in the iPhone's list | VitaPlay must be open, and Bluetooth on in the Vita's settings. |
| **One side forgot the pairing** | Delete the pairing on **both** sides, then do step 8 again. |
| **The identification files are missing** | `identity.pk8` and `certificate.p7b` must be in `ux0:data/VitaPlay/offline-mfi/`, with exactly these names. |
| **The iPhone is not joining the Wi-Fi** | Personal Hotspot must be off. Check that `VitaPlay-CP` is in the iPhone's Wi-Fi list. Press **Triangle** in VitaPlay to create it again. |
| My apps disappeared after a restart | You probably held L. Turn the Vita off and on again without touching it. Don't format anything. |
| The plugin list is broken and the Vita misbehaves | Start the Vita while holding **L**: no plugin loads. Put your backup of `config.txt` back, then restart. |

**SELECT** opens the details: what is loaded, and what happened, with the time.

![Details and history](images/6-details.png)

If you open an issue, describe what the screen says and join these files from `ux0:data/VitaPlay/`:
`log.txt`, `softap.log` and `l2capprobe.log`. **They contain your iPhone's Bluetooth address**: replace it
before posting. Never post anything from `offline-mfi/`.

## Updating

Install the new `VitaPlay.vpk` over the old one, then do step 4 again (the plugins in `ur0:tai/` are
separate copies), and restart.

## Uninstalling

1. In `config.txt` (step 5), remove the lines `ur0:tai/vitaplaybt.skprx` and `ur0:tai/vitauap.skprx`. Remove
   `ur0:tai/vitacontrol.skprx` too if you don't use it for controllers.
2. Restart the Vita.
3. Delete those files from `ur0:tai/`.
4. Hold your finger on the VitaPlay bubble, then delete it.
5. Delete `ux0:data/VitaPlay/`. It holds your settings and your identity files.
6. On the iPhone: **Settings > Bluetooth**, tap **(i)** next to PS Vita, **Forget This Device**.
