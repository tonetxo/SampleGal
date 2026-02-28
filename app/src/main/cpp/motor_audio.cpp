#include "motor_audio.h"
#include <algorithm>
#include <android/log.h>
#include <cmath>
#include <cstring>

#define LOG_TAG "MotorAudio"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace samplegal {

MotorAudio::MotorAudio() {
  // Configura as voces inicialmente como libres
  for (auto &voz : mVoces) {
    (void)voz; // inicialización por defecto no construtor de VozSampler
  }
}

MotorAudio::~MotorAudio() { liberar(); }

bool MotorAudio::inicializar() {
  if (mInicializado)
    return true;

  if (!abrirFluxoSaida()) {
    LOGE("Fallou a apertura do fluxo de saída");
    return false;
  }

  if (!mGravacion.inicializar(kFrecuenciaMostra)) {
    LOGE("Fallou a inicialización do módulo de gravación");
    // Continuamos sen gravación — non é fatal
  }

  mInicializado = true;
  LOGI("Motor inicializado correctamente");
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
  LOGI("Motor liberado");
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
      // Non forzamos kTamanoBuffer para que Oboe use o tamaño óptimo do
      // hardware (Burst Size)
      ->setDataCallback(this);

  oboe::Result resultado = constructor.openStream(mFluxoSaida);
  if (resultado != oboe::Result::OK) {
    LOGE("openStream fallou: %s", oboe::convertToText(resultado));
    return false;
  }

  resultado = mFluxoSaida->start();
  if (resultado != oboe::Result::OK) {
    LOGE("start fallou: %s", oboe::convertToText(resultado));
    return false;
  }

  // Configurar o tamaño real do buffer: burstSize * 4 ofrece máis marxe
  // contra under-runs en hardware de gama media (~5ms latencia extra)
  int32_t burstSize = mFluxoSaida->getFramesPerBurst();
  mFluxoSaida->setBufferSizeInFrames(burstSize * 4);

  LOGI("Fluxo de saída aberto: %d Hz, latencia estimada: %d ms, Buffer: %d",
       mFluxoSaida->getSampleRate(),
       (int)(burstSize * 1000 / mFluxoSaida->getSampleRate()),
       mFluxoSaida->getBufferSizeInFrames());
  return true;
}

// ── Callback de audio (execútase no hilo de audio de alta prioridade)
// ─────────

oboe::DataCallbackResult MotorAudio::onAudioReady(oboe::AudioStream * /*fluxo*/,
                                                  void *audioData,
                                                  int32_t numFotogramas) {

  // ── Drenar a cola de eventos de nota (fío JNI → fío de audio) ─────────────
  // É seguro: só este fío (audio) consume da cola.
  EventoNota evento;
  while (mColaEventos.desencolar(evento)) {
    if (evento.tipo == TipoEventoNota::ACTIVAR)
      procesarNotaActivada(evento.nota);
    else
      procesarNotaDesactivada(evento.nota);
  }

  // ── Adoptar mostra pendente (swap seguro no fío de audio) ─────────────────
  if (mHaiMostraPendente.load(std::memory_order_acquire)) {
    for (auto &voz : mVoces) {
      voz.forzarLibre();
    }
    mDatosMostra.swap(mMostraPendente);
    mHaiMostraPendente.store(false, std::memory_order_release);
  }

  auto *saida = reinterpret_cast<float *>(audioData);

  // Limpar o buffer de saída
  std::fill(saida, saida + numFotogramas * 2, 0.0f);

  const float volume = mVolume.load(std::memory_order_relaxed);
  float nivelPico = 0.0f;

  // Mesturar todas as voces activas
  for (auto &voz : mVoces) {
    if (voz.estaActiva()) {
      voz.render(saida, numFotogramas);
    }
  }

  // Aplicar volume mestre, saturación suave (soft clipping) e calcular nivel VU
  for (int i = 0; i < numFotogramas * 2; ++i) {
    saida[i] = std::tanh(saida[i] * volume);
    float absSample = std::fabs(saida[i]);
    if (absSample > nivelPico)
      nivelPico = absSample;
  }

  // Actualizar VU meter con suavizado exponencial
  float vuActual = mNivelVU.load(std::memory_order_relaxed);
  mNivelVU.store(vuActual * 0.9f + nivelPico * 0.1f, std::memory_order_relaxed);

  // ── Captura de saída para gravación de debug ─────────────────────────────
  if (mGrabandoSalida.load(std::memory_order_relaxed)) {
    const float *pSaida = static_cast<const float *>(audioData);
    size_t numMostras = numFotogramas * 2;
    size_t idx = mIndiceGrabacionSalida.load(std::memory_order_relaxed);
    if (idx + numMostras <= mBufferGrabacionSalida.size()) {
      std::memcpy(mBufferGrabacionSalida.data() + idx, pSaida,
                  numMostras * sizeof(float));
      mIndiceGrabacionSalida.store(idx + numMostras, std::memory_order_relaxed);
    } else {
      mGrabandoSalida.store(false, std::memory_order_relaxed);
    }
  }

  return oboe::DataCallbackResult::Continue;
}

