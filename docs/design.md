# AirBeige design

AirBeige is AirPlay for beige boxes: a classic AirPlay receiver that runs on a Power Mac under Mac OS 9, so a modern Mac, iPhone or iPad can play to it with nothing installed on the sending side.

## Summary

- The classic Mac runs a small application that advertises itself over Bonjour as an AirPlay speaker. It shows up in a modern Mac's Sound › Output and in any iPhone's AirPlay picker, under the classic Mac's File Sharing name.
- When a sender picks it, the application speaks classic AirPlay ("AirPlay 1", the protocol of the 2004 AirPort Express): it proves itself with an RSA signature, decrypts the AES-encrypted Apple Lossless stream, decodes it and plays it through the Sound Manager at the time the sender asks for.
- Volume set on the sender changes the classic Mac's system volume.
- The cost is latency. Classic AirPlay buffers about 2 seconds, which senders compensate for when playing video. Sounds that should be instant, such as alerts, arrive late.

## Glossary

- **Classic AirPlay (RAOP):** the original AirPlay audio protocol. A sender controls the session over RTSP (a text protocol over TCP) and streams audio as RTP packets over UDP. It has no official specification; shairport-sync's source is the reference used here.
- **shairport-sync:** a widely used open-source AirPlay receiver. Its version 5.6.3 is the reference implementation for this design.
- **Apple-Challenge:** a random value the sender sends; the receiver must sign it with the AirPort Express private key to be accepted.
- **AirPort Express key:** the RSA-2048 private key from Apple's AirPort Express firmware. It has been public for over a decade and every open-source classic AirPlay receiver contains it, but it is Apple's key.
- **ALAC:** Apple Lossless, the audio codec classic AirPlay uses.
- **RTP timestamp:** a frame counter on each audio packet (44,100 per second), used to schedule playback.
- **Sync and timing packets:** the sender's clock information. The receiver must ask for the sender's time and then use sync packets to know when each RTP timestamp should be heard.
- **Open Transport (OT):** Mac OS 9's networking stack. A **notifier** is a function OT calls when data arrives, outside the application's event loop.
- **Sound Manager:** Mac OS 9's audio API. Buffers are queued on a channel and a callback fires as each is consumed.
- **Interrupt and deferred-task time:** code that runs outside the event loop. It must not allocate memory or call most Toolbox routines, and should avoid floating point.
- **Retro68:** a GCC cross-compiler for classic Mac OS. **Universal Interfaces 3.4** are Apple's OS 9 headers and libraries, taken from MPW 3.5 Golden Master.
- **LaunchAPPL / LaunchAPPLServer:** Retro68's tool for sending a freshly built application to a real Mac over TCP and running it there. Applications report back through a file named `out`.

## Decisions

| Topic | Decision |
|---|---|
| Classic Mac | Power Mac G4 "Silver Doors" (Mirrored Drive Doors), Mac OS 9.2.2, Open Transport 2.8.3, Sound Manager 3.7.1, 1 GB RAM, wired Ethernet |
| Route | A classic AirPlay receiver on the G4, chosen 2026-12-02 over a HAL plug-in on the modern Mac (see "Alternatives considered") |
| Senders | Any classic AirPlay sender. Verified with macOS 27.2.1 (`AirPlay/1005.13.5`) and an iPhone (`AirPlay/1005`) |
| Use case | Music and video at classic AirPlay's ~2 s latency |
| Volume | The sender's volume sets the G4's system volume, the one the Sound control panel shows. AirPlay's 0 dB is full volume (`0x0100`). The G4's own volume is put back when the session ends (added 2026-12-02) |
| AirPort Express key | Not in the repository or the application: the user gives it at run time, and it is kept in AirBeige Preferences. Tests and development builds take a PEM file (`AIRBEIGE_KEY_PEM`), compiled as text in the build directory; a helper script extracts it from a shairport-sync checkout |
| Discovery | Bonjour `_raop._tcp`, named after the G4's File Sharing computer name ("Macintosh" when it is empty) |
| OS 9 toolchain | Retro68 (PowerPC, CFM) with Universal Interfaces 3.4 |
| Testing | Portable code with host unit tests; OS 9 code on the real G4 through LaunchAPPLServer |

