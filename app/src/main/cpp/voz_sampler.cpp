#include "voz_sampler.h"
#include <algorithm>
#include <cmath>

namespace samplegal {

/// Constante Pi portátil (evita M_PI non estándar)
static constexpr float kPi = 3.14159265358979323846f;

/// Crossfade mínimo automático nos puntos de bucle (evita clics por
/// descontinuidade). 512 mostras a 48kHz = ~10.7ms, suficiente para
/// a maioría de formas de onda sen causar artefactos audibles.
static constexpr int32_t kCrossfadeMinimo = 512;

/// Crossfade mínimo cando TimeStretch está activo. RubberBand procesa
/// por bloques e necesita transicións máis longas para evitar artefactos.
/// 8192 mostras a 48kHz = ~170ms, cubre múltiples frames de análise de RubberBand
static constexpr int32_t kCrossfadeMinimoTimeStretch = 8192;

VozSampler::VozSampler() = default;

void VozSampler::activar(int nota, float velocidade, const float *datosMostra,
                         size_t lonxitudeMostra, int32_t frecuenciaMostra) {
  mFrecuenciaMostra = frecuenciaMostra;
  mVelocidade = velocidade;
  mFrecuencia = notaAFrecuencia(nota);
  mNotaActual = nota;
  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;

  // O inicio debe ser sempre matemático para manter o timing.
  mPosicion = 0.0;

  // Garantir que a envolvente comece en 0.0 para que sexa un Fundido de Entrada
  // matemático perfecto. Xa temos un tempo mínimo de ataque (1.5ms) que evitará
  // o clic.
  mEnvelope = 0.0f;

  // Calcular incremento de posición para pitch (ratio de resampling)
  // A mostra está gravada a frecuenciaMostra con nota base MIDI 60 (Do4, 261.63
  // Hz)
  static constexpr float kNotaBase = 60.0f;
  static constexpr float kFrecBase = 261.63f;
  mIncremento = static_cast<double>(mFrecuencia) / kFrecBase;

  // Activar bucle por defecto se hai mostra
  if (lonxitudeMostra > 0) {
    mInicioBucle.store(static_cast<size_t>(lonxitudeMostra * 0.1),
                       std::memory_order_relaxed);
    mFinBucle.store(static_cast<size_t>(lonxitudeMostra * 0.9),
                    std::memory_order_relaxed);
    mBucleActivo.store(true, std::memory_order_relaxed);
  } else {
    mBucleActivo.store(false, std::memory_order_relaxed);
  }

  mEstado = EstadoVoz::ATACANDO;

  // Calcular rates ADSR a partir dos tempos (en segundos) e a frecuencia de
  // mostra
  float sr = static_cast<float>(mFrecuenciaMostra);

  // Mínimo de de-click para evitar chasquidos se o ataque é demasiado curto (<
  // 1ms) ou arrinca fóra dun paso por cero.
  float atkTime = std::max(0.0015f, kAtaqueDefecto);
  float decTime = kDecayDefecto;
  float relTime = kReleaseDefecto;
  float stlTime = kRouboDefecto;

  // Se se configuraron valores personalizados vía definirADSR, úsanse eses
  if (mRateAtaque > 0.0f) {
    // Xa están calculados por definirADSR, pero forzámoslles un límite de
    // seguridade anti-clip. O límite será 1.5 milisegundos de ramp-up como
    // mínimo absoluto para calquera transitorio.
    float maxRate = 1.0f / (0.0015f * sr);
    if (mRateAtaque > maxRate)
      mRateAtaque = maxRate;
  } else {
    mRateAtaque = 1.0f / (atkTime * sr);
    mRateDecay = 1.0f / (decTime * sr);
    mNivelSustain = kSustainDefecto;
    mRateRelease = 1.0f / (relTime * sr);
    mRateRoubo = 1.0f / (stlTime * sr);
  }

  // Configurar timestretch se está activo
  if (mTimeStretchActivo) {
    mTimeStretch.configurar(frecuenciaMostra);
    // O RubberBand fará o pitch shift á pitch desexada (mIncremento)
    // mentres preserva o tempo orixinal (timeRatio=1.0 xa definido no
    // envoltorio)
    mTimeStretch.definirRate(static_cast<float>(mIncremento));
    mTimeStretch.activar(true);

    // Inicializar fade-in para evitar clics iniciais
    mFadeInRestante = kFadeInDuracion;
    mHpZ1 = 0.0f;
    mHpInicializado = false;

    // Pre-alocar buffers con capacidade xenerosa para evitar mallocs no fío de
    // audio 16384 mostras é máis que suficiente para calquera bloque de
    // RubberBand
    if (mTsBufferEntrada.capacity() < 16384)
      mTsBufferEntrada.reserve(16384);
    if (mTsBufferSaida.capacity() < 16384)
      mTsBufferSaida.reserve(16384);
    mTsBufferEntrada.clear();
    mTsBufferSaida.clear();
    mTsIndiceSaida = 0;

    // Cando operamos con estiramiento profesional (RubberBand), xogamos ao
    // revés: A taxa de lectura de VozSampler debe ser orixinal (1.0), para
    // darlle as mostras puras orixinais respectando os bucles físicos, e
    // deixamos que RubberBand as remostre (pitch shift) asíncronamente nos seus
    // bloques internos.
    mIncremento = 1.0;
  } else {
    mTimeStretch.activar(false);
  }
}

void VozSampler::roubar(int nota, float velocidade, const float *datosMostra,
                        size_t lonxitudeMostra, int32_t frecuenciaMostra) {
  // Gardar os datos da nova nota
  mNotaPendente = nota;
  mVelocidadePendente = velocidade;
  mDatosMostraPendente = datosMostra;
  mLonxitudeMostraPendente = lonxitudeMostra;
  mFrecuenciaMostraPendente = frecuenciaMostra;

  // Se xa estaba libre ou non tiña envelope, activar directamente
  if (mEstado == EstadoVoz::LIBRE || mEnvelope <= 0.0f) {
    activar(nota, velocidade, datosMostra, lonxitudeMostra, frecuenciaMostra);
  } else {
    // Iniciar o fade-out rápido
    mEstado = EstadoVoz::ROUBANDO;
  }
}

void VozSampler::liberarNota() {
  if (mEstado == EstadoVoz::ATACANDO || mEstado == EstadoVoz::DECAENDO ||
      mEstado == EstadoVoz::MANTEMENTO) {
    mEstado = EstadoVoz::LIBERANDO;
  }
}

bool VozSampler::estaActiva() const { return mEstado != EstadoVoz::LIBRE; }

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
  mTimeStretchActivo = activo;
}

