#include "voz_sampler.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace samplegal {

static constexpr float kPi = 3.14159265358979323846f;
static constexpr int32_t kCrossfadeMinimo = 2048;
static constexpr int32_t kCrossfadeSuavizado = 256;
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
                       mReleaseActual, 0.050f,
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
    if (mTimeStretchActivo.load(std::memory_order_relaxed) && mTimeStretcher) {
      mTimeStretcher->reiniciar();
    }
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

float VozSampler::lerMostraEnPosicion(double posicion) const {
  if (!mDatosMostra || mLonxitudeMostra == 0)
    return 0.0f;

  size_t idx = static_cast<size_t>(posicion);
  if (idx >= mLonxitudeMostra)
    idx = mLonxitudeMostra - 1;
    
  size_t i0 = idx;
  size_t i1 = std::min(idx + 1, mLonxitudeMostra - 1);
  float f = static_cast<float>(posicion - static_cast<double>(i0));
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
  double dCfLen = static_cast<double>(cfLen);
  double zonaInicio = dFin - dCfLen;
  double zonaFadeIn = zonaInicio + dCfLen * 0.1;

  // Fóra da zona de crossfade: retornar mostra directamente
  if (mPosicion >= dFin)
    return mostra;

  // Zona de crossfade completa: [finB - cfLen, finB)
  if (mPosicion >= zonaInicio) {
    double alpha = (mPosicion - zonaInicio) / dCfLen;
    alpha = std::clamp(alpha, 0.0, 1.0);

    // Posición espello no inicio do bucle
    double posOther = dIni + (mPosicion - zonaInicio);

    // Seguridade: asegurar límites
    if (posOther >= static_cast<double>(mLonxitudeMostra))
      posOther = static_cast<double>(mLonxitudeMostra - 1);

    // Interpolación linear da mostra espello
    size_t i0 = static_cast<size_t>(posOther);
    size_t i1 = std::min(i0 + 1, mLonxitudeMostra - 1);
    float frac = static_cast<float>(posOther - static_cast<double>(i0));
    float mostraOther =
        mDatosMostra[i0] + frac * (mDatosMostra[i1] - mDatosMostra[i0]);

    // LUT equal-power: sinal actual desvanécese, sinal espello entra
    int lutIdx =
        std::clamp(static_cast<int>(static_cast<float>(alpha) * (kLutSize - 1)),
                   0, kLutSize - 1);

    return mostra * sEqPowerLutOut[lutIdx] + mostraOther * sEqPowerLutIn[lutIdx];
  }

  // Zona de pre-suavizado: entrada gradual ao crossfade nas últimas mostras
  // Isto prevé clics cando a posición salta repentinamente á zona de crossfade
  if (mPosicion >= zonaInicio - kCrossfadeSuavizado) {
    double alphaPre = (mPosicion - (zonaInicio - kCrossfadeSuavizado)) /
                      static_cast<double>(kCrossfadeSuavizado);
    alphaPre = alphaPre * alphaPre * (3.0 - 2.0 * alphaPre);

    double posOther = dIni;
    size_t i0 = static_cast<size_t>(posOther);
    size_t i1 = std::min(i0 + 1, mLonxitudeMostra - 1);
    float frac = static_cast<float>(posOther - static_cast<double>(i0));
    float mostraOther =
        mDatosMostra[i0] + frac * (mDatosMostra[i1] - mDatosMostra[i0]);

    float amount = static_cast<float>(alphaPre) * 0.05f;
    return mostra * (1.0f - amount) + mostraOther * amount;
  }

  return mostra;
}

