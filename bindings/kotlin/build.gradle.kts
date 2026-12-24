plugins {
    kotlin("jvm") version "1.9.25"
}

group = "dev.draconis"
version = "0.1.0"

repositories {
    mavenCentral()
}

java {
    toolchain {
        languageVersion.set(JavaLanguageVersion.of(21))
    }
}

tasks.withType<JavaCompile>().configureEach {
    sourceCompatibility = "21"
    targetCompatibility = "21"
}

tasks.withType<org.jetbrains.kotlin.gradle.tasks.KotlinCompile>().configureEach {
    kotlinOptions {
        jvmTarget = "21"
    }
}

dependencies {
    testImplementation(kotlin("test"))
}

val repoRoot = project.projectDir.resolve("../..").canonicalFile
val dracLibDir = File(System.getenv("DRACONIS_LIB_DIR") ?: repoRoot.resolve("out/lib").path).canonicalFile
val dracIncludeDir = File(System.getenv("DRACONIS_INCLUDE_DIR") ?: repoRoot.resolve("c-api/include").path).canonicalFile
val javaHome = File(System.getenv("JAVA_HOME") ?: System.getProperty("java.home"))
val osName = System.getProperty("os.name").lowercase()
val jniPlatformDir = when {
    osName.contains("mac") -> "darwin"
    osName.contains("win") -> "win32"
    else -> "linux"
}
val jniLibDir = layout.buildDirectory.dir("jni").get().asFile
val jniLibName = when {
    osName.contains("mac") -> "libdraconis_jni.dylib"
    osName.contains("win") -> "draconis_jni.dll"
    else -> "libdraconis_jni.so"
}
val cc = System.getenv("CC") ?: "cc"

val buildJni by tasks.registering(Exec::class) {
    val source = projectDir.resolve("src/main/cpp/draconis_jni.c")
    inputs.file(source)
    inputs.file(dracIncludeDir.resolve("draconis_c.h"))
    outputs.file(jniLibDir.resolve(jniLibName))
    doFirst { jniLibDir.mkdirs() }
    commandLine(
        cc,
        "-shared", "-fPIC", "-O2", "-Wall", "-Wextra",
        "-I${javaHome.resolve("include")}",
        "-I${javaHome.resolve("include").resolve(jniPlatformDir)}",
        "-I$dracIncludeDir",
        source.absolutePath,
        "-L$dracLibDir",
        "-ldraconis_c",
        "-Wl,-rpath,$dracLibDir",
        "-o", jniLibDir.resolve(jniLibName).absolutePath
    )
}

val runExample by tasks.registering(JavaExec::class) {
    group = "application"
    description = "Run Kotlin example (like other bindings)"
    dependsOn("classes", buildJni)

    mainClass.set("draconis.examples.MainKt")
    classpath = sourceSets["main"].runtimeClasspath
    jvmArgs("-Djava.library.path=$jniLibDir")
}

tasks.test {
    dependsOn(buildJni)
    jvmArgs("-Djava.library.path=$jniLibDir")
}
