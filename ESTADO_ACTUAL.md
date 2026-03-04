# Estado Actual - SampleGal
**Data: 4 de marzo de 2026**

## Resumo
SampleGal evolucionou ata converterse nun sampler funcional e estable. Hoxe completouse a arquitectura de audio, o sistema de efectos, a xestión de presets e ferramentas de edición de audio (recorte).

## Logros e Características Implementadas
1. **Motor de Audio Nativo Robusto**: 
    - Corrixida a reprodución en modo normal (resampling).
    - Implementada polifonía real mediante suma de buffers (ata 8 voces simultáneas).
    - Soporte completo para RubberBand R3 (Finer engine) con latencia compensada.
    - Sincronización precisa do indicador de posición en todos os modos (ALL/LOOP).
2. **Efectos en Tempo Real**:
    - **Reverb**: Algoritmo de Schroeder (Comb + All-pass) integrado na saída mestra.
    - **Delay**: Liña de retardo con feedback e suavizado de tempo.
    - **Loop Sync**: Sincronización automática do tempo de delay coa lonxitude do bucle actual.
3. **Ferramentas de Edición**:
    - **Tixeiras (Trim)**: Capacidade de recortar a mostra permanentemente segundo os marcadores de bucle para eliminar silencios ou illar sons.
4. **Xestor de Presets**:
    - Sistema de gardado e carga de presets nomeados (Audio PCM + todos os parámetros ADSR/Loop/FX).
    - Persistencia mediante JSON (GSON) e ficheiros PCM privados.
    - Botón de importación directa de ficheiros externos (WAV/MP3/OGG).
5. **Reprodución e Exportación**:
    - **Botón Play (One-shot)**: Comportamento de reprodutor estándar (de principio a fin sen bucle).
    - **Teclado (Gate)**: Comportamento de sampler (respecta bucles e ADSR).
    - **Compartir**: Integración co menú de compartir de Android para enviar as gravacións de saída (WAV estéreo).

## Problemas Coñecidos (Bugs Activos)
- Actualmente non se detectaron fallos críticos. A estabilidade do fío de audio é alta incluso con efectos activos.

## Tarefas Pendentes (Próximos Pasos)
1. **Filtros (VCF)**: Engadir unha sección de filtrado (Low-pass/High-pass) con resonancia.
2. **LFO / Modulación**: Implementar osciladores de baixa frecuencia para modular o pitch ou o filtro.
3. **Mellora do Visor de Onda**: Engadir soporte para zoom máis fluido e visualización de picos pre-calculados para mostras moi longas.

## Historial Recente (4 de marzo 2026)
- **Corrección de Polifonía e Silencio**: Solucionouse o bug que minguaba o son ao tocar varias notas e o silencio en modo sen stretch.
- **Implementación de FX**: Creouse `efectos.h` e integrouse na cadea de renderizado de `MotorAudio`.
- **Trim e Presets**: Engadiuse a funcionalidade de recorte permanente e o diálogo de xestión de presets con interface retro.
- **Android Sharing**: Migrouse o sistema de gardado de ficheiros para permitir compartir os Renders directamente dende a app.
