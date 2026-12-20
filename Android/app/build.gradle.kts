import java.io.FileInputStream
import java.util.Properties

plugins {
    alias(libs.plugins.android.application)
}

// MQTT settings come from local.properties (git-ignored). The defaults below
// are generic demo values shared with MCU_S3/src/secrets.example.h.
val localProps = Properties().apply {
    val file = rootProject.file("local.properties")
    if (file.exists()) FileInputStream(file).use { load(it) }
}

fun localValue(key: String, fallback: String): String =
    localProps.getProperty(key) ?: fallback

android {
    namespace = "com.example.pockettermchat"
    compileSdk {
        version = release(37)
    }

    defaultConfig {
        applicationId = "com.example.pockettermchat"
        minSdk = 24
        targetSdk = 37
        versionCode = 2
        versionName = "1.1"

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"

        buildConfigField("String", "MQTT_HOST", "\"${localValue("mqtt.host", "broker.emqx.io")}\"")
        buildConfigField("int", "MQTT_PORT", localValue("mqtt.port", "1883"))
        buildConfigField("String", "TOPIC_GROUP", "\"${localValue("mqtt.topic.group", "homebuddy/demo/all")}\"")
        buildConfigField("String", "TOPIC_PRIVATE_YI", "\"${localValue("mqtt.topic.private.yi", "homebuddy/demo/private-a")}\"")
        buildConfigField("String", "TOPIC_PRIVATE_RONG", "\"${localValue("mqtt.topic.private.rong", "homebuddy/demo/private-b")}\"")
    }

    // 一部手机只装一个家人账号：四个 flavor 各生成一个独立 APK。
    flavorDimensions += "member"
    productFlavors {
        create("zhengyi") {
            dimension = "member"
            applicationIdSuffix = ".zhengyi"
            versionNameSuffix = "-zy"
            buildConfigField("String", "MEMBER_NAME", "\"ZhengYi\"")
            resValue("string", "app_name", "暖家 · ZY")
        }
        create("zhengrong") {
            dimension = "member"
            applicationIdSuffix = ".zhengrong"
            versionNameSuffix = "-zr"
            buildConfigField("String", "MEMBER_NAME", "\"ZhengRong\"")
            resValue("string", "app_name", "暖家 · ZR")
        }
        create("xiangchen") {
            dimension = "member"
            applicationIdSuffix = ".xiangchen"
            versionNameSuffix = "-xc"
            buildConfigField("String", "MEMBER_NAME", "\"XiangChen\"")
            resValue("string", "app_name", "暖家 · XC")
        }
        create("weichen") {
            dimension = "member"
            applicationIdSuffix = ".weichen"
            versionNameSuffix = "-wc"
            buildConfigField("String", "MEMBER_NAME", "\"WeiChen\"")
            resValue("string", "app_name", "暖家 · WC")
        }
    }

    buildFeatures {
        buildConfig = true
        resValues = true
    }

    buildTypes {
        release {
            optimization {
                enable = true
                packageScope = setOf("androidx.**", "kotlin.**", "kotlinx.**")
            }
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
}

dependencies {
    implementation(libs.androidx.activity.ktx)
    implementation(libs.androidx.appcompat)
    implementation(libs.androidx.constraintlayout)
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.recyclerview)
    implementation(libs.material)
    implementation(libs.paho.mqtt)
    testImplementation(libs.junit)
    androidTestImplementation(libs.androidx.espresso.core)
    androidTestImplementation(libs.androidx.junit)
}
