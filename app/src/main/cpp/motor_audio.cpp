#include "motor_audio.h"
#include <algorithm>
#include <android/log.h>
#include <cmath>
#include <cstring>
#include <oboe/Oboe.h>
#include <thread>

#define LOG_TAG "MotorAudio"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace samplegal {

MotorAudio::MotorAudio() = default;

MotorAudio::~MotorAudio() { liberar(); }

bool MotorAudio::inicializar() {
  if (mInicializado)
    return true;
  if (!abrirFluxoSaida())
    return false;
  if (!mGravacion.inicializar(kFrecuenciaMostra)) {
    LOGE("Fallou a inicialización do módulo de gravación");
  }
  mInicializado = true;
  LOGI("Motor inicializado");
  return true;
}

void MotorAudio::liberar() {
  if (!mInicializado)
    return;
  if (mFluxoSaida) {
    mFluxoSaida->stop();
    mFluxoSaida->close();
    mFluxoSaida.reset();
  }
  mGravacion.liberar();
  mInicializado = false;
}

bool MotorAudio::abrirFluxoSaida() {
  oboe::AudioStreamBuilder constructor;
  constructor.setDirection(oboe::Direction::Output)
      ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
      ->setSharingMode(oboe::SharingMode::Exclusive)
      ->setFormat(oboe::AudioFormat::Float)
      ->setChannelCount(oboe::ChannelCount::Stereo)
      ->setSampleRate(kFrecuenciaMostra)
      ->setUsage(oboe::Usage::Media)
      ->setContentType(oboe::ContentType::Music)
      ->setDataCallback(this);

  oboe::Result resultado = constructor.openStream(mFluxoSaida);
  if (resultado != oboe::Result::OK)
    return false;

  resultado = mFluxoSaida->start();
  if (resultado != oboe::Result::OK)
    return false;

  mFluxoSaida->setBufferSizeInFrames(mFluxoSaida->getFramesPerBurst() * 4);
  return true;
}

void MotorAudio::procesarEventos() {
  EventoNota evento;
  while (mColaEventos.desencolar(evento)) {
    if (evento.tipo == TipoEventoNota::ACTIVAR) {
      // CLAVE ANTI-CLIC: Detección de glissando rápido.
      // Se as notas cambian en <50ms, desactivamos stretch para evitar clics.
      uint64_t frameActual = mFotogramasMundo.load(std::memory_order_relaxed);
      uint64_t delta =
          frameActual - mUltimoFrameNota.load(std::memory_order_relaxed);
      mUltimoFrameNota.store(frameActual, std::memory_order_relaxed);

      // 50ms = 2400 fotogramas a 48000Hz. Se é máis rápido, estamos en
      // glissando.
      bool glissandoRapido = (delta < 2400);
      mEnGlissandoRapido.store(glissandoRapido, std::memory_order_relaxed);

      // Durante glissando rápido, desactivar stretch para evitar clics por
      // picos de CPU, xa que RubberBand require reiniciarse en cada nota.
      bool stretchActivo = mTimeStretchActivo.load() && !glissandoRapido;

      float bi = mInicioBucleNorm.load() * mDatosMostra.size();
      float bf = mFinBucleNorm.load() * mDatosMostra.size();
      double posIni = (mModoBucle.load() == 1) ? static_cast<double>(bi) : 0.0;
      mVoicePool.notaActivada(
          evento.nota, mIntensidade.load(), mTon.load(),
          mDatosMostra.empty() ? nullptr : mDatosMostra.data(),
          mDatosMostra.size(), kFrecuenciaMostra, posIni, stretchActivo);
      mVoicePool.definirPuntosBucleAll(static_cast<size_t>(bi),
                                       static_cast<size_t>(bf));
      size_t lonBucle = (bf > bi) ? (size_t)(bf - bi) : 0;
      mVoicePool.definirCrossfadeAll(
          static_cast<int32_t>(mCrossfadeNorm.load() * lonBucle));
    } else {
      mVoicePool.notaDesactivada(evento.nota);
    }
  }
}

void MotorAudio::procesarSwapMostra() {
  if (mHaiMostraPendente.load(std::memory_order_acquire)) {
    mVoicePool.forzarLibre();
    mDatosMostra.swap(mMostraPendente);
    mHaiMostraPendente.store(false, std::memory_order_release);
  }
}

oboe::DataCallbackResult MotorAudio::onAudioReady(oboe::AudioStream *fluxo,
                                                  void *audioData,
                                                  int32_t numFotogramas) {
  // Oboe getXRunCount devolve ResultWithValue<int32_t>
  auto xrunResult = fluxo->getXRunCount();
  if (xrunResult) {
    mXRunCount.store(xrunResult.value(), std::memory_order_relaxed);
  }

  mFotogramasMundo.fetch_add(numFotogramas, std::memory_order_relaxed);

  procesarEventos();
  procesarSwapMostra();

  auto *saida = reinterpret_cast<float *>(audioData);
  std::fill(saida, saida + numFotogramas * 2, 0.0f);
  mVoicePool.render(saida, numFotogramas);

  const float volume = mVolume.load(std::memory_order_relaxed);
  float nivelPico = 0.0f;
  for (int i = 0; i < numFotogramas * 2; ++i) {
    saida[i] = std::tanh(saida[i] * volume);
    nivelPico = std::max(nivelPico, std::abs(saida[i]));
  }
  mNivelVU.store(mNivelVU.load() * 0.9f + nivelPico * 0.1f,
                 std::memory_order_relaxed);

  if (mGrabandoSalida.load(std::memory_order_relaxed)) {
    size_t idx = mIndiceGrabacionSalida.load(std::memory_order_relaxed);
    if (idx + numFotogramas * 2 <= mBufferGrabacionSalida.size()) {
      std::memcpy(mBufferGrabacionSalida.data() + idx, saida,
                  numFotogramas * 2 * sizeof(float));
      mIndiceGrabacionSalida.store(idx + numFotogramas * 2,
                                   std::memory_order_relaxed);
    } else
      mGrabandoSalida.store(false);
  }
  return oboe::DataCallbackResult::Continue;
}

