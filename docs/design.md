# AirBeige design

AirBeige is AirPlay for beige boxes: a virtual sound output on a modern Mac that plays through a Power Mac running Mac OS 9.

## Summary

- A Core Audio HAL plug-in on the modern Mac adds an output device called "AirBeige". Anything played to it is converted to 16-bit big-endian PCM and sent over UDP to the old Mac.
- A small OS 9 application on the old Mac receives the packets with Open Transport and plays them through the Sound Manager. All audio work happens in the Open Transport notifier and Sound Manager callbacks, so playback carries on while the Finder or a menu holds the CPU.
- The old Mac reports how full its buffer is. The plug-in uses that to run its clock at the old Mac's real rate, so neither side drifts and nothing is resampled.
- Volume and mute on the AirBeige device set the old Mac's system volume.

## Glossary

- **HAL plug-in (AudioServerPlugIn)**: a bundle loaded by `coreaudiod`, the macOS audio server, that adds virtual audio devices. It runs inside `coreaudiod`'s sandbox.
- **Open Transport (OT)**: Mac OS 9's networking stack. A **notifier** is a function OT calls when data arrives, at deferred-task time rather than from the application's event loop.
- **Sound Manager**: Mac OS 9's audio API. A **sound channel** plays queued commands: `bufferCmd` plays a buffer of samples and `callBackCmd` calls back when the buffers queued before it have played.
- **Interrupt and deferred-task time**: code that runs outside the application's event loop. It must not allocate memory or call most Toolbox routines.
- **Jitter buffer**: audio held back on the receiver to absorb uneven packet arrival.
- **Clock drift**: two crystals never tick at exactly the same rate, typically differing by tens of parts per million.
- **Retro68**: a GCC cross-compiler for classic Mac OS. **Universal Interfaces 3.4** are Apple's OS 9 headers and libraries, taken from MPW 3.5 Golden Master.
- **LaunchAPPL / LaunchAPPLServer**: Retro68's tool for sending a freshly built application to a real Mac over TCP and running it there.

## Decisions

| Topic | Decision |
|---|---|
| Old Mac | Power Mac G4 "Silver Doors" (Mirrored Drive Doors), Mac OS 9.2.2, wired gigabit Ethernet |
| Modern Mac | Apple Silicon, the latest macOS, HAL plug-in installed in `/Library/Audio/Plug-Ins/HAL` |
| Use case | Music and video. Target latency 50–80 ms, reported to macOS so video players keep lip sync |
| Volume | The device's volume and mute set the old Mac's **system** volume. No flow back from the old Mac |
| Discovery | Bonjour. The G4 advertises `_airbeige._udp` under its File Sharing name, with TXT `v=1`. The modern Mac uses the receiver on its own when exactly one is on the network |
| Modern Mac sender | A HAL plug-in. An AirPlay receiver relay was tried and ruled out: macOS never lists an AirPlay receiver that resolves to one of its own addresses (see "AirPlay findings") |
| OS 9 toolchain | Retro68 (PowerPC, CFM) with Universal Interfaces 3.4 from MPW 3.5 GM |
| OS 9 testing | The real G4 through LaunchAPPLServer over TCP on the LAN. No emulator: their audio timing comes from the host's clock |
| macOS builds | Option A: the user runs the commands on the Mac and pastes back the output |

## Audio format

44.1 kHz, 16-bit signed, stereo interleaved, big-endian. That is about 1.4 Mbit/s. The modern Mac does the Float32 to 16-bit big-endian conversion, so the G4 only copies bytes into Sound Manager buffers.

Samples are not scaled for volume on the modern Mac. Scaling a 16-bit signal before sending throws away resolution at low volume, so the old Mac's output stage does the scaling.

## Wire protocol

UDP only. TCP would hold up every packet queued behind a lost one, which is worse for live audio than a few milliseconds of silence. Every field is big-endian. The plug-in sends to a fixed port on the G4, and the G4 replies to whatever address and port the audio came from.

