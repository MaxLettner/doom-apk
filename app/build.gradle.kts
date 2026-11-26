plugins {
    id("com.android.application")
}

android {
    namespace = "com.maxlettner.doom"
    compileSdk = 36
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "com.maxlettner.doom"
        minSdk = 24
        // 35+ forces edge-to-edge, which a NativeActivity without java code can't opt out of
        targetSdk = 34
        versionCode = 1
        versionName = "1.0"
        ndk { abiFilters += listOf("arm64-v8a", "armeabi-v7a") }
    }

    buildTypes {
        release {
            // debug key, so the release apk installs without a keystore
            signingConfig = signingConfigs.getByName("debug")
        }
    }

    externalNativeBuild {
        cmake { path = file("src/main/cpp/CMakeLists.txt") }
    }
}
