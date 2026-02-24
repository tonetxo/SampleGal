#pragma once
#include <vector>
#include <atomic>

namespace samplegal {

/// Estado dunha voz individual
enum class EstadoVoz {
    LIBRE,
    ATACANDO,
    MANTEMENTO,
    LIBERANDO
};

/// Tipo de forma de onda para o modo sintetizador
enum class FormaOnda {
    SERRA     = 0,
    CADRADA   = 1,
    TRIANGULO = 2,
    SENO      = 3,
    MOSTRA    = 4
};

/**
 * VozSampler: representa unha voz única dentro do pool de polifonía.
 *
 * Modos de operación:
 *  - MOSTRA: reproduce un buffer PCM float32 cargado externamente
 *  - Resto:  xera formas de onda básicas (sintetizador)
 *
 * Soporta pitch shifting vía resampling lineal e bucle con crossfade.
 */
class VozSampler {
public:
    VozSampler();

    /// Activa a voz para a nota MIDI dada co volume indicado
    void activar(int nota, float velocidade,
                 const float* datosMostra, size_t lonxitudeMostra,
                 int32_t frecuenciaMostra,
                 FormaOnda forma);

    /// Inicia a fase de liberación (ADSR)
    void liberarNota();

    /// Xera os seguintes [numFotogramas] estéreo no buffer de saída (sumando)
    void render(float* bufferSaida, int32_t numFotogramas);

    bool estaActiva() const;

    // ── Parámetros de bucle ───────────────────────────────────────────────────

    void definirPuntosBucle(size_t inicio, size_t fin);
    void desactivarBucle();

private:
    // Converte nota MIDI a frecuencia en Hz
    static float notaAFrecuencia(int nota);

    // Xera a mostra seguinte no modo sintetizador
    float xerarMostraSintetizador();

    // Reproduce a seguinte mostra do buffer cargado (con resampling)
    float lerMostraBuffer();

    EstadoVoz   mEstado{EstadoVoz::LIBRE};
    FormaOnda   mForma{FormaOnda::SERRA};

    // Parámetros de nota
    float   mFrecuencia{440.0f};
    float   mVelocidade{1.0f};

    // Posición de lectura no buffer (precisa de punto flotante para resampling)
    double  mPosicion{0.0};

    // Incremento de posición por fotograma (ratio de resampling)
    double  mIncremento{1.0};

    // Fase para o xerador de ondas (0.0 – 1.0)
    double  mFaseOnda{0.0};

    // Frecuencia de mostra do dispositivo
    int32_t mFrecuenciaMostra{48000};

    // Buffer da mostra (punteiro a datos externos, non propietario)
    const float* mDatosMostra{nullptr};
    size_t       mLonxitudeMostra{0};

    // Marcadores de bucle
    size_t  mInicioBucle{0};
    size_t  mFinBucle{0};
    bool    mBucleActivo{false};

    // Crossfade (en fotogramas)
    static constexpr int32_t kLonxitudeCrossfade = 256;

    // ADSR simplificado
    float   mEnvelope{0.0f};
    static constexpr float kAtaque   = 0.001f; // por fotograma
    static constexpr float kRelease  = 0.005f;
};

} // namespace samplegal