float VozSampler::procesarCrossframeAcumulado(double posicionBase, double incremento,
                                               size_t iniB, size_t finB,
                                               size_t cfLen) const {
  if (cfLen == 0 || mLonxitudeMostra == 0 || !mDatosMostra)
    return lerMostraEnPosicion(posicionBase);

  double dIni = static_cast<double>(iniB);
  double dFin = static_cast<double>(finB);
  double dCfLen = static_cast<double>(cfLen);
  double zonaInicio = dFin - dCfLen;
  double zonaFadeIn = zonaInicio + dCfLen * 0.1;

  double posicionFinal = posicionBase + incremento;

  bool enZonaInicial = (posicionBase >= zonaInicio && posicionBase < dFin);
  bool enZonaFinal = (posicionFinal >= zonaInicio && posicionFinal < dFin);

  if (!enZonaInicial && !enZonaFinal) {
    return lerMostraEnPosicion(posicionBase);
  }

  int numSubMostras = std::max(1, static_cast<int>(std::ceil(incremento)));
  float acumulado = 0.0f;

  for (int s = 0; s < numSubMostras; ++s) {
    double posSub = posicionBase + (posicionFinal - posicionBase) * s / numSubMostras;

    if (posSub < zonaInicio - kCrossfadeSuavizado || posSub >= dFin) {
      acumulado += lerMostraEnPosicion(posSub);
      continue;
    }

    if (posSub >= zonaInicio) {
      double alpha = (posSub - zonaInicio) / dCfLen;
      alpha = std::clamp(alpha, 0.0, 1.0);

      double posOther = dIni + (posSub - zonaInicio);
      if (posOther >= static_cast<double>(mLonxitudeMostra))
        posOther = static_cast<double>(mLonxitudeMostra - 1);

      float mostraOther = lerMostraEnPosicion(posOther);
      float posMostra = lerMostraEnPosicion(posSub);

      int lutIdx =
          std::clamp(static_cast<int>(static_cast<float>(alpha) * (kLutSize - 1)),
                     0, kLutSize - 1);

      acumulado += posMostra * sEqPowerLutOut[lutIdx] + mostraOther * sEqPowerLutIn[lutIdx];
    } else {
      double alphaPre = (posSub - (zonaInicio - kCrossfadeSuavizado)) /
                        static_cast<double>(kCrossfadeSuavizado);
      alphaPre = alphaPre * alphaPre * (3.0 - 2.0 * alphaPre);

      float mostraOther = lerMostraEnPosicion(dIni);
      float posMostra = lerMostraEnPosicion(posSub);

      float amount = static_cast<float>(alphaPre) * 0.05f;
      acumulado += posMostra * (1.0f - amount) + mostraOther * amount;
    }
  }

  return acumulado / static_cast<float>(numSubMostras);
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
                                 size_t finB, size_t lonB, size_t cfLen) {
  mPosicion += incremento;
  if (bucle && mPosicion >= static_cast<double>(finB)) {
    // Wrap á posición onde o crossfade rematou de transicionar.
    // O crossfade mesclou cara a [iniB, iniB+cfLen], así que ao facer wrap
    // debemos continuar dende iniB+cfLen para evitar un salto no sinal.
    size_t wrapTarget = iniB + cfLen;
    size_t lonEfectiva = (finB > wrapTarget) ? (finB - wrapTarget) : 1;
    double overshoot = mPosicion - static_cast<double>(finB);
    mPosicion = static_cast<double>(wrapTarget) +
                std::fmod(overshoot, static_cast<double>(lonEfectiva));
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

  // En modo stretch, usar crossfade máis longo para dar tempo a RubberBand
  size_t cfLenStretch = calcularLonxitudeCrossfade(lonB, cfPercent, bucle);
  if (bucle && cfLenStretch > 0) {
    cfLenStretch = std::max(cfLenStretch, static_cast<size_t>(lonB * 0.15f));
  }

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
      double posAntes = mPosicion;
      float mostra = lerMostraBuffer();
      mostra = aplicarCrossfadeBucle(mostra, iniB, finB, cfLenStretch);

      // Fade-in post-wrap para RubberBand
      if (mMaposPostWrap.load(std::memory_order_relaxed)) {
        int contador = mMaposContadorFade.load(std::memory_order_relaxed);
        float fadeMult = static_cast<float>(contador) / static_cast<float>(kFadeInDuracion);
        fadeMult = std::sin(fadeMult * kPi * 0.5f);
        mostra *= fadeMult;
        contador++;
        if (contador >= kFadeInDuracion) {
          mMaposPostWrap.store(false, std::memory_order_relaxed);
        } else {
          mMaposContadorFade.store(contador, std::memory_order_relaxed);
        }
      }

      mBufferEntradaRT[i] = mostra;

      avanzarPosicion(1.0, bucle, iniB, finB, lonB, cfLenStretch);

      // Detectar wrap e activar fade-in post-wrap
      if (bucle && mPosicion < posAntes) {
        mMaposPostWrap.store(true, std::memory_order_relaxed);
        mMaposContadorFade.store(0, std::memory_order_relaxed);
      }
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
    avanzarPosicion(mIncremento, bucle, iniB, finB, lonB, cfLen);
  }
}

float VozSampler::notaAFrecuencia(int nota) {
  return 440.0f * std::pow(2.0f, (nota - 69) / 12.0f);
}

} // namespace samplegal
