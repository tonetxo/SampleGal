# ESTADO ACTUAL DO PROXECTO: SampleGal

*Data da actualización: febreiro de 2026*

## Resumo
SampleGal é un sampler musical en desenvolvemento nativo para Android (Kotlin + C++). O seu obxectivo é ofrecer carga de mostras, control de envolventes (ADSR), bucles (loops) e modificación do ton (pitch-shifting) con preservación da duración da mostra.

## Logros e Características Implementadas
1. **Motor de Audio Nativo (Oboe/C++)**: A aplicación usa a API de baixo nivel Oboe para renderizar audio estéreo en tempo real sen latencia.
2. **Control MIDI (Polyphony)**: A clase `MotorAudio` xestiona de forma dinámica un pool de voces (`VozSampler`) para permitir tocar acordes con distintas velocidades.
3. **Mestura e ADSR**: O son interpólase mentres se calcula cun envolvente ADSR suave que xestiona o ataque e decaída dos sons ao premer/soltar o teclado.
4. **Looping e Crossfade**: O sistema permite definir puntos de bucle (Loop Start / Loop End). Cando o cabezal chega ao final do bucle, salta ao inicio usando un *Equal-Power Crossfade* de 20ms para mesturar os extremos e disimular o corte na onda.
5. **Pitch-Shifting con preservación temporal (RubberBand)**: Substituiuse a versión manual de WSOLA polo estándar da industria, **RubberBand** (xunto a KissFFT). Isto permite variar a entonación da nota respectando a duración orixinal da mostra usando o botón **STRETCH** da interface principal.
6. **Interface Gráfica (Jetpack Compose)**: Interface limpa con visor de forma de onda, controis superiores compactos e un teclado para disparar notas directamente aplicadas ao `MotorAudioNativo` en C++.

## Problemas Coñecidos (Bugs Activos)
Aínda que a calidade tonal é agora óptima coa afinación "R3 Clean" (sen formantes), *aínda existen algúns pequenos "clics" de audio audibles* nalgúns puntos críticos, probablemente no empalme ou retroalimentación das mostras durante a reprodución acelerada, ou cando se rematan os buffers da voz. 

## Tarefas Pendentes (Próximos Pasos)
1. **Eliminar os clics residuais**: Analizar a transición de buffers en `VozSampler.cpp` e a sincronización exacta entre a lectura de bucles nativa e a alimentación de RubberBand.
2. **Refinar a xestión de ADSR/Release** cando o stretch está activo para evitar cortes abruptos.
3. **Implementación de LFO/Filtros** (opcional, baseado nos requisitos seguintes de SampleGal).
4. **Xestión de ficheiros locais**: Guardar proxectos/mostras cargadas e o seu estado de loops de forma permanente entre sesións.

## Historial Recente
- Eliminouse WSOLA caseiro polo uso intensivo da CPU e as distorsións de fase (ruído metálico).
- Compilouse KissFFT e RubberBand de forma estática no NDK por CMake, configurado exclusivamente con `-DUSE_BQRESAMPLER` e sen fíos (para lixeireza en móbiles).
