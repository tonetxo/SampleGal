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

## 7. Verificación e Correccións de Android Studio
- [x] Corrección do gradle-wrapper a `9.2.1` e AGP a `9.0.1` xunto con Kotlin `2.2.10`
- [x] Inclusión do plugin `foojay-resolver-convention`
- [x] Resolución de iconas en `AndroidManifest.xml`
- [x] Correccións de API en `PantallaSampler.kt` e cálculo con `LocalDensity` en `TecladoMusical.kt`
- [x] Cambio de `ibmplexmono` a `galiciadiario1922_regular` en `MonoFont`
- [x] **Commit Inicial en Git** creado co código base unificado e compilable

## 8. Seguintes Pasos
- [ ] Implementar acción de cortar (`onCortar`) en UI para xerar mostras ao voo
- [ ] Conectar os marcadores de loop da onda do Canvas á reprodución real do motor
- [ ] Limpeza xeral e axustes finos
