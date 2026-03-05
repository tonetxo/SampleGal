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

  // Limpar cola de eventos e voces antes de abrir o fluxo para evitar enganches
  // previos
  mColaEventos.baleirar();
  mVoicePool.forzarLibre();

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

  // Forzar silencio e liberar voces e eventos antes de pechar o fío de audio
  mColaEventos.baleirar();
  mVoicePool.forzarLibre();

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

      float bi = mInicioBucleNorm.load() * mDatosMostra.size();
      float bf = mFinBucleNorm.load() * mDatosMostra.size();

      // Se NON é bucle (botón Play), empezamos sempre dende o principio
      // absoluto (0.0) Se É bucle (teclado), respectamos o modo (ALL=0.0 /
      // LOOP=bi)
      double posIni =
          (!evento.conBucle)
              ? 0.0
              : ((mModoBucle.load() == 1) ? static_cast<double>(bi) : 0.0);

      // 1. Configurar bucle e crossfade primeiro
      mVoicePool.definirPuntosBucleAll(static_cast<size_t>(bi),
                                       static_cast<size_t>(bf));
      mVoicePool.definirCrossfadeAll(mCrossfadeNorm.load());

      mVoicePool.notaActivada(
          evento.nota, mIntensidade.load(), mTon.load(),
          mDatosMostra.empty() ? nullptr : mDatosMostra.data(),
          mDatosMostra.size(), kFrecuenciaMostra, posIni, evento.conBucle);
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

  procesarEventos();
  procesarSwapMostra();

  auto *saida = reinterpret_cast<float *>(audioData);
  std::fill(saida, saida + numFotogramas * 2, 0.0f);
  mVoicePool.render(saida, numFotogramas);

  // --- Procesamento de Efectos (só reconfigura se cambiaron os parámetros) ---
  const bool reverbOn = mReverbActiva.load(std::memory_order_relaxed);
  const bool delayOn = mDelayActivo.load(std::memory_order_relaxed);

  if (mEfectosDirty.exchange(false, std::memory_order_relaxed)) {
    const float mixFx = mEfectosMezcla.load(std::memory_order_relaxed);
    const bool syncOn = mDelayLoopSync.load(std::memory_order_relaxed);
    if (reverbOn) {
      mReverb.configurar(mixFx, 0.85f);
    }
    if (delayOn) {
      int32_t tempoDelay = 12000;
      if (syncOn && !mDatosMostra.empty()) {
        float bi = mInicioBucleNorm.load() * mDatosMostra.size();
        float bf = mFinBucleNorm.load() * mDatosMostra.size();
        if (bf > bi)
          tempoDelay = static_cast<int32_t>(bf - bi);
      }
      mDelay.configurar(tempoDelay, 0.4f, mixFx);
    }
  }

  if (reverbOn || delayOn) {
    for (int i = 0; i < numFotogramas; ++i) {
      float mono = (saida[i * 2] + saida[i * 2 + 1]) * 0.5f;
      float procesada = mono;

      if (delayOn)
        procesada = mDelay.procesar(procesada);
      if (reverbOn)
        procesada = mReverb.procesar(procesada);

      // Sumar efecto (wet) ao sinal orixinal (dry)
      // O sinal xa ven mezclado se o procesador interno o fai,
      // pero aquí podemos facer un bypass ou suma paralela.
      // Como o procesar(mono) xa devolve dry/wet mix interno,
      // simplemente asignamos ou sumamos segundo desexemos.
      saida[i * 2] = procesada;
      saida[i * 2 + 1] = procesada;
    }
  }

  const float volume = mVolume.load(std::memory_order_relaxed);
  float nivelPico = 0.0f;
  for (int i = 0; i < numFotogramas * 2; ++i) {
    float x = saida[i] * volume;
    // Aproximación rápida de tanh (polinomio racional, ~3x máis rápido)
    float x2 = x * x;
    saida[i] = x * (27.0f + x2) / (27.0f + 9.0f * x2);
    nivelPico = std::max(nivelPico, std::abs(saida[i]));
  }
  mNivelVU.store(mNivelVU.load() * 0.9f + nivelPico * 0.1f,
                 std::memory_order_relaxed);

  if (mGrabandoSaida.load(std::memory_order_relaxed)) {
    size_t idx = mIndiceGravacionSaida.load(std::memory_order_relaxed);
    if (idx + numFotogramas * 2 <= mBufferGravacionSaida.size()) {
      std::memcpy(mBufferGravacionSaida.data() + idx, saida,
                  numFotogramas * 2 * sizeof(float));
      mIndiceGravacionSaida.store(idx + numFotogramas * 2,
                                  std::memory_order_relaxed);
    } else
      mGrabandoSaida.store(false);
  }
  return oboe::DataCallbackResult::Continue;
}

