# I-Qbot Wi-Fi bridge

Control a DeAgostini **I-Droid:01 / I-Qbot** (2006) from an iPhone, iPad,
or anything else with a browser.

```
iPhone  --Wi-Fi-->  ESP32-WROOM  --Bluetooth SPP-->  I-Droid:01
(Safari)            (this sketch)   PIN 0000          (unmodified)
```

The robot is not modified in any way: the board pairs with it over
Bluetooth exactly as the original PC remote did. Its sibling project
[**iqbot-control**](https://github.com/ojoojoo/iqbot-control) is an
Android app that talks the same protocol directly, and carries the
fuller write-up of how that protocol works.
<img width="420" alt="The I-Droid:01 with the ESP32 bridge mounted on its chest, LCD reading BT Connected" src="docs/robot-with-esp32.jpg" />

## Why a bridge and not an iPhone app

iOS gives third-party apps no API for Bluetooth Classic **SPP/RFCOMM**.
CoreBluetooth is Bluetooth Low Energy only, and the only sanctioned route
to a Classic serial device is Apple's External Accessory framework, which
requires MFi licensing *and* an Apple authentication coprocessor inside
the accessory. A 2006 part-work robot has neither, and it has no BLE
radio either, because BLE did not exist until Bluetooth 4.0 in 2010.

So no iPhone app can reach this robot, however it is written. A small
board holds the Bluetooth link instead and serves a web page. One
codebase then works on every phone, tablet and laptop in the house, and
there is no App Store, no developer account and no Mac in the way.

## Hardware
<img width="420" alt="Close-up of the ESP32 on its breadboard, wired into the robot's chest connector" src="docs/esp32-wiring-closeup.jpg" />

| Needed | Not usable |
| --- | --- |
| **ESP32-WROOM-32** (sold as "ESP32 DevKit V1", "ESP32 Dev Module", "NodeMCU-32S"), around EUR 5 | ESP32-**S2**, **S3**, **C3**, **C6**, **H2** |

The S-series and C-series parts have Wi-Fi and BLE but **no Bluetooth
Classic radio at all**, so they cannot speak SPP. This is not a software
limit; it is missing silicon. Verified against the core's own sdkconfig:

```
esp32-libs/sdkconfig     CONFIG_BT_CLASSIC_ENABLED=y  CONFIG_BT_SPP_ENABLED=y
esp32s3-libs/sdkconfig   (neither)
```

The sketch will refuse to build for those chips with a message saying so,
rather than failing later in a wall of linker errors.

**Nothing is wired to the robot.** The ESP32 pairs with the robot's
existing Bluetooth module, exactly as the phone does. The robot is not
opened, soldered or modified.

Power for the ESP32, easiest first:

1. A USB power bank, velcroed to the robot with the board.
2. USB from the PC, for bench testing. Bluetooth reaches about 10 m, so
   the board can stay on the desk while the robot roams.
3. The robot's own battery through a buck converter to the 5V pin. The
   tidy permanent option. Measure the pack first.

## Build and flash

Arduino IDE with the **esp32 core 3.x** installed (3.3.12 here).

* Board: **ESP32 Dev Module**
* Partition scheme: **No FS 4MB (2MB APP x2)** (`no_fs`) — two app slots,
  which is what makes over-the-air updates possible, and no filesystem,
  which this project never used: the page lives in PROGMEM and the
  settings in NVS. The default layout is far too small for Bluedroid
  plus the web server. `huge_app` fits and was used at first, but it has
  a single app slot and so cannot do OTA at all.

`no_fs` keeps `nvs` at offset `0x9000` size `0x5000`, exactly where
`huge_app` puts it, so switching between the two preserves the saved
Wi-Fi, DNS and robot settings.

From the IDE, open `IqbotBridge/IqbotBridge.ino` and upload. Or:

```
build.bat             compile only
flash.bat COM20       compile and upload over USB
ota.ps1               compile and upload over Wi-Fi   <- use this
```

Current size: 87% of a 2 MB app slot, 20% of dynamic memory.

**Use `ota.ps1`.** The board lives bolted inside a robot; USB is not a
reasonable way to reach it. `ota.ps1` builds, POSTs the binary to
`/api/ota`, waits for the reboot, and confirms the new version is
running by reading `fw` back from `/api/state`. Bump `FW_VERSION` in the
sketch each time so that check means something.

```
ota.ps1                          build, then flash iqbot.domain.local
ota.ps1 -Target 10.0.0.50     by address
ota.ps1 -SkipBuild               push whatever was built last
```

USB is still needed for exactly one thing: changing the partition table,
because the running firmware has to have a second app slot to receive an
update into. If you ever switch partition scheme, that flash goes over
the cable. **Disconnect the robot-side power before plugging USB in** —
on these DevKits the USB 5 V and the 5V pin are the same net, so the
buck converter and the PC would be fighting each other.

The OTA endpoint is **not authenticated**. Anyone who can reach the
board on the LAN can replace its firmware. That is a fair trade on a
home network behind a firewall and a bad one anywhere else.

## First run

1. The board comes up as its own access point: **IQbot-Bridge**,
   password **idroid01**. That default is published here, so change
   `AP_PASS` in `IqbotBridge.ino` before you trust it — anyone within
   Wi-Fi range of the robot has read this page too.
2. Join it from the phone and open <http://192.168.4.1>.
3. Tap the status pill, top right. Under **Wi-Fi**, press *Scan for
   networks* and pick yours, then type the password.
4. Optionally set a **fixed address** and the **DNS** fields. On a
   network whose DHCP server cannot register DNS records — many routers
   and firewalls run a minimal one that cannot — a fixed address plus one
   static A record is the sturdiest way to be found by name. The board also sends an RFC 2136 dynamic
   update to the DNS server on every boot, which works if the zone
   accepts nonsecure updates.
5. Save. It reboots, joins your network, **and the access point shuts
   down** (see "One radio, two jobs" below for why). It is then at
   `http://<hostname>.<zone>`, with the IP on the serial console at
   115200 baud.
6. Tap the pill again, **Scan for the robot**, pick it, **Connect**.
7. On iOS, Share -> *Add to Home Screen* gives it an icon and runs it
   full-screen with no browser chrome.

The robot must be awake for the scan to find it, and the first command
after a boot answers "waking the Bluetooth radio - try again in a
moment". That is deliberate; the retry works.

An example configuration, with placeholder values:

```
network   YourNetwork          address   10.0.0.50/24 static
gateway   10.0.0.1             DNS       10.0.0.10
name      iqbot.domain.local   robot     00:11:22:33:44:55
```

## What it does

Four tabs, matching the functions of the Android app and the original
desktop remote:

* **Drive** — everything that moves. Hold-to-move pad, slow/fast, soft curves, spins of 45 to 180 degrees, head tilt and pan, both arms, hip, eye and ear LEDs, nav lights, tool power. Driving and posing are one page on purpose: the two are used together, and switching tabs mid-manoeuvre meant letting go of the wheels.
* **Voice** — all 140 phrases with a filter box, 16 sounds, the two recorded-message slots, chest display text
* **Sensors** — the three sonars, both batteries, temperature, and the sonar-power / obstacle-avoidance bits of base register 2/5
* **Files** — the robot's ten program slots: run, stop, compile, list, read into an editor, back up into the phone's storage, download as a file, upload with an explicit overwrite tick

Plus a register explorer, so anything discovered later can be tried
without a firmware change.

## Behaviour worth knowing

**The RJ12 socket is a real RS-232 port, and it is dead.** Recorded here
because it looks like an obvious shortcut and it is not, and because
nothing published says so.

There is an RJ12 jack on the back of the robot, driven by a **Sipex
SP3223E** RS-232 transceiver, date code 0637, original to the board. The
conductors map to the chip like this:

| RJ12 pin | Chip pin | Signal | Logic-side pin |
| --- | --- | --- | --- |
| 2 | 18 | GND | — |
| 3 | 8 `T2OUT` | CTS, robot to host | 12 `T2IN` |
| 5 | 16 `R1IN` | RTS, host to robot | 15 `R1OUT` |
| 6 | 17 `T1OUT` | data, robot to host | 13 `T1IN` |

Note the split: channel 1 carries data-out and RTS-in, channel 2 carries
CTS-out and data-in, so the robot's incoming data arrives at `R2IN` (9)
and reaches the processor at `R2OUT` (10), not at `R1OUT`.

Measured, with the robot powered and running normally:

* `T1OUT` at the connector: 0.15 to 0.2 V, drifting. An idle RS-232 line
  sits at -5 to -12 V, so nothing is driving it.
* `T1IN`, the logic-side transmit, upstream of a driver that can be shut
  down: flat at 0 V with 109 mV of noise. A UART idles *high*. This one
  does not idle high; it is simply low.
* A falling-edge trigger at 1.49 V, armed across a full power cycle,
  never fired. There is no boot banner and no traffic of any kind.

So the hardware for a serial port is fitted and nothing drives it. The
robot runs Linux 2.4.26 on an ARM920T i.MX1, and `/proc/tty/driver/ttyMX`
names the three UARTs by their traffic:

```
0: irq:29  tx:20199  rx:0        the kernel console, transmit only
1: irq:23  tx:3957   rx:8024     the Bluetooth module - our own link
2: irq:23  tx:0      rx:0        never used
```

ttyMX2 is the obvious candidate for the RJ12. Chasing it to the end:

* There is **no device node** for it. `/dev` holds no `ttyMX*` entry at
  all, and `/dev` lives on the read-only cramfs root, so one cannot be
  added there.
* A node can be made anyway. `/tmp` is tmpfs, programs run as root, and
  `mknod("/tmp/mx2", S_IFCHR|0600, (4<<8)|66)` succeeds - major 4, minor
  66, per the driver table.
* Opening it succeeds. `tcsetattr` then fails, **every write is refused,
  and the port's counters never leave zero.**

The conclusion is that the third UART is registered by the driver but
not actually clocked or pin-muxed on this board. Tapping the
transceiver's logic side would have been attractive - 3.3 V, no level
shifter, and dropping Bluetooth entirely would free the ~100 kB of heap
Bluedroid occupies while leaving the robot's own Bluetooth free for
another client. None of it is reachable. `examples/ttymx2-probe.c` is
the program that settled it.

**The camera, without touching the video stream.** The robot's own
`take_picture()` writes a 640x480 JPEG into `pictures/` on its
filesystem, and the file-transfer capability can read it back out. That
makes vision reachable without ever implementing the video chunks the
Android app uses — write `1` to Brain register 3 to fire the shutter,
read register 5 for the index, then fetch `pictures/pictNNNN.jpg`.

**The camera holds exactly 50 pictures, and the listing lies about it.**
Brain register 5 returns 254 when the store is full, and the store is full
at 50 files - `pict0001.jpg` through `pict0050.jpg`. Three things about
this cost an evening to work out:

* `/api/dir` **truncates at 30 entries**, so for a long time the robot
  appeared to hold 30 pictures when it held 50. Count files with a user
  program (`examples/picstat.c`), not with the directory listing.
* **Truncating a picture to zero bytes does not free its slot.** The cap
  counts directory entries, not bytes. Disk space is never the constraint:
  the partition is 9216 KB with over 6 MB free while the camera refuses.
* The 254 is **latched**, not recomputed when you read it. After freeing
  slots the register still reads 254; it only corrects itself on the next
  successful shot, which then lands in the lowest free slot.

The file-transfer capability has no delete, but a user program runs as
root and can call `unlink`. Two programs do this, and both are bounded by
an explicit list or range rather than by scanning the directory:

* `examples/picfree.c` — a hard-coded whitelist of indices, for a one-off
  clear-out of pictures already archived off the robot.
* `examples/picpurge.c` — clears slots 1 to 30 only, the scratch range an
  automated session writes to. Compile it into a program slot once and it
  can then be triggered with a single call:
  `/api/cmd?a=prog&act=run&slot=8`. That is how a long unattended run
  keeps the camera from filling: shoot, read, purge when full, carry on.

Keep the ranges honest. Anything above slot 30 here is the owner's own
photography, and neither program will touch it.

**The base module can wedge, and it lies about it.** Observed after a long
session: the base acknowledges every register write and actuates nothing.
What makes this hard to diagnose is which things fail together — the
wheels, the hip and the **sonar** all stop at once, because all three are
the base module, while the head and the arms are different modules and
carry on working. The robot looks alive, every command returns `ok`, and
the sonar reads a flat `0 0 0` that a guard will read as "the way is
clear" while the camera can plainly see furniture a foot away.

The tell is the hip register, base 2/9:

| | wedged | healthy |
| --- | --- | --- |
| hip register 2/9 | `128` | `24` |
| sonar l/c/r | `0 0 0` regardless of what is there | varies |
| commands | all return `ok` | all return `ok` |

Nothing sent over the link clears it — not stopping programs, not
rewriting base register 5, not standing the hip up. Only a power cycle.
`motortest.py` walks each motor group in turn, which is the fastest way
to see that head and arms move and the base does not; `robotstate.py`
dumps the registers behind it.

Two things were in the way, both now dealt with:

* `/api/get` wraps a file in JSON and cannot carry binary — a JPEG comes
  back as a parse error. `/api/raw` streams the bytes out instead,
  chunk by chunk as they arrive from the robot, buffering none of them.
  That matters on a board with ~28 kB of free heap and files of 25-33 kB.
* Nothing in the UI ever listed anything but `programs/`. The Files tab
  now has a camera roll.

**Expect about twelve seconds a picture, and design around it.** The
link carries one transfer at a time at roughly 2 kB/s. The camera roll
was first built as a grid of thumbnails and that was a mistake: thirty
images queued behind one Bluetooth link had loaded *none* of themselves
after thirty seconds, and left enough browser connections parked against
the single-threaded server to take the board down. It now lists the
files and fetches one only when asked.

A read-back caveat: register 5 answers 254 for *too many pictures* once
the store is full, and the file protocol has no delete at all — only
open, close, read, write and list. `/api/clear` therefore truncates a
file to zero bytes and leaves the directory entry behind. That does
**not** satisfy the robot's counter, which counts entries and not bytes;
the measurements are below. Deleting really does need `unlink`, and the
only thing here that can call it is a user program running as root.

**Letting a local model drive it** is a separate project:
[**iqbot-llm**](https://github.com/ojoojoo/iqbot-llm). It runs a model in
Ollama against the HTTP API described here — nine tools, one call per
round, vision through the camera — and needs nothing from this repository
but a reachable bridge. Deciding what the robot should do and getting the
bytes to the robot are different problems, so they are versioned apart.

One thing belongs here rather than there, because it is a property of the
bridge: **reflexes stay out of the model's hands.** The driver reads the
sonar itself and refuses a bad move before any motor turns, and the
deadman in this firmware is the backstop underneath that. A robot whose
only protection is a language model's good judgement will eventually
drive down the stairs.

**Running the robot's own programs.** The robot stores ten C-like
programs and can compile and run them itself. Two Brain registers drive
it, and they are the ones the PC editor's Start button and the robot's
own `User Program → Start Px` menu entry both end up writing:

| module/register | access | meaning |
| --- | --- | --- |
| 0/4 `BR_UP_INDEX` | R/W | which slot is selected, 1 to 10 |
| 0/2 `BR_USER_PROGRAM` | W | 0 stop, 1 start, 2 compile |

The Brain module is the one part of the robot that never appears on the
I2C bus between modules — it is reachable only through the Bluetooth
link's internal capability. That happens to be the path this bridge
already uses for every register, so module 0 needed no special handling.

Three things worth knowing, all learned the hard way:

* **Register 2 is write-only.** Nothing can be read back to say whether
  a program is running, or which one. The page reports what it sent and
  no more, and *Stop* stops whatever is going.
* **A compile keeps the Brain busy for about a minute**, and while it is
  busy every write to register 2 is refused. The first attempt to start
  a freshly compiled program will usually fail; the page now says so in
  those words rather than printing `refused write 0/2`.
* **Source alone will not run.** The compiler leaves the built program
  beside the source under the same name without the `.c`, and that is
  what the slot list looks for: a slot showing *not compiled* offers a
  Compile button in place of Run.

`examples/bridge-test.c` is a deliberately motionless program — display
and eye LEDs only — for checking that the Run path works without sending
the robot anywhere.

**Buttons, not sliders, and the protocol is the reason.** Three of the
body controls started life as sliders and all three were wrong:

* The **head** takes an absolute position, but on a register picked by the
  direction of travel — tilt up and tilt down are two different registers,
  as are pan left and pan right. A single slider can only ever write one of
  each pair, so dragging it back the other way wrote a smaller number to the
  *up* register rather than tilting down. It is now a step button per
  direction, the way the Android app and the original PC remote do it, with
  the position tracked in the page. Nothing reports the real position back,
  so that tally is dead reckoning; *Centre head* resets both ends of it.
* The **arms** are not positional at all. Those registers carry motion —
  2 up, 4 down, 0 stop, and nothing else does anything. A 0–255 slider was
  meaningless. They are hold-to-move buttons now, repeating every 400 ms
  while held and writing 0 on release.
* The **hip** likewise answers to 4 (stand) and 8 (sit), so it is two
  buttons.

The release path has to know which button was held: an arm stops by writing
0 to its own register, the wheels stop via the base stop command. Sending
the wrong one leaves the other running.

**One connection at a time, and a switch for how to handle that.** The
robot accepts a single Bluetooth connection, so whoever holds it locks
everyone else out. The *Keep the link open* tick on the connection panel
chooses between two behaviours:

| | off (default) | on |
| --- | --- | --- |
| link | opened on demand, released after 5 min idle | held permanently |
| first command after a quiet spell | ~3 s reconnect | ~300 ms |
| Android app / PC remote | can have the robot | locked out |

Off is the sociable setting; on is the responsive one. The reconnect is
genuinely only a few seconds, but it lands on the *first* command after
a pause, which is exactly when it is most annoying — and note that
having the page open does **not** keep the link alive, because the
four-second `/api/state` poll deliberately does not count as activity.
If the bridge is the only thing that ever talks to the robot, turn the
switch on and forget about it.

`/api/state` reports `releases` and `drops` separately, so "it keeps
disconnecting" can be told apart from "it keeps letting go on purpose"
without guessing.

**Dead-man stop.** If the wheels are turning and the page goes quiet for
1.5 seconds — tab closed, phone locked, Wi-Fi dropped — the bridge stops
the wheels itself rather than letting the robot drive on.

**Overwrite is explicit.** Uploading to an occupied program slot is
refused and reported back unless *Overwrite* is ticked. There is no
delete in the robot's protocol at all; "clear" truncates to zero bytes.

**Obstacle avoidance fights your programs.** The robot's own avoidance
behaviour lives in bit 0 of base register 2/5 and will contest the wheels
with a running program. Leave it off on the Sensors tab while running
your own code.

## One radio, two jobs

The ESP32 has a single 2.4 GHz RF module shared by Wi-Fi and Bluetooth.
Espressif's coexistence table rates the combinations, and two rows of it
shaped this firmware:

| Wi-Fi state | with Bluetooth BR/EDR |
| --- | --- |
| STA connected | **Y** — supported, stable |
| SoftAP with a client connected | **C1** — supported, *unstable* |

Both of those were learned the hard way here:

* An early build kept the access point up permanently so a wrong Wi-Fi
  password could never lock anyone out. The first time Bluedroid started
  while the AP had a client, the whole network stack went down and the
  board became unreachable on every address. **The AP now runs only
  while there is no station connection**, and returns by itself if a
  join fails.
* An early build also called `robot.begin()` in `setup()`. That gave
  Bluetooth Classic the radio from boot, and a Wi-Fi scan then returns
  an **empty list rather than an error** — which looks exactly like "no
  networks in range" and is miserable to diagnose. Bluetooth is now
  started lazily, and `/api/wifiscan` calls `Robot::suspendRadio()` to
  hand the radio back for the duration of a scan.
* Starting Bluedroid is violent enough to drop the TCP connection that
  asked for it. So `requireLink()` never starts the radio itself: it
  raises a flag, answers "waking the Bluetooth radio - try again in a
  moment", and `loop()` does the work with no request in flight. The
  retry a few seconds later finds it ready. It also holds a five-second
  floor between attempts, after a stuck socket once drove it into a
  connect storm that logged ~1,400 lines a second.

Free heap is about 130 kB with Bluetooth down and 29 kB with it up, which
is why the file-read path checks the heap before buffering anything.

## What this build learned about the protocol

**A multi-byte read returns consecutive registers**, not several bytes of
one register. Reading three wide at 2/7 comes back as 2/7, 2/8, 2/9 —
found by seeing the hip position from 2/9 fall out of the end of an
ultrasound read. So `INTERNAL_READ3` at 2/6 fetches all three sonars in
one round trip instead of three, which is what `Robot::sonar()` now does.
This is not in `PROTOCOL.md` in the `iqbot-app` project and should be.

**The ultrasound registers latch, and read zero in between.** This one
was diagnosed wrongly first, and the wrong version is worth recording
because the trap is easy to fall into.

Registers 2/6, 2/7 and 2/8 returned `0 / 0 / 0` on every read, through
every variation tried: all four values of base register 2/5, with and
without `CAP_BUS` granted (the robot does grant it, caps 0x49 → 0x4B),
with a write-to-trigger poke first, and reading one, two and three bytes
wide. Neighbouring registers in the same module returned real data
throughout (2/9 hip = 24, 2/13 = 103, 2/15 = 153, 2/16 = 255), so the
read path was clearly sound. The conclusion drawn — that the sonar
simply did not report through registers in any client — was wrong.

What was actually happening: **the room was empty**. Zero is the sensor
saying "nothing within range", not "no reading". The moment a bin was
put 23 cm in front of the robot, the centre channel started reporting
`23` — on roughly one read in three, zero on the others, because the
register holds a figure only briefly after each ping.

So `Robot::sonar()` samples six times at 40 ms and keeps the most recent
non-zero per channel. Zero after all six genuinely means clear.

The UI had a matching bug: its bars show proximity, so a near object
fills the bar — and zero, meaning *clear*, was rendering as *completely
blocked*. Zero now shows as "clear" with an empty bar.

## Caveats, honestly

* **Pairing worked first time on real hardware** (ESP32-D0WD-V3 against
  an original I-Droid:01), but it is still the most fragile step. The robot
  is a Bluetooth 1.x device using legacy PIN pairing, and the Arduino
  core's SPP is built with Secure Simple Pairing support, which is known
  to upset old peers. The firmware calls `disableSSP()` and
  `setPin("0000", 4)`, then tries three ways in turn: SDP-discovered
  channel with authentication, channel 1 with authentication, channel 1
  with no security. If none works, the serial console says which were
  tried. The robot shows up in a scan as **(unnamed)** — old devices
  often return no friendly name in an inquiry response.
* **Video is not implemented.** The capability is requested so the robot
  sees an identical client to the Android app, but no frames are asked
  for: a `VIDEO_BLOCK` whose length was never negotiated would
  desynchronise the stream permanently.
* **`BluetoothSerial` is deprecated** and will be dropped in esp32 core
  4.0. Stay on 3.x, or the SPP work moves to ESP-IDF directly.
* **Register value 206 is ambiguous.** Phrases occupy register 3/1 values
  66..206 and sounds start at 206, so one of the two bases is off by one
  in this reconstruction. It never bites, because sound index 0 is the
  "Select a Sound" placeholder and is never sent.

## Files

```
IqbotBridge/IqbotBridge.ino   Wi-Fi, stored config, HTTP API
IqbotBridge/robot.h/.cpp      the wire protocol and the link
IqbotBridge/page.h            GENERATED - do not edit
ui.html                       the control page; edit this
make_page.py                  bakes ui.html + the phrase banks into page.h
build.bat / flash.bat         compile, and compile-and-upload
```

The phrase and sound names are lifted out of the Android app's
`Phrases.java` by `make_page.py` rather than retyped, so the two clients
cannot drift apart on the numbering. After editing `ui.html`:

```
python make_page.py
build.bat
```

## Protocol

Unchanged from the Android app, deliberately, so the two clients stay
interchangeable. [`PROTOCOL.md`](https://github.com/ojoojoo/iqbot-control/blob/main/PROTOCOL.md)
in the iqbot-control project is the
reference: chunk ids, `regaddr = ((module & 7) << 5) | (reg & 31)`, the
capability handshake, the file-transfer chunks, and the fact that the
stream carries no length prefix, sync byte or checksum — so a single lost
byte is unrecoverable and the only cure is to reconnect.

## Licence

MIT. See [`LICENSE`](LICENSE).

The DeAgostini manuals, the C-like library reference and the module
datasheets that this work was derived from are not mine to redistribute
and are deliberately absent from this repository. Everything here was
written from scratch against a robot on the desk.
