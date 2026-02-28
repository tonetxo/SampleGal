#pragma once
#include "gravacion.h"
#include "voz_sampler.h"
#include <array>
#include <atomic>
#include <memory>
#include <oboe/Oboe.h>
#include <vector>

namespace samplegal {

/// Tipo de evento de nota
enum class TipoEventoNota : uint8_t { ACTIVAR, DESACTIVAR };

/// Un evento de nota na cola (lock-free SPSC ring buffer)
struct EventoNota {
  TipoEventoNota tipo;
  int nota{0};
};

/// Cola lock-free SPSC para pasar eventos de nota do fío JNI ao fío de audio.
/// Tamaño: potencia de 2 para que o modulo sexa un AND bit a bit.
template <size_t N> class ColaSPSC {
  static_assert((N & (N - 1)) == 0, "N debe ser potencia de 2");

public:
  /// Encolar (chámase dende o fío JNI). Devolve false se está chea.
  bool encolar(const EventoNota &e) noexcept {
    size_t produccion = mProduccion.load(std::memory_order_relaxed);
    size_t seguinte = (produccion + 1) & (N - 1);
    if (seguinte == mConsumo.load(std::memory_order_acquire))
      return false; // chea
    mBuffer[produccion] = e;
    mProduccion.store(seguinte, std::memory_order_release);
    return true;
  }
  /// Desencolar (chámase só dende o fío de audio).
  bool desencolar(EventoNota &saida) noexcept {
    size_t consumo = mConsumo.load(std::memory_order_relaxed);
    if (consumo == mProduccion.load(std::memory_order_acquire))
      return false; // baleira
    saida = mBuffer[consumo];
    mConsumo.store((consumo + 1) & (N - 1), std::memory_order_release);
    return true;
  }

private:
  std::array<EventoNota, N> mBuffer;
  std::atomic<size_t> mProduccion{0};
  std::atomic<size_t> mConsumo{0};
};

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

  /// Indica se o motor está inicializado
  bool estaInicializado() const { return mInicializado; }

  // ── Reprodución ──────────────────────────────────────────────────────────

  /// Activa unha voz para a nota MIDI indicada (0-127)
  void notaActivada(int nota);

  /// Desactiva a voz da nota MIDI indicada
  void notaDesactivada(int nota);

  // ── Gravación ────────────────────────────────────────────────────────────

  void iniciarGravacion();
  void deterGravacion();

  // ── Gravación de Saída (Debug) ───────────────────────────────────────────
  void iniciarGrabacionSalida();
  void deterGrabacionSalida();
  bool estaGrabandoSalida() const { return mGrabandoSalida.load(); }
  void obterDatosGravacionSalida(const float **datos, size_t *lonxitude) const;

  // ── Parámetros globais ────────────────────────────────────────────────────

  void definirVolume(float volume); ///< 0.0 – 1.0
  void definirTon(float semitonos); ///< semítonos relativos ao ton base
  void
  definirIntensidade(float intensidade); ///< 0.0 – 1.0 velocidade/amplitude
  void definirPuntosBucle(float inicio, float fin); ///< 0.0 - 1.0
  void definirCrossfade(
      float valor); ///< 0.0 - 1.0 (porcentaxe da lonxitude do bucle)
  void definirModoBucle(int modo); ///< 0 = mostra completa + loop, 1 = só loop
  void activarTimeStretch(
      bool activo); ///< Activa pitch shift con preservación de duración

  /// Define parámetros ADSR para todas as voces (tempos en segundos)
  void definirADSR(float ataque, float decay, float sustain, float release);

  /// Define o suavizado de pitch para glissando (0.01 - 0.5)
  void definirSuavizadoPitch(float rate);

  // ── Carga de mostras ──────────────────────────────────────────────────────

  /// Carga un ficheiro WAV/OGG na mostra compartida
  bool cargarMostra(const char *ruta);

  /// Carga datos PCM float32 mono xa decodificados (ex: desde MediaCodec en
  /// Kotlin) Permite soportar MP3 e calquera formato decodificable por Android
  bool cargarMostraPCM(const float *datos, size_t numMostras);

  void obterDatosMostra(const float **datos, size_t *lonxitude) const;

  // ── Callback de Oboe ──────────────────────────────────────────────────────

  oboe::DataCallbackResult onAudioReady(oboe::AudioStream *fluxo,
                                        void *audioData,
                                        int32_t numFotogramas) override;

  // ── Métricas (para o VU meter) ────────────────────────────────────────────

  float nivelVU() const {
    float vu = mNivelVU.load();
    if (mGravacion.estado() == EstadoGravacion::GRAVANDO) {
      float micVu = mGravacion.nivelVU();
      return (micVu > vu) ? micVu : vu;
    }
    return vu;
  }

  /** Retorna a posición de reprodución da última voz activa (0.0 - 1.0) */
  float obterPosicionReproducion() const;

private:
  /// Crea e abre o fluxo de saída
  bool abrirFluxoSaida();

  /// Reinicia o motor tras un desconecte de dispositivo
  void reiniciarFluxo();

  /// Procesa un evento ACTIVAR-NOTA (só dentro do fío de audio)
  void procesarNotaActivada(int nota);

  /// Procesa un evento DESACTIVAR-NOTA (só dentro do fío de audio)
  void procesarNotaDesactivada(int nota);

  std::shared_ptr<oboe::AudioStream> mFluxoSaida;
  std::vector<VozSampler> mVoces{kNumVoces};
  Gravacion mGravacion;

  // Mostra compartida entre voces (só modificable desde o fío de audio)
  std::vector<float> mDatosMostra;

  // ── Patrón de carga segura: o fío JNI escribe aquí, o fío de audio fai swap
  // ──
  std::vector<float> mMostraPendente;
  std::atomic<bool> mHaiMostraPendente{false};

  // Buffer de gravación de saída (para debug de clics)
  std::vector<float> mBufferGrabacionSalida;
  std::atomic<size_t> mIndiceGrabacionSalida{0};
  std::atomic<bool> mGrabandoSalida{false};

  // Parámetros (acceso atómico desde o callback de audio)
  std::atomic<float> mVolume{0.8f};
  std::atomic<float> mTon{0.0f};
  std::atomic<float> mIntensidade{1.0f};
  std::atomic<float> mNivelVU{0.0f};

  // Puntos de bucle normalizados (0.0 - 1.0), persistentes entre notas
  std::atomic<float> mInicioBucleNorm{0.1f};
  std::atomic<float> mFinBucleNorm{0.9f};

  // Crossfade normalizado (0.0 - 1.0)
  std::atomic<float> mCrossfadeNorm{0.0f};

  // Modo de bucle: 0 = mostra completa + loop, 1 = só loop
  std::atomic<int> mModoBucle{0};

  // TimeStretch: pitch shift con preservación de duración
  std::atomic<bool> mTimeStretchActivo{false};

  /// Cola lock-free de eventos de nota (JNI → audio thread)
  ColaSPSC<64> mColaEventos;

  bool mInicializado{false};
};

} // namespace samplegal
