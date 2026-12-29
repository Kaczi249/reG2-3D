import java.util.Properties

plugins {
    id("com.android.application")
}

// The libraries of deps.sh (one folder per ABI): -Preg2.deps=<prefix>, reg2.deps in local.properties, or REG2_ANDROID_DEPS.
val localProperties = Properties().apply {
    val f = rootProject.file("local.properties")
    if (f.exists()) f.inputStream().use { load(it) }
}
fun setting(name: String, env: String): String? =
    providers.gradleProperty(name).orNull ?: localProperties.getProperty(name) ?: System.getenv(env)

val deps = setting("reg2.deps", "REG2_ANDROID_DEPS")
    ?: throw GradleException("Build the libraries with port/android/deps.sh, then pass their prefix as -Preg2.deps=<prefix>")
val reg2Version = setting("reg2.version", "REG2_VERSION") ?: "0.1.0-dev"
// One APK for every ABI listed: arm64-v8a and armeabi-v7a, or for example -Preg2.abis=x86_64 for an emulator.
val abis = (setting("reg2.abis", "REG2_ANDROID_ABIS") ?: "arm64-v8a,armeabi-v7a").split(",").map { it.trim() }

// libSDL3.so beside the app's own libraries.
val generatedJniLibs = layout.buildDirectory.dir("generated/reg2/jniLibs")
val copySdl = tasks.register<Copy>("copySdl") {
    for (abi in abis) {
        from("$deps/$abi/lib/libSDL3.so") { into(abi) }
    }
    into(generatedJniLibs)
}

// The libraries' licenses (deps.sh) in the APK, as assets/licenses.
val generatedAssets = layout.buildDirectory.dir("generated/reg2/assets")
val copyLicenses = tasks.register<Copy>("copyLicenses") {
    from("$deps/${abis[0]}/licenses")
    into(generatedAssets.map { it.dir("licenses") })
}

// The 3D view's assets (models and atlases, the files port/stage_assets.cmake lists) in the APK, under assets/assets: the desktop build copies them beside
// the binary, on Android the game reads them from the package through SDL's IO (see LoadAtStartup in
// port/renderer/models3d.cpp, which probes "assets/assets/models").
val copy3dAssets = tasks.register<Sync>("copy3dAssets") {
    from(rootProject.file("../../assets/models")) {
        into("models")
        include("cars/car_*.glb", "peds/ped_*.glb", "objects/obj_*.glb", "vegetation/*.glb", "weapons/wpn_*.glb")
        includeEmptyDirs = false
    }
    from(rootProject.file("../../assets/atlases")) {
        into("atlases")
        include("*.rgba", "*.bin")
    }
    from(rootProject.file("../../assets/audio")) { into("audio") }
    // reG2-3D (turn 1031): the fills of the map's open walls (world3d_bake.cpp)
    from(rootProject.file("../../assets/facefills")) {
        into("facefills")
        include("*.csv")
    }
    into(generatedAssets.map { it.dir("assets") })
}

// The model list the game reads instead of listing the folder: one relative path per line, sorted, LF separated.
val writeModelIndex = tasks.register("writeModelIndex") {
    dependsOn(copy3dAssets)
    val indexFile = generatedAssets.map { it.file("assets/models/index.txt") }
    outputs.file(indexFile)
    doLast {
        val modelsDir = indexFile.get().asFile.parentFile
        val relative = modelsDir.walkTopDown()
            .filter { it.isFile && it.extension == "glb" }
            .map { it.relativeTo(modelsDir).invariantSeparatorsPath }
            .sorted()
            .toList()
        indexFile.get().asFile.writeText(relative.joinToString("\n") + if (relative.isEmpty()) "" else "\n")
    }
}

