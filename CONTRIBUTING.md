# Contributing to AirBeige

Thank you for wanting to help. AirBeige is a small project with one maintainer, working in spare time, and so far it has been tested on one machine: a Power Mac G4 (Mirrored Drive Doors) running Mac OS 9.2.2. The rules below exist so that neither your time nor the maintainer's is wasted.

**In short:**

1. **Discuss before you write code.** Open an issue and agree on the change first. Pull requests without prior discussion are likely to be rejected, however good they are.
2. **Contribute only what can ship under the MIT licence.** Your own code is licensed under MIT; code from elsewhere must be under a licence compatible with it.
3. **Keep the tests green.** Every test that applies to your change must pass, and the pull request must say what you ran and on which Mac.

## The most useful contribution: reports from other Macs

Because AirBeige has only been tried on one Mac, a report that it works, or does not, on another PowerPC Mac, another version of Mac OS, or with another sender is valuable even without a fix. Open an issue with the details listed below.

## Reporting a problem

Search the existing issues first, and keep to one problem per issue. Issues are for bugs and agreed work; general questions about setting up a classic Mac are better asked in the retro Mac communities.

Please include:

- **The Mac:** its model, the Mac OS version, the memory installed, and whether it is real hardware or an emulator. Apple System Profiler shows the first three. AirBeige has only been tested on real hardware.
- **AirBeige:** its version, from **About AirBeige**.
- **The sender:** the device, its system version (for example macOS 27.2 or iOS 26), and the app playing (Music, Safari, Finder…).
- **The network:** wired or Wi-Fi, on each side.
- **What happened:** the steps, what you expected, and what happened instead.
- **The log:** turn on **Edit › Preferences… › Write a log file to:**, reproduce the problem, and attach the file. Read it first: it records addresses on your network.
- **For sound out of step with video:** the **Sound output delay** in Preferences, and whether you measured it with **Measure…**.

## Proposing a change

Open an issue that describes the problem and the change you have in mind, and wait until the approach is agreed before writing code. A pull request that arrives without that discussion is likely to be rejected, however well made, because:

- every change to the Mac OS 9 side has to be checked by hand on real hardware, which is the scarcest resource this project has;
- the design and the decisions behind it are recorded in [docs/design.md](docs/design.md), and a change that does not fit them costs more to review than to write;
- some things are deliberately out of scope (see "Out of scope for now" in the design), such as AirPlay 2, video and several senders at once.

For a change to the interface, show it (a sketch or a screenshot is enough) and say how it answers the checklist in Appendix C of Apple's *Macintosh Human Interface Guidelines*, against which AirBeige's interface is reviewed.

## Licensing

AirBeige is free software under the [MIT licence](LICENSE). By contributing, you agree that your contribution is licensed under it, as GitHub's terms of service also provide ("inbound=outbound"). There is no contributor agreement to sign, but you must have the right to submit what you send: it is your own work, or your employer allows it, and it carries no third party's code except as described here.

Code from elsewhere may be added only under a licence compatible with MIT that allows distribution as part of a compiled application:

- **Accepted:** MIT, the BSD licences, ISC, zlib, and Apache 2.0. Apache-licensed files keep their licence: modified files must say so, and their notices must be kept, as for the ALAC and mDNSResponder code already here.
- **Not accepted:** GPL, LGPL and AGPL code, which would bring their terms to the whole application; licences that forbid commercial use; and code with no licence at all, which nobody may redistribute.

Vendored code goes under `third_party` as a git subtree with its upstream history and its licence file, its licence is added to the **AirBeige Acknowledgements** document (`AIRBEIGE_LICENCES` in `src/os9/resources.cmake`), and it gets a row in the README's third-party table.

**Never commit:**

- the AirPort Express key, any other private key, or anything generated from one;
- Apple's Universal Interfaces, MPW or other Apple development files, which their licence does not allow to be redistributed;
- ROMs or system software;
- captures from your own network: test vectors use the documentation addresses `192.0.2.0/24` (RFC 5737) and invented names.

## AI-assisted contributions

AirBeige itself is written with an AI model under its maintainer's direction, so AI-assisted contributions are welcome on the same terms. Say in the pull request which tool you used and for what. You must have read, understood and tested every line you submit, be able to explain it, and answer review comments yourself. The licensing rules above apply in full: you must have the right to submit the result under MIT.

## Tests must be green

The README explains how to build. Before opening a pull request:

- **Host tests:** all must pass.

  ```
  cmake -S . -B build/host -DAIRBEIGE_KEY_PEM=/path/to/airport_express.pem
  cmake --build build/host
  ctest --test-dir build/host
  ```

  The tests that sign and decrypt need the key; without it they are not built, and CMake says which. If you ran without the key, say so.

- **Tests on the classic Mac:** if you changed anything under `src/os9`, the resources or the build, run the tests that cover it on a real Mac through LaunchAPPL (the README lists them all). In particular:
  - `AirBeigeG4Tests` for anything in `src/core`: the host tests on big-endian PowerPC (it needs the key);
  - `AirBeigeG4Loopback`, `AirBeigeG4Playback`, `AirBeigeG4Loss` and `AirBeigeG4Stall` for the receiver and playback;
  - `AirBeigeG4Prefs` and `AirBeigeG4Log` for the preferences file and the log;
  - `AirBeigeG4Windows` for any interface change. It takes about five minutes, turns Balloon Help on and moves the pointer by itself;
  - `AirBeigeG4Latency` for the output delay measurement. It needs a cable from line out to line in, and plays loud clicks;
  - `AirBeigeG4Soak`, two hours of playback, for changes to timing or playback.

  There is no continuous integration for Mac OS 9, so paste each program's summary line into the pull request (`PASSED` or `FAILED`, or `== all: N failures` from `AirBeigeG4Tests`), with the Mac model and Mac OS version they ran on.

- **New behaviour comes with a test,** and a bug fix with a test that fails before the fix and passes after it. An interface change adds its states to `AirBeigeG4Windows`, which checks margins, text fit and Balloon Help.

## Writing the change

- Portable logic goes in `src/core`: C99 (and C++ for the ALAC wrapper) with no Mac OS calls, covered by host tests. Mac OS 9 code goes in `src/os9`.
- Code that runs at interrupt or deferred-task time (Open Transport notifiers, Sound Manager callbacks, Time Manager tasks) must not allocate memory or call Toolbox routines that may move memory, and keeps to integer arithmetic.
- Match the surrounding code. Indent with four spaces; `.editorconfig` sets this up in most editors. Comments say why, not what.
- User-visible wording lives in `src/os9/ui.r`, written in UTF-8 and converted to Mac Roman when built; a character Mac Roman lacks stops the build. The wording uses British spelling, as in "licence". Every new menu item, dialog item and window part gets a Balloon Help message.
- When behaviour changes, update [docs/design.md](docs/design.md) and the [README](README.md) in the same pull request.
- Code under `third_party` is changed as little as possible, so that upstream can still be merged.

## Commits and pull requests

- One logical change per commit, and one topic per pull request. A clean-up goes in its own commit, saying that it changes no behaviour.
- Commit subjects are sentences in the imperative, starting with a capital and without a full stop or prefix, for example "Measure the output delay from Preferences". The body says what changed, why, and how it was checked, including on which Mac. Plain text, no Markdown.
- Rebase onto `main` rather than merging it in.
- In the pull request, link the issue where the change was agreed, list what you tested and where, and say if an AI tool helped.

## Conduct

Be courteous and patient. The maintainer may lock or close a discussion that is not.
