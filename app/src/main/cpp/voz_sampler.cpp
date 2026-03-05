#include "voz_sampler.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace samplegal {

static constexpr float kPi = 3.14159265358979323846f;
static constexpr int32_t kCrossfadeMinimo = 512;
static constexpr int32_t kLutSize = 1024;

// LUT de equal-power crossfade (thread-safe via std::once_flag)
static float sEqPowerLutOut[kLutSize];
static float sEqPowerLutIn[kLutSize];
static std::once_flag sLutFlag;

static void inicializarLUT() {
  for (int i = 0; i < kLutSize; ++i) {
    float alpha = static_cast<float>(i) / (kLutSize - 1);
    sEqPowerLutOut[i] = std::cos(alpha * kPi * 0.5f);
    sEqPowerLutIn[i] = std::sin(alpha * kPi * 0.5f);
  }
}

VozSampler::VozSampler() {
  std::call_once(sLutFlag, inicializarLUT);
  mTimeStretcher = std::make_unique<TimeStretcher>(48000, 1);
  mBufferEntradaRT.resize(kBufferRTSize);
  mBufferSaidaRT.resize(kBufferRTSize);
}

VozSampler::~VozSampler() = default;

int32_t VozSampler::obterLatenciaInicial() const {
  if (mTimeStretcher && mTimeStretchActivo.load(std::memory_order_relaxed)) {
    return mTimeStretcher->obterLatenciaInicial();
  }
  return 0;
}

void VozSampler::activar(int nota, float velocidade, float ton,
                         const float *datosMostra, size_t lonxitudeMostra,
                         int32_t frecuenciaMostra, double posicionInicial,
                         bool conBucle) {
  mFrecuenciaMostra = frecuenciaMostra;
  mVelocidade = velocidade;

  int notaTransposta = std::clamp(nota + static_cast<int>(ton), 0, 127);
  mFrecuencia = notaAFrecuencia(notaTransposta);
  mNotaActual = nota;

  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;
  mPosicion = posicionInicial;

  size_t iniB = mInicioBucle.load(std::memory_order_relaxed);
  size_t finB = mFinBucle.load(std::memory_order_relaxed);
  mBucleActivo.store(conBucle && (finB > iniB), std::memory_order_relaxed);

  static constexpr float kFrecBase = 261.63f;
  mRatePitchObxectivo = static_cast<float>(mFrecuencia) / kFrecBase;
  mRatePitchSuavizado = mRatePitchObxectivo;
  mIncremento = static_cast<double>(mRatePitchSuavizado);

  // Configurar TimeStretcher SÓ se Stretch está activo
  bool stretchActivo = mTimeStretchActivo.load(std::memory_order_relaxed);
  if (stretchActivo && mTimeStretcher && mDatosMostra && mLonxitudeMostra > 0) {
    mTimeStretcher->inicializar(datosMostra, lonxitudeMostra);
    mTimeStretcher->definirRatioPitch(mRatePitchObxectivo);
    mTimeStretcher->activar(true);

    mLatenciaInicial = obterLatenciaInicial();
    mMostrasProcesadas = 0;
    mLatenciaRespetada = false;
    mFadeInRestante = kFadeInDuracion;
  } else {
    mLatenciaInicial = 0;
    mMostrasProcesadas = 0;
    mLatenciaRespetada = true;
    mFadeInRestante = kFadeInDuracion;
    if (mTimeStretcher)
      mTimeStretcher->activar(false);
  }

  mEnvelope.configurar(mAtaqueActual, mDecayActual, mSustainActual,
                       mReleaseActual, 0.010f,
                       static_cast<float>(mFrecuenciaMostra));

  mDcX1 = 0.0f;
  mDcZ1 = 0.0f;
  mEnvelope.gatillo(true);
}

void VozSampler::roubar(int nota, float velocidade, float ton,
                        const float *datosMostra, size_t lonxitudeMostra,
                        int32_t frecuenciaMostra, double posicionInicial,
                        bool conBucle) {
  mNotaPendente = nota;
  mVelocidadePendente = velocidade;
  mTonPendente = ton;
  mDatosMostraPendente = datosMostra;
  mLonxitudeMostraPendente = lonxitudeMostra;
  mFrecuenciaMostraPendente = frecuenciaMostra;
  mPosicionPendente = posicionInicial;
  mBuclePendente = conBucle;

  if (mEnvelope.obterEstado() == EstadoVoz::LIBRE ||
      mEnvelope.obterNivel() <= 0.0f) {
    activar(nota, velocidade, ton, datosMostra, lonxitudeMostra,
            frecuenciaMostra, posicionInicial, conBucle);
    mNotaPendente = -1;
  } else {
    mEnvelope.roubar();
  }
}