One C header, `protocol/airbeige_protocol.h`, defines the packet layouts for both sides. It is the single source of truth for the format.

Common header (8 bytes): magic `'ABge'` (4 bytes), version (1), type (1), reserved (2).

| Type | Direction | Body | When |
|---|---|---|---|
| `AUDIO` | Mac → G4 | sequence (u32), sample time of the first frame (u64), frame count (u16), reserved (u16), then PCM | Every IO cycle |
| `STATE` | Mac → G4 | volume left, volume right (u16 each, Sound Manager scale, `0x0100` = full), mute (u8) | On every change, and once a second while the device exists, so a lost packet heals itself |
| `STATUS` | G4 → Mac | last sequence received (u32), buffer fill in frames (u32), underruns (u32), packets lost (u32) | About every 50 ms while audio flows |

An `AUDIO` packet carries at most 256 frames (1,024 bytes of PCM, 5.8 ms), which fits in one Ethernet frame without fragmenting.

## Clock: the old Mac sets the pace

The G4's sound hardware consumes samples at its own crystal's rate. If the modern Mac produces them at a slightly different rate, the G4's buffer slowly empties or overflows.

The plug-in owns the device's clock: Core Audio asks it for timestamps (`GetZeroTimeStamp`) and asks apps for audio at that rate. The plug-in sets the nominal host-time length of one period from the G4's `STATUS` reports. If the G4's buffer is filling up, it lengthens the period slightly; if it is draining, it shortens it. The correction comes from a small proportional-integral controller on buffer fill, clamped to ±1,000 ppm. macOS then produces audio at the G4's rate, and nothing has to be resampled.

The controller is a pure function, `(fill, target, state) → (ratio, state)`. It lives in shared C code and is unit-tested on the host.

## OS 9 server

- **Network:** an Open Transport UDP endpoint in asynchronous mode with a notifier. On `T_DATA` the notifier calls `OTRcvUData` and copies the PCM into a ring buffer, placed by sample time. The ring is preallocated at start-up with room for about one second.
- **Playback:** one stereo `sampledSynth` sound channel at 44.1 kHz. The callback refills buffers from a queue of three, each 1,024 frames (23 ms). Each `bufferCmd` is followed by a `callBackCmd`. When the callback fires, at interrupt time, it copies the next 1,024 frames from the ring into the buffer that just finished, and queues that buffer with `SndDoCommand(…, true)`.
- **Jitter buffer:** playback starts once the ring holds the target fill (40 ms to begin with). On underrun, it plays silence, counts the underrun, and refills to the target before resuming.
- **Volume:** `STATE` sets the system volume with `SetDefaultOutputVolume`, which is the volume the Sound control panel shows (verified on the G4, 2026-12-02). The level is absolute, 0 to `0x0100` per channel, so the server reads the current level first and maps the Mac's volume onto that scale deliberately.
- **Status:** the callback schedules an Open Transport deferred task to send `STATUS`, because Open Transport calls are restricted at hardware interrupt time.
- **User interface:** one window showing the listening address, buffer fill, underruns and lost packets, plus a Quit menu item. The event loop only redraws that window.
- **Bonjour:** Apple's mDNSResponder-170 core plus its Mac OS 9 platform layer (`mDNSMacOS9.c`, last changed 2007, Apache 2.0), compiled into the app. It runs at Open Transport notifier time like the audio receiver. Building it with Retro68 needs a rename of Open Transport's `uid_t`, `gid_t` and `dev_t` around `OpenTptClient.h`, and empty stubs for four wide-area DNS hooks the 2007 layer never implemented. On quit the server calls `mDNS_StartExit`, runs its event loop until `mDNS_ExitNow` reports every record gone, then calls `mDNS_FinalExit`. The `mDNS_Close` macro does both steps at once, which closes the endpoint before any goodbye is sent and leaves the receiver listed on other Macs until its records expire.

## Choosing the receiver

The plug-in browses for `_airbeige._udp` and resolves each instance to an address and port.

