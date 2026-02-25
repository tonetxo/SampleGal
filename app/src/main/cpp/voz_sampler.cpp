#include "voz_sampler.h"
#include <algorithm>
#include <cmath>

namespace samplegal {

VozSampler::VozSampler() = default;

void VozSampler::activar(int nota, float velocidade, const float *datosMostra,
                         size_t lonxitudeMostra, int32_t frecuenciaMostra) {
  mFrecuenciaMostra = frecuenciaMostra;
  mVelocidade = velocidade;
  mFrecuencia = notaAFrecuencia(nota);
  mNotaActual = nota;
  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;
  mPosicion = 0.0;
  mEnvelope = 0.0f;

  // Calcular incremento de posición para pitch (ratio de resampling)
  // A mostra está gravada a frecuenciaMostra con nota base MIDI 60 (Do4, 261.63
  // Hz)
  static constexpr float kNotaBase = 60.0f;
  static constexpr float kFrecBase = 261.63f;
  mIncremento = static_cast<double>(mFrecuencia) / kFrecBase;

  // Activar bucle por defecto se hai mostra
  if (lonxitudeMostra > 0) {
    mInicioBucle = static_cast<size_t>(lonxitudeMostra * 0.1);
    mFinBucle = static_cast<size_t>(lonxitudeMostra * 0.9);
    mBucleActivo = true;
  } else {
    mBucleActivo = false;
  }

  mEstado = EstadoVoz::ATACANDO;

  // Configurar timestretch se está activo
  if (mTimeStretchActivo) {
    mTimeStretch.configurar(frecuenciaMostra);
    // O RubberBand fará o pitch shift á pitch desexada (mIncremento)
    // mentres preserva o tempo orixinal (timeRatio=1.0 xa definido no
    // envoltorio)
    mTimeStretch.definirRate(static_cast<float>(mIncremento));
    mTimeStretch.activar(true);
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
  if (mEstado == EstadoVoz::ATACANDO || mEstado == EstadoVoz::MANTEMENTO) {
    mEstado = EstadoVoz::LIBERANDO;
  }
}

bool VozSampler::estaActiva() const { return mEstado != EstadoVoz::LIBRE; }

void VozSampler::definirPuntosBucle(size_t inicio, size_t fin) {
  mInicioBucle = inicio;
  mFinBucle = std::min(fin, mLonxitudeMostra > 0 ? mLonxitudeMostra - 1 : 0);
  mBucleActivo = (inicio < mFinBucle);
}

void VozSampler::desactivarBucle() { mBucleActivo = false; }

void VozSampler::definirCrossfade(int32_t mostras) {
  mLonxitudeCrossfade = std::max(0, mostras);
}

void VozSampler::definirPosicionInicial(double posicion) {
  mPosicion = posicion;
}

void VozSampler::activarTimeStretch(bool activo) {
  mTimeStretchActivo = activo;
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

  // ── Crossfade: mesturar coas mostras previas ao inicio do bucle cando nos
  // achegamos ao fin ── Limitamos o crossfade para non ler antes de 0 nin ser
  // máis longo que o propio bucle
  size_t lonxitudeBucle =
      mFinBucle > mInicioBucle ? mFinBucle - mInicioBucle : 0;
  int32_t maxCrossfade =
      static_cast<int32_t>(std::min(mInicioBucle, lonxitudeBucle));
  int32_t crossfade = std::min(mLonxitudeCrossfade, maxCrossfade);

  if (mBucleActivo && crossfade > 0) {
    double finBucle = static_cast<double>(mFinBucle);
    double inicioBucle = static_cast<double>(mInicioBucle);
    double crossfadeLen = static_cast<double>(crossfade);
    double inicioFade = finBucle - crossfadeLen;

    if (mPosicion >= inicioFade && mPosicion < finBucle) {
      // Progreso do fade de 0.0 (inicio do fade) a 1.0 (fin do bucle)
      double progreso = (mPosicion - inicioFade) / crossfadeLen;
      float alpha = static_cast<float>(progreso);

      // A mostra de entrada debe rematar EXACTAMENTE en inicioBucle cando acabe
      // o fade. Polo tanto, empeza en inicioBucle - crossfadeLen.
      double offsetFade = mPosicion - inicioFade;
      double posInicio = inicioBucle - crossfadeLen + offsetFade;

      float mostraInicio = lerInterpolada(posInicio);

      // Crossfade equal-power (corrixe clics de perda de enerxía nos agudos)
      // alpha vai de 0.0 (inicio fade) a 1.0 (fin fade)
      // gainOut (mostra vella) fai un fade out (coseno de 0 a 90)
      // gainIn (mostra nova) fai un fade in (seno de 0 a 90)
      float gainOut = std::cos(alpha * M_PI * 0.5f);
      float gainIn = std::sin(alpha * M_PI * 0.5f);
      mostra = mostra * gainOut + mostraInicio * gainIn;
    }
  }

  // Avanzar posición
  mPosicion += mIncremento;

  // Xestión do bucle
  if (mBucleActivo && mPosicion >= static_cast<double>(mFinBucle)) {
    double sobrante = mPosicion - static_cast<double>(mFinBucle);
    mPosicion = static_cast<double>(mInicioBucle) + sobrante;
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

    while (mostrasXeradas < numFotogramas) {
      // Primeiro: consumir mostras xa dispoñibles no buffer de saída
      int32_t dispoñibles =
          static_cast<int32_t>(mTsBufferSaida.size()) - mTsIndiceSaida;
      if (dispoñibles > 0) {
        int32_t copiar = std::min(dispoñibles, numFotogramas - mostrasXeradas);

        for (int32_t i = 0; i < copiar; ++i) {
          // Aplicar ADSR envelope DESPOIS de RubberBand (non antes!)
          switch (mEstado) {
          case EstadoVoz::ATACANDO:
            mEnvelope += kAtaque;
            if (mEnvelope >= 1.0f) {
              mEnvelope = 1.0f;
              mEstado = EstadoVoz::MANTEMENTO;
            }
            break;
          case EstadoVoz::MANTEMENTO:
            break;
          case EstadoVoz::LIBERANDO:
            mEnvelope -= kRelease;
            if (mEnvelope <= 0.0f) {
              mEnvelope = 0.0f;
              mEstado = EstadoVoz::LIBRE;
            }
            break;
          case EstadoVoz::ROUBANDO:
            mEnvelope -= kRouboFadeOut;
            if (mEnvelope <= 0.0f) {
              mEnvelope = 0.0f;
              // Fade-out rematado, activar a nova nota
              activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                      mLonxitudeMostraPendente, mFrecuenciaMostraPendente);
              // Como a nota acaba de activarse, no seguinte ciclo xa estará
              // ATACANDO
            }
            break;
          default:
            break;
          }

          float mostra =
              mTsBufferSaida[mTsIndiceSaida + i] * mEnvelope * mVelocidade;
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

      // Resetar buffer de saída para a nova ronda (mantendo a capacidade)
      mTsBufferSaida.clear();
      mTsIndiceSaida = 0;

      int32_t requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());

      if (requiridas > 0) {
        // Asegurar capacidade (resize só aloca memoria se crecemos por riba da
        // capacidade actual)
        if (mTsBufferEntrada.size() < (size_t)requiridas) {
          mTsBufferEntrada.resize(requiridas);
        }

        // Alimentar mostras CRUDAS (sen ADSR!) a RubberBand
        for (int32_t i = 0; i < requiridas; ++i) {
          mTsBufferEntrada[i] = lerMostraBuffer();
        }

        // Procesar e recuperar todo o dispoñible
        // NOTA: procesar chamará a std::vector::resize no buffer de saída,
        // polo que debemos ter reservado espazo dabondo antes.
        if (mTsBufferSaida.capacity() < 4096)
          mTsBufferSaida.reserve(4096);

        mTimeStretch.procesar(mTsBufferEntrada.data(), requiridas,
                              mTsBufferSaida, 0);
      } else {
        // RubberBand non necesita máis entrada, só recuperar saída
        int32_t necesarias = numFotogramas - mostrasXeradas;
        if (mTsBufferSaida.capacity() < (size_t)necesarias)
          mTsBufferSaida.reserve(necesarias);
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
  for (int32_t i = 0; i < numFotogramas; ++i) {
    if (mEstado == EstadoVoz::LIBRE)
      break;

    // ADSR envelope
    switch (mEstado) {
    case EstadoVoz::ATACANDO:
      mEnvelope += kAtaque;
      if (mEnvelope >= 1.0f) {
        mEnvelope = 1.0f;
        mEstado = EstadoVoz::MANTEMENTO;
      }
      break;
    case EstadoVoz::MANTEMENTO:
      break;
    case EstadoVoz::LIBERANDO:
      mEnvelope -= kRelease;
      if (mEnvelope <= 0.0f) {
        mEnvelope = 0.0f;
        mEstado = EstadoVoz::LIBRE;
        return; // Rematou
      }
      break;
    case EstadoVoz::ROUBANDO:
      mEnvelope -= kRouboFadeOut;
      if (mEnvelope <= 0.0f) {
        mEnvelope = 0.0f;
        // Fade-out rematado, activar a nova nota
        activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                mLonxitudeMostraPendente, mFrecuenciaMostraPendente);
      }
      break;
    default:
      break;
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
