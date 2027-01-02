**Beta. iPad üzerinde test edilmedi.** / Untested on device.

Unofficial fork of [Husk](https://github.com/Leviidev/Husk) 3.5.1 by Leviidev and contributors. Licences and credits are in the repository.

- Added missing bionic libc/libm calls, pthread barriers and spin locks, C11 threads, iconv and others
- MoltenVK (Vulkan) set up for apps on the Java and NativeActivity launch paths
- SDL games can open the system file picker (SDL_ShowOpenFileDialog), which did nothing before; saving and folders are not supported
- The file picker no longer cancels its own newer request, and waits for the screen to be free before showing
- Per-game settings: 30 FPS limit (OpenGL ES games) and launch arguments (SDL games)
- Split Unity and Flutter apps on the Java path stay on OpenGL ES
- On an iOS memory warning Husk returns free memory at once; Java threads take less address space where it is scarce; C code is built for speed.
- Settings > Storage shows what takes space and deletes leftover copies and failed imports.
- Unity games that run through their own Java launcher now get the low-address-space memory setting too (Nine Sols crashed on a 512 MB reservation).
- .NET/Xamarin ports that start the game in a second process (Celeste) no longer stop on `mono/android/Runtime.register`.
- Native methods are found for classes used by an app's second process.
- About 125 more Android C library functions, starting with futimesat (a Resident Evil 4 port stopped on it)
- With JIT on, games use it even if "Play without JIT" is switched on
- Adding an APK asks "Translation Layer / Android" again: on some iPads the file was taken in and the question never appeared
- Picked files are moved rather than copied a second time, and mallopt and setns are provided
- The APK scanner no longer reports libraries it did not analyse as ok

No game has been verified to run better with these changes. JIT is needed as in upstream Husk.
The IPA reuses prebuilt components from upstream's 3.5 release; Android 17 (Kernarium) is not included.
