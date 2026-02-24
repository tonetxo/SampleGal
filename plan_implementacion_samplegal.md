# SampleGal — Plan de Implementación

Sampler de audio profesional para Android, con motor nativo en C++ (Oboe), interface en Kotlin/Compose integramente en galego, e deseño visual vintage inspirado no mockup proporcionado.

![Mockup de referencia](/home/tonetxo/.gemini/antigravity/brain/e8c8e4c9-d0b0-429d-8692-a190e52e16bb/interface.png)

---


## Proposed Changes

### Compoñente 1: Scaffolding do Proxecto

Crear un proxecto Android nativo con soporte CMake/NDK para C++ e Jetpack Compose para a UI.

#### [NEW] Estrutura base do proxecto

```
SampleGal/
├── app/
│   ├── build.gradle.kts           # Deps: Compose, Oboe
│   ├── src/main/
│   │   ├── cpp/
│   │   │   ├── CMakeLists.txt     # Build nativo
│   │   │   ├── motor_audio.h      # Cabeceira do motor
│   │   │   ├── motor_audio.cpp    # Implementación Oboe
│   │   │   ├── voz_sampler.h      # Voz individual
│   │   │   ├── voz_sampler.cpp
│   │   │   ├── gravacion.h        # Captura de audio
│   │   │   ├── gravacion.cpp
│   │   │   └── ponte_jni.cpp      # Funcións JNI
│   │   ├── assets/
│   │   │   └── GALICIADIARIO1922-Regular.otf # Fonte para o título
│   │   ├── java/com/samplegal/
│   │   │   ├── MainActivity.kt
│   │   │   ├── MotorAudioNativo.kt      # Wrapper JNI
│   │   │   ├── ui/
│   │   │   │   ├── tema/
│   │   │   │   │   ├── Cor.kt           # Paleta vintage
│   │   │   │   │   ├── Tipo.kt          # Tipografía
│   │   │   │   │   └── Tema.kt          # MaterialTheme
│   │   │   │   ├── PantallaSampler.kt   # Pantalla principal
│   │   │   │   ├── BarraSuperior.kt     # Power, VU, controis
│   │   │   │   ├── VisorOnda.kt        # Visualizador forma de onda central con loop
│   │   │   │   ├── SelectorOnda.kt     # Botóns tipo de onda
│   │   │   │   └── TecladoMusical.kt   # Piano en pantalla inferior
│   │   │   └── ficheiros/
│   │   │       └── XestorFicheiros.kt   # SAF integration
│   │   └── res/
│   │       ├── drawable/                # Iconas
│   │       └── values/strings-gl.xml    # Strings en galego
├── build.gradle.kts                     # Proxecto raíz
├── settings.gradle.kts
└── gradle/
```

---

### Compoñente 2: Motor de Audio C++ (Oboe)

O núcleo de audio nativo, responsable da reprodución, gravación e procesamento DSP.

#### [NEW] [motor_audio.h](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/cpp/motor_audio.h)

Clase `MotorAudio` que implementa `oboe::AudioStreamCallback`:
- Xestión do fluxo de saída (reprodución) e entrada (gravación)
- Pool de voces (`VozSampler`) con polifonía (8 voces)
- Mezclador que suma as saídas de todas as voces activas
- Parámetros globais: volume mestre, ton base, intensidade

#### [NEW] [voz_sampler.h](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/cpp/voz_sampler.h) / [voz_sampler.cpp](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/cpp/voz_sampler.cpp)

Cada `VozSampler` xestiona:
- Buffer de mostra cargada (PCM float32)
- Reprodución con velocidade variable (pitch shifting via resampling)
- Puntos de bucle (`inicio_bucle`, `fin_bucle`) con crossfade configurable
- Estados: `LIBRE`, `ATACANDO`, `MANTEMENTO`, `LIBERANDO`
- Xerador de formas de onda básicas (serra, cadrada, triángulo, seno) para o modo sintetizador

#### [NEW] [gravacion.h](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/cpp/gravacion.h) / [gravacion.cpp](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/cpp/gravacion.cpp)

- Buffer circular para captura desde o micrófono vía Oboe input stream
- Control de estado: `PREPARADA`, `GRAVANDO`, `REMATADA`
- Conversión do buffer gravado a mostra reproducible

---

### Compoñente 3: Ponte JNI

#### [NEW] [ponte_jni.cpp](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/cpp/ponte_jni.cpp)

```cpp
// Funcións expostas a Kotlin
extern "C" {
    // Ciclo de vida
    void Java_com_samplegal_MotorAudioNativo_inicializar(JNIEnv*, jobject);
    void Java_com_samplegal_MotorAudioNativo_liberar(JNIEnv*, jobject);
    
    // Reprodución
    void Java_com_samplegal_MotorAudioNativo_reproducirNota(JNIEnv*, jobject, jint nota);
    void Java_com_samplegal_MotorAudioNativo_deterNota(JNIEnv*, jobject, jint nota);
    
    // Gravación
    void Java_com_samplegal_MotorAudioNativo_iniciarGravacion(JNIEnv*, jobject);
    void Java_com_samplegal_MotorAudioNativo_deterGravacion(JNIEnv*, jobject);
    
    // Parámetros
    void Java_com_samplegal_MotorAudioNativo_definirTon(JNIEnv*, jobject, jfloat);
    void Java_com_samplegal_MotorAudioNativo_definirIntensidade(JNIEnv*, jobject, jfloat);
    void Java_com_samplegal_MotorAudioNativo_definirFormaOnda(JNIEnv*, jobject, jint);
    
    // Ficheiros
    void Java_com_samplegal_MotorAudioNativo_cargarMostra(JNIEnv*, jobject, jstring ruta);
}
```

