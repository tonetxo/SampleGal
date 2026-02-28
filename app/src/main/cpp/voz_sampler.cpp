#include "voz_sampler.h"
#include <algorithm>
#include <cmath>

namespace samplegal {

/// Constante Pi portátil (evita M_PI non estándar)
static constexpr float kPi = 3.14159265358979323846f;

/// Crossfade mínimo automático nos puntos de bucle (evita clics por
/// descontinuidade). 256 mostras a 48kHz = ~5.3ms.
static constexpr int32_t kCrossfadeMinimo = 256;

/// Crossfade mínimo cando TimeStretch está activo. RubberBand procesa
/// por bloques e necesita transicións máis longas para evitar artefactos.
/// 1024 mostras a 48kHz = ~21ms, suficiente para evitar descontinuidades de
/// fase.
static constexpr int32_t kCrossfadeMinimoTimeStretch = 1024;

VozSampler::VozSampler() = default;

void VozSampler::activar(int nota, float velocidade, const float *datosMostra,
                         size_t lonxitudeMostra, int32_t frecuenciaMostra,
                         double posicionInicial) {
  mFrecuenciaMostra = frecuenciaMostra;
  mVelocidade = velocidade;
  mFrecuencia = notaAFrecuencia(nota);
  mNotaActual = nota;
  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;

  // O inicio aplícase desde o parámetro, permitindo respectar o modo bucle.
  mPosicion = posicionInicial;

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
  if (mTimeStretchActivo.load(std::memory_order_relaxed)) {
    mTimeStretch.configurar(frecuenciaMostra);
    // O RubberBand fará o pitch shift á pitch desexada (mIncremento)
    // mentres preserva o tempo orixinal (timeRatio=1.0 xa definido no
    // envoltorio)
    mTimeStretch.definirRate(static_cast<float>(mIncremento));
    mTimeStretch.activar(true);

    // Inicializar fade-in para evitar clics iniciais
    mFadeInRestante = kFadeInDuracion;
    mHpX1 = 0.0f;
    mHpZ1 = 0.0f;
    mHpInicializado = false;

    // Pre-alocar buffers cunha soa alocación. Usamos resize() en lugar de
    // reserve() para que .size() sexa o tamaño real e poidamos usar .data()
    // en todo o rango. Nunca se chamará resize() de novo no fío de audio.
    static constexpr size_t kTsBufferTamaño = 16384;
    if (mTsBufferEntrada.size() < kTsBufferTamaño)
      mTsBufferEntrada.resize(kTsBufferTamaño, 0.0f);
    if (mTsBufferSaida.size() < kTsBufferTamaño)
      mTsBufferSaida.resize(kTsBufferTamaño, 0.0f);
    mTsSaidaLonxitude = 0;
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
  if (mEstado == EstadoVoz::LIBRE || mEnvelope <= 0.0f) {
    activar(nota, velocidade, datosMostra, lonxitudeMostra, frecuenciaMostra,
            posicionInicial);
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
  mTimeStretchActivo.store(activo, std::memory_order_relaxed);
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

  // Función auxiliar: ler mostra interpolada nunha posición dada con protección
  auto lerInterpolada = [this](double pos) -> float {
    if (pos < 0.0)
      pos = 0.0;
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
  int32_t crossfadeMinimo =
      mTimeStretchActivo ? kCrossfadeMinimoTimeStretch : kCrossfadeMinimo;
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
    double lonxitude = static_cast<double>(lonxitudeBucle);
    if (lonxitude > 0.0) {
      // Usar fmod garante que se o usuario move os marcadores drasticamente,
      // a posición entra inmediatamente no rango do bucle en lugar de tardar.
      mPosicion =
          static_cast<double>(inicioBucle) + std::fmod(sobrante, lonxitude);
    } else {
      mPosicion = static_cast<double>(inicioBucle);
    }
  } else if (!bucleActivo &&
             mPosicion >= static_cast<double>(mLonxitudeMostra)) {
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
  if (mTimeStretchActivo.load(std::memory_order_relaxed) &&
      mTimeStretch.estaActivo()) {
    int32_t mostrasXeradas = 0;

    // Suavizado exponencial para evitar clics nas transicións de estado
    float envelopeObxectivo = 0.0f;
    float rateSuavizado = 0.0f;

    while (mostrasXeradas < numFotogramas) {
      // Primeiro: consumir mostras xa dispoñibles no buffer de saída
      int32_t dispoñibles = mTsSaidaLonxitude - mTsIndiceSaida;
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
            // Release mínimo de 10ms para evitar clics por caída brusca
            rateSuavizado = std::min(mRateRelease, 1.0f / (0.010f * 48000.0f));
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
          } else if (mEstado == EstadoVoz::DECAENDO &&
                     mEnvelope <= mNivelSustain) {
            mEstado = EstadoVoz::MANTEMENTO;
          } else if (mEstado == EstadoVoz::LIBERANDO && mEnvelope <= 0.0f) {
            mEstado = EstadoVoz::LIBRE;
          } else if (mEstado == EstadoVoz::ROUBANDO && mEnvelope <= 0.0f) {
            mEstado = EstadoVoz::LIBRE;

            // Fade-out rematado, activar a nova nota
            activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                    mLonxitudeMostraPendente, mFrecuenciaMostraPendente,
                    mPosicionPendente);

            // Baleirar buffer de saída para a nova nota
            mTsSaidaLonxitude = 0;
            mTsIndiceSaida = 0;

            // Reiniciar fade-in e filtro para a nova nota
            mFadeInRestante = kFadeInDuracion;
            mHpX1 = 0.0f;
            mHpZ1 = 0.0f;
            mHpInicializado = false;

            // Reiniciar variables para a nova nota
            envelopeObxectivo = 0.0f;
            rateSuavizado = mRateAtaque;

            // Romper o procesamento do bloque actual: os fotogramas restantes
            // xa son cero (o buffer foi limpo en motor_audio antes de render).
            mostrasXeradas += i;
            copiar = 0;
            break;
          }

          // Obter mostra de RubberBand e aplicar filtro DC-blocking
          float mostraRubber = mTsBufferSaida[mTsIndiceSaida + i];

          // DC-blocking high-pass: y[n] = x[n] - x[n-1] + R * y[n-1]
          // R = 0.995 → corte ~38 Hz a 48 kHz. Elimina o DC offset que
          // RubberBand pode introducir entre bloques de procesamento.
          if (!mHpInicializado) {
            mHpX1 = mostraRubber;
            mHpZ1 = 0.0f;
            mHpInicializado = true;
            mostraRubber = 0.0f; // primeira mostra é cero (parte do fade-in)
          } else {
            float filtrada = mostraRubber - mHpX1 + 0.995f * mHpZ1;
            mHpX1 = mostraRubber;
            mHpZ1 = filtrada;
            mostraRubber = filtrada;
          }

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

        // Cando se consumiron todas as mostras válidas, resetear índices
        if (mTsIndiceSaida >= mTsSaidaLonxitude) {
          mTsSaidaLonxitude = 0;
          mTsIndiceSaida = 0;
        }
        continue;
      }

      // Buffer de saída baleiro — necesitamos procesar máis entrada
      if (mEstado == EstadoVoz::LIBRE) {
        break;
      }

      // Resetar índices para a nova ronda (sen tocar o vector, xa pre-alocado)
      mTsSaidaLonxitude = 0;
      mTsIndiceSaida = 0;

      int32_t requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());

      if (requiridas > 0) {
        // Limitar ao tamaño pre-alocado para NUNCA facer malloc no fío de audio
        requiridas =
            std::min(requiridas, static_cast<int32_t>(mTsBufferEntrada.size()));

        // Alimentar mostras a RubberBand
        for (int32_t i = 0; i < requiridas; ++i) {
          mTsBufferEntrada[i] = lerMostraBuffer();
        }

        mTsSaidaLonxitude = mTimeStretch.procesar(
            mTsBufferEntrada.data(), requiridas, mTsBufferSaida.data(),
            static_cast<int32_t>(mTsBufferSaida.size()));
      } else {
        // RubberBand non necesita máis entrada, só recuperar saída
        int32_t necesarias = numFotogramas - mostrasXeradas;
        mTsSaidaLonxitude = mTimeStretch.recuperar(
            mTsBufferSaida.data(),
            std::min(necesarias, static_cast<int32_t>(mTsBufferSaida.size())));
      }

      // Se non hai saída dispoñible tras procesar, continuamos alimentando
      // en lugar de romper (romper causa un clic de silencio instantáneo).
      if (mTsSaidaLonxitude == 0) {
        if (requiridas == 0) {
          // Fallback de seguridade para evitar loop infinito se RubberBand
          // falla
          break;
        }
        continue;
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
      rateSuavizado = std::min(mRateRelease, 1.0f / (0.010f * sr));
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
              mLonxitudeMostraPendente, mFrecuenciaMostraPendente,
              mPosicionPendente);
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
