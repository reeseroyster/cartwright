# Porting to Android

The app was built with this in mind. What is already in place:

- The patch engine (`src/core`) has no Qt in it and compiles and links for arm64 with NDK 27 (without LZMA until step 2). It has not been run on a device yet.
- The interface is QML, which Qt runs on Android. Below 760 px wide it switches to a phone layout, and `tests/ui_tests.cpp` exercises it at 400 px.
- Everything works from arrow keys, Enter and Back, which is what handhelds send from their D-pad and buttons.
- Settings, library and catalog are plain JSON files.

What the port needs, in order:

1. **Kits.** Qt for Android (arm64-v8a and x86_64) at the desktop Qt version, plus OpenSSL for HTTPS from KDAB's `android_openssl`.
2. **libarchive and liblzma** built with the NDK. SDL3 is optional and can stay off, because Android delivers controllers as keys.
3. **Storage.** `App::Paths` is the only place that names folders. ROM and game folders come from the system folder picker as `content://` URIs. Directory listing, atomic saves and folder watching can't be relied on there, so `RomLibrary::scan` and the final write in `App::save` need an Android path. This is the main piece of work.
4. **Browser downloads.** An app can't freely watch Downloads on current Android. Register for "Open with" and "Share" on ZIP, IPS and BPS files, and send those to `App::installFile`.
5. **Play.** `App::play` starts a process on Linux. On Android it should send an `ACTION_VIEW` intent, or the explicit activity for RetroArch, with a `FileProvider` URI.
6. **Packaging.** Adaptive icon, edge-to-edge insets, and a signing key kept outside the repository.
