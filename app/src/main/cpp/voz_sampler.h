#pragma once
#include "timestretch.h"
#include <atomic>
#include <vector>

namespace samplegal {

/// Estado dunha voz individual
enum class EstadoVoz { LIBRE, ATACANDO, MANTEMENTO, LIBERANDO, ROUBANDO };

/**
 * VozSampler: reproduce un buffer PCM float32 cargado externamente.
 *
 * Soporta pitch shifting vía resampling lineal e bucle con crossfade regulable.
 */
class VozSampler {
public:
  VozSampler();

  /// Activa a voz para a nota MIDI dada co volume indicado
  void activar(int nota, float velocidade, const float *datosMostra,
               size_t lonxitudeMostra, int32_t frecuenciaMostra);

  /// Roubar esta voz suavemente: fade-out rápido e reactivar coa nota pendente
  void roubar(int nota, float velocidade, const float *datosMostra,
              size_t lonxitudeMostra, int32_t frecuenciaMostra);

  /// Inicia a fase de liberación (ADSR)
  void liberarNota();

  /// Xera os seguintes [numFotogramas] estéreo no buffer de saída (sumando)
  void render(float *bufferSaida, int32_t numFotogramas);

  bool estaActiva() const;
  int obterNota() const { return mNotaActual; }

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

  // Marcadores de bucle
  size_t mInicioBucle{0};
  size_t mFinBucle{0};
  bool mBucleActivo{false};

  // Crossfade regulable (en mostras, 0 = sen crossfade)
  int32_t mLonxitudeCrossfade{0};

  // ADSR simplificado
  float mEnvelope{0.0f};
  static constexpr float kAtaque = 0.002f; // ~500 mostras @48kHz ≈ 10ms
  static constexpr float kRelease = 0.005f;
  static constexpr float kRouboFadeOut = 0.01f; // ~100 mostras @48kHz ≈ 2ms

  // Datos pendentes para voice-stealing suave
  int mNotaPendente{-1};
  float mVelocidadePendente{0.0f};
  const float *mDatosMostraPendente{nullptr};
  size_t mLonxitudeMostraPendente{0};
  int32_t mFrecuenciaMostraPendente{48000};

  // TimeStretch WSOLA para pitch shift con preservación de duración
  TimeStretch mTimeStretch;
  bool mTimeStretchActivo{false};
  std::vector<float>
      mTsBufferEntrada; // buffer temporal de entrada para RubberBand
  std::vector<float> mTsBufferSaida; // buffer de saída procesado por RubberBand
  int32_t mTsIndiceSaida{
      0}; // índice de lectura no buffer de saída (evita erase)
};

} // namespace samplegal