## How a session goes

Observed with macOS 27.2.1 against shairport-sync, and read from shairport-sync's source.

1. **Discovery.** The G4 advertises `XXXXXXXXXXXX@Media G4._raop._tcp` on port 5000 with an IPv4 address only. The 12 hex digits are a stable 6-byte device ID. The TXT record must offer encryption and ALAC (`et=0,1`, `cn=0,1`): macOS refuses to stream to a receiver that offers less.
2. **OPTIONS.** Sent when the device is picked, and again with an `Apple-Challenge` when playback starts. The G4 answers with `Apple-Response`: an RSA signature over the challenge, the G4's IPv4 address and the 6-byte device ID, zero-padded to 32 bytes.
3. **ANNOUNCE.** An SDP body naming ALAC (352 frames per packet, 16-bit, stereo, 44.1 kHz), the AES key encrypted with RSA-OAEP (`rsaaeskey`), the AES IV, and the allowed latency range (0.25 s to 2 s).
4. **SETUP.** The sender gives its control and timing ports. The G4 returns its three UDP ports (audio, control, timing), which it binds once at start-up.
5. **RECORD.** Playback begins. The G4 starts asking the sender for its time on the timing port.
6. **Streaming.** Audio packets arrive about every 8 ms. Sync packets on the control port tie RTP timestamps to the sender's clock. `SET_PARAMETER` carries volume. `FLUSH` follows pause and seek.
7. **TEARDOWN.** The sender ends the session.

## Architecture on the G4

One application. Code is split into a portable core, written in plain C with no Mac OS calls and unit-tested on the build host, and an OS 9 layer around it.

### Execution contexts

| Context | Work done there | Why there |
|---|---|---|
| Open Transport notifiers (UDP) | Audio packets, and audio resent on the control port: AES-decrypt and ALAC-decode into the playback ring at their RTP timestamp, and note each sequence number for the resend tracking. Sync packets and timing replies: queue them, each with the time it arrived | Keeps audio flowing while the event loop is stalled, for example while a menu is held. All buffers are preallocated |
| Sound Manager callback | Copy the next buffer's worth of PCM from the ring, at the time the last published schedule gives, adjusting by one frame when drift exceeds the tolerance, and queue it | Driven by the audio hardware; the spike measured ±0.45 ms jitter |
| Event loop (task time) | Apply the queued sync packets to the timeline and timing replies to the clock model, and publish the schedule the callback reads (double-buffered); send timing requests (four at 0.3 s intervals, then every 3 s) and resend requests for missing packets; RTSP: parse requests, RSA operations, replies; Bonjour; the window, menus and dialogs | Queued packets keep their arrival time, so applying them later loses no precision. RSA needs a few kilobytes of stack and may take a while on the G4; RTSP is not time-critical |

Known consequence: while the event loop is stalled, RTSP replies wait, no timing or resend requests go out, and the clock model and timeline stop updating. Audio keeps playing from the last published schedule, and the queued sync packets are applied when the stall ends; a `FLUSH` or volume change takes effect only then. This is acceptable for a first version and is tested explicitly (plan step 9).

### Playback scheduling