android {
    namespace = "org.reg2"
    // reG2-3D (t775): compile against the newest stable SDK (API 37.2); targetSdk stays 36 for runtime compatibility
    compileSdk = 37
    compileSdkMinor = 2
    buildToolsVersion = "37.0.0"
    // reG2-3D (t771): NDK 29.0.14206865 -> 30.0.16248370
    ndkVersion = "30.0.16248370"

    defaultConfig {
        // reG2-3D: its own id, not upstream reG2's io.github.reG2_project.reG2 — with the shared id a phone that had
        // reG2 (versionCode 1001) refused reG2-3D (100..) as a downgrade ("package appears to be invalid"), and the two
        // could not be installed side by side.
        applicationId = "io.github.kaczi249.reg23d"
        minSdk = (property("reg2.minSdk") as String).toInt()
        targetSdk = 36
        versionName = reg2Version
        // x.y.z as xxyyzz, a release's number above the previous one's.
        val parts = Regex("^(\\d+)\\.(\\d+)\\.(\\d+)").find(reg2Version)?.destructured?.toList()?.map { it.toInt() }
            ?: throw GradleException("reg2.version $reg2Version does not start with x.y.z")
        if (parts[1] > 99 || parts[2] > 99) throw GradleException("reg2.version $reg2Version: y and z must be below 100")
        versionCode = parts[0] * 10000 + parts[1] * 100 + parts[2]
        ndk {
            abiFilters += abis
        }
        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DANDROID_STL=c++_static",
                    "-DGTA2_ANDROID_DEPS=$deps",
                    "-DGTA2_VERSION=$reg2Version",
                )
                // Reproducible: no checkout or library path in the binaries.
                // reG2-3D (docs-3d/UPSTREAM-3D.md): a folder with a space in its name ("GTA 2") broke the flags —
                // CMAKE_C_FLAGS is a space-separated string, so a mapped path with a space is quoted here and stays
                // one argument for the compiler.
                fun prefixMap(from: String, to: String): String =
                    "-ffile-prefix-map=" + (if (from.contains(' ')) "\"$from\"" else from) + "=$to"
                val prefixMaps = listOf(
                    prefixMap(rootProject.file("../..").canonicalPath, "."),
                    prefixMap(File(deps).canonicalPath, "/deps"),
                )
                cFlags += prefixMaps
                cppFlags += prefixMaps
                targets += "gta2"
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            // reG2-3D (t775): CMake 3.31.6 -> 4.4.5
            version = "4.4.5"
        }
    }

    // Release signing from the environment (the CI's secrets): REG2_KEYSTORE (a path), REG2_KEYSTORE_PASSWORD,
    // REG2_KEY_ALIAS and REG2_KEY_PASSWORD, or from port/android/keystore.properties (storeFile, storePassword,
    // keyAlias, keyPassword) that tools/android/android-sign.sh keygen writes beside this project and git ignores — the
    // environment wins. Neither: the release APK is left unsigned.
    val signingProps = Properties().apply {
        val f = rootProject.file("keystore.properties")
        if (f.exists()) f.inputStream().use { load(it) }
    }
    fun signingValue(key: String, env: String): String? =
        System.getenv(env)?.takeIf { it.isNotEmpty() } ?: signingProps.getProperty(key)?.takeIf { it.isNotEmpty() }
    val keystore = signingValue("storeFile", "REG2_KEYSTORE")
    if (keystore != null) {
        signingConfigs.create("release") {
            storeFile = rootProject.file(keystore)
            storePassword = signingValue("storePassword", "REG2_KEYSTORE_PASSWORD")
            keyAlias = signingValue("keyAlias", "REG2_KEY_ALIAS")
            keyPassword = signingValue("keyPassword", "REG2_KEY_PASSWORD")
        }
    }

    buildTypes {
        getByName("release") {
            isMinifyEnabled = false
            // PNGs as committed: aapt2's crunching may differ between machines, which breaks reproducible builds.
            isCrunchPngs = false
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfigs.findByName("release")?.let { signingConfig = it }
        }
        getByName("debug") {
            // The game's own code is the slow part: optimised in the debug APK too.
            externalNativeBuild {
                cmake {
                    arguments += "-DCMAKE_BUILD_TYPE=RelWithDebInfo"
                }
            }
        }
    }

    packaging {
        jniLibs {
            // Uncompressed and page aligned: loaded in place from the APK.
            useLegacyPackaging = false
        }
    }

    lint {
        abortOnError = false
    }

    // No dependency metadata block (encrypted for Google Play): F-Droid and reproducible builds refuse it.
    dependenciesInfo {
        includeInApk = false
        includeInBundle = false
    }
}

// reG2-3D (t771): AGP 9 takes no Provider directories in the sourceSets block — the Variant API lists the same three
// directories (the tasks are wired through preBuild below).
androidComponents {
    onVariants { variant ->
        variant.sources.java?.addStaticSourceDirectory("$deps/${abis[0]}/sdl-java")
        variant.sources.jniLibs?.addStaticSourceDirectory(generatedJniLibs.get().asFile.absolutePath)
        variant.sources.assets?.addStaticSourceDirectory(generatedAssets.get().asFile.absolutePath)
    }
}

tasks.named("preBuild") {
    dependsOn(copySdl, copyLicenses, copy3dAssets, writeModelIndex)
}