void VozSampler::liberarNota() { mEnvelope.gatillo(false); }
bool VozSampler::estaActiva() const { return mEnvelope.estaActivo(); }

void VozSampler::definirPuntosBucle(size_t inicio, size_t fin) {
  mInicioBucle.store(inicio, std::memory_order_relaxed);
  mFinBucle.store(
      std::min(fin, mLonxitudeMostra > 0 ? mLonxitudeMostra - 1 : (size_t)0),
      std::memory_order_relaxed);
}

void VozSampler::desactivarBucle() {
  mBucleActivo.store(false, std::memory_order_relaxed);
}

void VozSampler::definirCrossfade(float percentaxe) {
  mCrossfadePercentaxe.store(std::clamp(percentaxe, 0.0f, 1.0f),
                             std::memory_order_relaxed);
}

void VozSampler::definirPosicionInicial(double posicion) {
  mPosicion = posicion;
}

void VozSampler::activarTimeStretch(bool activo) {
  mTimeStretchActivo.store(activo, std::memory_order_relaxed);
  if (mTimeStretcher)
    mTimeStretcher->activar(activo);
}

void VozSampler::definirADSR(float ataque, float decay, float sustain,
                             float release) {
  mAtaqueActual = ataque;
  mDecayActual = decay;
  mSustainActual = sustain;
  mReleaseActual = release;
  mEnvelope.configurar(ataque, decay, sustain, release, 0.010f,
                       static_cast<float>(mFrecuenciaMostra));
}

void VozSampler::definirSuavizadoPitch(float rate) {
  mRateSuavizadoPitch = std::clamp(rate, 0.01f, 0.5f);
}

float VozSampler::obterPosicionRelativa() const {
  if (mLonxitudeMostra == 0)
    return 0.0f;

  double pos = mPosicion;
  bool stretchActivo = mTimeStretchActivo.load(std::memory_order_relaxed);

  if (stretchActivo && mTimeStretcher && mTimeStretcher->estaActivo()) {
    // Compensar a latencia de RubberBand (a saída vai por detrás da entrada)
    pos -= static_cast<double>(mLatenciaInicial);
    if (pos < 0.0)
      pos = 0.0;
  }

  return static_cast<float>(pos / static_cast<double>(mLonxitudeMostra));
}

// ============================================================================
// FUNCIÓNS AUXILIARES EXTRAÍDAS
// ============================================================================

float VozSampler::lerMostraBuffer() {
  if (!mDatosMostra || mLonxitudeMostra == 0)
    return 0.0f;

  size_t idx = static_cast<size_t>(mPosicion);
  if (idx >= mLonxitudeMostra)
    return 0.0f;

  size_t i0 = idx;
  size_t i1 = std::min(idx + 1, mLonxitudeMostra - 1);
  float f = static_cast<float>(mPosicion - static_cast<double>(i0));
  return mDatosMostra[i0] + f * (mDatosMostra[i1] - mDatosMostra[i0]);
}

size_t VozSampler::calcularLonxitudeCrossfade(size_t lonBucle, float cfPercent,
                                              bool bucle) const {
  if (!bucle || lonBucle <= static_cast<size_t>(kCrossfadeMinimo * 2)) {
    return 0;
  }
  return static_cast<size_t>(
      kCrossfadeMinimo +
      cfPercent * (static_cast<float>(lonBucle) / 2.0f - kCrossfadeMinimo));
}

