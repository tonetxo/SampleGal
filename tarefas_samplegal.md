# SampleGal — Tarefas de Implementación

## 1. Planificación
- [x] Ler especificación `SampleGal.md` e mockup `interface.png`
- [x] Crear plan de implementación detallado
- [x] Aprobación do usuario e axustes de layout

## 2. Scaffolding do Proxecto Android
- [x] `settings.gradle.kts` + `build.gradle.kts` raíz
- [x] `app/build.gradle.kts` (Compose, Oboe, Material3, CMake/NDK)
- [x] `gradle/libs.versions.toml` — catálogo de versións
- [x] `AndroidManifest.xml` — permisos audio/micrófono/SAF
- [x] `res/values/strings.xml` — strings en galego
- [x] `res/values/themes.xml` — tema XML base
- [x] Fonte `galiciadiario1922_regular.otf` en `res/font/`

## 3. Motor de Audio C++ (Oboe)
- [x] `motor_audio.h/.cpp` — init Oboe LowLatency, mestura de voces, VU meter
- [x] `voz_sampler.h/.cpp` — ADSR, xeración de formas de onda, resampling/pitch, bucle+crossfade
- [x] `gravacion.h/.cpp` — captura mono Oboe, buffer dinámico, detención automática
- [x] `CMakeLists.txt` — enlaza Oboe (prefab), android, log, OpenSLES

## 4. Ponte JNI
- [x] `ponte_jni.cpp` — ciclo de vida, notas, gravación, parámetros, cargarMostra, nivelVU
- [x] `MotorAudioNativo.kt` — wrapper Kotlin con `external fun`
- [x] **Nova JNI:** `cargarMostraPCM` para recibir audio xa decodificado dende Kotlin.

## 5. Interface de Usuario (Jetpack Compose)
- [x] `Cor.kt` — paleta vintage marrón/ámbar
- [x] `Tipo.kt` — GALICIADIARIO1922 + IBM Plex Mono
- [x] `Tema.kt` — Material3 darkColorScheme vintage
- [x] `BarraSuperior.kt` — power, VU meter analóxico animado, iconas acción
- [x] `VisorOnda.kt` — Canvas PCM, marcadores de bucle, zoom/pan por xestos
- [x] `SelectorOnda.kt` — 5 botóns forma de onda
- [x] `TecladoMusical.kt` — piano multitouch 13 teclas (Do4–Do5)
- [x] `PantallaSampler.kt` — layout principal, estado integrado, chamadas JNI
- [x] `MainActivity.kt` — permisos, SAF launcher, ciclo de vida

## 6. Xestión de Ficheiros
- [x] `XestorFicheiros.kt` — SAF, exportar WAV (cabeceiras RIFF, PCM 16-bit mono)
- [x] `DecodificadorAudio.kt` — Soporte nativo universal (MP3, WAV, OGG, AAC) usando MediaExtractor+MediaCodec. Fai mixdown a PCM mono float32 automático no hilo IO.

## 7. Verificación
- [ ] `./gradlew assembleDebug` sen erros (require Android NDK + SDK)
- [ ] Test manual: UI visible e interactiva no dispositivo
