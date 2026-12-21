plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.kapt")
}

android {
    namespace = "com.ocrpro.app"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.ocrpro.app"
        minSdk = 26
        targetSdk = 35
        versionCode = 7
        versionName = "0.7.0"
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++20"
                arguments += listOf("-DANDROID_STL=c++_shared")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    // Stage 7 personal signing: a fixed keystore is checked in so every CI/local build
    // (debug and release) shares one signature and installs as an in-place upgrade.
    // It is a personal-research key only — not for public store distribution.
    // Environment variables (OCRPRO_KEYSTORE / _PASSWORD / _ALIAS / _KEY_PASSWORD)
    // still override it for a private release key when configured.
    signingConfigs {
        create("personal") {
            storeFile = file("../keystore/ocrpro-personal.jks")
            storePassword = "ocrpro-personal-2026"
            keyAlias = "ocrpro"
            keyPassword = "ocrpro-personal-2026"
        }
        create("release") {
            val storePath = System.getenv("OCRPRO_KEYSTORE")
            if (!storePath.isNullOrBlank()) {
                storeFile = file(storePath)
                storePassword = System.getenv("OCRPRO_KEYSTORE_PASSWORD")
                keyAlias = System.getenv("OCRPRO_KEY_ALIAS")
                keyPassword = System.getenv("OCRPRO_KEY_PASSWORD")
            }
        }
    }
    buildTypes {
        debug {
            signingConfig = signingConfigs.getByName("personal")
        }
        release {
            isMinifyEnabled = false
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            val storePath = System.getenv("OCRPRO_KEYSTORE")
            signingConfig = if (!storePath.isNullOrBlank()) {
                signingConfigs.getByName("release")
            } else {
                signingConfigs.getByName("personal")
            }
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
    buildFeatures {
        compose = true
    }
    composeOptions {
        kotlinCompilerExtensionVersion = "1.5.15"
    }
    packaging {
        jniLibs.useLegacyPackaging = true
    }
    sourceSets["main"].assets.srcDir("../../../ml/models")
    testOptions {
        unitTests.isIncludeAndroidResources = true
        unitTests.all {
            // Optional screenshot output dir (JVM-rendered UI evidence, stage 7).
            System.getProperty("ocrpro.screenshotDir")?.let { dir ->
                it.systemProperty("ocrpro.screenshotDir", dir)
            }
        }
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.09.03")
    implementation(composeBom)
    implementation("androidx.core:core-ktx:1.13.1")
    implementation("androidx.activity:activity-compose:1.9.2")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.6")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-tooling-preview")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.material:material-icons-extended")
    implementation("androidx.documentfile:documentfile:1.0.1")
    implementation("com.microsoft.onnxruntime:onnxruntime-android:1.22.0")
    implementation("androidx.room:room-runtime:2.6.1")
    implementation("androidx.room:room-ktx:2.6.1")
    kapt("androidx.room:room-compiler:2.6.1")
    implementation("androidx.work:work-runtime-ktx:2.9.1")
    debugImplementation("androidx.compose.ui:ui-tooling")
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.robolectric:robolectric:4.14.1")
    testImplementation("androidx.compose.ui:ui-test-junit4")
    debugImplementation("androidx.compose.ui:ui-test-manifest")
}