float VozSampler::aplicarCrossfadeBucle(float mostra, size_t iniB, size_t finB,
                                        size_t cfLen) const {
  if (cfLen == 0 || mLonxitudeMostra == 0 || !mDatosMostra)
    return mostra;

  double dIni = static_cast<double>(iniB);
  double dFin = static_cast<double>(finB);
  double dLon = dFin - dIni;
  double halfCf = static_cast<double>(cfLen) * 0.5;

  double alpha = -1.0;
  double posOther = 0.0;

  // Rexión centrada no salto de posicion: [finB - halfCf, finB] e [iniB,
  // iniB + halfCf]
  if (mPosicion >= dFin - halfCf && mPosicion < dFin) {
    // Fase 1: Final do bucle mixando cara ao inicio
    alpha = (mPosicion - (dFin - halfCf)) / static_cast<double>(cfLen);
    posOther = mPosicion - dLon;
  } else if (mPosicion >= dIni && mPosicion < dIni + halfCf) {
    // Fase 2: Inicio do bucle mixando dende o final
    alpha = (mPosicion - dIni + halfCf) / static_cast<double>(cfLen);
    posOther = mPosicion + dLon;
  }

  if (alpha >= 0.0) {
    // Seguridade: asegurar que posOther está dentro de límites antes de cast
    if (posOther < 0.0)
      posOther = 0.0;
    if (posOther >= static_cast<double>(mLonxitudeMostra))
      posOther = static_cast<double>(mLonxitudeMostra - 1);

    size_t i0 = static_cast<size_t>(posOther);
    size_t i1 = std::min(i0 + 1, mLonxitudeMostra - 1);
    float frac = static_cast<float>(posOther - static_cast<double>(i0));
    float mostraOther =
        mDatosMostra[i0] + frac * (mDatosMostra[i1] - mDatosMostra[i0]);

    float fAlpha = static_cast<float>(alpha);
    int lutIdx =
        std::clamp(static_cast<int>(fAlpha * (kLutSize - 1)), 0, kLutSize - 1);

    if (mPosicion < dFin && mPosicion >= dFin - halfCf) {
      // Fase 1: fading out 'mostra' (End), fading in 'mostraOther' (Start)
      // Usamos a LUT que xa ten o suavizado sinusoidal (S-Curve)
      return mostra * sEqPowerLutOut[lutIdx] +
             mostraOther * sEqPowerLutIn[lutIdx];
    } else {
      // Fase 2: fading in 'mostra' (Start), fading out 'mostraOther' (End)
      return mostra * sEqPowerLutIn[lutIdx] +
             mostraOther * sEqPowerLutOut[lutIdx];
    }
  }

  return mostra;
}

bool VozSampler::procesarNotaPendente(float &env) {
  if (mEnvelope.obterEstado() != EstadoVoz::LIBRE)
    return false;

  if (mNotaPendente != -1) {
    activar(mNotaPendente, mVelocidadePendente, mTonPendente,
            mDatosMostraPendente, mLonxitudeMostraPendente,
            mFrecuenciaMostraPendente, mPosicionPendente, mBuclePendente);
    mNotaPendente = -1;
    env = mEnvelope.obterNivel();
    return false; // continúa o render con nova nota
  }
  return true; // break: non hai máis que facer
}

void VozSampler::avanzarPosicion(double incremento, bool bucle, size_t iniB,
                                 size_t finB, size_t lonB) {
  mPosicion += incremento;
  if (bucle && mPosicion >= static_cast<double>(finB)) {
    if (lonB > 0) {
      mPosicion = static_cast<double>(iniB) +
                  std::fmod(mPosicion - static_cast<double>(finB),
                            static_cast<double>(lonB));
    } else {
      mPosicion = static_cast<double>(iniB);
    }
  } else if (!bucle && mPosicion >= static_cast<double>(mLonxitudeMostra)) {
    mPosicion = static_cast<double>(mLonxitudeMostra);
    liberarNota();
  }
}

// ============================================================================
// RENDER PRINCIPAL — despacha a renderStretch() ou renderNormal()
// ============================================================================

void VozSampler::render(float *bufferSaida, int32_t numFotogramas) {
  if (!mDatosMostra || mLonxitudeMostra == 0 || !estaActiva())
    return;

  bool stretchActivo = mTimeStretchActivo.load(std::memory_order_relaxed);
  size_t iniB = mInicioBucle.load(std::memory_order_relaxed);
  size_t finB = mFinBucle.load(std::memory_order_relaxed);
  bool bucle = mBucleActivo.load(std::memory_order_relaxed);

  if (stretchActivo && mTimeStretcher && mTimeStretcher->estaActivo()) {
    renderStretch(bufferSaida, numFotogramas, iniB, finB, bucle);
  } else {
    renderNormal(bufferSaida, numFotogramas, iniB, finB, bucle);
  }
}

// ============================================================================
// MODO STRETCH con RubberBand
// ============================================================================

