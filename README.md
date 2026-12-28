# AYANEO Slide: firmware fixes

**English** · [Tiếng Việt](README.VI.md)

Unofficial fixes for the AYANEO Slide (board `AS01`), without touching the BIOS chip.

## Contents

1. [Why this repo exists](#why)
2. [What it fixes](#fixes)
3. [How it works](#how)
4. [Installation](#install)
   - [Before you start](#before)
   - [Step 1: Turn Secure Boot off and set the required BIOS options](#secure-boot-off)
   - [Step 2: Build the loader](#build)
   - [Step 3: Install the loader](#loader)
   - [Step 4: Flash the modded EC](#ec)
   - [Optional: Turn Secure Boot back on](#secure-boot-on)
5. [FAQ](#faq)
6. [Uninstall](#uninstall)
7. [For developers](#dev)

<a id="why"></a>

## 1. Why this repo exists

The AYANEO Slide is good hardware held back by its firmware. The battery is not shown as charging when it is, the fan keeps spinning in sleep, Windows sometimes stops with a blue screen, and Linux may never wake up again.

The newest BIOS is from June 2024 and still has these faults. This repo fixes them.

Made for BIOS `20240606` and EC `0.1B.1`. Tested on one 32 GB machine.

<a id="fixes"></a>

## 2. What it fixes

| # | Problem | Seen on | Fixed by | Status |
|---|---|---|---|---|
| [01](patches/01-ac-status/README.md) | The battery is not shown as charging, although it is | Windows | Loader | Works |
| [02](patches/02-touch-bluescreen/README.md) | Blue screen (`0x133`) while starting Windows | Windows | Loader | Needs more testing |
| [03](patches/03-power-button/README.md) | The power button does not wake the machine | Windows | Loader | Works |
| [04](patches/04-sleep-fan/README.md) | The fan keeps running in sleep | Windows, Linux | Loader + modded EC | Works |
| [05](patches/05-low-battery-fan/README.md) | The fan misbehaves after the battery drops to 15 % or below | Any system | Modded EC | In use, not confirmed |
| [06](patches/06-linux-heartbeat/README.md) | Linux suddenly restarts by itself | Linux | Loader | No restart seen so far |
| [07](patches/07-linux-wake-hang/README.md) | Linux wakes to a black screen | Linux | Loader | Works |
| [08](patches/08-brightness/README.md) | The lowest and highest brightness look almost the same | Windows, Linux | Loader | Tried on our machine |
| [09](patches/09-sleep-lights/README.md) | The lights around the sticks stay on in sleep | Windows | Loader + modded EC | Not tried yet |

> **The fixes apply to every operating system installed on the machine, Windows and Linux alike**, as long as you open it through the loader.

<a id="how"></a>

## 3. How it works

Most of these faults come from two places:

- **ACPI tables**: the description of the hardware that the BIOS hands to the operating system. Some entries are wrong or missing.
- **The EC**: a small chip that runs the fan, the charging and the power button.

Changing the BIOS itself is risky, so we leave it alone and correct its mistakes at every start:

```
Power on → BIOS → Frog's OS Loader → Windows or Linux
                        │
                        └─ corrects the ACPI tables in memory
```

- **The loader** is a small boot menu. You choose a system, it corrects the ACPI tables in memory, then starts that system. Nothing is written to the BIOS.
- **The patches** are in [`patches/`](patches), one folder per problem. If a patch does not match your machine, the loader skips it.
- **The modded EC** is the original EC with a few small edits for the fan. This is the only permanent change.

<a id="install"></a>

## 4. Installation

<a id="before"></a>

### Before you start

- **Save your BitLocker recovery key on another device.** Windows may ask for it later. To show it, run this in Command Prompt as administrator:

  ```bat
  manage-bde -protectors -get C:
  ```

- Back up your important data.
- Prepare an empty USB drive.

You use this at your own risk.

<a id="secure-boot-off"></a>

### Step 1: Turn Secure Boot off and set the required BIOS options

> **You must set an administrator password in the BIOS before it lets you change Secure Boot.** Write it down.

1. Turn the machine on and hold **Esc** or **Del** to enter the BIOS.
2. Open `Security` and set an `Administrator Password`. Leave `User Password` empty.
3. Open `Security` > `Secure Boot` and set `Secure Boot` to `Disabled`.
4. Open `Advanced` > `AMD PBS` and set `S3/Modern Standby Support` to `Modern Standby Enable`, then `Modern Standby Type` to `Modern Standby + S0i2 + S0i3`. Fixes 03, 04 and 09 need Modern Standby.
5. Save and exit.

<a id="build"></a>

### Step 2: Build the loader

Build on macOS or Linux. Install the tools:

```sh
# macOS
brew install acpica lld

# Debian or Ubuntu
sudo apt install acpica-tools clang lld python3 xxd curl unzip
```

Download this repo, open a terminal in its folder, and run:

```sh
sh loader/build.sh
```

Copy **everything inside** `loader/out/usb` to the root of a USB drive formatted as **FAT32 (MBR)**.

**Try it first:** plug the USB drive into the Slide, press **F7** at power-on and choose the drive. The loader runs without being installed.

<a id="loader"></a>

### Step 3: Install the loader

Run **one** installer, from either system. The loader finds the others by itself.

**Windows:** right-click `install_windows.bat` on the USB drive, choose **Run as administrator**, then press Enter. Then turn off Fast Startup in Control Panel > Power Options > Choose what the power buttons do.

**Linux:** install `efibootmgr`, plus `sbctl` or `sbsigntool` if you want Secure Boot back later. Then open a terminal in the USB drive and run:

```sh
sudo sh install_linux.sh
```

When you see `INSTALLED`, remove the USB drive and restart. The loader now opens first. Your old boot entries are still there under **F7**.

To update, build again and run the **same** installer again.

<a id="ec"></a>

### Step 4: Flash the modded EC

> [!CAUTION]
> **If this fails, the machine may never turn on again, and we know of no way to repair it.** You can skip this step: you only lose fixes 04, 05 and 09.

**On Windows, check [DAM](#dam) first.** If it is disabled, tasks can keep running in sleep with the fan off, which heats up the machine and may damage the hardware.

You need:

- Secure Boot off
- the charger plugged in and the battery at 50 % or more
- the original EC, version `0.1B.1`

Then:

1. In the loader, press **Tab** and choose **C. Flash Modded EC**.
2. Read the warning, then type `FLASH`.
3. The machine compares your EC with the original. If it differs, it stops and writes nothing.
4. At `LAST CHANCE`, press **q** to stop, or any other key to write.
5. **Do not touch the power button or the charger** while it is writing. When it succeeds, the machine turns itself off.
6. Wait a few seconds, then hold the power button to turn it on again.

If you see an error instead, take a photo and get help before you do anything else.

After a successful flash, the loader's title says `(Modded EC)`.

<a id="secure-boot-on"></a>

### Optional: Turn Secure Boot back on

Do this after flashing the EC, because the flash tools do not run while Secure Boot is on.

1. Enter the BIOS (in the loader: **Tab**, then **E**).
2. Open `Security` > `Secure Boot`, set `Secure Boot Mode` to `Custom`, then open `Key Management`.
3. Choose `Authorized Signatures (db)` > `Append`.
4. When asked about the factory default, choose **No**.
5. On the **internal drive**, not the USB drive, choose `EFI` > `AS01` > `AS01.cer`, then `Public Key Certificate`.
6. Save and exit, then check that the loader still starts.
7. Enter the BIOS again, set `Secure Boot` to `Enabled`, then save and exit.

If the loader no longer starts, turn Secure Boot off again.

> [!WARNING]
> In `Key Management`, use only `Append`. Never choose `Update`, `Delete`, `Restore Factory Keys` or `Reset To Setup Mode`: they can delete keys that your systems need.

<a id="faq"></a>

## 5. FAQ

<a id="dam"></a>

### Windows: the machine gets hot in sleep, or games keep running

Check **DAM** (Desktop Activity Moderator), the part of Windows that freezes apps during sleep. If it is disabled, apps keep running while the fan is off. Our machine reached 112 °C this way.

Open Command Prompt as administrator:

```bat
sc qc dam
```

If `START_TYPE` says `DISABLED`, run this and restart:

```bat
sc config dam start= system
```

### Windows asks for the BitLocker recovery key

This is normal after changing Secure Boot or adding the loader. Enter the key you saved.

### The loader starts a system by itself

It opens the last system you chose after 5 seconds. Press any key to stop it.

### The fixes seem to have no effect

Make sure the loader appears at power-on. If it does not, press F7, choose `Frog's OS Loader`, then run the installer again.

### `INVALID SIGNATURE, refused by Secure Boot`

In the loader, choose **D. Fix Invalid Signature** and press **Y**, but only for a system you installed yourself. You may have to repeat this after that system is updated.

For `bad shim signature` or `prohibited by secure boot policy` on Linux, sign the kernel or enroll its key with MOK.

### The loader refuses to flash the EC

| Message | What to do |
|---|---|
| `plug in the charger` | Connect the charger |
| `charge the battery to 50 % or more` | Charge first |
| `the fan is not in automatic mode` | Set the fan back to automatic in your fan control app |
| `EC does not answer as version 0.1B.1` | Your EC is a different version and is not supported |
| `another drive has a different \EFI\AS01\ecflash, remove it` | Unplug the USB drive |
| `EC flash tools are not signed on purpose` | Turn Secure Boot off |
| `the EC does not hold the original image` | Your EC is already modified, or is a different build |

`mm: Invalid data width` is normal.

Never boot a USB drive made from the `vendor/ec` folder just to look around: it flashes the EC without asking.

### The blue screen `0x133` came back

Make sure you started Windows through the loader. If you did, please report it with the file from `C:\Windows\Minidump`.

### The battery still drains in Windows sleep

This is normal: sleep is not a full shutdown, so the battery still goes down a little. For long breaks, use Hibernate.

### Linux still wakes to a black screen

Run `grep GP18 /proc/acpi/wakeup`. If it prints nothing, Linux was not started through the loader.

### The gamepad keeps disconnecting on Linux

This is a known problem and is not fixed yet.

### The screen flickers at the lowest brightness

Raise the brightness a little and please report it.

<a id="uninstall"></a>

## 6. Uninstall

1. If you ever used **D. Fix Invalid Signature**, open it again and press **X**.
2. Remove the loader:
   - **Windows:** run `install_windows.bat` as administrator and type `remove`.
   - **Linux:** `sudo sh install_linux.sh remove`

The modded EC can stay. To go back to the original, use **B. Flash Original EC** *before* removing the loader. It carries the same risk as step 4.

<a id="dev"></a>

## 7. For developers

Read [AGENTS.md](AGENTS.md) before you change anything. The full analysis is in [`docs/`](docs).
