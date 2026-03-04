#include "voz_sampler.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace samplegal {

static constexpr float kPi = 3.14159265358979323846f;
static constexpr int32_t kCrossfadeMinimo = 512;
static constexpr int32_t kLutSize = 1024;

static float sEqPowerLutOut[kLutSize];
static float sEqPowerLutIn[kLutSize];
static bool sLutInicializada = false;

static void inicializarLUT() {
  if (sLutInicializada) return;
  for (int i = 0; i < kLutSize; ++i) {
    float alpha = static_cast<float>(i) / (kLutSize - 1);
    sEqPowerLutOut[i] = std::cos(alpha * kPi * 0.5f);
    sEqPowerLutIn[i] = std::sin(alpha * kPi * 0.5f);
  }
  sLutInicializada = true;
}

VozSampler::VozSampler() {
  inicializarLUT();
  mTimeStretcher = std::make_unique<TimeStretcher>(48000, 1);
  mBufferRubberBand.resize(2048);
}

VozSampler::~VozSampler() = default;

int32_t VozSampler::obterLatenciaInicial() const {
  return 2048;
}

void VozSampler::activar(int nota, float velocidade, float ton,
                         const float *datosMostra, size_t lonxitudeMostra,
                         int32_t frecuenciaMostra, double posicionInicial) {
  mFrecuenciaMostra = frecuenciaMostra;
  mVelocidade = velocidade;

  int notaTransposta = std::clamp(nota + static_cast<int>(ton), 0, 127);
  mFrecuencia = notaAFrecuencia(notaTransposta);
  mNotaActual = nota;

  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;
  mPosicion = posicionInicial;

  static constexpr float kFrecBase = 261.63f;
  mRatePitchObxectivo = static_cast<float>(mFrecuencia) / kFrecBase;
  mRatePitchSuavizado = mRatePitchObxectivo;
  mIncremento = static_cast<double>(mRatePitchSuavizado);

  // Configurar TimeStretcher SÓ se Stretch está activo
  bool stretchActivo = mTimeStretchActivo.load(std::memory_order_relaxed);
  if (stretchActivo && mTimeStretcher && mDatosMostra && mLonxitudeMostra > 0) {
    mTimeStretcher->inicializar(datosMostra, lonxitudeMostra);
    mTimeStretcher->definirRatioPitch(mRatePitchObxectivo);
    mTimeStretcher->definirPosicion(posicionInicial);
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
    if (mTimeStretcher) mTimeStretcher->activar(false);
  }

  mEnvelope.configurar(mAtaqueActual, mDecayActual, mSustainActual,
                       mReleaseActual, 0.010f,
                       static_cast<float>(mFrecuenciaMostra));

  mDcX1 = 0.0f; mDcZ1 = 0.0f;
  mEnvelope.gatillo(true);
}

void VozSampler::roubar(int nota, float velocidade, float ton,
                        const float *datosMostra, size_t lonxitudeMostra,
                        int32_t frecuenciaMostra, double posicionInicial) {
  mNotaPendente = nota; mVelocidadePendente = velocidade; mTonPendente = ton;
  mDatosMostraPendente = datosMostra; mLonxitudeMostraPendente = lonxitudeMostra;
  mFrecuenciaMostraPendente = frecuenciaMostra; mPosicionPendente = posicionInicial;

  if (mEnvelope.obterEstado() == EstadoVoz::LIBRE || mEnvelope.obterNivel() <= 0.0f) {
    activar(nota, velocidade, ton, datosMostra, lonxitudeMostra, frecuenciaMostra, posicionInicial);
    mNotaPendente = -1;
  } else {
    mEnvelope.roubar();
  }
}

void VozSampler::liberarNota() { mEnvelope.gatillo(false); }
bool VozSampler::estaActiva() const { return mEnvelope.estaActivo(); }