| Receivers found | What happens |
|---|---|
| Exactly one | Use it |
| None | Keep browsing and send nothing; start the moment one appears |
| Several | Open question: refuse to guess and require one to be named, or take the first |
| The chosen one disappears | Stop sending, then apply the same rules again. A G4 that comes back with a new IP address is found again by name |

Instances whose TXT `v` differs from the plug-in's protocol version are ignored.

## macOS plug-in

- **Device:** one AudioServerPlugIn with one device ("AirBeige"), one stereo output stream, 44.1 kHz only, plus a volume control and a mute control. At the IO boundary the stream format is Float32, as Core Audio expects.
- **IO:** in the `WriteMix` operation of `DoIOOperation`, the plug-in clips Float32 samples to 16-bit big-endian and sends `AUDIO` packets with a non-blocking `sendto`, straight from the IO thread. Trade-off: a system call on the real-time thread is not ideal, but the alternative, a ring buffer plus a sender thread, adds latency and code. We revisit only if measurements show overloads.
- **Feedback:** a plug-in thread receives `STATUS` and feeds the clock controller.
- **Latency:** `kAudioDevicePropertyLatency` reports the jitter buffer target plus the G4's output buffering, so players delay video to match.
- **Target address:** found with Bonjour, as described in "Choosing the receiver".
- **Build:** a Makefile using the Xcode command-line tools (`clang`, `codesign`), ad hoc signed.

## Risks and unknowns

1. **Can the plug-in use the network and Bonjour from inside `coreaudiod`'s sandbox?** `AudioServerPlugIn.h` says a plug-in that uses network resources must set the `AudioServerPlugIn_Network` key to true. A 2012 report says sockets were still denied. Bonjour browsing goes through the mDNSResponder daemon, which the sandbox may block separately. **Answered 2026-12-01 on macOS 27.2.1:** with the key set, a plug-in loaded in `com.apple.audio.Core-Audio-Driver-Service.helper` created a UDP socket, sent to `127.0.0.1` (received) and to the Mac's LAN address (`sendto` succeeded), received a datagram on a bound port, and browsed Bonjour, with no sandbox denials. Delivery to another host is not yet observed. If any of this regresses, networking and Bonjour move to a helper process reached through `AudioServerPlugIn_MachServices` (QA1811), and this design is revisited.
2. **Does an ad hoc signed plug-in load on Apple Silicon with the latest macOS?** Yes: an ad hoc signed bundle loaded on macOS 27.2.1 (2026-12-01).
3. **Can the development machine reach the G4?** TCP to the G4 works. UDP from the development machine may not, so the test sender for step 6 runs on the modern Mac unless it does.
4. **What latency does the G4's Sound Manager add?** Its output device buffers below our three buffers by an amount we don't know yet. Measured in step 5.

## Plan

Each step ends in a check that either passes or tells us the design must change.

