import java.net.URI
import java.security.MessageDigest
import java.util.zip.ZipInputStream

plugins {
    id("com.android.application")
}

// Automatically fetch the official SDL3 Android Prefab AAR if not cached locally
val sdlVersion = "3.4.22"
val sdlZipUrl = "https://github.com/libsdl-org/SDL/releases/download/release-$sdlVersion/SDL3-devel-$sdlVersion-android.zip"
val sdlZipSha256 = "803fe14168ce74c638b16a1188d845e893cc52f934795af4cd934861907c3907"
val sdlAarName = "SDL3-$sdlVersion.aar"
val sdlLibsDir = file("libs")
val sdlAarFile = file("libs/$sdlAarName")

if (!sdlAarFile.exists()) {
    logger.lifecycle("Downloading official SDL3 Android AAR ($sdlVersion)...")
    sdlLibsDir.mkdirs()
    val tmpZip = file("${layout.buildDirectory.get().asFile}/tmp/SDL3-devel-$sdlVersion-android.zip")
    tmpZip.parentFile.mkdirs()
    URI(sdlZipUrl).toURL().openStream().use { input ->
        tmpZip.outputStream().use { output -> input.copyTo(output) }
    }
    val digest = MessageDigest.getInstance("SHA-256")
    tmpZip.inputStream().use { input ->
        val buf = ByteArray(8192)
        while (true) {
            val n = input.read(buf)
            if (n <= 0) break
            digest.update(buf, 0, n)
        }
    }
    val gotSha = digest.digest().joinToString("") { "%02x".format(it) }
    if (!gotSha.equals(sdlZipSha256, ignoreCase = true)) {
        tmpZip.delete()
        throw GradleException("SDL3 Android zip SHA-256 mismatch: expected $sdlZipSha256, got $gotSha")
    }
    var extracted = false
    ZipInputStream(tmpZip.inputStream()).use { zis ->
        while (true) {
            val entry = zis.nextEntry ?: break
            if (entry.name == sdlAarName) {
                sdlAarFile.outputStream().use { out -> zis.copyTo(out) }
                extracted = true
                break
            }
        }
    }
    tmpZip.delete()
    if (!extracted) {
        throw GradleException("Failed to extract $sdlAarName from $sdlZipUrl")
    }
    logger.lifecycle("Cached $sdlAarFile")
}

val propVersionName = providers.gradleProperty("versionName").orNull
val propVersionCode = providers.gradleProperty("versionCode").orNull?.toIntOrNull()

val ksPath = System.getenv("ANDROID_KEYSTORE_PATH")
val ksPassword = System.getenv("ANDROID_KEYSTORE_PASSWORD")
val ksAlias = System.getenv("ANDROID_KEY_ALIAS")
val ksKeyPassword = System.getenv("ANDROID_KEY_PASSWORD")
val hasReleaseKeystore = !ksPath.isNullOrBlank()
    && file(ksPath).isFile
    && !ksPassword.isNullOrBlank()
    && !ksAlias.isNullOrBlank()
    && !ksKeyPassword.isNullOrBlank()

android {
    namespace = "com.snakesdecomp.android"
    compileSdk = 35
    ndkVersion = "27.3.13750724"

    defaultConfig {
        applicationId = "com.snakesdecomp.android"
        minSdk = 24
        targetSdk = 35
        versionCode = propVersionCode ?: 100
        versionName = propVersionName ?: "0.1.0"

        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }

        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DANDROID_STL=none",
                    "-DFETCHCONTENT_BASE_DIR=${project.rootDir.absolutePath}/.cmake-deps"
                )
            }
        }
    }

    signingConfigs {
        if (hasReleaseKeystore) {
            create("release") {
                storeFile = file(ksPath!!)
                storePassword = ksPassword
                keyAlias = ksAlias
                keyPassword = ksKeyPassword
                enableV1Signing = false
                enableV2Signing = true
                enableV3Signing = true
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = if (hasReleaseKeystore) {
                logger.lifecycle("Signing release APK with configured release keystore.")
                signingConfigs.getByName("release")
            } else {
                logger.lifecycle("No release keystore configured; signing release APK with debug fallback key.")
                signingConfigs.getByName("debug")
            }
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
        debug {
            isDebuggable = true
        }
    }

    buildFeatures {
        prefab = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = "3.31.6"
        }
    }

    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }
}

dependencies {
    implementation(files("libs/$sdlAarName"))
    implementation("androidx.appcompat:appcompat:1.7.0")
    implementation("com.google.android.material:material:1.12.0")
    implementation("androidx.documentfile:documentfile:1.0.1")
}
