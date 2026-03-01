#include "voz_sampler.h"
#include <algorithm>
#include <cmath>

namespace samplegal {

/// Constante Pi portátil (evita M_PI non estándar)
static constexpr float kPi = 3.14159265358979323846f;

/// Crossfade mínimo automático nos puntos de bucle (evita clics por
/// descontinuidade). 256 mostras a 48kHz = ~5.3ms.
static constexpr int32_t kCrossfadeMinimo = 256;

/// 512 mostras a 48kHz = ~10.6ms. É o mínimo para que RubberBand
/// non faga ruído de fase ao procesar o punto de bucle.
static constexpr int32_t kCrossfadeMinimoTimeStretch = 512;

/// Lookup Table (LUT) para crossfade equal-power (seno/coseno) en tempo real
static constexpr int32_t kLutSize = 1024;
static float sEqPowerLutOut[kLutSize];
static float sEqPowerLutIn[kLutSize];
static bool sLutInicializada = false;

static void inicializarLUT() {
  if (sLutInicializada)
    return;
  for (int i = 0; i < kLutSize; ++i) {
    float alpha = static_cast<float>(i) / (kLutSize - 1);
    sEqPowerLutOut[i] = std::cos(alpha * kPi * 0.5f);
    sEqPowerLutIn[i] = std::sin(alpha * kPi * 0.5f);
  }
  sLutInicializada = true;
}

VozSampler::VozSampler()
    : mTsBufferEntrada(kTsBufferTamano, 0.0f),
      mTsBufferSaida(kTsBufferTamano, 0.0f) {
  inicializarLUT();
}

void VozSampler::activar(int nota, float velocidade, const float *datosMostra,
                         size_t lonxitudeMostra, int32_t frecuenciaMostra,
                         double posicionInicial) {
  mFrecuenciaMostra = frecuenciaMostra;
  mVelocidade = velocidade;
  mFrecuencia = notaAFrecuencia(nota);
  mNotaActual = nota;

  // Actualizar sempre a mostra cando se chama a activar(),
  // xa que esta función só se invoca cando a voz está lista para a nova nota.
  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;
  mPosicion = posicionInicial;

  // Calcular incremento de posición para pitch (ratio de resampling)
  static constexpr float kFrecBase = 261.63f;
  mIncremento = static_cast<double>(mFrecuencia) / kFrecBase;

  // Configurar envelope cos parámetros ACTUAIS
  mEnvelope.configurar(mAtaqueActual, mDecayActual, mSustainActual,
                       mReleaseActual, kRouboDefecto,
                       static_cast<float>(mFrecuenciaMostra));

  // Configurar timestretch se está activo
  if (mTimeStretchActivo.load(std::memory_order_relaxed)) {
    mTimeStretch.configurar(frecuenciaMostra);
    mTimeStretch.activar(true);

    // Gardar o rate obxectivo para suavizar no render
    mRatePitchObxectivo = static_cast<float>(mIncremento);
    mRatePitchSuavizado = mRatePitchObxectivo;
    mTimeStretch.definirRate(mRatePitchSuavizado);

    // Inicializar fade-in para evitar clics iniciais
    mFadeInRestante = kFadeInDuracion;

    // Reiniciar o filtro DC blocker en cada nova nota real
    mHpX1 = 0.0f;
    mHpZ1 = 0.0f;
    mHpInicializado = false;

    // IMPORTANTE: No modo TimeStretch, a mostra lée a velocidade normal (1.0)
    mIncremento = 1.0;

    // CLAVE ANTI-CLIC (NOTAS ENGANCHADAS): Limpar calquera audio residual no
    // buffer de saída de RubberBand da nota anterior para que non soe ao
    // comezar esta.
    mTsSaidaLonxitude = 0;
    mTsIndiceSaida = 0;
    mUltimaMostraValida = 0.0f;

    // Restaurar o release orixinal (puido ser modificado por roubar())
    mEnvelope.configurar(mAtaqueActual, mDecayActual, mSustainActual,
                         mReleaseActual, kRouboDefecto,
                         static_cast<float>(mFrecuenciaMostra));
  } else {
    mTimeStretch.activar(false);
    mRatePitchSuavizado = 1.0f;
    mRatePitchObxectivo = 1.0f;
  }

  // Disparar o envelope
  mEnvelope.gatillo(true);
}

void VozSampler::roubar(int nota, float velocidade, const float *datosMostra,
                        size_t lonxitudeMostra, int32_t frecuenciaMostra,
                        double posicionInicial) {
  // Gardar os datos da nova nota
  mNotaPendente = nota;
  mVelocidadePendente = velocidade;
  mDatosMostraPendente = datosMostra;
  mLonxitudeMostraPendente = lonxitudeMostra;
  mFrecuenciaMostraPendente = frecuenciaMostra;
  mPosicionPendente = posicionInicial;

  // Se xa estaba libre ou non tiña envelope, activar directamente
  if (mEnvelope.obterEstado() == EstadoVoz::LIBRE ||
      mEnvelope.obterNivel() <= 0.0f) {
    activar(nota, velocidade, datosMostra, lonxitudeMostra, frecuenciaMostra,
            posicionInicial);
    mNotaPendente = -1; // Reset pending state
  } else {
    // Iniciar o fade-out rápido para roubar a voz sen clics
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
  mBucleActivo.store(inicio < mFinBucle.load(std::memory_order_relaxed),
                     std::memory_order_relaxed);
}

void VozSampler::desactivarBucle() {
  mBucleActivo.store(false, std::memory_order_relaxed);
}

void VozSampler::definirCrossfade(int32_t mostras) {
  mLonxitudeCrossfade.store(std::max(0, mostras), std::memory_order_relaxed);
}

void VozSampler::definirPosicionInicial(double posicion) {
  // Buscar paso por cero dende a posición solicitada
  size_t inicioSeguro = static_cast<size_t>(posicion);
  if (mDatosMostra != nullptr && mLonxitudeMostra > 0) {
    size_t maxBusca = std::min(inicioSeguro + 400, mLonxitudeMostra - 1);
    for (size_t i = inicioSeguro; i < maxBusca; ++i) {
      if (i == 0)
        continue;
      if (mDatosMostra[i] == 0.0f ||
          (mDatosMostra[i - 1] < 0.0f && mDatosMostra[i] > 0.0f) ||
          (mDatosMostra[i - 1] > 0.0f && mDatosMostra[i] < 0.0f)) {
        inicioSeguro = i;
        break;
      }
    }
  }
  mPosicion = static_cast<double>(inicioSeguro);
}

void VozSampler::activarTimeStretch(bool activo) {
  mTimeStretchActivo.store(activo, std::memory_order_relaxed);
}

void VozSampler::definirADSR(float ataque, float decay, float sustain,
                             float release) {
  // Gardar os parámetros para usalos en activar/roubar
  mAtaqueActual = ataque;
  mDecayActual = decay;
  mSustainActual = sustain;
  mReleaseActual = release;

  // Aplicar inmediatamente ao envelope actual
  mEnvelope.configurar(ataque, decay, sustain, release, kRouboDefecto,
                       static_cast<float>(mFrecuenciaMostra));
}

void VozSampler::definirSuavizadoPitch(float rate) {
  // Rango válido: 0.01 (máis suave, ~200ms) a 0.5 (case directo, ~4ms)
  mRateSuavizadoPitch = std::clamp(rate, 0.01f, 0.5f);
}

// ── Lectura do buffer de mostra con resampling lineal e crossfade ────────────

float VozSampler::lerMostraBuffer() {
  if (!mDatosMostra || mLonxitudeMostra == 0)
    return 0.0f;

  // Función auxiliar: ler mostra interpolada nunha posición dada con protección
  auto lerInterpolada = [this](double pos) -> float {
    pos = std::max(0.0, pos);
    size_t idx0 = static_cast<size_t>(pos);
    size_t idx1 = idx0 + 1;
    float frac = static_cast<float>(pos - static_cast<double>(idx0));

    if (idx0 >= mLonxitudeMostra)
      idx0 = mLonxitudeMostra - 1;
    if (idx1 >= mLonxitudeMostra)
      idx1 = mLonxitudeMostra - 1;

    return mDatosMostra[idx0] +
           frac * (mDatosMostra[idx1] - mDatosMostra[idx0]);
  };

  float mostra = lerInterpolada(mPosicion);

  // ── Cargar parámetros de bucle unha vez (snapshot consistente dos atómicos)
  // ──
  const size_t inicioBucle = mInicioBucle.load(std::memory_order_relaxed);
  const size_t finBucle = mFinBucle.load(std::memory_order_relaxed);
  const bool bucleActivo = mBucleActivo.load(std::memory_order_relaxed);
  const int32_t cfUsuario = mLonxitudeCrossfade.load(std::memory_order_relaxed);
  size_t lonxitudeBucle = finBucle > inicioBucle ? finBucle - inicioBucle : 0;

  // ── Crossfade: mesturar co audio da rexión equivalente no CICLO ANTERIOR
  // do bucle, NON coa rexión previa ao inicio do bucle (que pode conter
  // transitorios/ataque con contido espectral moi diferente, causando
  // artefactos audibles ao pasar por RubberBand).
  int32_t crossfadeMinimo =
      mTimeStretchActivo ? kCrossfadeMinimoTimeStretch : kCrossfadeMinimo;
  // Limitar o crossfade para que non sexa maior que a metade do bucle.
  int32_t maxCrossfade = static_cast<int32_t>(lonxitudeBucle / 2);
  int32_t crossfade = cfUsuario;
  if (bucleActivo) {
    if (mTimeStretchActivo) {
      // No modo stretch, necesitamos un mínimo para evitar artefactos de fase.
      // 0% agora será 512 mostras, que é audiblemente moi corto.
      crossfade = std::max(crossfade, kCrossfadeMinimoTimeStretch);
    } else if (crossfade <= 0) {
      // No modo normal, usamos un mínimo anti-clic moi pequeno (1ms).
      crossfade = std::max(crossfade, 48);
    }
  }
  crossfade = std::min(crossfade, maxCrossfade);

  if (bucleActivo && crossfade > 0) {
    double dFinBucle = static_cast<double>(finBucle);
    double crossfadeLen = static_cast<double>(crossfade);
    double inicioFade = dFinBucle - crossfadeLen;

    if (mPosicion >= inicioFade && mPosicion < dFinBucle) {
      float alpha = static_cast<float>((mPosicion - inicioFade) / crossfadeLen);

      // Crossfade equal-power usando LUT (máis rápido que libm)
      int idxLut = static_cast<int>(alpha * (kLutSize - 1));
      if (idxLut < 0)
        idxLut = 0;
      if (idxLut >= kLutSize)
        idxLut = kLutSize - 1;

      float gainOut = sEqPowerLutOut[idxLut];
      float gainIn = sEqPowerLutIn[idxLut];

      // UNIFIED SEAMLESS BLEND:
      // Mesturamos o final do bucle [fin-L, fin] co principio [start, start+L]
      // para poder saltar directamente a [start+L] sen saltos de fase.
      double posRelativaIn =
          static_cast<double>(inicioBucle) + (mPosicion - inicioFade);

      mostra = mostra * gainOut + lerInterpolada(posRelativaIn) * gainIn;
    }
  }

  // Avanzar posición
  mPosicion += mIncremento;

  // Xestión do bucle
  if (bucleActivo && mPosicion >= static_cast<double>(finBucle)) {
    // SALTO SEAMLESS: Saltamos a inicio + crossfade.
    // Como o crossfade que remata en finBucle estivo mesturando co audio
    // que empeza en inicioBucle, ao final do crossfade (en finBucle)
    // o audio que escoitamos é EXACTAMENTE o que hai en inicioBucle +
    // crossfade. Saltando aí evitamos o salto de fase de L mostras que causaba
    // o clic.
    double resto = std::fmod(mPosicion - static_cast<double>(finBucle),
                             static_cast<double>(lonxitudeBucle));
    mPosicion = static_cast<double>(inicioBucle) +
                static_cast<double>(crossfade) + resto;
  } else if (!bucleActivo &&
             mPosicion >= static_cast<double>(mLonxitudeMostra)) {
    // Fin da mostra sen bucle → inicia liberación
    liberarNota();
    mPosicion = static_cast<double>(mLonxitudeMostra - 1);
  }

  return mostra;
}

// ── Pre-carga de RubberBand antes do primeiro render ────────────────────────

void VozSampler::preCargarTimeStretch() {
  if (!mTimeStretchActivo.load(std::memory_order_relaxed) ||
      !mTimeStretch.estaActivo())
    return;

  int32_t totalPreFill = 0;
  // R2 (Faster) precisa menos pre-carga que R3: ~2048 mostras son suficientes.
  // Isto evita picos excesivos de CPU no momento do disparo.
  constexpr int32_t kMinMostrasPreFill = 2048;

  // Alimentar RubberBand con mostras reais para "quecer" o motor de xeito
  // rápido.
  for (int ronda = 0; ronda < 8 && totalPreFill < kMinMostrasPreFill; ++ronda) {
    int32_t requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());
    if (requiridas <= 0) {
      // RubberBand non necesita entrada; recuperar o que teña
      int32_t recuperadas = mTimeStretch.recuperar(
          mTsBufferSaida.data() + totalPreFill,
          static_cast<int32_t>(kTsBufferTamano) - totalPreFill);
      totalPreFill += recuperadas;
      if (recuperadas == 0) {
        // Non hai máis datos dispoñibles, intentar alimentar máis
        requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());
        if (requiridas <= 0)
          break;
      } else {
        continue; // Temos datos, seguir recuperando
      }
    }
    requiridas = std::min(requiridas, static_cast<int32_t>(kTsBufferTamano));

    // Ler mostras crudas do sample buffer
    for (int32_t i = 0; i < requiridas; ++i) {
      mTsBufferEntrada[i] = lerMostraBuffer();
    }

    // Procesar e acumular saída
    int32_t producidas = mTimeStretch.procesar(
        mTsBufferEntrada.data(), requiridas,
        mTsBufferSaida.data() + totalPreFill,
        static_cast<int32_t>(kTsBufferTamano) - totalPreFill);
    totalPreFill += producidas;
  }

