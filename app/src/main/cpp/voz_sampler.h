#pragma once
#include "envelope.h"
#include "time_stretcher.h"
#include <atomic>
#include <memory>
#include <vector>

namespace samplegal {

using EstadoVoz = EstadoEnvelope;

/**
 * VozSampler: reproduce un buffer PCM con pitch shifting.
 * 
 * Usa unha instancia de TimeStretcher (RubberBand) por voz para evitar
 * discontinuidades de fase. O crossfade faise na SAÍDA, non na entrada.
 */
class VozSampler {
public:
  VozSampler();
  ~VozSampler();

  void activar(int nota, float velocidade, float ton, const float *datosMostra,
               size_t lonxitudeMostra, int32_t frecuenciaMostra,
               double posicionInicial, bool conBucle = true);

  void roubar(int nota, float velocidade, float ton, const float *datosMostra,
              size_t lonxitudeMostra, int32_t frecuenciaMostra,
              double posicionInicial, bool conBucle = true);

  void liberarNota();
  void render(float *bufferSaida, int32_t numFotogramas);

  bool estaActiva() const;
  int obterNota() const { return mNotaActual; }
  float obterNivel() const { return mEnvelope.obterNivel(); }
  EstadoVoz obterEstado() const { return mEnvelope.obterEstado(); }
  void forzarLibre() { mEnvelope.forzarLibre(); }

  float obterPosicionRelativa() const;

  void definirPuntosBucle(size_t inicio, size_t fin);
  void desactivarBucle();
  void definirCrossfade(float percentaxe);
  void definirPosicionInicial(double posicion);

  void activarTimeStretch(bool activo);
  void definirADSR(float ataque, float decay, float sustain, float release);
  void definirSuavizadoPitch(float rate);
  float obterSuavizadoPitch() const { return mRateSuavizadoPitch; }

  // Obter latencia inicial de RubberBand (en mostras)
  int32_t obterLatenciaInicial() const;

private:
  static float notaAFrecuencia(int nota);
  float lerMostraBuffer();
  
  int mNotaActual{-1};
  float mFrecuencia{440.0f};
  float mVelocidade{1.0f};
  double mPosicion{0.0};
  double mIncremento{1.0};
  int32_t mFrecuenciaMostra{48000};

  const float *mDatosMostra{nullptr};
  size_t mLonxitudeMostra{0};

  std::atomic<size_t> mInicioBucle{0};
  std::atomic<size_t> mFinBucle{0};
  std::atomic<bool> mBucleActivo{false};
  std::atomic<float> mCrossfadePercentaxe{0.0f};

  Envelope mEnvelope;

  float mAtaqueActual{0.005f};
  float mDecayActual{0.050f};
  float mSustainActual{0.8f};
  float mReleaseActual{0.050f};

  // TimeStretcher (RubberBand) - UN por voz
  std::unique_ptr<TimeStretcher> mTimeStretcher;
  std::atomic<bool> mTimeStretchActivo{false};
  
  // Buffer para audio procesado por RubberBand
  std::vector<float> mBufferRubberBand;
  
  // Contador para latencia inicial
  int32_t mMostrasProcesadas{0};
  int32_t mLatenciaInicial{0};
  bool mLatenciaRespetada{false};

  // Fade-in inicial para respetar latencia
  int32_t mFadeInRestante{0};
  static constexpr int32_t kFadeInDuracion = 512;

  // Filtro DC
  float mDcX1{0.0f};
  float mDcZ1{0.0f};

  // Pitch
  float mRatePitchSuavizado{1.0f};
  float mRatePitchObxectivo{1.0f};
  float mRateSuavizadoPitch{0.05f};
  
  // Datos pendentes para voice-stealing
  int mNotaPendente{-1};
  float mVelocidadePendente{0.0f};
  float mTonPendente{0.0f};
  const float *mDatosMostraPendente{nullptr};
  size_t mLonxitudeMostraPendente{0};
  int32_t mFrecuenciaMostraPendente{48000};
  double mPosicionPendente{0.0};
  bool mBuclePendente{false};
};

} // namespace samplegal
