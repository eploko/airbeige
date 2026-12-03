# Architecture

This document describes the high-level architecture of AirBeige. If you want to find your way around the code, start here. It names files, functions and types but does not link to them: use your editor's search to find them, and their neighbours. For the reasoning behind the design and its measurements, see `docs/design.md`; for building and testing, the README and CONTRIBUTING.md.

## Bird's Eye View

AirBeige turns a PowerPC Mac running Mac OS 9 into a classic AirPlay speaker. A modern Mac or an iPhone finds it over Bonjour, opens an RTSP session over TCP, and streams encrypted Apple Lossless audio over UDP, along with sync packets that say when each frame must be heard. AirBeige proves itself with the AirPort Express key, decrypts and decodes each packet as it arrives, and plays the audio through the Sound Manager at the moment the sender asked for, about two seconds after it was sent.

Two things shape everything else. First, the classic Mac multitasks cooperatively: the application gets time only when it asks for events, and a held menu or a busy Finder can stop that for seconds. So everything that keeps sound flowing runs at interrupt time, in Open Transport notifiers and the Sound Manager's callback, where code may not allocate memory or call most of the Toolbox. Second, the classic Mac is slow and the protocol is old and undocumented, so the protocol logic is kept apart from Mac OS and tested on a modern computer, against byte sequences captured from real senders.

So the code is two layers: a portable core that knows nothing about Mac OS, and a Mac OS 9 application around it.

## Code Map

Pay attention to the **Architecture Invariant** notes: they often describe something deliberately absent from the code. **Boundary** marks the places where one side must not know how the other works.

### `src/core`

The protocol and the arithmetic, in plain C (and one C++ wrapper), compiled both for the build host and for the classic Mac.

- `rtsp.c` and `sdp.c` parse requests and ANNOUNCE bodies in place, as spans into the caller's buffer.
- `session.c` decides how the receiver answers each request (`ab_session_handle`), and keeps what the session has learnt in `ab_session`: the stream's format, the AES key, the sender's ports, a volume or FLUSH to act on.
- `airplay_crypto.c` signs the Apple-Challenge, recovers the AES key and decrypts audio, using BearSSL; `base64.c` handles base64 as AirPlay writes it, without padding. `airport_key.c` loads the AirPort Express key from PEM and checks it is the right one.
- `clock.c` models the sender's clock from timing exchanges; `timeline.c` turns sync packets into when each RTP timestamp is due (`ab_timeline`); `drift.c` decides when to drop or repeat a frame to stay on schedule.
- `ring.c` holds decoded audio by RTP timestamp; `resend.c` decides which lost packets to ask for again; `queue.c` carries packets from interrupt time to the event loop.
- `volume.c` maps AirPlay's decibels to the system volume; `alac_decoder.cpp` wraps Apple's decoder.

**Architecture Invariant:** nothing in `src/core` includes a Mac OS header or does any input or output. It is handed bytes and times, and returns replies and decisions. This is what lets every protocol path be tested on the build host, and the same tests run unchanged on the classic Mac.

**Architecture Invariant:** nothing in `src/core` allocates memory, except creating the ALAC decoder, which happens once per session at task time. Parsers work within the caller's buffers, and the ring's storage is the caller's.

**Architecture Invariant:** the parts the interrupt-time code uses (`ring.c`, `queue.c`, `timeline.c`, `drift.c`, the AES path) use integer arithmetic only.

**Boundary:** `src/core` is the boundary between the protocol and the platform. The Mac OS 9 layer feeds it parsed requests and received packets, and acts on what changed in `ab_session` afterwards.

### `src/os9`, the receiver

The Mac OS 9 side of the protocol: networking, playback and Bonjour.

- `rtsp_server.c` accepts TCP connections on port 5000, feeds each request to its session, sends the replies, starts and stops streaming, and applies the volume.
- `rtp.c` owns the three UDP endpoints (audio, control and timing) and their notifiers. The audio notifier decrypts and decodes straight into the ring, and the control notifier does the same for audio the sender resends; otherwise the control and timing notifiers only queue packets (sync packets and timing replies). `ab_rtp_idle`, called from the event loop, applies the queued packets to the clock and timeline, sends timing and resend requests, and publishes the schedule that playback reads.
- `playback.c` keeps three buffers queued on a Sound Manager channel; its callback fills each with the audio due when it will be heard, counting the output delay from Preferences.
- `bonjour.c` advertises the `_raop._tcp` service through mDNSResponder; `netinfo.c` finds the address and the hardware address that names the device.

**Architecture Invariant:** code that runs in a notifier or the Sound Manager callback never allocates, never calls a Toolbox routine that may move memory, and never logs. Everything it needs is allocated beforehand at task time; anything it learns reaches the event loop through a queue, the ring, or counters it writes.

**Architecture Invariant:** there are no locks. Interrupt-time code and task time share the ring, the queues, the resend state and the schedule, and at any moment each has one writer. The schedule playback reads is double-buffered (`ab_rtp_schedule`). When task time must change what a notifier writes, as a FLUSH clears the ring and the resend state, it first raises a flag the interrupt-time code checks (`gFlushing`); the ring's read position is set by its writer only before the ring is published, and by its reader after. `AB_COMPILER_BARRIER` orders the writes. The one unguarded case is playback's statistics, which task time resets while the callback updates them; a race costs at most one reading. The classic Mac has one CPU, so ordering is all that is needed.

**Architecture Invariant:** RSA runs only at task time, in the event loop: it needs several kilobytes of stack and about 54 ms per operation on the G4.

