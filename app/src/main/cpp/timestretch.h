#pragma once
#include <vector>
#include <cstdint>

namespace samplegal {

/**
 * TimeStretch: procesador WSOLA (Waveform Similarity Overlap-Add).
 *
 * Permite estirar ou comprimir audio no dominio temporal sen alterar o pitch.
 * Úsase para compensar o cambio de velocidade producido polo resampling,
 * conseguindo así un pitch shift con preservación de duración.
 *
 * Enfoque:
 *  - Hop de síntese FIXO (garante solapamento correcto da ventá de Hann)
 *  - Hop de análise VARIABLE (controlado polo rate)
 *  - Correlación cruzada para buscar o mellor punto de aliñamento
 */
class TimeStretch {
public:
    TimeStretch();

    /// Inicializa os buffers internos para a frecuencia de mostra dada
    void configurar(int32_t frecuenciaMostra);

    /// Define o factor de estiramiento temporal
    /// rate > 1.0 → saída máis longa (estiramiento)
    /// rate < 1.0 → saída máis curta (compresión)
    void definirRate(float rate);

    /// Activa ou desactiva o procesamento (bypass cando inactivo)
    void activar(bool activo);

    /// Limpa todos os buffers internos (usar ao cambiar de mostra)
    void reiniciar();

    /// Indica se o procesador está activo
    bool estaActivo() const { return mActivo; }

    /**
     * Procesa un bloque de mostras mono.
     * @param entrada    Punteiro ás mostras de entrada
     * @param numMostras Número de mostras de entrada
     * @param saida      Vector onde se engaden as mostras de saída
     */
    void procesar(const float* entrada, int32_t numMostras, std::vector<float>& saida);

private:
    /// Busca o mellor desprazamento por correlación cruzada normalizada
    int buscarMellorDesprazamento(const float* referencia, int lonRef,
                                  const float* candidata, int lonCand) const;

    /// Xera a ventá de Hann para o solapamento
    void xerarVenta();

    // ── Parámetros do algoritmo ──────────────────────────────────────────────
    static constexpr int kTamanoVenta    = 1024;  // ~21 ms a 48 kHz
    static constexpr int kHopSintese     = 512;   // hop fixo = 50% overlap na saída
    static constexpr int kRangoBusca     = 64;    // ±64 mostras para correlación

    bool    mActivo{false};
    float   mRate{1.0f};
    int32_t mFrecuenciaMostra{48000};

    // Buffer de acumulación de entrada
    std::vector<float> mBufferEntrada;

    // Buffers de saída con solapamento + normalización
    std::vector<float> mBufferSaida;
    std::vector<float> mBufferVenta;     // sum of window values for normalization

    // Ventá de Hann
    std::vector<float> mVenta;

    // Posicións de lectura/escritura
    double mPosicionAnalise{0.0};        // posición no buffer de entrada (punto flotante)
    int    mPosicionSintese{0};          // posición de escritura na saída
    int    mMostrasEmitidas{0};          // mostras xa copiadas á saída final
};

} // namespace samplegal
