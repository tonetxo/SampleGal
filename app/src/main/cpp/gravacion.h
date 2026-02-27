#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <oboe/Oboe.h>
#include <vector>

namespace samplegal {

/// Estado do módulo de gravación
enum class EstadoGravacion { PREPARADA, GRAVANDO, REMATADA };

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
  void procesarFotogramas(const float *datos, int32_t numFotogramas);

  // ── Acceso aos datos ──────────────────────────────────────────────────────

  const float *datos() const { return mBuffer.data(); }
  size_t lonxitude() const { return mPosFinal; }
  EstadoGravacion estado() const { return mEstado.load(); }

  /// Limpa o buffer para unha nova gravación
  void reiniciar();

  /// Obter o nivel VU actual da gravación (0.0 a 1.0)
  float nivelVU() const { return mNivelVU.load(); }

private:
  std::vector<float> mBuffer;
  size_t mPosEscribir{0}; // posición de escritura no buffer (sen alocacións)
  size_t mPosFinal{0};
  size_t mCapacidadeMaxima;
  std::atomic<EstadoGravacion> mEstado{EstadoGravacion::PREPARADA};
  std::atomic<float> mNivelVU{0.0f};
  int32_t mFrecuenciaMostra{48000};

  std::shared_ptr<oboe::AudioStream> mFluxoEntrada;
  std::unique_ptr<oboe::AudioStreamDataCallback> mCallbackEntrada;
};

} // namespace samplegal
