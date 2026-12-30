**Beta. iPad üzerinde test edilmedi.** / Untested on device.

Unofficial fork of [Husk](https://github.com/Leviidev/Husk) 3.5.1 by Leviidev and contributors. Licences and credits are in the repository.

- Added missing bionic libc/libm calls, pthread barriers and spin locks, C11 threads, iconv and others
- MoltenVK (Vulkan) set up for apps on the Java and NativeActivity launch paths
- The APK scanner no longer reports libraries it did not analyse as ok

No game has been verified to run better with these changes. JIT is needed as in upstream Husk.
The IPA reuses prebuilt components from upstream's 3.5 release; Android 17 (Kernarium) is not included.
