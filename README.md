# AirBeige

AirPlay for beige boxes: a classic AirPlay receiver that runs on Mac OS 9.

AirBeige turns a PowerPC Mac running Mac OS 9 into an AirPlay speaker. It advertises itself over Bonjour, so it appears in a modern Mac's **Sound › Output** and in an iPhone's AirPlay picker under the classic Mac's File Sharing name. Nothing needs installing on the sending side.

![AirBeige's window on Mac OS 9 while playing: "Media G4", "Playing from 192.0.2.220", the volume at −20 dB, and Details showing the address, packets, timing, playing time, decoding time and the sender's AirPlay version](screenshots/playing-details.png)

More screenshots, of the other windows and dialogs, are in [screenshots/](screenshots/).

## What it does

- Speaks classic AirPlay ("AirPlay 1", the protocol of the 2004 AirPort Express): it answers the sender's RSA challenge, decrypts the AES-encrypted Apple Lossless stream, decodes it and plays it through the Sound Manager at the moment the sender asks for.
- Keeps time with the sender, correcting clock drift one frame at a time, and counts the sound hardware's own output delay (13 ms on the G4 it was measured on; Preferences sets it, and can measure it), so the sound stays in step with video on the sender.
- Follows the sender's volume control by setting the classic Mac's system volume (AirPlay's 0 dB is full volume). When a session ends, it puts the previous system volume back.
- Asks the sender to resend lost packets.

Like every classic AirPlay receiver it plays about 2 seconds behind. Senders delay video to match, but sounds that should be instant, such as alerts, arrive late.

## Status

Working on one machine: a Power Mac G4 (Mirrored Drive Doors) running Mac OS 9.2.2 on wired Ethernet, playing from macOS 27.2.1 and from an iPhone. Other Macs and other versions of Mac OS have not been tried.

The design, the decisions behind it and the measurements are in [docs/design.md](docs/design.md).

## Requirements

**On the classic Mac:**

- A PowerPC Mac with Mac OS 9 (tested on 9.2.2)
- Open Transport with a TCP/IP connection on the same network as the sender
- 4 MB of memory for AirBeige

**To build:**

- CMake 3.20 or later, Python 3, and a C99 and C++ compiler for the host tests
- [Retro68](https://github.com/autc04/Retro68), built for PowerPC with Universal Interfaces 3.4 (from MPW 3.5 Golden Master), for the Mac OS 9 build
- The AirPort Express private key, as a PEM file (see below)

## The AirPort Express key

Classic AirPlay senders only play to receivers that sign their challenge with the AirPort Express's RSA key. The key is not in this repository. To make a PEM file from a [shairport-sync](https://github.com/mikebrady/shairport-sync) source checkout:

```
python3 tools/extract_shairport_key.py <shairport-sync source dir> airport_express.pem
```

AirBeige contains no key: it is given the key at run time and checks it is the AirPort Express one. Building it does not need the key. The tests that sign and decrypt do, passed as `AIRBEIGE_KEY_PEM`; without it they are not built, and CMake says which. `-DAIRBEIGE_EMBED_DEV_KEY=ON` also builds the key into a development AirBeige for testing on the classic Mac through LaunchAPPL; never give such a build to anyone. The key ends up as C in the build directory, so keep builds in `build/`, which git ignores.

## Building and testing

**Host tests** (the portable core: RTSP, SDP, crypto, clock, timeline, volume, ALAC and the rest; and the build's tools for icons, licences and the release):

```
cmake -S . -B build/host -DAIRBEIGE_KEY_PEM=/path/to/airport_express.pem
cmake --build build/host
ctest --test-dir build/host
```

**Mac OS 9 build:**

```
cmake -S . -B build/os9 -DAIRBEIGE_KEY_PEM=/path/to/airport_express.pem -DCMAKE_TOOLCHAIN_FILE=<Retro68 build>/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
cmake --build build/os9
```

The application is `build/os9/src/os9/AirBeige.bin` (MacBinary; StuffIt Expander turns it back into the application), with `AirBeige.dsk`, a disk image, beside it. The release is `AirBeige-1.0.sit.bin` beside them: a StuffIt archive in MacBinary, holding the folder **AirBeige 1.0** with the application and **AirBeige Acknowledgements**, the licences as a SimpleText document (`AirBeige Acknowledgements.bin` is that document on its own). Builds are optimised by default: unoptimised, the RSA signature takes about 470 ms on the G4.

Two cache variables help testing: `AIRBEIGE_LOG_FILE` makes AirBeige always write its log to that file next to the application (empty by default, when the log follows Preferences), and `AIRBEIGE_RUN_SECONDS` quits after that many seconds (default 0: run until Command-Q).

**Tests on the classic Mac** run through Retro68's LaunchAPPL, with LaunchAPPLServer running there and accepting TCP connections. Results come back in a file named `out`, which LaunchAPPL prints. For example:

```
LaunchAPPL -e tcp --tcp-address <classic Mac's address> build/os9/tests/g4/AirBeigeG4Tests.bin
```

| Program | What it checks |
|---|---|
| `AirBeigeG4Tests` | The core's host tests, run on big-endian PowerPC |
| `AirBeigeG4Bench` | Timings of RSA and AES, and the Ethernet hardware address |
| `AirBeigeG4Loopback` | The UDP side of a session against a fake sender on the classic Mac's own address |
| `AirBeigeG4Playback` | The same, played through the Sound Manager (muted) at the deadlines |
| `AirBeigeG4Loss` | Recovery when one packet in 50 is lost |
| `AirBeigeG4Stall` | Playback while the event loop is stalled for 10 seconds |
| `AirBeigeG4Soak` | Two hours of muted playback |
| `AirBeigeG4Latency` | The sound output delay with line out cabled to line in, directly and through the Measure Output Delay dialog; makes short clicks |
| `AirBeigeG4Prefs` | The preferences file: key, settings and the log's alias across relaunches, renames and damage |
| `AirBeigeG4Log` | The log writer: the user's log appended with Mac line ends, test logs emptied |
| `AirBeigeG4Windows` | Draws every window state and dialog on the classic Mac's screen and returns the pixels |

`tools/rtsp_probe.py` replays the OPTIONS and ANNOUNCE of a recorded macOS session against a running AirBeige and prints the replies; `--session` continues through SETUP, RECORD, FLUSH and TEARDOWN, and `--session --volume` also sets the classic Mac's system volume to AirPlay's −20 dB. `tools/snapshots_to_png.py` turns what `AirBeigeG4Windows` returns into PNG files.

## Running

Copy `AirBeige-1.0.sit.bin` to the classic Mac and drop it on StuffIt Expander, which makes the folder **AirBeige 1.0**. Open AirBeige from it. The first time, its window asks for the AirPort Express key: drop the PEM file on it, or click **Choose File…**. AirBeige keeps the key in **AirBeige Preferences** in the System Folder's Preferences folder; to make it ask again, throw that file away. From then on the window shows the receiver's status. On the sender, choose the classic Mac's name as the output. Closing the window leaves AirBeige running (**Window › AirBeige Status** brings it back); quit with Command-Q. **Edit › Preferences…** turns on a log file and chooses where it goes, and sets the sound output delay: type it in milliseconds, or click **Measure…** and follow the steps, with a cable from the sound output port to the sound input port. An amplifier or receiver that processes the sound adds a delay the measurement cannot see; add it by hand.

## Documentation

- [ARCHITECTURE.md](ARCHITECTURE.md): how the code is organised, where to find things, and the rules the code keeps.
- [docs/design.md](docs/design.md): the design, the decisions behind it, the plan and the measurements.
- [CONTRIBUTING.md](CONTRIBUTING.md): reporting problems, proposing changes, licensing and tests.
- [screenshots/](screenshots/): the windows and dialogs, as the classic Mac draws them.

## Licence

AirBeige is free software under the MIT licence: see [LICENSE](LICENSE). Its code is by Claude, and its design, direction and testing by Andrey Subbotin. The code it bundles keeps its own licences, below; all of them are in the **AirBeige Acknowledgements** document that ships beside the application, and inside the application itself.

## Third-party code

| Code | Use | Licence |
|---|---|---|
| [BearSSL](https://bearssl.org/) | RSA, SHA-1 and AES | MIT (`third_party/bearssl/LICENSE.txt`) |
| [Apple Lossless Audio Codec](https://github.com/macosforge/alac) | Decoding the stream; the encoder is used only by tests | Apache 2.0 (`third_party/alac/LICENSE`) |
| [mDNSResponder](https://opensource.apple.com/) 170, with its Mac OS 9 layer | Bonjour | Mostly Apache 2.0 (`third_party/mdnsresponder/LICENSE`); its MD5 code is under the OpenSSL and SSLeay licences (`third_party/notices/mDNSResponder-MD5.txt`) |

shairport-sync 5.6.3 was the reference for the protocol's details; none of its code is included.