The clock model maps the G4's `Microseconds()` time to the sender's NTP time. Following shairport-sync, it keeps recent timing samples, each with a dispersion (its round trip less the sender's processing time), trusts older ones less over time, and anchors the estimate on the sample with the lowest dispersion; once there is enough history, a least-squares fit adds the drift between the two clocks. A sync packet then gives, for any RTP timestamp, the sender time at which it must be heard. The Sound Manager callback knows when the buffer it queues will start playing: now, plus the audio still queued ahead of it, plus the output delay: what the Sound Manager and the hardware add, set in Preferences in whole milliseconds and 13 ms unless changed, from the measurement in plan step 6. A new value takes effect at once, also mid-song, by re-anchoring playback as after a `FLUSH`.

- Before the first deadline the G4 plays silence.
- Late packets are skipped.
- When the gap between when a frame will be heard and its deadline stays beyond ±2 ms, one frame per 1,024-frame Sound Manager buffer is dropped or repeated (shairport-sync does it per packet). No resampling.

### Volume

AirPlay sends volume in decibels: 0 (loudest) down to −30, and −144 for mute. The G4's system volume is absolute, 0 to `0x0100` per channel. The mapping treats that scale as linear in amplitude: level = 256 × 10^(dB/20), rounded, at least 1 unless muted, so 0 dB is `0x0100` and −30 dB is `0x0008`. −144 sets level 0. Whether the scale really is linear is checked by ear in plan step 6.

This G4 normally sits at `0x0006` because it drives an amplifier, which is just below AirPlay's −30 dB. Most of the sender's slider is therefore louder than the usual listening level; this was accepted when the mapping was chosen.

Before AirBeige first changes the system volume it saves the current setting, and puts it back when the connection that changed it ends: TEARDOWN, the sender disconnecting, or AirBeige quitting. If another session is playing then, that session takes over the restoring. A change made on the G4 itself during a session is undone by the restore.

AirBeige also remembers the last AirPlay volume any sender set while it runs, and applies it again when a session starts, as shairport-sync does: senders assume the receiver keeps their volume, and iOS ends the session on pause and starts a new one on resume without sending it again. Before any sender has set a volume, the G4's level is left alone. Verified with macOS 27.2.1 on 2026-12-02: across three sessions (two ended by the Mac, one by quitting AirBeige mid-song, including a change to full volume) the saved level came back each time.

### Memory

Everything is allocated at task time: at start-up, the playback ring (4 seconds of stereo 16-bit PCM, about 700 KB), the RTSP buffers and the Sound Manager buffers; when a session starts streaming, the ALAC decoder's state. Measuring the output delay records into temporary memory, outside the partition. The application's partition is sized accordingly.

## Interface

AirBeige is an ordinary Mac OS 9 application in the Platinum look: one window, menus, an About box and Preferences. Its design was settled with the owner on 2026-12-02 and 2026-12-03, and checked against the checklist in Apple's *Macintosh Human Interface Guidelines* (Appendix C).

- **The key.** AirBeige contains no key. The first time it opens, its window asks for the AirPort Express key: a file dropped on its drop well, or picked with Choose File…. A file is refused, with the reason in a stop alert, unless it holds an RSA key whose modulus has the AirPort Express key's SHA-1 fingerprint and whose private parts survive a sign-and-verify round trip. The key is kept in DER form in **AirBeige Preferences** (System Folder › Preferences, resources `AKey`, `ABpf` and `alis`); throwing that file away makes AirBeige ask again. Tests and development builds may compile the developer's key in (`AIRBEIGE_EMBED_DEV_KEY`); releases never do.
- **The status window.** The name senders see, a status line (starting, ready, connected, playing, no network), the AirPlay volume with Appearance's relevance bar as its meter, and a Details triangle whose state is remembered: this Mac's address, packets and how many came late or were lost, timing (the worst smoothed error of the last 10 seconds), how long the session has played, decoding time and the sender's AirPlay version. A sender counts as playing only while audio arrived in the last second, as macOS pauses with a `FLUSH` inside the session. The close box hides the window; Window › AirBeige Status (⌘1) brings it back.
- **Menus.** About AirBeige…; File: Open Key File… (while the key is missing), Close Window, Quit; Edit, with Preferences… at its foot; Window.
- **About and the licences.** The About box shows version 1.0 from `vers` 1, the credits, the copyright and the licence, with OK alone. The licences of AirBeige, BearSSL, ALAC and mDNSResponder are gathered from `LICENSE` and `third_party` at build time into **AirBeige Acknowledgements**, a SimpleText document shipped beside the application, as applications of the time shipped theirs, and into a `TEXT` resource inside the application, so the notices travel with every copy of it. An Acknowledgements window was tried first and removed on 2026-12-03: Appearance's scrolling text box took no Page Up or Page Down, and the window could not be dragged.
- **Preferences.** Logging is off until turned on. The checkbox only switches it; the log goes to "AirBeige Log" on the desktop until Choose… picks another file, kept as an alias, and the location and Choose… are dimmed while logging is off. The log is appended to, as a SimpleText file with Mac line ends. Test builds always log to `out` (`AIRBEIGE_LOG_FILE`).
- **The output delay.** Preferences also holds the sound output delay, 0 to 999 ms in a field that takes only digits, so it needs no alert; OK is dimmed while the field is empty. It is stored in the settings record (`ABpf` version 2; a version 1 record keeps its settings and gets 13 ms). Measure… opens **Measure Output Delay** over Preferences: it asks for a cable from the sound output port to the sound input port, warns that the clicks are loud, and offers the sound input's sources with the line input chosen. Measuring holds the Mac for about 10 seconds, as the method needs the recording's progress watched without gaps, with a progress bar, the time left and Stop, Escape or Command-period. The result is offered as "Use 13 ms", which fills Preferences' field; nothing is kept until Preferences' OK. Measure… is dimmed while a sender is connected, as both need the sound output, and while the dialog is open senders are turned away with 453, as shairport-sync turns them away when another sender plays. A measurement sees only the Mac's own output; delays after the line out, such as an amplifier's or receiver's processing, can only be typed in.
- **Dialogs, alerts and help.** Every dialog, alert and Open or Save dialog passes its idle time and the window's updates to AirBeige (`modal.c`), so the receiver keeps running while one is open. While a dialog or alert is in front the menu bar still works: File, Window and About are dimmed, and Edit's Cut, Copy, Paste and Clear act on a dialog's text field, by menu or Command key; Undo stays dimmed, as a field in a dialog keeps no undo. Escape and Command-period close About. Every window shows 16 pixels from its frame to the nearest ink, and its labels fit with 24 pixels to spare, while Measure Output Delay's wrapped wording keeps 16 pixels to grow; the key and status windows are 376 pixels wide for that. Balloon Help covers the menus (`hmnu`), the dialogs (`hdlg`) and the window's parts, which AirBeige shows itself.
- **The release.** One file, `AirBeige-1.0.sit.bin`: a StuffIt 1.5.1 archive (uncompressed, as Tom Bereiter's `sit` writes them) of the folder **AirBeige 1.0**, holding the application and AirBeige Acknowledgements, in MacBinary, as small applications of the time shipped. `tools/make_release.py` names the folder from the application's `vers` resource, so `finder.r` stays the one place the version is set. macutils' `macunpack`, built from its 1994 source, unpacked it with every CRC right and both files as they went in.
- **The icon and Finder resources.** The owner's 32×32 and 16×16 artwork becomes the icon family at build time, at every colour depth, checked against the G4's own palettes; the creator code is `ABge`, and a build step sets the "has bundle" flag Retro68 leaves clear.
- **Wording** lives in `src/os9/ui.r`, written in UTF-8 and converted to Mac Roman at build time; a character Mac Roman lacks stops the build.

Verification: `AirBeigeG4Windows` draws every window state, the About box, Preferences and the key alerts on the G4's screen and returns the pixels, which were checked by eye and measured for their margins; it also checks that dialogs pass idle time on (with a Time Manager watchdog, so a broken loop fails instead of hanging), that Escape and Command-period close what they should, that every line of text fits, and that every menu, dialog and window part has its balloon; that typing and pasting into Preferences' output delay keeps to digits and Command-X cuts it; it draws Measure Output Delay in each of its states, checked for margins, labels and room for its wording; `AirBeigeG4Latency`, with line out cabled to line in, measures the delay directly and through that dialog, as a user would drive it, and checks that a stopped measurement puts the volume and input back; `AirBeigeG4Prefs` (33 checks) and `AirBeigeG4Log` cover the preferences file and the log; `test_airport_key` covers the key loader, with mutation checks; `test_licences` checks the acknowledgements document's MacBinary header and that it holds the same text as the resource; `test_release` checks every CRC and length in the release archive and that each file comes out as it went in. Still to be tried by hand on the G4: dropping a real key file, and a refused one while AirBeige is in the background (it should come to the front with the alert); expanding the release with StuffIt Expander and opening AirBeige Acknowledgements; Details during real playback, and playing on while Preferences is open; Command-period from the main keyboard; the balloons themselves; the icon in the Finder; and, for the output delay, the Edit menu by mouse in Preferences, Preferences dimmed behind Measure Output Delay, picking an input from its pop-up, and Stop clicked during a measurement.

## Components

| Component | Choice | Licence | Notes |
|---|---|---|---|
| RSA and AES | BearSSL, upstream git at `7bea48e` (2026-04-06, 39 commits after the 0.6 release): `br_rsa_i31_pkcs1_sign` with no hash identifier (raw PKCS#1 v1.5), `br_rsa_i31_oaep_decrypt` with SHA-1, `br_aes_big_cbcdec_*`; and to check the key, `br_sha1_*` with `br_rsa_i31_private` and `br_rsa_i31_public` | MIT | Never allocates and needs no randomness for these operations. Verified byte-for-byte against OpenSSL on the build host (plan step 1) and run on the G4 (plan step 2) |
| Base64 | Own, about 40 lines | n/a | AirPlay omits `=` padding in both directions |
| ALAC | Apple's ALAC decoder (`macosforge/alac`) | Apache 2.0 | Allocates only in `Init()`; written for PowerPC. A small C++ class. Fallback: David Hammerton's `alac.c` (MIT-style), which must not use its `alac_set_info` on a big-endian host |
| Bonjour | Apple mDNSResponder-170 core with its Mac OS 9 layer | Apache 2.0 | Proven in the Bonjour spike. Needs a rename of Open Transport's `uid_t`, `gid_t` and `dev_t` around `OpenTptClient.h`, four empty wide-area DNS hooks, and a two-phase exit (`mDNS_StartExit`, wait for `mDNS_ExitNow`, `mDNS_FinalExit`); the `mDNS_Close` macro skips the goodbyes; and, in the application, its `DebugStr` calls (MacsBug breaks that freeze a Mac without MacsBug) renamed into our log, and the library built unoptimised, because at `-O3` it registers nothing |
| Device ID | The G4's Ethernet MAC address, from `OTInetGetInterfaceInfo` (`fHWAddr`) | n/a | Verified on the G4: OT 2.8.3 fills it (interface info version 3, 6 bytes, in Apple's 00:03:93 range) |

Third-party code is vendored as git subtrees with upstream history, so local changes stay visible and upstream can still be merged.

## Risks and unknowns

1. **macOS may hold two RTSP connections open at once** (the first `OPTIONS` and the session). The server handles at least two. Not seen so far: in plan step 3 macOS 27 used one connection per attempt (three `OPTIONS`, the challenge, `ANNOUNCE`, `SETUP`).
2. **The Sound Manager's output latency** below our buffers is measured (plan step 6): 13.27 ms on the Mirrored Drive Doors G4, the same in every run to within 9 µs. The Sound Manager cannot report it there: `siOutputLatency` (`'olte'`) returns −32767 both from the channel and from the output device. Other Macs will differ, so the delay is a setting that Preferences can measure. The measurement includes the input's own delay, so a Mac with a slow input path will play early by that much; other Macs' input names and whether their internal speaker plays with a cable in the line out have not been seen.
3. **G4 performance** is measured: ALAC decoding plus AES takes 121 µs per 352-frame packet on average and 423 µs at worst, at notifier time (plan step 5). The crypto is measured (plan step 2): 54 ms per RSA operation, two per session at task time, and 36 µs of AES per packet, in an optimised build. Unoptimised, RSA took 468 ms, so builds default to Release.
4. **Stalled event loop** delays RTSP replies. A sender might drop the session if a reply is very late.
5. **The sync packet rate of real senders** is not yet measured. The latency macOS uses is observed: its sync packets imply 77,175 frames, which with the fixed offset of 11,025 make 88,200 (2 s), as the host tests reproduce.
6. **Apple may drop classic AirPlay** from its senders. There is no mitigation short of AirPlay 2, which is out of scope.

## Plan

Each step ends in a check that either passes or tells us the design must change.

1. **Portable core with host tests.** Base64, RTSP request parsing and response building, SDP parsing, the challenge block, BearSSL wrappers, the clock model, the deadline and drift arithmetic, and the volume mapping. *Check:* host unit tests pass, including the challenge signature and OAEP decryption matching OpenSSL output for the same key, and the clock model recovering a simulated offset and ±200 ppm drift. Passed 2026-12-02: 7 test programs on the host, all modules compile for the G4 with Retro68. The signer reproduces an Apple-Response made by OpenSSL byte for byte, macOS's real session key decrypts, the clock model predicts ±200 ppm drift within 0.5 ms three seconds ahead, and in a two-hour simulation at 200 ppm single-frame corrections hold the error within 2.03 ms.
2. **Crypto on the G4.** Build BearSSL and the wrappers with Retro68 and run the same test vectors on the G4. *Check:* identical signature and decrypted key, with timings logged; the device ID read from `fHWAddr`. Passed 2026-12-02: all 51 host test cases pass unchanged on the G4, including the byte-for-byte signature and the session key; timings as in risk 3; the MAC address is read.
3. **Challenge spike.** Bonjour `_raop._tcp` plus an RTSP server that answers `OPTIONS` and `ANNOUNCE`. *Check:* "Media G4" appears in the Mac's Sound › Output; starting playback gets past the challenge to an `ANNOUNCE` whose AES key decrypts to 16 bytes, logged on the G4. Passed 2026-12-02: "Media G4" appears in Sound › Output; on two playback attempts from macOS 27.2.1 the G4 answered the challenge and recovered the session key, then stopped at `SETUP` as planned. OpenSSL confirms the G4's Apple-Response.
4. **Session and timing.** `SETUP`, `RECORD`, the three UDP ports, timing requests and sync packets. *Check:* the clock offset settles (logged), sync packets arrive, and the session stays up for 5 minutes. Partly passed 2026-12-02 without a Mac: in a loopback test on the G4 (a fake sender on the G4's own address, clock 100 ppm fast) the clock settles to within 3 µs with drift measured at 100,033 ppb, 60 sync packets give macOS's 88200-frame latency, and 7,518 of 7,518 audio packets arrive without gaps; a replayed macOS session runs from OPTIONS to TEARDOWN. The 5-minute session with macOS itself is still to run.
5. **Decode.** AES and ALAC on received packets into the ring. *Check:* no decode errors over 5 minutes, decode time per packet logged well under 8 ms, and a captured buffer matches the source audio when written out and compared on the Mac. Passed without a Mac 2026-12-02: 200 packets from Apple's ALAC encoder decode bit-exact on the host and the G4, and Apple's encoder writes the same configuration as macOS's fmtp; in the G4 loopback test, 7,518 encrypted ALAC packets decode at notifier time with no errors (121 µs average, 423 µs worst per packet) and 7,393 play back from the ring bit-exact. Decoding macOS's own audio came later, with the sessions in step 6.
6. **Playback.** The Sound Manager chain plays the ring at the computed deadlines; volume applied. *Check:* music from the Mac plays cleanly on the G4; the measured output latency is recorded; the volume control works within the agreed mapping. Partly passed without a Mac 2026-12-02: in the muted loopback test the Sound Manager plays the ring with 1.94 s of start-up silence (the 2 s latency), then within +0.4 to +2.4 ms of every deadline; volume is applied through `SetDefaultOutputVolume`. With macOS 27.2.1 (2026-12-02), music played cleanly by ear in two sessions: 6,902 packets decoded without errors or gaps, about half a second of silence before the first frame was due, and the volume slider followed in real time (46 changes). The output latency was measured on 2026-12-02 with line out cabled to line in (`tests/g4/latency.c`): 18 of 18 clicks were heard 13,261 to 13,270 µs after the time playback's formula gave them, so the output delay was set to 13265 µs (since then the default, 13 ms in `AB_PLAYBACK_DEFAULT_OUTPUT_DELAY_MS`, which Preferences can change); rerun with it, the clicks land within ±5 µs. Input delays can only add to the measurement, so it is an upper bound, and playback may run up to that overstatement early. The input reports progress every 512 frames (11.6 ms), so the output very likely works in the same blocks, with the rest in the converters' filters; that split is inferred, not measured.
7. **Drift.** One-frame corrections. *Check:* 2 hours of playback with no audible glitches and the timing error logged within ±2 ms after settling; a lip-sync test video looks in sync. A two-hour muted loopback soak on the G4 (2026-12-02): 902,046 packets decoded without errors, 310,085 buffers, no resyncs, no repeated frames, drift measured at 100,002 ppb against 100 ppm, clock error 4 µs; raw lateness reached 11 ms at least once, which the smoothed error the drift module acts on ignores. A second two-hour soak passed every check: smoothed and raw lateness within +0.2 to +2.2 ms, no buffer beyond 3 ms, no resyncs. Listening and lip sync wait for the Mac.
8. **Pause, seek, stop and loss.** `FLUSH`, `TEARDOWN`, resend requests. *Check:* pausing, seeking, skipping tracks and stopping behave correctly; with packets deliberately dropped, resends recover them. Partly passed without a Mac 2026-12-02: with one packet in 50 lost on purpose, every loss but the last was requested, resent and played bit-exact; a replayed macOS FLUSH and TEARDOWN are handled. Pause works with real senders (macOS sends a FLUSH inside the session, iOS ends the session and starts a new one, as the Interface and Volume sections describe); seek and skip are still to try.
9. **Robustness.** Held menus, Finder copies, two senders in turn, an iPhone. *Check:* audio continues through a 10-second held menu; control resumes after; an iPhone plays. Partly passed without a Mac 2026-12-02: with the event loop stopped for 10 s while the sender carries on, audio plays on with no silence or resync and the queued sync packets are applied afterwards. On 2026-12-02 with real senders: music played on while the Finder copied the Encarta application on the G4; an iPhone (also `AirPlay/1005`, encrypted ALAC) played three sessions without decode errors, with resend requests recovering real Wi-Fi losses. A held menu during real playback is still to try.

## Alternatives considered

**A HAL plug-in on the modern Mac** with a custom UDP protocol to a simple G4 player. It would give 50–80 ms latency, but needs software installed on the Mac and does not serve iPhones. Its risks were tested before this design was chosen: an ad hoc signed AudioServerPlugIn with `AudioServerPlugIn_Network` loads on macOS 27.2.1 in `com.apple.audio.Core-Audio-Driver-Service.helper` and can send and receive UDP and browse Bonjour. The full design is in commit `d0e14fd`.

**An AirPlay receiver on the modern Mac** relaying to the G4 was ruled out. Tested on 2026-12-01 with Homebrew shairport-sync 5.6.3 (classic only):

- macOS's own AirPlay Receiver (`ControlCenter`) holds port 5000, so a second receiver needs another port.
- The receiver was advertised and an iPhone played to it, but the same Mac never listed it in Sound › Output. Copies advertised with another hostname, with `127.0.0.1`, with a fresh device ID, and from another Mac pointing at this Mac's address were all hidden. A receiver running on another Mac was listed.
- So macOS hides any AirPlay receiver that resolves to one of its own addresses.

What macOS requires of a classic receiver, tested with proxy advertisements pointing at shairport-sync on another Mac:

| Advertised | Result |
|---|---|
| IPv4 address only | macOS connects over IPv4 |
| No encryption, PCM only | First `OPTIONS` only; no playback |
| No encryption, ALAC allowed | "Can't connect" |
| Encryption allowed, PCM only | First `OPTIONS` only; Music skips tracks, Spotify refuses |
| Encryption and ALAC allowed | Plays, using encrypted ALAC |

## Spikes

Throwaway experiments. Their code is not kept.

| Spike | What it proved |
|---|---|
| HAL sandbox | A deviceless AudioServerPlugIn with `AudioServerPlugIn_Network` sends and receives UDP and browses Bonjour |
| G4 hello | LaunchAPPL round trip in under a second; the G4's OS, Open Transport and Sound Manager versions |
| G4 Bonjour | mDNSResponder-170 with its OS 9 layer advertises under the File Sharing name and says goodbye with the two-phase exit |
| G4 Sound Manager | Three 1,024-frame buffers refilled at interrupt time play gaplessly (60 s, 0 late callbacks, ±0.45 ms jitter); `SetDefaultOutputVolume` is the Sound control panel's volume |

## Out of scope for now

AirPlay 2, video and screen mirroring, metadata and cover art, remote control from the G4 (DACP), several senders at once, and any interface beyond the window, About box and Preferences described above.
