#pragma once
#include "efectos.h"
#include "gravacion.h"
#include "voice_pool.h"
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
  bool conBucle{true};
};

/// Cola lock-free SPSC para pasar eventos de nota do fío JNI ao fío de audio.
template <size_t N> class ColaSPSC {
  static_assert((N & (N - 1)) == 0, "N debe ser potencia de 2");

public:
  bool encolar(const EventoNota &e) noexcept {
    size_t produccion = mProduccion.load(std::memory_order_relaxed);
    size_t seguinte = (produccion + 1) & (N - 1);
    if (seguinte == mConsumo.load(std::memory_order_acquire))
      return false;
    mBuffer[produccion] = e;
    mProduccion.store(seguinte, std::memory_order_release);
    return true;
  }
  bool desencolar(EventoNota &saida) noexcept {
    size_t consumo = mConsumo.load(std::memory_order_relaxed);
    if (consumo == mProduccion.load(std::memory_order_acquire))
      return false;
    saida = mBuffer[consumo];
    mConsumo.store((consumo + 1) & (N - 1), std::memory_order_release);
    return true;
  }
  void baleirar() noexcept {
    mConsumo.store(mProduccion.load(std::memory_order_relaxed),
                   std::memory_order_release);
  }

private:
  std::array<EventoNota, N> mBuffer;
  std::atomic<size_t> mProduccion{0};
  std::atomic<size_t> mConsumo{0};
};

static constexpr int kNumVoces =
    8; // Volver a 8 voces (suficiente para a maioría de casos)
static constexpr int32_t kFrecuenciaMostra = 48000;

class MotorAudio : public oboe::AudioStreamDataCallback {
public:
  MotorAudio();
  ~MotorAudio();

  bool inicializar();
  void liberar();
  bool estaInicializado() const { return mInicializado; }
  bool estaMostraPendente() const {
    return mHaiMostraPendente.load(std::memory_order_acquire);
  }

  void notaActivada(int nota, bool conBucle = true);
  void notaDesactivada(int nota);

  void iniciarGravacion();
  void deterGravacion();

  void iniciarGrabacionSalida();
  void deterGrabacionSalida();
  bool estaGrabandoSalida() const { return mGrabandoSalida.load(); }
  void obterDatosGravacionSalida(const float **datos, size_t *lonxitude) const;

  void definirVolume(float volume);
  void definirTon(float semitonos);
  void definirIntensidade(float intensidade);
  void definirPuntosBucle(float inicio, float fin);
  void definirCrossfade(float valor);
  void definirModoBucle(int modo);
  void activarTimeStretch(bool activo);
  void definirADSR(float ataque, float decay, float sustain, float release);
  void definirSuavizadoPitch(float rate);
  void recortarMostra();

  void definirEfectosMezcla(float valor);
  void activarReverb(bool activo);
  void activarDelay(bool activo);
  void activarDelayLoopSync(bool activo);

  bool cargarMostra(const char *ruta);
  bool cargarMostraPCM(const float *datos, size_t numMostras);
  void obterDatosMostra(const float **datos, size_t *lonxitude) const;

  oboe::DataCallbackResult onAudioReady(oboe::AudioStream *fluxo,
                                        void *audioData,
                                        int32_t numFotogramas) override;

  float nivelVU() const {
    float vu = mNivelVU.load();
    if (mGravacion.estado() == EstadoGravacion::GRAVANDO) {
      float micVu = mGravacion.nivelVU();
      return (micVu > vu) ? micVu : vu;
    }
    return vu;
  }

  float obterPosicionReproducion() const;

  // Diagnóstico
  void obterDiagnostico(int &oAvail, float &oPos) {
    mVoicePool.obterDiagnostico(oAvail, oPos);
  }
  int32_t obterXRunCount() const { return mXRunCount.load(); }

private:
  bool abrirFluxoSaida();
  void reiniciarFluxo();
  void procesarEventos();
  void procesarSwapMostra();

  std::shared_ptr<oboe::AudioStream> mFluxoSaida;
  VoicePool mVoicePool{kNumVoces};
  Gravacion mGravacion;
  Reverb mReverb;
  Delay mDelay{kFrecuenciaMostra * 2}; // Máximo 2 segundos de delay

  std::vector<float> mDatosMostra;
  std::vector<float> mMostraPendente;
  std::atomic<bool> mHaiMostraPendente{false};

  std::vector<float> mBufferGrabacionSalida;
  std::atomic<size_t> mIndiceGrabacionSalida{0};
  std::atomic<bool> mGrabandoSalida{false};

  std::atomic<float> mVolume{0.8f};
  std::atomic<float> mTon{0.0f};
  std::atomic<float> mIntensidade{1.0f};
  std::atomic<float> mNivelVU{0.0f};

  std::atomic<float> mInicioBucleNorm{0.1f};
  std::atomic<float> mFinBucleNorm{0.9f};
  std::atomic<float> mCrossfadeNorm{0.0f};
  std::atomic<int> mModoBucle{0};
  std::atomic<bool> mTimeStretchActivo{false};

  std::atomic<float> mEfectosMezcla{0.2f};
  std::atomic<bool> mReverbActiva{false};
  std::atomic<bool> mDelayActivo{false};
  std::atomic<bool> mDelayLoopSync{true};
  std::atomic<bool> mEfectosDirty{true};

  ColaSPSC<128> mColaEventos;
  std::atomic<int32_t> mXRunCount{0};
  bool mInicializado{false};
};

} // namespace samplegal