#### [NEW] [MotorAudioNativo.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/MotorAudioNativo.kt)

Wrapper Kotlin con `external fun` e carga da biblioteca nativa:

```kotlin
object MotorAudioNativo {
    init { System.loadLibrary("samplegalaudio") }
    
    external fun inicializar()
    external fun liberar()
    external fun reproducirNota(nota: Int)
    external fun deterNota(nota: Int)
    external fun iniciarGravacion()
    external fun deterGravacion()
    external fun definirTon(ton: Float)
    external fun definirIntensidade(intensidade: Float)
    external fun definirFormaOnda(tipo: Int)
    external fun cargarMostra(ruta: String)
}
```

---

### Compoñente 4: Interface de Usuario (Jetpack Compose)

Deseño vintage inspirado no mockup, con cores escuras e acentos ámbar/ouro.

#### [NEW] [Cor.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/ui/tema/Cor.kt)

Paleta extraída do mockup:

| Rol | Cor | Hex |
|-----|-----|-----|
| Fondo principal | Marrón moi escuro | `#3B2415` |
| Fondo secundario | Marrón escuro | `#2A1A0E` |
| Acento primario | Ámbar/ouro | `#D4A830` |
| Acento secundario | Laranxa cálida | `#E8862A` |
| Texto primario | Ouro claro | `#E8C860` |
| Texto secundario | Ámbar suave | `#B89040` |
| Bordo activo | Ámbar brillante | `#D4A830` |
| Superficie control | Gris escuro | `#4A3828` |

#### [NEW] [Tipo.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/ui/tema/Tipo.kt)

Tipografías retro/vintage: a fonte local **GALICIADIARIO1922-Regular.otf** para o título "SampleGal", e **Courier Prime** ou **IBM Plex Mono** para controis.

#### [NEW] [PantallaSampler.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/ui/PantallaSampler.kt)

Layout vertical principal (`Column`):
1. **Título** — "SampleGal" na tipografía `GALICIADIARIO1922-Regular.otf`
2. **Barra superior** — Power, VU meter, iconas de acción
3. **Visor de onda** — Área táctil grande no centro (onde antes estaba o XY pad) para ver a onda, marcadores de loop, zoom e pan.
4. **Controis de parámetros** — Dropdowns X/Y (se seguen sendo necesarios ou substituídos os controis, manteremos algúns axustes aquí).
5. **Selector de onda** — 5 botóns de forma de onda
6. **Teclado musical** — Piano na parte inferior.

#### [NEW] [BarraSuperior.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/ui/BarraSuperior.kt)

Barra con:
- **Botón power** — Cadrado gris con icona ⏻, activa/desactiva o motor
- **VU meter** — Semicírculo con agulla analóxica animada, bordo ámbar
- **Iconas** — Cortar (✂), gravar (⏺), carpeta (📁), reproducir (▶)

#### [NEW] [VisorOnda.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/ui/VisorOnda.kt)

- Canvas grande no centro (recuadro laranxa do mockup) con bordo ámbar
- Debuxo da forma de onda actual (liña ámbar sobre fondo escuro)
- Xestos: `beliscar` para zoom, `arrastrar` para pan
- Interacción para establecer marcadores de loop (`inicio_bucle`, `fin_bucle`)
- Substitúe ao XY Pad anterior.

#### [NEW] [TecladoMusical.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/ui/TecladoMusical.kt)

- Piano dunha oitava+ con teclas brancas e negras
- Cada tecla envía `reproducirNota(nota)` via JNI
- Multitouch para acordes

---

### Compoñente 5: Xestión de Ficheiros

#### [NEW] [XestorFicheiros.kt](file:///home/tonetxo/Desenvolvemento/SampleGal/app/src/main/java/com/samplegal/ficheiros/XestorFicheiros.kt)

- `ActivityResultContract` para abrir ficheiros de audio (WAV, OGG, MP3)
- Función `gardarMostra()` para exportar a mostra gravada
- Integración con Storage Access Framework

---

## Verification Plan

### Build e Compilación
```bash
# Desde a raíz do proxecto
./gradlew assembleDebug
```
Verificar que compila sen erros tanto a parte Kotlin como a C++ (NDK).

### Tests Unitarios
```bash
./gradlew test
```
- Test de `VozSampler`: verificar que xera formas de onda correctas (serra, cadrada, etc.)
- Test de `MotorAudio`: verificar inicialización e liberación de recursos
- Test de crossfade: verificar transición suave nos puntos de bucle

### Verificación Manual (Usuario)

> [!NOTE]
> Dado que trátase dunha app Android con audio nativo, moitas funcionalidades requiren probas nun dispositivo real ou emulador.

1. **Instalar no dispositivo/emulador:** `./gradlew installDebug`
2. **Verificar UI:** Comprobar que a interface coincide co mockup (cores, disposición, tipografía)
3. **Probar Visor de onda:** Establecer marcadores de loop, arrastrar para pan e beliscar para zoom.
4. **Probar selector de onda:** Seleccionar cada forma e verificar que soa diferente.
5. **Probar gravación:** Gravar un clip curto e verificalo no visor de onda central.
6. **Probar teclado:** Tocar varias notas na parte inferior e verificar polifonía.
7. **Probar carga de ficheiro:** Usar o botón carpeta para cargar un WAV.