  mTsSaidaLonxitude = totalPreFill;
  mTsIndiceSaida = 0;
  mUltimaMostraValida = 0.0f;
}

// ── Render: xera fotogramas estéreo sumados no buffer de saída
// ────────────────

void VozSampler::render(float *bufferSaida, int32_t numFotogramas) {
  if (!mDatosMostra || mLonxitudeMostra == 0) {
    // Sen mostra cargada → silencio
    mEnvelope.forzarLibre();
    return;
  }

  // ── Modo TimeStretch (pitch shift con preservación de duración grazas a
  // RubberBand) ────────── CLAVE: Alimentamos mostras CRUDAS (sen ADSR) a
  // RubberBand para evitar artefactos de ventaneo. O envelope aplícase DESPOIS
  // sobre a saída procesada.
  if (mTimeStretchActivo.load(std::memory_order_relaxed) &&
      mTimeStretch.estaActivo()) {

    int32_t mostrasXeradas = 0;

    while (mostrasXeradas < numFotogramas) {
      // CLAVE ANTI-CLIC: Se o envelope rematou e hai nota pendente, activar XA.
      if (mEnvelope.obterEstado() == EstadoVoz::LIBRE && mNotaPendente != -1) {
        activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                mLonxitudeMostraPendente, mFrecuenciaMostraPendente,
                mPosicionPendente);
        mNotaPendente = -1;
        // Reiniciar buffers de traballo tralo cambio
        mTsSaidaLonxitude = 0;
        mTsIndiceSaida = 0;
      }

      int32_t dispoñibles = mTsSaidaLonxitude - mTsIndiceSaida;

      // Se non hai mostras dispoñibles, tentar obter máis
      if (dispoñibles <= 0) {
        mTsSaidaLonxitude = 0;
        mTsIndiceSaida = 0;

        // Se estamos LIBRE e non hai nota pendente, xa non xeramos máis
        if (mEnvelope.obterEstado() == EstadoVoz::LIBRE)
          break;

        int32_t requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());

        // Primeiro intentar recuperar saída residual
        mTsSaidaLonxitude = mTimeStretch.recuperar(
            mTsBufferSaida.data(), static_cast<int32_t>(mTsBufferSaida.size()));

        // Se non hai saída, alimentar con nova entrada (só se non estamos en
        // release)
        if (mTsSaidaLonxitude == 0 && requiridas > 0) {
          requiridas = std::min(requiridas,
                                static_cast<int32_t>(mTsBufferEntrada.size()));

          mRatePitchSuavizado +=
              (mRatePitchObxectivo - mRatePitchSuavizado) * mRateSuavizadoPitch;
          mTimeStretch.definirRate(mRatePitchSuavizado);

          for (int32_t i = 0; i < requiridas; ++i) {
            mTsBufferEntrada[i] = lerMostraBuffer();
          }

          mTsSaidaLonxitude = mTimeStretch.procesar(
              mTsBufferEntrada.data(), requiridas, mTsBufferSaida.data(),
              static_cast<int32_t>(mTsBufferSaida.size()));
        }

        dispoñibles = mTsSaidaLonxitude;

        // Se aínda non hai mostras (shortfall de RubberBand), usar
        // last-sample-hold
        if (dispoñibles <= 0) {
          for (int32_t i = mostrasXeradas; i < numFotogramas; ++i) {
            float env = mEnvelope.procesar();
            mUltimaMostraValida *= 0.995f;
            float mostra = mUltimaMostraValida * env * mVelocidade;
            bufferSaida[i * 2] += mostra;
            bufferSaida[i * 2 + 1] += mostra;
          }
          return;
        }
      }

      // Consumir mostras dispoñibles
      int32_t copiar = std::min(dispoñibles, numFotogramas - mostrasXeradas);

      for (int32_t i = 0; i < copiar; ++i) {
        float env = mEnvelope.procesar();
        float mostraRubber = mTsBufferSaida[mTsIndiceSaida + i];

        // Filtro DC-blocking
        if (!mHpInicializado) {
          mHpX1 = mostraRubber;
          mHpZ1 = 0.0f;
          mHpInicializado = true;
          mostraRubber = 0.0f;
        } else {
          float filtrada = mostraRubber - mHpX1 + 0.995f * mHpZ1;
          mHpX1 = mostraRubber;
          mHpZ1 = filtrada;
          mostraRubber = filtrada;
        }

        // Fade-in inicial (rampa lineal para evitar o salto ao final da
        // exponencial)
        float fadeInGain = 1.0f;
        if (mFadeInRestante > 0) {
          fadeInGain = static_cast<float>(kFadeInDuracion - mFadeInRestante) /
                       static_cast<float>(kFadeInDuracion);
          mFadeInRestante--;
        }

        int32_t idx = mostrasXeradas + i;
        float mostra = mostraRubber * fadeInGain * env * mVelocidade;
        mUltimaMostraValida = mostra;

        bufferSaida[idx * 2] += mostra;
        bufferSaida[idx * 2 + 1] += mostra;
      }

      mTsIndiceSaida += copiar;
      mostrasXeradas += copiar;

      if (mTsIndiceSaida >= mTsSaidaLonxitude) {
        mTsSaidaLonxitude = 0;
        mTsIndiceSaida = 0;
      }
    }

    return;
  }

  // ── Modo clásico (resampling puro, sen preservación de duración) ──────────
  for (int32_t i = 0; i < numFotogramas; ++i) {
    float env = mEnvelope.procesar();
    if (mEnvelope.obterEstado() == EstadoVoz::LIBRE) {
      if (mNotaPendente != -1) {
        activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                mLonxitudeMostraPendente, mFrecuenciaMostraPendente,
                mPosicionPendente);
        mNotaPendente = -1;
      } else
        break;
    }
    float mostra = lerMostraBuffer();
    float saida = mostra * env * mVelocidade;

    // Saída estéreo (L e R iguais — mono)
    bufferSaida[i * 2] += saida;
    bufferSaida[i * 2 + 1] += saida;
  }
}

// ── Conversión nota MIDI → Hz
// ─────────────────────────────────────────────────

float VozSampler::notaAFrecuencia(int nota) {
  return 440.0f * std::pow(2.0f, (nota - 69) / 12.0f);
}

} // namespace samplegal