void MotorAudio::notaActivada(int nota, bool conBucle) {
  mColaEventos.encolar({TipoEventoNota::ACTIVAR, nota, conBucle});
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

void MotorAudio::iniciarGravacionSaida() {
  mBufferGravacionSaida.assign(30 * 48000 * 2, 0.0f);
  mIndiceGravacionSaida.store(0);
  mGrabandoSaida.store(true);
}

void MotorAudio::deterGravacionSaida() {
  mGrabandoSaida.store(false);
  mBufferGravacionSaida.resize(mIndiceGravacionSaida.load());
}

void MotorAudio::obterDatosGravacionSaida(const float **datos,
                                          size_t *lonxitude) const {
  *datos = mBufferGravacionSaida.data();
  *lonxitude = mBufferGravacionSaida.size();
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
  mVoicePool.definirCrossfadeAll(valor);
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

void MotorAudio::resetearMotor() {
  mColaEventos.baleirar();
  mVoicePool.forzarLibre();
}

void MotorAudio::recortarMostra() {
  if (mDatosMostra.empty())
    return;

  float bi = mInicioBucleNorm.load() * static_cast<float>(mDatosMostra.size());
  float bf = mFinBucleNorm.load() * static_cast<float>(mDatosMostra.size());

  size_t inicio = static_cast<size_t>(
      std::clamp(bi, 0.0f, static_cast<float>(mDatosMostra.size() - 1)));
  size_t fin = static_cast<size_t>(
      std::clamp(bf, 0.0f, static_cast<float>(mDatosMostra.size())));

  if (fin <= inicio)
    return;

  // Forzar silencio antes de cambiar o buffer
  mVoicePool.forzarLibre();

  std::vector<float> novoBuffer(mDatosMostra.begin() + inicio,
                                mDatosMostra.begin() + fin);

  // Usar swap pendente para seguridade no fío de audio
  int_fast16_t retries = 0;
  while (mHaiMostraPendente.load(std::memory_order_acquire) &&
         retries++ < 1000) {
    std::this_thread::yield();
  }

  mMostraPendente.swap(novoBuffer);
  mHaiMostraPendente.store(true, std::memory_order_release);

  // Reiniciar marcadores ao 0-100% da nova mostra
  mInicioBucleNorm.store(0.0f);
  mFinBucleNorm.store(1.0f);
}

void MotorAudio::definirEfectosMezcla(float valor) {
  mEfectosMezcla.store(std::clamp(valor, 0.0f, 1.0f));
  mEfectosDirty.store(true, std::memory_order_relaxed);
}

void MotorAudio::activarReverb(bool activo) {
  mReverbActiva.store(activo);
  if (!activo)
    mReverb.reiniciar();
  mEfectosDirty.store(true, std::memory_order_relaxed);
}

void MotorAudio::activarDelay(bool activo) {
  mDelayActivo.store(activo);
  if (!activo)
    mDelay.reiniciar();
  mEfectosDirty.store(true, std::memory_order_relaxed);
}

void MotorAudio::activarDelayLoopSync(bool activo) {
  mDelayLoopSync.store(activo);
  mEfectosDirty.store(true, std::memory_order_relaxed);
}

bool MotorAudio::cargarMostra(const char * /*ruta*/) {
  // TODO: Implementar carga directa de ficheiros (WAV/OGG) se necesario.
  // Por agora, toda a carga faise vía cargarMostraPCM() desde Kotlin.
  return false;
}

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
