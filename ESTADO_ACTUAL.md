# Estado Actual - SampleGal
**Data: 1 de marzo de 2026**

## Resumo
SampleGal é un sampler musical en desenvolvemento nativo para Android (Kotlin + C++). O seu obxectivo é ofrecer carga de mostras, control de envolventes (ADSR), bucles (loops) e modificación do ton (pitch-shifting) con preservación da duración da mostra.

## Logros e Características Implementadas
1. **Motor de Audio Nativo (Oboe/C++)**: A aplicación usa a API de baixo nivel Oboe para renderizar audio estéreo en tempo real sen latencia.
2. **Control MIDI (Polyphony)**: A clase `MotorAudio` xestiona de forma dinámica un pool de voces (`VozSampler`) para permitir tocar acordes con distintas velocidades.
3. **Mestura e ADSR**: O son interpólase mentres se calcula cun envolvente ADSR suave que xestiona o ataque e decaída dos sons ao premer/soltar o teclado.
4. **Looping e Crossfade Sen Clics**: O sistema permite definir puntos de bucle (Loop Start / Loop End). Ao chegar ao final do bucle, execútase
    - Equal-Gain Crossfade (v2) para bucles sen clics.
    - RubberBand R2 (Faster engine) para pitch shift sen cambio de tempo.
    - Arquitectura **Ping-Pong** para TimeStretch (manexo de latencia e transicións suaves).
    - **Seguridade en Tempo Real**: Eliminadas alocacións de memoria (malloc) no fío de audio mediante pre-alocación controlada.
    - **Sincronización Robusta**: Implementada comunicación non bloqueante entre JNI e o fío de audio para carga de mostras.
un *Equal-Gain Crossfade* lineal co audio previo ao punto de inicio, garantindo unha transición 100% continua sen clics nin Modulación de Amplitude.
5. **Pitch-Shifting con preservación temporal (RubberBand)**: Integrado o estándar da industria **RubberBand**. Optimizado para Android móbil usando o motor R2 (Faster)
    - Nomenclatura unificada en Galego (Gravación/Saída) en toda a capa nativa e UI.
    - UI sincronizada co motor mediante banderas atómicas (eliminados `delay` harcodeados).
e desactivando o suavizado, garantindo o cumprimento dos prazos reais de CPU sen under-runs.
6. **Interface Gráfica (Jetpack Compose)**: Interface limpa con visor de forma de onda, controis superiores compactos e botóns de gravación estéreo de saída (REC OUT) para depuración.

## Problemas Coñecidos (Bugs Activos)
A arquitectura de audio estéreo principal estabilizouse e os artefactos foron eliminados en gran medida. Actualmente non hai fallos críticos de reprodución de audio identificados.

## Tarefas Pendentes (Próximos Pasos)
1. **ADSR e Reverb**: Finalizar a implementación completa da envolvente ADSR e engadir un efecto de **Reverb** para darlle profundidade ao son.
2. **Refinar a xestión de ADSR/Release** cando o stretch está activo para evitar posibles cortes abruptos en notas longas ao soltar a tecla.
3. **Implementación de LFO/Moduladores** e a sección de filtros (VCF) planeados para o deseño de SampleGal.
3. **Persistencia**: Gardar os proxectos (mostras, puntos de loop e parámetros ADSR) cargados localmente de forma permanente entre sesións.
4. **Modo de reprodución de bucle avanzado**: Crear o conmutador de modo para decidir se tocar a mostra completa ata o bucle (ALL) ou tocar exclusivamente dentro dos puntos do bucle (LOOP).

## Historial Recente
- **Depuración e Seguridade en Tempo Real**: Elimináronse alocacións de memoria (mallocs/vector::resize) do fío principal de audio (callback), asegurando a prioridade do planificador C++ aliñando os buffers de Oboe ao *FramesPerBurst* recomendado polo hardware nativo do móbil.
- **Correccións en Crossfade e Voice Stealing**: Cambiouse o crossfade a *Equal-Power* (cos/sin) para evitar a perda de enerxía e clics nos armónicos agudos. Implementouse un sistema de roubo suave de voces (*soft voice stealing*) con fade-out asíncrono e un ataque (attack) suavizado, garantindo a ausencia de clics ao tocar notas rápidas consecutivas. Elimináronse tamén as alocacións de memoria residuais do proceso RubberBand no fío de audio.
- **RubberBand R2**: Revertiuse RubberBand ao motor *Faster* (con *SmoothingOff*) para evitar o estrangulamento de CPU que causaba XRuns durante a reprodución directa a pesar da integridade do son orixinal.
- **Deseño Steampunk e VUMeter Analóxico**: Portouse o esquema de cores *Steampunk* da aplicación GalVoder, e substituíronse os botóns por compoñentes interactivos optimizados de Jetpack Compose con *Material Icons*. Ademais, integrouse a monitorización dinámica do nivel de entrada de micrófono no fluxo C++ (Oboe), mostrándoa xunto cunha escala pseudo-logarítmica na nova agulla analóxica da interface para mellorar a utilidade e resposta visual durante as gravacións.