1. **Sandbox spike (macOS).** A plug-in with no devices and the network key tries, from inside `coreaudiod`: sending UDP to `127.0.0.1` and to the Mac's LAN address, receiving UDP on a bound port, and browsing Bonjour for `_airplay._tcp`. *Check:* `nc -ul` receives the packets, a datagram sent to the bound port is logged, the browse logs the known AirPlay devices, and `log stream` shows no sandbox denials. On any failure, stop and redesign (risk 1). Passed 2026-12-01, except that the LAN copies were not seen by `nc`, which I believe locks onto the first sender; delivery to another host is confirmed in step 6.
2. **Toolchain.** Build Retro68 for PowerPC with Universal Interfaces 3.4. *Check:* `LaunchAPPLServer.bin` is built with Open Transport support. Done 2026-12-01: it imports `OTClientLib` and `OTInetClientLib`.
3. **G4 link.** Install LaunchAPPLServer on the G4 and allow the development machine to reach it. *Check:* `LaunchAPPL -e tcp` runs a hello-world on the G4 and its output comes back to the development machine.
4. **Bonjour spike (G4).** Apple's responder, built with Retro68, advertises `_airbeige._udp` for two minutes, then deregisters. *Check:* `dns-sd -B _airbeige._udp` on the modern Mac lists the G4 under its File Sharing name, then shows it removed. Passed 2026-12-02: the G4 advertised as "Media G4" (its File Sharing name; "Macintosh" when that name is empty), and the Mac logged `Rmv` once the two-phase exit was used; all records were gone 26 ticks after `mDNS_StartExit`.
5. **Sound Manager spike (G4).** Play a generated 1 kHz tone at 44.1 kHz 16-bit stereo through the three-buffer callback chain, and change the volume with `SetDefaultOutputVolume`. *Check:* a clean tone for 60 seconds with zero late callbacks counted, and the volume change shows in the Sound control panel. Passed 2026-12-02: clean to the ear; 2,581 callbacks, intervals 22.78–23.66 ms against a nominal 23.22 ms, no late callbacks, no queueing errors at interrupt time; the panel's slider moved with `SetDefaultOutputVolume`.
6. **UDP receive (G4).** Add the Open Transport receiver and ring buffer. A test sender on the modern Mac streams a sine wave with the real protocol. *Check:* a clean tone for 10 minutes, and `STATUS` shows zero lost packets and zero underruns.
7. **Shared protocol and controller.** `airbeige_protocol.h`, packing and unpacking, and the drift controller, with host unit tests. *Check:* the tests cover byte order on a little-endian host, and they show the controller settling the buffer fill from a simulated ±200 ppm offset within a bounded time without overshooting the ring.
8. **Full plug-in.** Device, volume, mute, conversion, `AUDIO` and `STATE`, with the G4 found by Bonjour. *Check:* music played on the Mac comes out of the G4 with no address configured, and the volume keys change the G4's system volume.
9. **Drift control.** Wire `STATUS` into the controller. *Check:* 2 hours of playback with zero underruns and overruns, with buffer fill logged and staying within ±10 ms of target.
10. **Latency reporting.** *Check:* a lip-sync test video looks in sync, or, if a cable from the G4's line out to the Mac is available, the measured delay matches the reported latency within 10 ms.

## AirPlay findings

An AirPlay receiver on the modern Mac (shairport-sync relaying to the G4) was considered as a simpler sender and tested on 2026-12-01 with Homebrew shairport-sync 5.6.3, a classic-AirPlay-only build.

- macOS's own AirPlay Receiver (`ControlCenter`) holds port 5000, so shairport-sync needs `-p` to pick another port.
- The receiver was advertised (visible to `dns-sd -B _raop._tcp`) and an iPhone played to it.
- The same Mac never listed it in Sound › Output. Copies advertised with another hostname, with `127.0.0.1`, with a fresh device ID, and from another Mac pointing at this Mac's address were all hidden. A classic receiver running on another Mac was listed.

So macOS hides any AirPlay receiver that resolves to one of its own addresses, which rules out AirPlay for the Mac's own audio. An AirPlay relay remains a working option for sending iPhone or other Macs' audio to the G4, as a second sender on the same protocol.

## Spikes

Throwaway experiments that settled the questions above. Their code is not kept.

| Spike | What it proved |
|---|---|
| HAL sandbox | A deviceless AudioServerPlugIn with `AudioServerPlugIn_Network` sends and receives UDP and browses Bonjour (plan step 1) |
| G4 hello | LaunchAPPL round trip; the G4 runs Mac OS 9.2.2, Open Transport 2.8.3, Sound Manager 3.7.1 (plan step 3) |
| G4 Bonjour | mDNSResponder-170 with its OS 9 layer advertises and says goodbye (plan step 4) |
| G4 Sound Manager | Gapless callback-driven playback and system volume control (plan step 5) |

## Out of scope for now

Volume changes flowing back from the G4, low-latency use such as games, several old Macs playing at once, the AirPlay relay for other devices, and any user interface on the modern Mac.
