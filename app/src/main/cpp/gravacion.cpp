#include "gravacion.h"
#include <algorithm>
#include <android/log.h>
#include <chrono>
#include <cmath>
#include <cstring>
#include <oboe/Oboe.h>
#include <thread>

#define LOG_TAG "Gravacion"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace samplegal {

/// Clase interna que implementa o callback de entrada de Oboe
class CallbackEntrada : public oboe::AudioStreamDataCallback {
public:
  explicit CallbackEntrada(Gravacion &gravacion) : mGravacion(gravacion) {}

  oboe::DataCallbackResult onAudioReady(oboe::AudioStream * /*fluxo*/,
                                        void *audioData,
                                        int32_t numFotogramas) override {
    if (mGravacion.estado() == EstadoGravacion::GRAVANDO) {
      mGravacion.procesarFotogramas(reinterpret_cast<const float *>(audioData),
                                    numFotogramas);
    }
    return oboe::DataCallbackResult::Continue;
  }

private:
  Gravacion &mGravacion;
};

// ── Construtor / destrutor
// ────────────────────────────────────────────────────

Gravacion::Gravacion(size_t capacidadeMaximaFotogramas)
    : mCapacidadeMaxima(capacidadeMaximaFotogramas) {
  // Pre-alocar TODO o buffer para evitar realocacións durante a gravación
  mBuffer.resize(mCapacidadeMaxima, 0.0f);
}

// ── Inicialización
// ────────────────────────────────────────────────────────────

bool Gravacion::inicializar(int32_t frecuenciaMostra) {
  mFrecuenciaMostra = frecuenciaMostra;

  mCallbackEntrada.reset(new CallbackEntrada(*this));

  oboe::AudioStreamBuilder constructor;
  constructor.setDirection(oboe::Direction::Input)
      ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
      ->setSharingMode(oboe::SharingMode::Exclusive)
      ->setFormat(oboe::AudioFormat::Float)
      ->setChannelCount(oboe::ChannelCount::Mono)
      ->setSampleRate(frecuenciaMostra)
      ->setDataCallback(mCallbackEntrada.get());

  oboe::Result resultado = constructor.openStream(mFluxoEntrada);
  if (resultado != oboe::Result::OK) {
    LOGE("Non se puido abrir o fluxo de entrada: %s",
         oboe::convertToText(resultado));
    mCallbackEntrada.reset();
    return false;
  }

  // Oboe retén as referencias internamente, pero gardamos o shared_ptr para non
  // destruílo

  LOGI("Módulo de gravación inicializado: %d Hz mono", frecuenciaMostra);
  return true;
}

void Gravacion::liberar() {
  if (mFluxoEntrada) {
    mFluxoEntrada->stop();
    mFluxoEntrada->close();
    mFluxoEntrada.reset();
    mCallbackEntrada.reset();
  }
}

// ── Control de gravación
// ──────────────────────────────────────────────────────

void Gravacion::iniciar() {
  if (!mFluxoEntrada) {
    LOGI("iniciar: Fluxo de entrada nulo. Tentando inicializar...");
    inicializar(mFrecuenciaMostra);
    if (!mFluxoEntrada) {
      LOGE("iniciar: Fallou a inicialización do fluxo de entrada");
      return;
    }
  }

  // Resetear métricas
  mNivelVU.store(0.0f);
  mPosEscribir = 0;
  mPosFinal = 0;

  oboe::Result resultado = oboe::Result::ErrorBase;
  int reintentos = 3;

  while (reintentos > 0) {
    resultado = mFluxoEntrada->start();
    if (resultado == oboe::Result::OK) {
      break;
    }
    LOGW("iniciar: Fallou o start() do fluxo de entrada: %s",
         oboe::convertToText(resultado));

    // Se fallou, o fluxo pode estar desconectado. Recrear completamente:
    liberar();
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    LOGI("iniciar: Recreando fluxo de entrada...");
    inicializar(mFrecuenciaMostra);

    if (!mFluxoEntrada) {
      LOGE("iniciar: Non se puido recrear o fluxo");
      break;
    }

    reintentos--;
  }

  if (resultado == oboe::Result::OK) {
    mEstado.store(EstadoGravacion::GRAVANDO);
    LOGI("Gravación iniciada correctamente");
  } else {
    LOGE("iniciar: Non se puido iniciar a gravación tras varios intentos: %s",
         oboe::convertToText(resultado));
    mEstado.store(EstadoGravacion::PREPARADA);
  }
}

void Gravacion::deter() {
  mEstado.store(EstadoGravacion::REMATADA);
  if (mFluxoEntrada) {
    mFluxoEntrada->stop();
  }
  mPosFinal = mPosEscribir;
  LOGI("Gravación rematada: %zu fotogramas capturados", mPosFinal);
}

void Gravacion::reiniciar() {
  // Non facemos clear(): mantemos a memoria alocada, só reiniciamos o índice
  mPosEscribir = 0;
  mPosFinal = 0;
  mNivelVU.store(0.0f);
  mEstado.store(EstadoGravacion::PREPARADA);
}

// ── Callback (hilo de audio)
// ──────────────────────────────────────────────────

void Gravacion::procesarFotogramas(const float *datos, int32_t numFotogramas) {
  // Evitar sobrepasar a capacidade máxima
  size_t espazoDispo = mCapacidadeMaxima - mPosEscribir;
  size_t copiar = std::min(static_cast<size_t>(numFotogramas), espazoDispo);

  if (copiar == 0) {
    // Buffer cheo — deter automaticamente
    deter();
    return;
  }

  float nivelPico = 0.0f;
  for (size_t i = 0; i < copiar; ++i) {
    float absV = std::fabs(datos[i]);
    if (absV > nivelPico)
      nivelPico = absV;
  }

  float vuActual = mNivelVU.load();
  mNivelVU.store(vuActual * 0.8f + nivelPico * 0.2f);

  // Copia segura sen alocacións (memcpy sobre buffer pre-alocado)
  std::memcpy(mBuffer.data() + mPosEscribir, datos, copiar * sizeof(float));
  mPosEscribir += copiar;
}

} // namespace samplegal
