#pragma once
#include <vector>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace samplegal {

/// Estado do módulo de gravación
enum class EstadoGravacion {
    PREPARADA,
    GRAVANDO,
    REMATADA
};

/**
 * Gravacion: captura PCM float32 desde o micrófono con Oboe.
 *
 * Usa un buffer dinámico que crece durante a gravación.
 * Cando a gravación remata, os datos quedan dispoñibles para
 * ser transferidos ao MotorAudio como mostra reproducible.
 */
class Gravacion {
public:
    explicit Gravacion(size_t capacidadeMaximaFotogramas = 10 * 48000);

    /// Inicializa e abre o fluxo de entrada de Oboe
    bool inicializar(int32_t frecuenciaMostra);

    /// Libera o fluxo de entrada
    void liberar();

    // ── Control de gravación ──────────────────────────────────────────────────

    void iniciar();
    void deter();

    // ── Callback de audio (chamado desde o hilo de audio de Oboe) ────────────

    /// Recibe os fotogramas capturados polo micrófono
    void procesarFotogramas(const float* datos, int32_t numFotogramas);

    // ── Acceso aos datos ──────────────────────────────────────────────────────

    const float*        datos()     const { return mBuffer.data(); }
    size_t              lonxitude() const { return mPosFinal; }
    EstadoGravacion     estado()    const { return mEstado.load(); }

    /// Limpa o buffer para unha nova gravación
    void reiniciar();

private:
    std::vector<float>              mBuffer;
    size_t                          mPosFinal{0};
    size_t                          mCapacidadeMaxima;
    std::atomic<EstadoGravacion>    mEstado{EstadoGravacion::PREPARADA};
    int32_t                         mFrecuenciaMostra{48000};

    // Fluxo de entrada de Oboe (xestionado como punteiro opaco para evitar
    // dependencias circulares; realmente é oboe::AudioStream*)
    void* mFluxoEntrada{nullptr};
};

} // namespace samplegal
