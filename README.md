# Doom for Android

Doom 1 (shareware, v1.9) as a standalone APK: [doomgeneric](https://github.com/ozkl/doomgeneric) (commit e257a09, vendored in `app/src/main/cpp/doomgeneric`) in a `NativeActivity`, no Java/Kotlin code. The shareware `doom1.wad` is bundled in `app/src/main/assets`.

## Build

Needs JDK 17+ and an Android SDK with `platforms;android-36`, `build-tools;36.0.0`, `ndk;29.0.14206865`, `cmake;3.22.1`.

```sh
echo "sdk.dir=/path/to/android-sdk" > local.properties
./gradlew assembleRelease   # app/build/outputs/apk/release/app-release.apk (signed with the debug key)
adb install app/build/outputs/apk/release/app-release.apk
```

## Controls

- **Left half:** floating stick, drawn where you touch. Drag up/down to walk, left/right to turn; it also moves through menus.
- **Right half:** drag to turn smoothly. A quick tap confirms menus and messages (also "press Y") and skips screens.
- **Buttons (right edge):** ESC (menu), WPN (next weapon), USE (doors/switches), FIRE. They light up while held.
- **Back button:** ESC.

Config and savegames live in the app's private data directory.

## Not included

No sound or music (doomgeneric has none without SDL). Landscape only.

## License

GPL-2.0 (see `LICENSE`), as doomgeneric. `doom1.wad` is id Software's freely distributable shareware.