void MotorAudio::notaActivada(int nota) {
  mColaEventos.encolar({TipoEventoNota::ACTIVAR, nota});
}

void MotorAudio::notaDesactivada(int nota) {
  mColaEventos.encolar({TipoEventoNota::DESACTIVAR, nota});
}

void MotorAudio::iniciarGravacion() {
  mGravacion.reiniciar();
  mGravacion.iniciar();
}

void MotorAudio::deterGravacion() {
  mGravacion.deter();
  if (mGravacion.lonxitude() > 0) {
    int_fast16_t retries = 0;
    while (mHaiMostraPendente.load(std::memory_order_acquire) &&
           retries++ < 2000) {
      std::this_thread::yield();
    }
    mMostraPendente.assign(mGravacion.datos(),
                           mGravacion.datos() + mGravacion.lonxitude());
    mHaiMostraPendente.store(true, std::memory_order_release);
  }
}

void MotorAudio::iniciarGrabacionSalida() {
  mBufferGrabacionSalida.assign(30 * 48000 * 2, 0.0f);
  mIndiceGrabacionSalida.store(0);
  mGrabandoSalida.store(true);
}

void MotorAudio::deterGrabacionSalida() {
  mGrabandoSalida.store(false);
  mBufferGrabacionSalida.resize(mIndiceGrabacionSalida.load());
}

void MotorAudio::obterDatosGravacionSalida(const float **datos,
                                           size_t *lonxitude) const {
  *datos = mBufferGrabacionSalida.data();
  *lonxitude = mBufferGrabacionSalida.size();
}

void MotorAudio::definirVolume(float volume) {
  mVolume.store(std::clamp(volume, 0.0f, 1.0f));
}

void MotorAudio::definirTon(float semitonos) { mTon.store(semitonos); }

void MotorAudio::definirIntensidade(float intensidade) {
  mIntensidade.store(std::clamp(intensidade, 0.0f, 1.0f));
}

void MotorAudio::definirPuntosBucle(float inicio, float fin) {
  mInicioBucleNorm.store(inicio);
  mFinBucleNorm.store(fin);
  if (!mDatosMostra.empty())
    mVoicePool.definirPuntosBucleAll(
        static_cast<size_t>(inicio * mDatosMostra.size()),
        static_cast<size_t>(fin * mDatosMostra.size()));
}

void MotorAudio::definirCrossfade(float valor) {
  mCrossfadeNorm.store(valor);
  if (!mDatosMostra.empty()) {
    size_t lb =
        (mFinBucleNorm.load() - mInicioBucleNorm.load()) * mDatosMostra.size();
    mVoicePool.definirCrossfadeAll(static_cast<int32_t>(valor * lb));
  }
}

void MotorAudio::definirModoBucle(int modo) { mModoBucle.store(modo); }

void MotorAudio::activarTimeStretch(bool activo) {
  mTimeStretchActivo.store(activo);
  mVoicePool.activarTimeStretchAll(activo);
}

void MotorAudio::definirADSR(float ataque, float decay, float sustain,
                             float release) {
  mVoicePool.definirADSRAll(ataque, decay, sustain, release);
}

void MotorAudio::definirSuavizadoPitch(float rate) {
  mVoicePool.definirSuavizadoPitchAll(rate);
}

bool MotorAudio::cargarMostra(const char *ruta) { return true; }

bool MotorAudio::cargarMostraPCM(const float *datos, size_t numMostras) {
  if (datos == nullptr || numMostras == 0 ||
      numMostras > 50000000) { // Limit to ~50M samples reasonable limit
    return false;
  }
  int_fast16_t retries = 0;
  while (mHaiMostraPendente.load(std::memory_order_acquire) &&
         retries++ < 5000) {
    std::this_thread::yield();
  }

  if (mHaiMostraPendente.load(std::memory_order_acquire)) {
    return false; // Still pending after timeout, reject load to prevent ANR
  }

  mMostraPendente.assign(datos, datos + numMostras);
  mHaiMostraPendente.store(true, std::memory_order_release);
  return true;
}

void MotorAudio::obterDatosMostra(const float **datos,
                                  size_t *lonxitude) const {
  if (!mDatosMostra.empty()) {
    *datos = mDatosMostra.data();
    *lonxitude = mDatosMostra.size();
  } else {
    *datos = nullptr;
    *lonxitude = 0;
  }
}

float MotorAudio::obterPosicionReproducion() const {
  return mVoicePool.obterPosicionRelativa();
}

} // namespace samplegal