// ── Reprodución (chamada dende o fío JNI)
// ───────────────────────────────────────────────────────────────

void MotorAudio::notaActivada(int nota) {
  // So encolar — NON tocar voces directo: o audio thread pode estar lendo
  mColaEventos.encolar({TipoEventoNota::ACTIVAR, nota});
}

void MotorAudio::notaDesactivada(int nota) {
  mColaEventos.encolar({TipoEventoNota::DESACTIVAR, nota});
}

// ── Procesamento de notas (chamado dende o fío de audio)
// ───────────────────────────────────────────────────────────────

void MotorAudio::procesarNotaActivada(int nota) {
  VozSampler *vozSeleccionada = nullptr;

  // 1. Tentar atopar unha voz libre
  for (auto &voz : mVoces) {
    if (!voz.estaActiva()) {
      vozSeleccionada = &voz;
      break;
    }
  }

  // 2. Se non hai voces libres, facer "Voice Stealing" intelixente
  if (!vozSeleccionada) {
    // Prioridade: voces en ROUBANDO > LIBERANDO > calquera (voz 0 como
    // fallback)
    for (auto &voz : mVoces) {
      if (voz.obterEstado() == EstadoVoz::ROUBANDO) {
        vozSeleccionada = &voz;
        break;
      }
    }
    if (!vozSeleccionada) {
      for (auto &voz : mVoces) {
        if (voz.obterEstado() == EstadoVoz::LIBERANDO) {
          vozSeleccionada = &voz;
          break;
        }
      }
    }
    if (!vozSeleccionada) {
      vozSeleccionada = &mVoces[0];
    }
  }

  const float intensidade = mIntensidade.load();
  const float ton = mTon.load();

  int notaTransposta = nota + static_cast<int>(ton);
  notaTransposta = std::clamp(notaTransposta, 0, 127);

  double posicionInicial = 0.0;
  size_t bi = 0;
  size_t bf = 0;
  int32_t cf = 0;

  if (!mDatosMostra.empty()) {
    bi = static_cast<size_t>(mInicioBucleNorm.load() * mDatosMostra.size());
    bf = static_cast<size_t>(mFinBucleNorm.load() * mDatosMostra.size());
    size_t lonBucle = (bf > bi) ? (bf - bi) : 0;
    cf = static_cast<int32_t>(mCrossfadeNorm.load() * lonBucle);

    // Modo só loop: iniciar reprodución no punto de inicio do bucle
    if (mModoBucle.load() == 1) {
      posicionInicial = static_cast<double>(bi);
    }
  }

  // Se a voz estaba libre, activala; se non, roubala suavemente
  if (!vozSeleccionada->estaActiva()) {
    vozSeleccionada->activar(notaTransposta, intensidade,
                             mDatosMostra.empty() ? nullptr
                                                  : mDatosMostra.data(),
                             mDatosMostra.size(), kFrecuenciaMostra, posicionInicial);
  } else {
    vozSeleccionada->roubar(notaTransposta, intensidade,
                            mDatosMostra.empty() ? nullptr
                                                 : mDatosMostra.data(),
                            mDatosMostra.size(), kFrecuenciaMostra, posicionInicial);
  }

  // Aplicar puntos de bucle e crossfade do usuario (persistentes)
  if (!mDatosMostra.empty()) {
    vozSeleccionada->definirPuntosBucle(bi, bf);
    vozSeleccionada->definirCrossfade(cf);
    // TimeStretch: activar se corresponde
    vozSeleccionada->activarTimeStretch(mTimeStretchActivo.load());
  }
}

void MotorAudio::procesarNotaDesactivada(int nota) {
  // Libera todas as voces que están a tocar esa nota
  // (Nota: para un seguimento exacto por nota necesitaría gardar qué voz →
  // nota)
  for (auto &voz : mVoces) {
    if (voz.estaActiva() && voz.obterNota() == nota) {
      voz.liberarNota();
    }
  }
}

// ── Gravación
// ─────────────────────────────────────────────────────────────────

void MotorAudio::iniciarGravacion() {
  mGravacion.reiniciar();
  mGravacion.iniciar();
  if (mGravacion.estado() == EstadoGravacion::GRAVANDO) {
    LOGI("MotorAudio: Gravación iniciada con éxito");
  } else {
    LOGE("MotorAudio: Fallou o inicio da gravación");
  }
}

void MotorAudio::deterGravacion() {
  mGravacion.deter();
  // Transferir o gravado como mostra pendente (o fío de audio fará o swap)
  if (mGravacion.lonxitude() > 0) {
    // Esperar a que se consuma calquera mostra pendente anterior
    while (mHaiMostraPendente.load(std::memory_order_acquire)) {
      // Spin moi breve — o callback de audio é rápido
    }
    mMostraPendente.assign(mGravacion.datos(),
                           mGravacion.datos() + mGravacion.lonxitude());
    mHaiMostraPendente.store(true, std::memory_order_release);
    LOGI("Gravación rematada: %zu mostras (pendente de swap)",
         mMostraPendente.size());
  }
}

