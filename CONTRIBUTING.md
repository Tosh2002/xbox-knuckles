# Contributing to Xbox Knuckles

Thank you for taking the time to contribute. This project exists specifically to
help people with limited mobility have a full VR experience. Every improvement
matters more than usual.

---

## Where help is most needed

**Accessibility feedback:** if you use this software and something does not
work for your specific situation, please open an issue. Your use case directly
shapes what gets built next.

**Bug reports:** especially around controller tracking, HMD detection, or
compatibility with specific SteamVR versions or headsets.

**Feature implementation:** see the roadmap in README.md. Control remapping
and headpat mode are the highest priority for 0.4.

**Testing:** if you can test on hardware other than a Bigscreen Beyond,
reports on what works and what does not are very valuable.

---

## Development setup

See the Building from source section in [README.md](README.md). Option A,
build and copy manually into SteamVR without the installer, is the fastest
loop for development.

---

## Opening an issue

When reporting a bug please include:

1. Your Windows version and SteamVR version
2. Your headset model
3. The relevant lines from `Steam\logs\vrserver.txt` filtered for `xbox_knuckles`
4. What you expected vs what happened

---

## Pull requests

- Keep pull requests focused, one change per PR makes review faster
- If you are adding a feature, open an issue first to discuss it
- The C++ driver and C# UI are separate projects. Changes to the pipe protocol
  need matching changes on both sides
- Test with a real SteamVR session before submitting

---

## Code of conduct

This project is for and by people who have been excluded from things others
take for granted. Be kind.
