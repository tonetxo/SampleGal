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

    // ── Reprodución ───────────────────────────────────────────────────────────

    /** Activa a nota MIDI indicada (0–127) */
    external fun reproducirNota(nota: Int)

    /** Desactiva a nota MIDI indicada */
    external fun deterNota(nota: Int)

    // ── Gravación ─────────────────────────────────────────────────────────────

    /** Inicia a captura de audio desde o micrófono */
    external fun iniciarGravacion()

    /** Detén a gravación e transfire o gravado como mostra */
    external fun deterGravacion()

    // ── Parámetros ────────────────────────────────────────────────────────────

    /** Axusta o volume mestre (0.0–1.0) */
    external fun definirVolume(volume: Float)

    /** Transposición en semítonos (negativo = máis grave, positivo = máis agudo) */
    external fun definirTon(semitonos: Float)

    /** Velocidade/amplitude das notas (0.0–1.0) */
    external fun definirIntensidade(intensidade: Float)

    /**
     * Selecciona a forma de onda:
     *  0 = Serra, 1 = Cadrada, 2 = Triángulo, 3 = Seno, 4 = Mostra cargada
     */
    external fun definirFormaOnda(tipo: Int)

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
}