### `src/os9`, the application and its interface

- `main.c` is the application: start-up, the event loop, menu commands, and the only place where the interface and the receiver meet. It builds the window's view from the receiver's state and applies what Preferences changed.
- `window.c` draws the one window, either asking for the key or showing the status, from an `ab_view` it is handed.
- `prefs_window.c`, `measure_window.c` and `about.c` are the dialogs; `modal.c` runs every dialog's loop.
- `measure.c`, which `measure_window.c` drives, measures the output delay by playing clicks into a cable from line out to line in. It touches only the Sound Manager and the sound input, not the network, and takes its buffer shape from `playback.h` so it measures what playback experiences.
- `prefs.c` reads and writes the preferences file; `log.c` writes the log; `strings.c` fetches wording.
- `ui.r` holds the menus, dialog layouts, all the wording and the Balloon Help; `finder.r` and `size.r` hold the Finder's resources and the memory partition.

**Architecture Invariant:** the interface knows nothing about AirPlay. `window.c`, the dialogs and `modal.c` include no receiver module; they show what `main.c` hands them and report what the user did through callbacks. Its two links to the receiver are functions `main.c` hands over: Preferences is told whether a sender is connected (`can_measure`), and passes the measuring dialog the function that turns senders away while it is open (`busy`).

**Architecture Invariant:** no user-visible text is written in C. Every word the user sees comes from `ui.r`: menus, dialogs and balloons straight from their resources, the rest through `ab_string`. The C code holds log messages and one name, "Macintosh", the fallback for an empty computer name, which must match the one mDNSResponder advertises. The item numbers in `strings.h`, `menus.h` and each dialog's enum must match `ui.r`.

**Architecture Invariant:** every dialog's loop passes its idle time and update events back to the application (`ab_modal_events`), so the receiver keeps working while a dialog is open, and opens the menu bar on the dialog's terms. The exception is measuring the output delay: `measure.c` then holds the Mac for about ten seconds, and only Stop, Escape and Command-period are read.

**Architecture Invariant:** AirBeige contains no key. The key arrives at run time, is checked, and is kept in the preferences file; only development builds may embed one.

**Boundary:** the preferences file is a persisted format with a version (`ABpf`); newer AirBeige must read older files.

### `tests` and `tests/g4`

`tests` holds the host tests, one executable per core module (`drift.c` is tested in `test_timeline`) and three for the build's tools, with vectors captured from real senders (`vectors_macos27.h`). `tests/g4` holds programs that run on the classic Mac through Retro68's LaunchAPPL: the host tests on big-endian PowerPC, a fake sender on the Mac's own address (`loopback.c`), the preferences file, the log, every window and dialog drawn on screen and measured (`windows_test.c`), and the output delay with a cable (`latency.c`).

### `tools`

Python scripts the build runs: icons from PNG (`png_to_icons.py`), wording from UTF-8 to Mac Roman (`rez_macroman.py`), the licences as a resource and a document (`licences_to_rez.py`), MacBinary (`macbinary.py`), the Finder's "has bundle" flag (`set_bundle_bit.py`) and the release archive (`make_release.py`). Others help by hand: the key extractor, the RTSP probe that replays a recorded session, and the converter for window snapshots.

### `third_party`

BearSSL, Apple's ALAC and mDNSResponder with its Mac OS 9 layer, each a git subtree with its upstream history.

**Architecture Invariant:** vendored code stays as upstream wrote it, apart from a few changes in commits of their own, so upstream can still be merged. Adaptations live on our side: `mdns_stubs.c`, `mdns_log.c` and compiler definitions in the build.

## Cross-Cutting Concerns

### Where code runs

Every function belongs to one of three contexts: Open Transport notifiers, the Sound Manager callback, or the event loop (task time). Header comments say which; "Task time only" means the event loop. Before calling anything from a notifier or the callback, check it is safe there.

### Time

Three clocks meet in playback, and mixing them up is the commonest mistake. The classic Mac's own time is `Microseconds()`, in microseconds; the sender's is NTP time, converted to microseconds by the clock model; and audio is counted in RTP frames, 44,100 per second. `ab_clock` maps the first two, `ab_timeline` maps the second to the third.

### Memory

The application's partition is fixed (`size.r`). Everything playback and the network need (the ring, about 4 seconds of audio; the decoder; the buffers) is allocated at start-up or session set-up, at task time. A temporary recording for measuring comes from temporary memory.

### Logging

`ab_log` writes timestamped lines at task time only. Code elsewhere records counters the event loop reads, and mDNSResponder's messages go through a queue (`mdns_log.c`). Logging is off unless Preferences turns it on; test builds always write `out`.

### Testing

Logic goes in `src/core` so that it can be tested on the host; what only the classic Mac can show (timing, the Sound Manager, drawing, the Help Manager) is tested there, through LaunchAPPL. The window tests draw every state and check it by measurement (margins, text fit, balloons), and return the pixels for a look. There is no continuous integration for Mac OS 9; results on hardware are pasted into pull requests.

### Build

One `CMakeLists.txt` builds `src/core` and either the host tests or, under Retro68, the application and the classic Mac's tests. Resources are compiled with Rez from sources the build generates or converts; the release is assembled by `make_release.py` from the application and the acknowledgements document, with the version taken from `finder.r`.

### Wording and the interface

The interface follows Apple's *Macintosh Human Interface Guidelines* and the Platinum look of Mac OS 8 and 9. Wording is written in UTF-8 in `ui.r`, in British spelling, and converted to Mac Roman at build time; a character Mac Roman lacks stops the build.
