#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include "libs/rubberband/rubberband/RubberBandStretcher.h"

namespace samplegal {

/**
 * TimeStretcher: Envoltorio simple para RubberBandStretcher.
 * 
 * Permite fazer pitch shifting SEN cambiar a duración da mostra (Stretch mode).
 * 
 * Usa RubberBand directamente no fío de audio - é RT-safe en modo real-time.
 */
class TimeStretcher {
public:
  TimeStretcher(int32_t frecuenciaMostra, size_t canles = 1);
  ~TimeStretcher();

  void inicializar(const float *datosMostra, size_t lonxitudeMostra);
  void definirRatioPitch(float ratio);
  
  /**
   * Procesa un bloque de entrada e produce saída con pitch shift.
   * @param bufferEntrada Entrada (mono ou estéreo)
   * @param bufferSaida Saída (mesmo tamaño que entrada)
   * @param numFotogramas Número de fotogramas
   * @return true se houbo procesamento, false se está en bypass
   */
  bool procesar(const float *bufferEntrada, float *bufferSaida, int32_t numFotogramas);
  
  void reiniciar();
  bool estaListo() const { return mEstáListo.load(std::memory_order_relaxed); }
  float obterPosicionRelativa() const;
  void activar(bool activo);
  bool estaActivo() const { return mActivo.load(std::memory_order_relaxed); }
  void definirPosicion(double posicion);

private:
  int32_t mFrecuenciaMostra{48000};
  size_t mCanles{1};
  const float *mDatosMostra{nullptr};
  size_t mLonxitudeMostra{0};
  std::unique_ptr<RubberBand::RubberBandStretcher> mStretcher;
  std::atomic<double> mPosicionEntrada{0.0};
  std::atomic<float> mRatioPitch{1.0f};
  std::atomic<bool> mActivo{false};
  std::atomic<bool> mEstáListo{false};
  
  // Buffers temporais pre-asignados
  std::vector<float> mBufferTemp;
};

} // namespace samplegal
