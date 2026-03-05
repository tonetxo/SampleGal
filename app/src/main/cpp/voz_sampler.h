#pragma once
#include "envelope.h"
#include "time_stretcher.h"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace samplegal {

using EstadoVoz = EstadoEnvelope;

/**
 * VozSampler: reproduce un buffer PCM con pitch shifting.
 *
 * Usa unha instancia de TimeStretcher (RubberBand) por voz para evitar
 * discontinuidades de fase. O crossfade aplícase nunha zona única
 * [finBucle - cfLen, finBucle) con equal-power (S-Curve), mesclando
 * o sinal do final co do inicio do bucle. Cando se fai o wrap, o sinal
 * xa é 100% o do inicio → continuidade perfecta sen saltos de alpha.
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
  // --- Funcións auxiliares extraídas ---
  static float notaAFrecuencia(int nota);
  float lerMostraBuffer();
  float lerMostraEnPosicion(double posicion) const;
  
  /** Calcula a lonxitude do crossfade en mostras */
  size_t calcularLonxitudeCrossfade(size_t lonBucle, float cfPercent,
                                    bool bucle) const;

  /** Aplica o crossfade equal-power no punto de loop */
  float aplicarCrossfadeBucle(float mostra, size_t iniB, size_t finB,
                              size_t cfLen) const;

  /** Calcula mostras acumuladas durante o crossfade con pitch alto */
  float procesarCrossframeAcumulado(double posicionBase, double incremento,
                                    size_t iniB, size_t finB, size_t cfLen) const;

  /** Xestiona a transición de voice-stealing (nota pendente) */
  bool procesarNotaPendente(float &env);

  /** Avanza posición e xestiona o wrapping do bucle */
  void avanzarPosicion(double incremento, bool bucle, size_t iniB, size_t finB,
                       size_t lonB, size_t cfLen);

  // --- Camiños de render separados ---
  void renderStretch(float *bufferSaida, int32_t numFotogramas, size_t iniB,
                     size_t finB, bool bucle);
  void renderNormal(float *bufferSaida, int32_t numFotogramas, size_t iniB,
                    size_t finB, bool bucle);

  // --- Estado da voz ---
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
  std::atomic<size_t> mLonxitudeBucleAnterior{0};
  std::atomic<bool> mMaposPostWrap{false};
  std::atomic<int> mMaposContadorFade{0};

  // Buffers pre-alocados para o fío RT (evitan malloc)
  std::vector<float> mBufferEntradaRT;
  std::vector<float> mBufferSaidaRT;
  static constexpr int32_t kBufferRTSize = 16384;

  // Diagnóstico RT-Safe
  std::atomic<int> mDbgAvail{0};
  std::atomic<float> mDbgPos{0.0f};

public:
  void obterDiagnostico(int &oAvail, float &oPos) const {
    oAvail = mDbgAvail.load(std::memory_order_relaxed);
    oPos = mDbgPos.load(std::memory_order_relaxed);
  }

private:
  // Contador para latencia inicial
  int32_t mMostrasProcesadas{0};
  int32_t mLatenciaInicial{0};
  bool mLatenciaRespetada{false};

  // Fade-in inicial para respetar latencia
  int32_t mFadeInRestante{0};
  static constexpr int32_t kFadeInDuracion = 1024;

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