void VozSampler::definirADSR(float ataque, float decay, float sustain,
                             float release) {
  float sr = static_cast<float>(mFrecuenciaMostra);

  // Mínimo absoluto de 1.5ms para ataques para que nunca de "clic" ao empezar
  // no medio dunha onda que non estea en paso por cero (zero-crossing).
  float atkEfectivo = std::max(0.0015f, ataque);

  mRateAtaque = 1.0f / (atkEfectivo * sr);
  mRateDecay = (decay > 0.0f) ? 1.0f / (decay * sr) : 1.0f;
  mNivelSustain = std::clamp(sustain, 0.0f, 1.0f);
  mRateRelease = (release > 0.0f) ? 1.0f / (release * sr) : 1.0f;
  mRateRoubo = 1.0f / (kRouboDefecto * sr); // sempre rápido
}

// ── Lectura do buffer de mostra con resampling lineal e crossfade ────────────

float VozSampler::lerMostraBuffer() {
  if (!mDatosMostra || mLonxitudeMostra == 0)
    return 0.0f;

  // Función auxiliar: ler mostra interpolada nunha posición dada
  auto lerInterpolada = [this](double pos) -> float {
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

  // ── Crossfade: mesturar coas mostras previas ao inicio do bucle cando nos
  // achegamos ao fin ── Limitamos o crossfade para non ler antes de 0 nin ser
  // máis longo que o propio bucle
  size_t lonxitudeBucle = finBucle > inicioBucle ? finBucle - inicioBucle : 0;
  int32_t maxCrossfade =
      static_cast<int32_t>(std::min(inicioBucle, lonxitudeBucle));
  // Se o usuario non definiu crossfade, aplicar un mínimo automático
  // para evitar clics por descontinuidade no punto de bucle
  // Se TimeStretch está activo, usar crossfade máis longo
  int32_t crossfadeMinimo = mTimeStretchActivo ? kCrossfadeMinimoTimeStretch : kCrossfadeMinimo;
  int32_t crossfadeEfectivo =
      cfUsuario > 0 ? cfUsuario : (bucleActivo ? crossfadeMinimo : 0);
  int32_t crossfade = std::min(crossfadeEfectivo, maxCrossfade);

  if (bucleActivo && crossfade > 0) {
    double dFinBucle = static_cast<double>(finBucle);
    double dInicioBucle = static_cast<double>(inicioBucle);
    double crossfadeLen = static_cast<double>(crossfade);
    double inicioFade = dFinBucle - crossfadeLen;

    if (mPosicion >= inicioFade && mPosicion < dFinBucle) {
      // Progreso do fade de 0.0 (inicio do fade) a 1.0 (fin do bucle)
      double progreso = (mPosicion - inicioFade) / crossfadeLen;
      
      // Usar curva equal-power sin/cos para suavidade máxima
      // Con TimeStretch, usamos un fade máis longo e suave
      float alpha = static_cast<float>(progreso);
      
      // A mostra de entrada debe rematar EXACTAMENTE en inicioBucle cando acabe
      // o fade. Polo tanto, empeza en inicioBucle - crossfadeLen.
      double offsetFade = mPosicion - inicioFade;
      double posInicio = dInicioBucle - crossfadeLen + offsetFade;

      float mostraInicio = lerInterpolada(posInicio);

      // Crossfade equal-power (corrixe clics de perda de enerxía nos agudos)
      float gainOut = std::cos(alpha * kPi * 0.5f);
      float gainIn = std::sin(alpha * kPi * 0.5f);
      mostra = mostra * gainOut + mostraInicio * gainIn;
    }
  }

  // Avanzar posición
  mPosicion += mIncremento;

  // Xestión do bucle
  if (bucleActivo && mPosicion >= static_cast<double>(finBucle)) {
    double sobrante = mPosicion - static_cast<double>(finBucle);
    mPosicion = static_cast<double>(inicioBucle) + sobrante;
    // O crossfade longo xa suaviza a transición para TimeStretch
  } else if (mPosicion >= static_cast<double>(mLonxitudeMostra)) {
    // Fin da mostra sen bucle → inicia liberación
    liberarNota();
    mPosicion = static_cast<double>(mLonxitudeMostra - 1);
  }

  return mostra;
}

// ── Render: xera fotogramas estéreo sumados no buffer de saída
// ────────────────

void VozSampler::render(float *bufferSaida, int32_t numFotogramas) {
  if (!mDatosMostra || mLonxitudeMostra == 0) {
    // Sen mostra cargada → silencio
    if (mEstado != EstadoVoz::LIBRE) {
      mEstado = EstadoVoz::LIBRE;
    }
    return;
  }

  // ── Modo TimeStretch (pitch shift con preservación de duración grazas a
  // RubberBand) ────────── CLAVE: Alimentamos mostras CRUDAS (sen ADSR) a
  // RubberBand para evitar artefactos de ventaneo. O envelope aplícase DESPOIS
  // sobre a saída procesada.
  if (mTimeStretchActivo && mTimeStretch.estaActivo()) {
    int32_t mostrasXeradas = 0;

    // Suavizado exponencial para evitar clics nas transicións de estado
    float envelopeObxectivo = 0.0f;
    float rateSuavizado = 0.0f;

    while (mostrasXeradas < numFotogramas) {
      // Primeiro: consumir mostras xa dispoñibles no buffer de saída
      int32_t dispoñibles =
          static_cast<int32_t>(mTsBufferSaida.size()) - mTsIndiceSaida;
      if (dispoñibles > 0) {
        int32_t copiar = std::min(dispoñibles, numFotogramas - mostrasXeradas);

        for (int32_t i = 0; i < copiar; ++i) {
          // Calcular obxectivo e rate segundo o estado
          switch (mEstado) {
          case EstadoVoz::ATACANDO:
            envelopeObxectivo = 1.0f;
            rateSuavizado = mRateAtaque;
            break;
          case EstadoVoz::DECAENDO:
            envelopeObxectivo = mNivelSustain;
            rateSuavizado = mRateDecay;
            break;
          case EstadoVoz::MANTEMENTO:
            envelopeObxectivo = mNivelSustain;
            rateSuavizado = 0.0f;
            break;
          case EstadoVoz::LIBERANDO:
            envelopeObxectivo = 0.0f;
            rateSuavizado = mRateRelease;
            break;
          case EstadoVoz::ROUBANDO:
            envelopeObxectivo = 0.0f;
            rateSuavizado = mRateRoubo;
            break;
          default:
            envelopeObxectivo = mEnvelope;
            rateSuavizado = 0.0f;
            break;
          }

          // Aplicar suavizado exponencial cara ao obxectivo
          if (mEnvelope < envelopeObxectivo) {
            mEnvelope = std::min(mEnvelope + rateSuavizado, envelopeObxectivo);
          } else if (mEnvelope > envelopeObxectivo) {
            mEnvelope = std::max(mEnvelope - rateSuavizado, envelopeObxectivo);
          }

          // Transicións de estado despois do suavizado
          if (mEstado == EstadoVoz::ATACANDO && mEnvelope >= 1.0f) {
            mEstado = EstadoVoz::DECAENDO;
          } else if (mEstado == EstadoVoz::DECAENDO && mEnvelope <= mNivelSustain) {
            mEstado = EstadoVoz::MANTEMENTO;
          } else if (mEstado == EstadoVoz::LIBERANDO && mEnvelope <= 0.0f) {
            mEstado = EstadoVoz::LIBRE;
          } else if (mEstado == EstadoVoz::ROUBANDO && mEnvelope <= 0.0f) {
            mEstado = EstadoVoz::LIBRE;
            
            // Fade-out rematado, activar a nova nota
            activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                    mLonxitudeMostraPendente, mFrecuenciaMostraPendente);
            
            // NON reiniciar TimeStretch inmediatamente - deixar que os buffers
            // antigos se esgoten naturalmente para evitar clics
            // O reinicio farase cando os buffers estean baleiros
            mTsBufferSaida.clear();
            mTsIndiceSaida = 0;
            // Non limpamos mTsBufferEntrada aquí para evitar descontinuidades
            
            // Reiniciar fade-in e filtro para a nova nota
            mFadeInRestante = kFadeInDuracion;
            mHpZ1 = 0.0f;
            mHpInicializado = false;
            
            // Reiniciar variables para a nova nota
            envelopeObxectivo = 0.0f;
            rateSuavizado = mRateAtaque;
          }

          // Obter mostra de RubberBand
          float mostraRubber = mTsBufferSaida[mTsIndiceSaida + i];

          // Aplicar fade-in inicial suave (exponencial) só ao comezo da nota
          float fadeInGain = 1.0f;
          if (mFadeInRestante > 0) {
            // Curva exponencial: 1 - e^(-t/tau)
            float t = static_cast<float>(kFadeInDuracion - mFadeInRestante);
            float tau = static_cast<float>(kFadeInDuracion) * 0.3f;
            fadeInGain = 1.0f - std::exp(-t / tau);
            mFadeInRestante--;
          }

          float mostra = mostraRubber * fadeInGain * mEnvelope * mVelocidade;
          int32_t idx = mostrasXeradas + i;
          bufferSaida[idx * 2] += mostra;
          bufferSaida[idx * 2 + 1] += mostra;
        }

        mTsIndiceSaida += copiar;
        mostrasXeradas += copiar;

        // Compactar buffer cando se consumiu todo (sen erase parcial)
        if (mTsIndiceSaida >= static_cast<int32_t>(mTsBufferSaida.size())) {
          mTsBufferSaida.clear();
          mTsIndiceSaida = 0;
        }
        continue;
      }

      // Buffer de saída baleiro — necesitamos procesar máis entrada
      if (mEstado == EstadoVoz::LIBRE) {
        break;
      }

      // Obter frecuencia de mostra para cálculos de rate
      float sr = static_cast<float>(mFrecuenciaMostra);

      // Actualizar o envelope aínda cando non haxa saída (evita saltos)
      switch (mEstado) {
      case EstadoVoz::ATACANDO:
        mEnvelope = std::min(mEnvelope + mRateAtaque, 1.0f);
        if (mEnvelope >= 1.0f) mEstado = EstadoVoz::DECAENDO;
        break;
      case EstadoVoz::DECAENDO:
        mEnvelope = std::max(mEnvelope - mRateDecay, mNivelSustain);
        if (mEnvelope <= mNivelSustain) mEstado = EstadoVoz::MANTEMENTO;
        break;
      case EstadoVoz::MANTEMENTO:
        break;
      case EstadoVoz::LIBERANDO:
        // Release mínimo de 10ms para evitar clics por caída brusca
        // O release orixinal pode ser moi curto (< 1ms) causando un "pop"
        {
          float rateReleaseEfectivo = std::max(mRateRelease, 1.0f / (0.010f * sr));
          mEnvelope = std::max(mEnvelope - rateReleaseEfectivo, 0.0f);
        }
        if (mEnvelope <= 0.0f) mEstado = EstadoVoz::LIBRE;
        break;
      case EstadoVoz::ROUBANDO:
        mEnvelope = std::max(mEnvelope - mRateRoubo, 0.0f);
        if (mEnvelope <= 0.0f) {
          mEstado = EstadoVoz::LIBRE;
          activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                  mLonxitudeMostraPendente, mFrecuenciaMostraPendente);
          // NON reiniciar inmediatamente - deixar que TimeStretch continúe
          // para evitar descontinuidades no fluxo de audio
          mTsBufferSaida.clear();
          mTsIndiceSaida = 0;
          // Non limpamos mTsBufferEntrada para manter continuidade
          mEnvelope = 0.0f;
          // Reiniciar fade-in para a nova nota
          mFadeInRestante = kFadeInDuracion;
          mHpZ1 = 0.0f;
          mHpInicializado = false;
        }
        break;
      default:
        break;
      }

      // Resetar buffer de saída para a nova ronda (mantendo a capacidade)
      mTsBufferSaida.clear();
      mTsIndiceSaida = 0;

      int32_t requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());

      if (requiridas > 0) {
        // Asegurar capacidade (resize só aloca memoria se crecemos por riba da
        // capacidade actual — xa pre-alocada en activar())
        if (mTsBufferEntrada.size() < (size_t)requiridas) {
          mTsBufferEntrada.resize(requiridas);
        }

        // Alimentar mostras a RubberBand CON DC blocker para evitar
        // descontinuidades de baixa frecuencia nos bucles
        for (int32_t i = 0; i < requiridas; ++i) {
          float mostraCruda = lerMostraBuffer();
          
          // DC blocker simple: y[n] = R*y[n-1] + x[n] - x[n-1]
          // Aplicado ANTES de RubberBand para evitar artefactos
          if (!mHpInicializado) {
            mHpZ1 = 0.0f;
            mHpInicializado = true;
          }
          // Forma directa estable do filtro
          float hpOut = mostraCruda - mHpZ1 + 0.995f * mHpZ1;
          mHpZ1 = mostraCruda;
          mTsBufferEntrada[i] = hpOut;
        }

        mTimeStretch.procesar(mTsBufferEntrada.data(), requiridas,
                              mTsBufferSaida, 0);
      } else {
        // RubberBand non necesita máis entrada, só recuperar saída
        int32_t necesarias = numFotogramas - mostrasXeradas;
        mTimeStretch.recuperar(mTsBufferSaida, necesarias);
      }

      // Se non hai saída dispoñible tras procesar, saímos para non bloquear
      if (mTsBufferSaida.empty()) {
        break;
      }
    }
    return;
  }

  // ── Modo clásico (resampling puro, sen preservación de duración) ──────────
  // Suavizado exponencial para evitar clics nas transicións de estado
  float envelopeObxectivo = 0.0f;
  float rateSuavizado = 0.0f;
  float sr = static_cast<float>(mFrecuenciaMostra);

  for (int32_t i = 0; i < numFotogramas; ++i) {
    if (mEstado == EstadoVoz::LIBRE)
      break;

    // Calcular obxectivo e rate segundo o estado
    switch (mEstado) {
    case EstadoVoz::ATACANDO:
      envelopeObxectivo = 1.0f;
      rateSuavizado = mRateAtaque;
      break;
    case EstadoVoz::DECAENDO:
      envelopeObxectivo = mNivelSustain;
      rateSuavizado = mRateDecay;
      break;
    case EstadoVoz::MANTEMENTO:
      envelopeObxectivo = mNivelSustain;
      rateSuavizado = 0.0f;
      break;
    case EstadoVoz::LIBERANDO:
      envelopeObxectivo = 0.0f;
      // Release mínimo de 10ms para evitar clics por caída brusca
      rateSuavizado = std::max(mRateRelease, 1.0f / (0.010f * sr));
      break;
    case EstadoVoz::ROUBANDO:
      envelopeObxectivo = 0.0f;
      rateSuavizado = mRateRoubo;
      break;
    default:
      envelopeObxectivo = mEnvelope;
      rateSuavizado = 0.0f;
      break;
    }

    // Aplicar suavizado exponencial cara ao obxectivo
    if (mEnvelope < envelopeObxectivo) {
      mEnvelope = std::min(mEnvelope + rateSuavizado, envelopeObxectivo);
    } else if (mEnvelope > envelopeObxectivo) {
      mEnvelope = std::max(mEnvelope - rateSuavizado, envelopeObxectivo);
    }

    // Transicións de estado despois do suavizado
    if (mEstado == EstadoVoz::ATACANDO && mEnvelope >= 1.0f) {
      mEstado = EstadoVoz::DECAENDO;
    } else if (mEstado == EstadoVoz::DECAENDO && mEnvelope <= mNivelSustain) {
      mEstado = EstadoVoz::MANTEMENTO;
    } else if (mEstado == EstadoVoz::LIBERANDO && mEnvelope <= 0.0f) {
      mEstado = EstadoVoz::LIBRE;
    } else if (mEstado == EstadoVoz::ROUBANDO && mEnvelope <= 0.0f) {
      mEstado = EstadoVoz::LIBRE;
      // Fade-out rematado, activar a nova nota
      activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
              mLonxitudeMostraPendente, mFrecuenciaMostraPendente);
      // Reiniciar variables para a nova nota
      envelopeObxectivo = 0.0f;
      rateSuavizado = mRateAtaque;
    }

    float mostra = lerMostraBuffer();
    float saida = mostra * mEnvelope * mVelocidade;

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