void VozSampler::definirPuntosBucle(size_t inicio, size_t fin) {
  mInicioBucle.store(inicio, std::memory_order_relaxed);
  mFinBucle.store(std::min(fin, mLonxitudeMostra > 0 ? mLonxitudeMostra - 1 : (size_t)0),
                  std::memory_order_relaxed);
  mBucleActivo.store(inicio < mFinBucle.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

void VozSampler::desactivarBucle() { mBucleActivo.store(false, std::memory_order_relaxed); }

void VozSampler::definirCrossfade(float percentaxe) {
  mCrossfadePercentaxe.store(std::clamp(percentaxe, 0.0f, 1.0f), std::memory_order_relaxed);
}

void VozSampler::definirPosicionInicial(double posicion) {
  mPosicion = posicion;
  if (mTimeStretchActivo.load(std::memory_order_relaxed) && mTimeStretcher) {
    mTimeStretcher->definirPosicion(posicion);
  }
}

void VozSampler::activarTimeStretch(bool activo) {
  mTimeStretchActivo.store(activo, std::memory_order_relaxed);
  if (mTimeStretcher) mTimeStretcher->activar(activo);
}

void VozSampler::definirADSR(float ataque, float decay, float sustain, float release) {
  mAtaqueActual = ataque; mDecayActual = decay; mSustainActual = sustain; mReleaseActual = release;
  mEnvelope.configurar(ataque, decay, sustain, release, 0.010f,
                       static_cast<float>(mFrecuenciaMostra));
}

void VozSampler::definirSuavizadoPitch(float rate) {
  mRateSuavizadoPitch = std::clamp(rate, 0.01f, 0.5f);
}

float VozSampler::obterPosicionRelativa() const {
  if (mLonxitudeMostra == 0) return 0.0f;
  
  double pos = mPosicion;
  bool stretchActivo = mTimeStretchActivo.load(std::memory_order_relaxed);
  
  if (stretchActivo && mTimeStretcher && mTimeStretcher->estaActivo()) {
    // Compensar a latencia de RubberBand (a saída que escoitamos vai por detrás da entrada que lemos)
    pos -= static_cast<double>(mLatenciaInicial);
    
    // Se estamos en bucle, asegurar que a posición compensada tamén rode
    if (mBucleActivo.load(std::memory_order_relaxed)) {
      size_t ini = mInicioBucle.load(std::memory_order_relaxed);
      size_t fin = mFinBucle.load(std::memory_order_relaxed);
      if (fin > ini) {
        double dIni = static_cast<double>(ini);
        double dLon = static_cast<double>(fin - ini);
        while (pos < dIni) pos += dLon;
        while (pos >= static_cast<double>(fin)) pos -= dLon;
      }
    } else {
      pos = std::clamp(pos, 0.0, static_cast<double>(mLonxitudeMostra));
    }
  }
  
  return static_cast<float>(pos / static_cast<double>(mLonxitudeMostra));
}

float VozSampler::lerMostraBuffer() {
  if (!mDatosMostra || mLonxitudeMostra == 0) return 0.0f;

  size_t idx = static_cast<size_t>(mPosicion);
  if (idx >= mLonxitudeMostra) return 0.0f;

  size_t i0 = idx;
  size_t i1 = std::min(idx + 1, mLonxitudeMostra - 1);
  float f = static_cast<float>(mPosicion - static_cast<double>(i0));
  return mDatosMostra[i0] + f * (mDatosMostra[i1] - mDatosMostra[i0]);
}

void VozSampler::render(float *bufferSaida, int32_t numFotogramas) {
  if (!mDatosMostra || mLonxitudeMostra == 0 || !estaActiva()) return;

  bool stretchActivo = mTimeStretchActivo.load(std::memory_order_relaxed);
  size_t iniB = mInicioBucle.load(std::memory_order_relaxed);
  size_t finB = mFinBucle.load(std::memory_order_relaxed);
  bool bucle = mBucleActivo.load(std::memory_order_relaxed);

  if (stretchActivo && mTimeStretcher && mTimeStretcher->estaActivo()) {
    // ========== MODO STRETCH con RubberBand ==========
    
    std::vector<float> bufferEntrada(numFotogramas);
    std::vector<float> bufferSaidaRB(numFotogramas);

    float cfPercent = mCrossfadePercentaxe.load(std::memory_order_relaxed);
    size_t lonB = (finB > iniB) ? (finB - iniB) : 0;
    size_t cfLen = (bucle && lonB > kCrossfadeMinimo * 2) ? 
                   static_cast<size_t>(kCrossfadeMinimo + cfPercent * (lonB / 2 - kCrossfadeMinimo)) : 0;

    // Recoller audio de entrada con bucle e crossfade PRE-stretch
    for (int32_t i = 0; i < numFotogramas; ++i) {
      float mostra = 0.0f;
      size_t idx = static_cast<size_t>(mPosicion);

      if (idx < mLonxitudeMostra) {
        mostra = mDatosMostra[idx];

        // Crossfade no bucle (PRE-stretch)
        if (bucle && cfLen > 0 && mPosicion >= static_cast<double>(finB - cfLen) && mPosicion < static_cast<double>(finB)) {
          double alpha = (mPosicion - static_cast<double>(finB - cfLen)) / static_cast<double>(cfLen);
          int lutIdx = static_cast<int>(alpha * (kLutSize - 1));
          lutIdx = std::clamp(lutIdx, 0, kLutSize - 1);
          
          double posIn = static_cast<double>(iniB) + (mPosicion - static_cast<double>(finB - cfLen));
          size_t i0 = static_cast<size_t>(posIn);
          size_t i1 = std::min(i0 + 1, mLonxitudeMostra - 1);
          float f = static_cast<float>(posIn - static_cast<double>(i0));
          float mostraIn = mDatosMostra[i0] + f * (mDatosMostra[i1] - mDatosMostra[i0]);
          
          mostra = mostra * sEqPowerLutOut[lutIdx] + mostraIn * sEqPowerLutIn[lutIdx];
        }
      }

      bufferEntrada[i] = mostra;
      mPosicion += 1.0;

      if (bucle && mPosicion >= static_cast<double>(finB)) {
        mPosicion = static_cast<double>(iniB) + std::fmod(mPosicion - static_cast<double>(finB), static_cast<double>(lonB));
      } else if (!bucle && mPosicion >= static_cast<double>(mLonxitudeMostra)) {
        mPosicion = static_cast<double>(mLonxitudeMostra);
        liberarNota();
      }
    }

    bool haiDatos = mTimeStretcher->procesar(bufferEntrada.data(), bufferSaidaRB.data(), numFotogramas);
    mMostrasProcesadas += numFotogramas;

    for (int32_t i = 0; i < numFotogramas; ++i) {
      float env = mEnvelope.procesar();
      if (mEnvelope.obterEstado() == EstadoVoz::LIBRE) {
        if (mNotaPendente != -1) {
          activar(mNotaPendente, mVelocidadePendente, mTonPendente,
                  mDatosMostraPendente, mLonxitudeMostraPendente,
                  mFrecuenciaMostraPendente, mPosicionPendente);
          mNotaPendente = -1;
          env = mEnvelope.obterNivel();
        } else break;
      }

      float fade = 1.0f;
      if (!mLatenciaRespetada && mMostrasProcesadas >= mLatenciaInicial) mLatenciaRespetada = true;
      if (!mLatenciaRespetada) fade = 0.0f;
      else if (mFadeInRestante > 0) {
        float alpha = static_cast<float>(kFadeInDuracion - mFadeInRestante) / kFadeInDuracion;
        fade = std::sin(alpha * kPi * 0.5f);
        mFadeInRestante--;
      }

      float mostra = (haiDatos ? bufferSaidaRB[i] : 0.0f) * fade;
      float filtrada = mostra - mDcX1 + 0.999f * mDcZ1;
      mDcX1 = mostra; mDcZ1 = filtrada;
      
      float saida = filtrada * env * mVelocidade;
      bufferSaida[i * 2] += saida;
      bufferSaida[i * 2 + 1] += saida;
    }

  } else {
    // ========== MODO NORMAL: Resampling clásico ==========
    float cfPercent = mCrossfadePercentaxe.load(std::memory_order_relaxed);
    size_t lonB = (finB > iniB) ? (finB - iniB) : 0;
    size_t cfLen = (bucle && lonB > kCrossfadeMinimo * 2) ? 
                   static_cast<size_t>(kCrossfadeMinimo + cfPercent * (lonB / 2 - kCrossfadeMinimo)) : 0;

    for (int32_t i = 0; i < numFotogramas; ++i) {
      float env = mEnvelope.procesar();
      if (mEnvelope.obterEstado() == EstadoVoz::LIBRE) {
        if (mNotaPendente != -1) {
          activar(mNotaPendente, mVelocidadePendente, mTonPendente,
                  mDatosMostraPendente, mLonxitudeMostraPendente,
                  mFrecuenciaMostraPendente, mPosicionPendente);
          mNotaPendente = -1;
          env = mEnvelope.obterNivel();
        } else break;
      }

      mRatePitchSuavizado += (mRatePitchObxectivo - mRatePitchSuavizado) * mRateSuavizadoPitch;
      mIncremento = static_cast<double>(mRatePitchSuavizado);

      // Ler mostra con resampling
      float mostra = lerMostraBuffer();

      // Crossfade no bucle (MODO NORMAL)
      if (bucle && cfLen > 0 && mPosicion >= static_cast<double>(finB - cfLen) && mPosicion < static_cast<double>(finB)) {
        double alpha = (mPosicion - static_cast<double>(finB - cfLen)) / static_cast<double>(cfLen);
        int lutIdx = static_cast<int>(alpha * (kLutSize - 1));
        lutIdx = std::clamp(lutIdx, 0, kLutSize - 1);
        
        double posIn = static_cast<double>(iniB) + (mPosicion - static_cast<double>(finB - cfLen));
        size_t i0 = static_cast<size_t>(posIn);
        size_t i1 = std::min(i0 + 1, mLonxitudeMostra - 1);
        float f = static_cast<float>(posIn - static_cast<double>(i0));
        float mostraIn = mDatosMostra[i0] + f * (mDatosMostra[i1] - mDatosMostra[i0]);
        
        mostra = mostra * sEqPowerLutOut[lutIdx] + mostraIn * sEqPowerLutIn[lutIdx];
      }

      float filtrada = mostra - mDcX1 + 0.999f * mDcZ1;
      mDcX1 = mostra; mDcZ1 = filtrada;
      mostra = filtrada;

      if (mFadeInRestante > 0) {
        float alpha = static_cast<float>(kFadeInDuracion - mFadeInRestante) / kFadeInDuracion;
        mostra *= std::sin(alpha * kPi * 0.5f);
        mFadeInRestante--;
      }

      float saida = mostra * env * mVelocidade;
      bufferSaida[i * 2] += saida;
      bufferSaida[i * 2 + 1] += saida;

      // AVANZAR POSICIÓN e BUCLE
      mPosicion += mIncremento;
      if (bucle && mPosicion >= static_cast<double>(finB)) {
        mPosicion = static_cast<double>(iniB) + std::fmod(mPosicion - static_cast<double>(finB), static_cast<double>(lonB));
      } else if (!bucle && mPosicion >= static_cast<double>(mLonxitudeMostra)) {
        mPosicion = static_cast<double>(mLonxitudeMostra);
        liberarNota();
      }
    }
  }
}

float VozSampler::notaAFrecuencia(int nota) {
  return 440.0f * std::pow(2.0f, (nota - 69) / 12.0f);
}

} // namespace samplegal