// ── Gravación de Saída (Debug) ───────────────────────────────────────────────

void MotorAudio::iniciarGrabacionSalida() {
  // PRE-ALOCAR MEMORIA fóra do fío de audio
  // 30 segundos a 48kHz estéreo = 2.88M mostras (~11.5 MB)
  mBufferGrabacionSalida.assign(30 * 48000 * 2, 0.0f);
  mIndiceGrabacionSalida.store(0, std::memory_order_relaxed);
  mGrabandoSalida.store(true);
  LOGI("Gravación de SAÍDA iniciada (memoria pre-alocada)");
}

void MotorAudio::deterGrabacionSalida() {
  mGrabandoSalida.store(false);
  // Axustar o tamaño ao que realmente se gravou
  size_t idx = mIndiceGrabacionSalida.load(std::memory_order_relaxed);
  mBufferGrabacionSalida.resize(idx);
  LOGI("Gravación de SAÍDA detida: %zu mostras", mBufferGrabacionSalida.size());
}

void MotorAudio::obterDatosGravacionSalida(const float **datos,
                                           size_t *lonxitude) const {
  *datos = mBufferGrabacionSalida.data();
  *lonxitude = mBufferGrabacionSalida.size();
}

// ── Parámetros
// ────────────────────────────────────────────────────────────────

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

  if (mDatosMostra.empty())
    return;

  size_t i = static_cast<size_t>(inicio * mDatosMostra.size());
  size_t f = static_cast<size_t>(fin * mDatosMostra.size());

  for (auto &voz : mVoces) {
    voz.definirPuntosBucle(i, f);
  }
}

void MotorAudio::definirCrossfade(float valor) {
  mCrossfadeNorm.store(std::clamp(valor, 0.0f, 1.0f));

  if (mDatosMostra.empty())
    return;

  float ini = mInicioBucleNorm.load();
  float fin = mFinBucleNorm.load();
  size_t bi = static_cast<size_t>(ini * mDatosMostra.size());
  size_t bf = static_cast<size_t>(fin * mDatosMostra.size());
  size_t lonBucle = (bf > bi) ? (bf - bi) : 0;
  int32_t cf = static_cast<int32_t>(valor * lonBucle);

  for (auto &voz : mVoces) {
    voz.definirCrossfade(cf);
  }
}

void MotorAudio::definirModoBucle(int modo) { mModoBucle.store(modo); }

void MotorAudio::activarTimeStretch(bool activo) {
  mTimeStretchActivo.store(activo);
  // Propagar ás voces activas
  for (auto &voz : mVoces) {
    voz.activarTimeStretch(activo);
  }
}

void MotorAudio::definirADSR(float ataque, float decay, float sustain,
                             float release) {
  for (auto &voz : mVoces) {
    voz.definirADSR(ataque, decay, sustain, release);
  }
}

void MotorAudio::definirSuavizadoPitch(float rate) {
  for (auto &voz : mVoces) {
    voz.definirSuavizadoPitch(rate);
  }
}

// ── Carga de mostras
// ──────────────────────────────────────────────────────────

bool MotorAudio::cargarMostra(const char *ruta) {
  // A decodificación real faise en Kotlin con MediaCodec
  // (DecodificadorAudio.kt) e os datos PCM envíanse vía cargarMostraPCM(). Esta
  // función rexistra só a intención.
  LOGI("Solicitude de carga de mostra: %s", ruta);
  return true;
}

bool MotorAudio::cargarMostraPCM(const float *datos, size_t numMostras) {
  if (!datos || numMostras == 0) {
    LOGE("cargarMostraPCM: datos nulos ou lonxitude cero");
    return false;
  }
  // Esperar a que se consuma calquera mostra pendente anterior
  while (mHaiMostraPendente.load(std::memory_order_acquire)) {
    // Spin moi breve — o callback de audio é rápido
  }
  // Escribir no buffer de staging (fío JNI). O fío de audio fará o swap.
  mMostraPendente.assign(datos, datos + numMostras);
  mHaiMostraPendente.store(true, std::memory_order_release);
  LOGI("Mostra PCM preparada para swap: %zu mostras (%.2f s)", numMostras,
       static_cast<float>(numMostras) / static_cast<float>(kFrecuenciaMostra));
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
  // Retornar a posición da primeira voz que atopemos activa e que sexa de tipo
  // MOSTRA
  for (const auto &voz : mVoces) {
    if (voz.estaActiva()) {
      return voz.obterPosicionRelativa();
    }
  }
  return -1.0f; // Indica que non hai nada soando
}

} // namespace samplegal
