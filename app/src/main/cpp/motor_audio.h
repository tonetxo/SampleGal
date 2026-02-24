#pragma once
#include <oboe/Oboe.h>
#include <vector>
#include <memory>
#include <atomic>
#include "voz_sampler.h"
#include "gravacion.h"

namespace samplegal {

/// Número máximo de voces simultáneas (polifonía)
static constexpr int kNumVoces = 8;

/// Frecuencia de mostra preferida
static constexpr int32_t kFrecuenciaMostra = 48000;

/// Tamaño do buffer de audio en fotogramas
static constexpr int32_t kTamanoBuffer = 256;

/**
 * MotorAudio: núcleo do sampler.
 * Implementa AudioStreamDataCallback para xerar audio de baixa latencia.
 * Xestiona un pool de VozSampler para polifonía e un Gravacion para captura.
 */
class MotorAudio : public oboe::AudioStreamDataCallback {
public:
    MotorAudio();
    ~MotorAudio();

    /// Inicializa os fluxos de Oboe (saída + entrada)
    bool inicializar();

    /// Libera todos os recursos de audio
    void liberar();

    // ── Reprodución ──────────────────────────────────────────────────────────

    /// Activa unha voz para a nota MIDI indicada (0-127)
    void notaActivada(int nota);

    /// Desactiva a voz da nota MIDI indicada
    void notaDesactivada(int nota);

    // ── Gravación ────────────────────────────────────────────────────────────

    void iniciarGravacion();
    void deterGravacion();

    // ── Parámetros globais ────────────────────────────────────────────────────

    void definirVolume(float volume);           ///< 0.0 – 1.0
    void definirTon(float semitonos);           ///< semítonos relativos ao ton base
    void definirIntensidade(float intensidade); ///< 0.0 – 1.0 velocidade/amplitude
    void definirFormaOnda(int tipo);            ///< 0=Serra, 1=Cadrada, 2=Triángulo, 3=Seno, 4=Mostra

    // ── Carga de mostras ──────────────────────────────────────────────────────

    /// Carga un ficheiro WAV/OGG na mostra compartida
    bool cargarMostra(const char* ruta);

    /// Carga datos PCM float32 mono xa decodificados (ex: desde MediaCodec en Kotlin)
    /// Permite soportar MP3 e calquera formato decodificable por Android
    bool cargarMostraPCM(const float* datos, size_t numMostras);

    void obterDatosMostra(const float** datos, size_t* lonxitude) const;

    // ── Callback de Oboe ──────────────────────────────────────────────────────

    oboe::DataCallbackResult onAudioReady(
        oboe::AudioStream* fluxo,
        void* audioData,
        int32_t numFotogramas) override;

    // ── Métricas (para o VU meter) ────────────────────────────────────────────

    float nivelVU() const { return mNivelVU.load(); }

private:
    /// Crea e abre o fluxo de saída
    bool abrirFluxoSaida();

    /// Reinicia o motor tras un desconecte de dispositivo
    void reiniciarFluxo();

    std::shared_ptr<oboe::AudioStream>  mFluxoSaida;
    std::vector<VozSampler>             mVoces{kNumVoces};
    Gravacion                           mGravacion;

    // Mostra compartida entre voces
    std::vector<float>  mDatosMostra;

    // Parámetros (acceso atómico desde o callback de audio)
    std::atomic<float>  mVolume{0.8f};
    std::atomic<float>  mTon{0.0f};
    std::atomic<float>  mIntensidade{1.0f};
    std::atomic<int>    mFormaOnda{0};
    std::atomic<float>  mNivelVU{0.0f};

    bool mInicializado{false};
};

} // namespace samplegal
