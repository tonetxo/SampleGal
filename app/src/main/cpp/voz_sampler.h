#pragma once
#include "timestretch.h"
#include <atomic>
#include <vector>

namespace samplegal {

/// Estado dunha voz individual (ADSR completo)
enum class EstadoVoz {
  LIBRE,
  ATACANDO,
  DECAENDO,
  MANTEMENTO,
  LIBERANDO,
  ROUBANDO
};

/**
 * VozSampler: reproduce un buffer PCM float32 cargado externamente.
 *
 * Soporta pitch shifting vía resampling lineal e bucle con crossfade regulable.
 */
class VozSampler {
public:
  VozSampler();

  /// Activa a voz para a nota MIDI dada co volume indicado e posición inicial
  void activar(int nota, float velocidade, const float *datosMostra,
               size_t lonxitudeMostra, int32_t frecuenciaMostra,
               double posicionInicial);

  /// Roubar esta voz suavemente: fade-out rápido e reactivar coa nota pendente
  void roubar(int nota, float velocidade, const float *datosMostra,
              size_t lonxitudeMostra, int32_t frecuenciaMostra,
              double posicionInicial);

  /// Inicia a fase de liberación (ADSR)
  void liberarNota();

  /// Xera os seguintes [numFotogramas] estéreo no buffer de saída (sumando)
  void render(float *bufferSaida, int32_t numFotogramas);

  bool estaActiva() const;
  int obterNota() const { return mNotaActual; }
  EstadoVoz obterEstado() const { return mEstado; }

  /// Forza a voz a LIBRE inmediatamente (sen fade-out). Usar só dende o fío de
  /// audio.
  void forzarLibre() {
    mEstado = EstadoVoz::LIBRE;
    mEnvelope = 0.0f;
  }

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

  EstadoVoz mEstado{EstadoVoz::LIBRE};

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

  // Crossfade regulable (en mostras, 0 = sen crossfade)
  std::atomic<int32_t> mLonxitudeCrossfade{0};

  // ADSR envelope
  float mEnvelope{0.0f};
  float mNivelSustain{0.8f}; // nivel de sustain (0.0 - 1.0)

  // Rates por mostra (calculadas a partir dos tempos en segundos)
  float mRateAtaque{0.0f};  // incremento por mostra durante Attack
  float mRateDecay{0.0f};   // decremento por mostra durante Decay
  float mRateRelease{0.0f}; // decremento por mostra durante Release
  float mRateRoubo{0.0f};   // decremento por mostra para voice-steal

  // Valores por defecto (en segundos)
  static constexpr float kAtaqueDefecto = 0.005f;  // 5ms
  static constexpr float kDecayDefecto = 0.050f;   // 50ms
  static constexpr float kSustainDefecto = 0.8f;   // 80%
  static constexpr float kReleaseDefecto = 0.015f; // 15ms
  static constexpr float kRouboDefecto = 0.010f;   // 10ms (suave anti-clic)

  // Datos pendentes para voice-stealing suave
  int mNotaPendente{-1};
  float mVelocidadePendente{0.0f};
  const float *mDatosMostraPendente{nullptr};
  size_t mLonxitudeMostraPendente{0};
  int32_t mFrecuenciaMostraPendente{48000};
  double mPosicionPendente{0.0};

  // TimeStretch WSOLA para pitch shift con preservación de duración
  TimeStretch mTimeStretch;
  std::atomic<bool> mTimeStretchActivo{false};
  std::vector<float> mTsBufferEntrada; // buffer temporal de entrada para
                                       // RubberBand (pre-alocado)
  std::vector<float>
      mTsBufferSaida; // buffer de saída procesado por RubberBand (pre-alocado)
  int32_t mTsIndiceSaida{0};    // índice de lectura no buffer de saída
  int32_t mTsSaidaLonxitude{0}; // número de mostras válidas no buffer de saída

  // High-pass filter (DC blocker) para eliminar DC offset de RubberBand
  // y[n] = x[n] - x[n-1] + R * y[n-1],  R = 0.995 → corte ~38 Hz a 48 kHz
  float mHpX1{0.0f}; // entrada anterior (x[n-1])
  float mHpZ1{0.0f}; // saída anterior (y[n-1])
  bool mHpInicializado{false};

  // Fade-in inicial para evitar clics ao comezar TimeStretch
  int32_t mFadeInRestante{0};
  /// ~20ms a 48kHz: tempo suficiente para que RubberBand estabilice
  /// o novo pitch scale tras cambiar de nota, especialmente con
  /// ADSR rápido e glissando.
  static constexpr int32_t kFadeInDuracion = 1024;

  // Pitch shift suavizado para glissando (só modo TimeStretch)
  float mRatePitchSuavizado{1.0f};
  float mRatePitchObxectivo{1.0f};
  float mRateSuavizadoPitch{0.02f}; // 0.01 = máis suave, 0.1 = máis directo
};

} // namespace samplegal
