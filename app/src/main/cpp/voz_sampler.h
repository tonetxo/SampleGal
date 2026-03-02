#pragma once
#include "envelope.h"
#include "timestretch.h"
#include <atomic>
#include <vector>

namespace samplegal {

/// Estado dunha voz individual (ADSR completo)
using EstadoVoz = EstadoEnvelope;

/**
 * VozSampler: reproduce un buffer PCM float32 cargado externamente.
 *
 * Soporta pitch shifting vía resampling lineal e bucle con crossfade regulable.
 */
class VozSampler {
public:
  VozSampler();

  /// Activa a voz para a nota MIDI dada co volume indicado e posición inicial
  void activar(int nota, float velocidade, float ton, const float *datosMostra,
               size_t lonxitudeMostra, int32_t frecuenciaMostra,
               double posicionInicial);

  /// Roubar esta voz suavemente: fade-out rápido e reactivar coa nota pendente
  void roubar(int nota, float velocidade, float ton, const float *datosMostra,
              size_t lonxitudeMostra, int32_t frecuenciaMostra,
              double posicionInicial);

  /// Inicia a fase de liberación (ADSR)
  void liberarNota();

  /// Xera os seguintes [numFotogramas] estéreo no buffer de saída (sumando)
  void render(float *bufferSaida, int32_t numFotogramas);

  bool estaActiva() const;
  int obterNota() const { return mNotaActual; }
  float obterNivel() const { return mEnvelope.obterNivel(); }
  EstadoVoz obterEstado() const { return mEnvelope.obterEstado(); }

  /// Forza a voz a LIBRE inmediatamente (sen fade-out). Usar só dende o fío de
  /// audio.
  void forzarLibre() { mEnvelope.forzarLibre(); }

  /** Devolve a posición de lectura normalizada (0.0 - 1.0) respecto á mostra */
  float obterPosicionRelativa() const {
    if (mLonxitudeMostra > 0) {
      return static_cast<float>(mPosicion /
                                static_cast<double>(mLonxitudeMostra));
    }
    return 0.0f;
  }

  // ── Parámetros de bucle ───────────────────────────────────────────────────

  void definirPuntosBucle(size_t inicio, size_t fin);
  void desactivarBucle();
  void definirCrossfade(int32_t mostras);
  void definirCrossfade(float percentaxe);
  void definirPosicionInicial(double posicion);

  /// Activa/desactiva o pitch shift con preservación de duración (WSOLA)
  void activarTimeStretch(bool activo);

  /// Define parámetros ADSR (tempos en segundos, sustain 0.0-1.0)
  void definirADSR(float ataque, float decay, float sustain, float release);

  /// Define o suavizado de pitch para glissando (0.01 - 0.5)
  void definirSuavizadoPitch(float rate);
  float obterSuavizadoPitch() const { return mRateSuavizadoPitch; }

private:
  // Converte nota MIDI a frecuencia en Hz
  static float notaAFrecuencia(int nota);

  // Reproduce a seguinte mostra do buffer cargado (con resampling e crossfade)
  float lerMostraBuffer();

  // Parámetros de nota
  int mNotaActual{-1};
  float mFrecuencia{440.0f};
  float mVelocidade{1.0f};

  // Posición de lectura no buffer (precisa de punto flotante para resampling)
  double mPosicion{0.0};

  // Incremento de posición por fotograma (ratio de resampling)
  double mIncremento{1.0};

  // Frecuencia de mostra do dispositivo
  int32_t mFrecuenciaMostra{48000};

  // Buffer da mostra (punteiro a datos externos, non propietario)
  const float *mDatosMostra{nullptr};
  size_t mLonxitudeMostra{0};

  // Marcadores de bucle (atómicos para acceso seguro entre fíos)
  std::atomic<size_t> mInicioBucle{0};
  std::atomic<size_t> mFinBucle{0};
  std::atomic<bool> mBucleActivo{false};

  // Cantidade de crossfade (0.0 = mínimo, 1.0 = máximo/metade do bucle)
  std::atomic<float> mCrossfadePercentaxe{0.0f};

  // Envelope ADSR
  Envelope mEnvelope;

  // Parámetros ADSR actuais (gardados para usalos en activar/roubar)
  float mAtaqueActual{kAtaqueDefecto};
  float mDecayActual{kDecayDefecto};
  float mSustainActual{kSustainDefecto};
  float mReleaseActual{kReleaseDefecto};

  // Valores por defecto (en segundos)
  static constexpr float kAtaqueDefecto = 0.005f;  // 5ms
  static constexpr float kDecayDefecto = 0.050f;   // 50ms
  static constexpr float kSustainDefecto = 0.8f;   // 80%
  static constexpr float kReleaseDefecto = 0.050f; // 50ms (aumentado para suavizar RubberBand)
  static constexpr float kRouboDefecto = 0.025f;   // 25ms (suave anti-clic para RubberBand)

  /// Tamaño pre-alocado dos buffers de TimeStretch (non se fai resize no audio
  /// thread). R2 necesita marxe para bloques irregulares: 65536 mostras.
  static constexpr size_t kTsBufferTamano = 65536;

  /// Pre-carga RubberBand alimentando mostras reais antes do primeiro render
  void preCargarTimeStretch();

  // Datos pendentes para voice-stealing suave
  int mNotaPendente{-1};
  float mVelocidadePendente{0.0f};
  float mTonPendente{0.0f};
  const float *mDatosMostraPendente{nullptr};
  size_t mLonxitudeMostraPendente{0};
  int32_t mFrecuenciaMostraPendente{48000};
  double mPosicionPendente{0.0};

  // TimeStretch WSOLA para pitch shift con preservación de duración
  TimeStretch mTimeStretch;
  std::atomic<bool> mTimeStretchActivo{false};
  std::vector<float> mTsBufferEntrada; // pre-alocado no constructor
  std::vector<float> mTsBufferSaida;   // pre-alocado no constructor
  int32_t mTsIndiceSaida{0};
  int32_t mTsSaidaLonxitude{0};
  float mUltimaMostraValida{0.0f}; // para last-sample-hold en shortfalls

  // High-pass filter (DC blocker) para eliminar DC offset de RubberBand
  // y[n] = x[n] - x[n-1] + R * y[n-1],  R = 0.995 → corte ~38 Hz a 48 kHz
  float mHpX1{0.0f}; // entrada anterior (x[n-1])
  float mHpZ1{0.0f}; // saída anterior (y[n-1])
  bool mHpInicializado{false};

  // Fade-in inicial para evitar clics ao comezar TimeStretch
  // ~85ms a 48kHz: tempo suficiente para que RubberBand estabilice
  int32_t mFadeInRestante{0};
  static constexpr int32_t kFadeInDuracion = 4096;

  // Pitch shift suavizado para glissando (só modo TimeStretch)
  // 0.02f = suavizado rápido (~25ms para estabilizar) para boa resposta táctil
  float mRatePitchSuavizado{1.0f};
  float mRatePitchObxectivo{1.0f};
  float mRateSuavizadoPitch{0.02f};
};

} // namespace samplegal