void VozSampler::renderStretch(float *bufferSaida, int32_t numFotogramas,
                               size_t iniB, size_t finB, bool bucle) {
  if (static_cast<size_t>(numFotogramas) > mBufferSaidaRT.size()) {
    mBufferSaidaRT.resize(numFotogramas);
  }

  float cfPercent = mCrossfadePercentaxe.load(std::memory_order_relaxed);
  size_t lonB = (finB > iniB) ? (finB - iniB) : 0;
  size_t cfLen = calcularLonxitudeCrossfade(lonB, cfPercent, bucle);

  // Paradigma Demand-Driven con límite de iteracións para previr bucles
  // infinitos
  int maxIteracionsDD = 64;
  while (estaActiva() && mTimeStretcher->dispoñibles() < numFotogramas &&
         maxIteracionsDD-- > 0) {
    int req = mTimeStretcher->mostrasRequiridas();
    if (req <= 0)
      req = 128; // Fallback se RubberBand non sabe cantas quere

    // Evitar realocacións de memoria polo fío de audio limitando o buffer
    req = std::min(req, static_cast<int>(mBufferEntradaRT.size()));

    for (int i = 0; i < req; ++i) {
      float mostra = lerMostraBuffer();
      mostra = aplicarCrossfadeBucle(mostra, iniB, finB, cfLen);
      mBufferEntradaRT[i] = mostra;

      avanzarPosicion(1.0, bucle, iniB, finB, lonB);
    }
    mTimeStretcher->procesarEntrada(mBufferEntradaRT.data(), req);
  }

  // Debug RT
  mDbgAvail.store(mTimeStretcher->dispoñibles(), std::memory_order_relaxed);
  mDbgPos.store(static_cast<float>(mPosicion), std::memory_order_relaxed);

  // Recupera o sinal procesado por RubberBand
  bool haiDatos =
      mTimeStretcher->recuperarSaida(mBufferSaidaRT.data(), numFotogramas);
  mMostrasProcesadas += numFotogramas;

  for (int32_t i = 0; i < numFotogramas; ++i) {
    float env = mEnvelope.procesar();
    if (procesarNotaPendente(env))
      break;

    float fade = 1.0f;
    if (!mLatenciaRespetada && mMostrasProcesadas >= mLatenciaInicial) {
      mLatenciaRespetada = true;
    }
    if (!mLatenciaRespetada) {
      fade = 0.0f;
    } else if (mFadeInRestante > 0) {
      float alpha = static_cast<float>(kFadeInDuracion - mFadeInRestante) /
                    kFadeInDuracion;
      fade = std::sin(alpha * kPi * 0.5f);
      mFadeInRestante--;
    }

    float mostra = (haiDatos ? mBufferSaidaRT[i] : 0.0f) * fade;
    float filtrada = mostra - mDcX1 + 0.999f * mDcZ1;
    mDcX1 = mostra;
    mDcZ1 = filtrada;

    float saida = filtrada * env * mVelocidade;
    bufferSaida[i * 2] += saida;
    bufferSaida[i * 2 + 1] += saida;
  }
}

// ============================================================================
// MODO NORMAL: Resampling clásico
// ============================================================================

void VozSampler::renderNormal(float *bufferSaida, int32_t numFotogramas,
                              size_t iniB, size_t finB, bool bucle) {
  float cfPercent = mCrossfadePercentaxe.load(std::memory_order_relaxed);
  size_t lonB = (finB > iniB) ? (finB - iniB) : 0;
  size_t cfLen = calcularLonxitudeCrossfade(lonB, cfPercent, bucle);

  for (int32_t i = 0; i < numFotogramas; ++i) {
    float env = mEnvelope.procesar();
    if (procesarNotaPendente(env))
      break;

    mRatePitchSuavizado +=
        (mRatePitchObxectivo - mRatePitchSuavizado) * mRateSuavizadoPitch;
    mIncremento = static_cast<double>(mRatePitchSuavizado);

    // Ler mostra con resampling (interpolación linear)
    float mostra = lerMostraBuffer();

    // Crossfade no bucle
    mostra = aplicarCrossfadeBucle(mostra, iniB, finB, cfLen);

    // Filtro DC
    float filtrada = mostra - mDcX1 + 0.999f * mDcZ1;
    mDcX1 = mostra;
    mDcZ1 = filtrada;
    mostra = filtrada;

    // Fade-in
    if (mFadeInRestante > 0) {
      float alpha = static_cast<float>(kFadeInDuracion - mFadeInRestante) /
                    kFadeInDuracion;
      mostra *= std::sin(alpha * kPi * 0.5f);
      mFadeInRestante--;
    }

    float saida = mostra * env * mVelocidade;
    bufferSaida[i * 2] += saida;
    bufferSaida[i * 2 + 1] += saida;

    // Avanzar posición e xestionar bucle
    avanzarPosicion(mIncremento, bucle, iniB, finB, lonB);
  }
}

float VozSampler::notaAFrecuencia(int nota) {
  return 440.0f * std::pow(2.0f, (nota - 69) / 12.0f);
}

} // namespace samplegal
