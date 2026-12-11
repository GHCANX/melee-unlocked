# 09. YouGame sign-in window: dropped

This phase planned a YouGame sign-in window built on Qt WebEngine. It is dropped: the maintainer's guidance is
that Linux stays fully native, with no Wine, no Proton and no web view (`README.md`, "Upstream guidance").

Sign-in with a YouGame code (the device-code flow) is in phase 07, PR 3. Nothing in the Qt launcher may depend on
Qt WebEngine or WebKitGTK (`00-architecture.md` rule 9).

`port/app/launcher_yougame_web.h` keeps its Linux stubs.

## Checked (2026-12-11)

No web view: no source under `port/linux/launcher` names Qt WebEngine or WebKit, and the built Qt launcher links
Qt Core, Gui, Widgets, Network (phase 08's single launcher) and DBus only. Sign-in by code is tested in phase 07.
