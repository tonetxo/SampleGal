package com.samplegal

/**
 * Wrapper Kotlin para o motor de audio nativo (C++ / Oboe).
 * Todas as funcións son nativas (JNI) agás as de ciclo de vida da Activity.
 */
object MotorAudioNativo {

    init {
        System.loadLibrary("samplegalaudio")
    }

    // ── Ciclo de vida ─────────────────────────────────────────────────────────

    /** Inicializa o motor de audio e o fluxo Oboe de baixa latencia */
    external fun inicializar()

    /** Libera todos os recursos de audio */
    external fun liberar()

    /** Indica se o motor está inicializado e con fluxos abertos */
    external fun estaInicializado(): Boolean

    /** Indica se hai unha transferencia de mostra PCM en curso ao fío de audio */
    external fun estaMostraPendente(): Boolean

    // ── Reprodución ───────────────────────────────────────────────────────────

    /** Activa a nota MIDI indicada (0–127). O parámetro conBucle indica se debe repetir. */
    external fun reproducirNota(nota: Int, conBucle: Boolean = true)

    /** Desactiva a nota MIDI indicada */
    external fun deterNota(nota: Int)

    // ── Gravación ─────────────────────────────────────────────────────────────

    /** Inicia a captura de audio desde o micrófono */
    external fun iniciarGravacion()

    /** Detén a gravación e transfire o gravado como mostra reproducible */
    external fun deterGravacion()

    // ── Gravación de Saída (Debug) ────────────────────────────────────────────

    /** Inicia a captura do audio final mezclado (post-stretch) */
    external fun iniciarGravacionSaida()

    /** Detén a captura de saída */
    external fun deterGravacionSaida()

    /** Indica se o motor está capturando a saída */
    external fun estaGravandoSaida(): Boolean

    /** Devolve os datos da última captura de saída como FloatArray */
    external fun obterDatosGravacionSaida(): FloatArray?

    // ── Parámetros ────────────────────────────────────────────────────────────

    /** Axusta o volume mestre (0.0–1.0) */
    external fun definirVolume(volume: Float)

    /** Transposición en semítonos (negativo = máis grave, positivo = máis agudo) */
    external fun definirTon(semitonos: Float)

    /** Velocidade/amplitude das notas (0.0–1.0) */
    external fun definirIntensidade(intensidade: Float)

    /** Define os puntos de inicio e fin do bucle (0.0 - 1.0) */
    external fun definirPuntosBucle(inicio: Float, fin: Float)

    /** Define a cantidade de crossfade no loop (0.0 = sen crossfade, 1.0 = máximo) */
    external fun definirCrossfade(valor: Float)

    /** Define o modo de bucle: 0 = mostra completa + loop, 1 = só loop */
    external fun definirModoBucle(modo: Int)

    /** Activa/desactiva o pitch shift con preservación de duración (RubberBand) */
    external fun activarTimeStretch(activo: Boolean)

    /**
     * Define os parámetros do envelope ADSR para todas as voces.
     * @param ataque  tempo de ataque en segundos (0.001 – 2.0)
     * @param decay   tempo de decaemento en segundos (0.001 – 2.0)
     * @param sustain nivel de sustain (0.0 – 1.0)
     * @param release tempo de liberación en segundos (0.001 – 5.0)
     */
    external fun definirADSR(ataque: Float, decay: Float, sustain: Float, release: Float)

    /** Define o suavizado de pitch para glissando (só modo TimeStretch). */
    external fun definirSuavizadoPitch(rate: Float)

    /** Recorta a mostra actual usando os marcadores de bucle como límites. */
    external fun recortarMostra()

    // ── Utilidades / Efectos ──────────────────────────────────────────────────
    external fun resetearMotor()

    /** Define o nivel de mestura dos efectos (0.0 - 1.0) */
    external fun definirEfectosMezcla(valor: Float)

    /** Activa/desactiva a Reverb */
    external fun activarReverb(activo: Boolean)

    /** Activa/desactiva o Delay */
    external fun activarDelay(activo: Boolean)

    /** Activa/desactiva a sincronización do delay co bucle */
    external fun activarDelayLoopSync(activo: Boolean)

    // ── Diagnóstico ──────────────────────────────────────────────────────────
    external fun obterDiagnosticoVoz(): FloatArray?

    // ── Ficheiros ─────────────────────────────────────────────────────────────

    /** Carga un ficheiro de audio (WAV/OGG) como mostra activa */
    external fun cargarMostra(ruta: String): Boolean

    /**
     * Carga directamente datos PCM float32 mono xa decodificados (ex: desde MediaCodec).
     * Úsase para soportar MP3 e outros formatos decodificados en Kotlin.
     */
    external fun cargarMostraPCM(datos: FloatArray): Boolean

    /** Devolve os datos PCM da mostra actual como FloatArray */
    external fun obterDatosMostra(): FloatArray?

    // ── Métricas ──────────────────────────────────────────────────────────────

    /** Nivel de sinal actual para o VU meter (0.0–1.0) */
    external fun nivelVU(): Float

    /** Posición de reprodución actual (0.0 - 1.0, ou -1.0 se non hai nada soando) */
    external fun obterPosicionReproducion(): Float
}
