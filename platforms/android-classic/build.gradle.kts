plugins {
    id("com.android.application") version "8.7.3"
    id("org.jetbrains.kotlin.android") version "2.0.21"
}

// Use one external SDL2 source tree for both Java and native code.
val sdl2Root = providers.gradleProperty("sdl2Root")
    .orElse(providers.environmentVariable("SDL2_ROOT"))
    .orNull
    ?.let { file(it).canonicalFile }
    ?: throw GradleException("Supply -Psdl2Root=/absolute/path/to/SDL2 (see README.md)")
val sdlJava = sdl2Root.resolve("android-project/app/src/main/java")
require(sdl2Root.resolve("include/SDL_version.h").isFile &&
        sdlJava.resolve("org/libsdl/app/SDLActivity.java").isFile) {
    "sdl2Root must contain an unpacked SDL2 source checkout, including its Android Java sources"
}

android {
    namespace = "org.captain.classic"
    compileSdk = 35
    ndkVersion = "28.0.13004108"

    defaultConfig {
        applicationId = "org.captain.classic"
        minSdk = 24
        targetSdk = 35
        versionCode = 1
        versionName = "0.0.1-scaffold"
        ndk {
            abiFilters += listOf("arm64-v8a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DSDL2_SOURCE_DIR=${sdl2Root.invariantSeparatorsPath}",
                    "-DANDROID_STL=c++_shared"
                )
                targets += listOf("SDL2", "classic_android")
            }
        }
    }

    sourceSets.getByName("main") {
        manifest.srcFile("AndroidManifest.xml")
        java.srcDirs("src/main/kotlin", sdlJava)
    }
    externalNativeBuild {
        cmake {
            path = file("CMakeLists.txt")
            version = "3.22.1"
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
    buildTypes {
        getByName("release") {
            // Static JNI names require keeping class/method names intact.
            isMinifyEnabled = false
        }
    }
    packaging {
        jniLibs {
            // SDL2 opens getMainSharedObject() using nativeLibraryDir.
            useLegacyPackaging = true
        }
    }
}
