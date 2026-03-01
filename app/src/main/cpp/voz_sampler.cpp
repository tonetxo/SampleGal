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
/// por bloques FFT (tamaño 2048 por defecto, incremento 256). O crossfade
/// ten que abarcar múltiples ventanas de análise para evitar
/// descontinuidades de fase nos puntos de bucle.
/// 4096 mostras a 48kHz = ~85ms = ~16 hops de procesamento.
static constexpr int32_t kCrossfadeMinimoTimeStretch = 4096;

VozSampler::VozSampler()
    : mTsBufferEntrada(kTsBufferTamano, 0.0f),
      mTsBufferSaida(kTsBufferTamano, 0.0f) {}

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

  // Calcular incremento de posición para pitch (ratio de resampling)
  // A mostra está gravada a frecuenciaMostra con nota base MIDI 60 (Do4, 261.63
  // Hz)
  static constexpr float kFrecBase = 261.63f;
  mIncremento = static_cast<double>(mFrecuencia) / kFrecBase;

  // Configurar envelope cos parámetros ACTUAIS (non os por defecto)
  mEnvelope.configurar(mAtaqueActual, mDecayActual, mSustainActual,
                       mReleaseActual, kRouboDefecto,
                       static_cast<float>(mFrecuenciaMostra));

  // Configurar timestretch se está activo
  if (mTimeStretchActivo.load(std::memory_order_relaxed)) {
    // Configurar a instancia de RubberBand se non existe aínda
    mTimeStretch.configurar(frecuenciaMostra);

    // CLAVE ANTI-CLIC: Voice Stealing Phase Reset.
    // Cando unha voz é roubada ("stealing") por unha nova nota con diferente
    // audio, debemos forzar a RubberBand a reiniciar o seu phase vocoder
    // (descartando os buffers internos) chamando a reiniciar(). Se omitimos
    // isto, RubberBand tenta suavizar o paso entre a mostra antiga e a nova, o
    // cal causa un artefacto/clic enorme. Como esta chamada está no
    // "activar()", a voz anterior xa rematou o seu fade-out de roubo.
    mTimeStretch.activar(true);

    // Gardar o rate obxectivo para suavizar no render e aplicalo xa
    // inicialmente
    mRatePitchObxectivo = static_cast<float>(mIncremento);
    mTimeStretch.definirRate(mRatePitchObxectivo);
    mRatePitchSuavizado = mRatePitchObxectivo;

    // Inicializar fade-in para evitar clics iniciais
    mFadeInRestante = kFadeInDuracion;

    // Reiniciar o filtro DC blocker en cada nova nota real
    mHpX1 = 0.0f;
    mHpZ1 = 0.0f;
    mHpInicializado = false;

    // Resetar índices do buffer de saída (sen tocar a memoria, xa pre-alocada)
    mTsSaidaLonxitude = 0;
    mTsIndiceSaida = 0;

    // IMPORTANTE: No modo TimeStretch, a mostra lée a velocidade normal (1.0)
    // O pitch shift fao RubberBand, non o resampling
    mIncremento = 1.0;

    // CLAVE ANTI-CLIC: Pre-cargar RubberBand con mostras reais
    // para que retrieve() teña datos desde o primeiro frame.
    preCargarTimeStretch();
  } else {
    mTimeStretch.activar(false);
    mRatePitchSuavizado = 1.0f;
    mRatePitchObxectivo = 1.0f;
  }

  // CLAVE RACE CONDITION: disparar o envelope SOAMENTE CANDO A VOZ ESTA
  // TOTALMENTE LISTA. Se o facemos ao principio de activar(), o fío de audio
  // podería comezar a chamar a render() e acceder a RubberBand mentres o fío
  // da UI aínda está executando preCargarTimeStretch(), causando clics brutais.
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
  } else {
    // Iniciar o fade-out rápido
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

  // ── Crossfade: mesturar co audio da rexión equivalente no CICLO ANTERIOR
  // do bucle, NON coa rexión previa ao inicio do bucle (que pode conter
  // transitorios/ataque con contido espectral moi diferente, causando
  // artefactos audibles ao pasar por RubberBand).
  size_t lonxitudeBucle = finBucle > inicioBucle ? finBucle - inicioBucle : 0;
  int32_t crossfadeMinimo =
      mTimeStretchActivo ? kCrossfadeMinimoTimeStretch : kCrossfadeMinimo;
  // Limitar o crossfade á metade do bucle (non á posición de inicio),
  // para que o "in" sempre lea dentro do rango do bucle.
  int32_t crossfade =
      std::min(cfUsuario > 0 ? cfUsuario : (bucleActivo ? crossfadeMinimo : 0),
               static_cast<int32_t>(lonxitudeBucle / 2));

  if (bucleActivo && crossfade > 0) {
    double dFinBucle = static_cast<double>(finBucle);
    double crossfadeLen = static_cast<double>(crossfade);
    double inicioFade = dFinBucle - crossfadeLen;

    if (mPosicion >= inicioFade && mPosicion < dFinBucle) {
      float alpha = static_cast<float>((mPosicion - inicioFade) / crossfadeLen);

      // Crossfade equal-power
      float gainOut = std::cos(alpha * kPi * 0.5f);
      float gainIn = std::sin(alpha * kPi * 0.5f);

      // CLAVE: Ler do ciclo ANTERIOR do bucle (posición - lonxitudeBucle).
      // Isto garante que o contido espectral do "in" é case idéntico
      // ao do "out", evitando artefactos de fase en RubberBand.
      mostra = mostra * gainOut +
               lerInterpolada(mPosicion - static_cast<double>(lonxitudeBucle)) *
                   gainIn;
    }
  }

  // Avanzar posición
  mPosicion += mIncremento;

  // Xestión do bucle
  if (bucleActivo && mPosicion >= static_cast<double>(finBucle)) {
    mPosicion = static_cast<double>(inicioBucle) +
                std::fmod(mPosicion - static_cast<double>(finBucle),
                          static_cast<double>(lonxitudeBucle));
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
  constexpr int32_t kMinMostrasPreFill = 4096; // Mínimo para evitar underrun

  // Alimentar RubberBand con varias rondas de mostras reais para
  // que teña datos procesados dispoñibles desde o primeiro callback.
  for (int ronda = 0; ronda < 16 && totalPreFill < kMinMostrasPreFill; ++ronda) {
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
        if (requiridas <= 0) break;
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
    
    // CLAVE ADSR: Procesar o envelope PRIMEIRO para todos os fotogramas.
    // Isto asegura que o ADSR avance correctamente independentemente da
    // latencia de RubberBand. Usamos buffer pre-asignado para evitar malloc.
    int32_t limite = std::min(numFotogramas, kMaxFotogramas);
    for (int32_t i = 0; i < limite; ++i) {
      mEnvelopeBuffer[i] = mEnvelope.procesar();
      
      // Verificar transición de nota durante o procesamento do envelope
      if (mEnvelope.obterEstado() == EstadoVoz::LIBRE && mNotaPendente != -1) {
        activar(mNotaPendente, mVelocidadePendente, mDatosMostraPendente,
                mLonxitudeMostraPendente, mFrecuenciaMostraPendente,
                mPosicionPendente);
        mNotaPendente = -1;
        mFadeInRestante = kFadeInDuracion;
        // Reiniciar o envelope para a nova nota
        mEnvelopeBuffer[i] = 0.0f; // Transición suave
      }
    }
    
    // Agora procesar as mostras de RubberBand
    int32_t mostrasXeradas = 0;
    
    while (mostrasXeradas < numFotogramas) {
      int32_t dispoñibles = mTsSaidaLonxitude - mTsIndiceSaida;
      
      if (dispoñibles <= 0) {
        // Non hai mostras dispoñibles, tentar obter máis
        mTsSaidaLonxitude = 0;
        mTsIndiceSaida = 0;
        
        int32_t requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());
        
        // Primeiro intentar recuperar
        mTsSaidaLonxitude = mTimeStretch.recuperar(
            mTsBufferSaida.data(), static_cast<int32_t>(mTsBufferSaida.size()));
        
        // Se non hai, alimentar con nova entrada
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
        
        // Se aínda non hai mostras, usar last-sample-hold
        if (dispoñibles <= 0) {
          for (int32_t i = mostrasXeradas; i < numFotogramas; ++i) {
            mUltimaMostraValida *= 0.995f;
            float envVal = (i < limite) ? mEnvelopeBuffer[i] : 0.0f;
            float mostra = mUltimaMostraValida * envVal * mVelocidade;
            bufferSaida[i * 2] += mostra;
            bufferSaida[i * 2 + 1] += mostra;
          }
          mUltimaMostraValida *= 0.995f;
          return;
        }
      }
      
      // Consumir mostras dispoñibles
      int32_t copiar = std::min(dispoñibles, numFotogramas - mostrasXeradas);
      
      for (int32_t i = 0; i < copiar; ++i) {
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
        
        // Fade-in inicial
        float fadeInGain = 1.0f;
        if (mFadeInRestante > 0) {
          float t = static_cast<float>(kFadeInDuracion - mFadeInRestante);
          float tau = static_cast<float>(kFadeInDuracion) * 0.3f;
          fadeInGain = 1.0f - std::exp(-t / tau);
          mFadeInRestante--;
        }
        
        int32_t idx = mostrasXeradas + i;
        float envVal = (idx < limite) ? mEnvelopeBuffer[idx] : 0.0f;
        float mostra = mostraRubber * fadeInGain * envVal * mVelocidade;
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
