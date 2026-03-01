#pragma once
#include <algorithm>
#include <cstdint>

#include <atomic>

namespace samplegal {

enum class EstadoEnvelope {
  LIBRE,
  ATACANDO,
  DECAENDO,
  MANTEMENTO,
  LIBERANDO,
  ROUBANDO
};

class Envelope {
public:
  Envelope() = default;

  void configurar(float ataque, float decay, float sustain, float release,
                  float roubo, float sampleRate);

  float procesar();

  void gatillo(bool activo);
  void roubar();

  bool estaActivo() const { return mEstado != EstadoEnvelope::LIBRE; }
  EstadoEnvelope obterEstado() const { return mEstado; }
  float obterNivel() const { return mNivel; }

  void forzarLibre() {
    mEstado = EstadoEnvelope::LIBRE;
    mNivel = 0.0f;
  }

private:
  std::atomic<EstadoEnvelope> mEstado{EstadoEnvelope::LIBRE};
  float mNivel{0.0f};
  float mNivelSustain{0.8f};

  float mRateAtaque{0.0f};
  float mRateDecay{0.0f};
  float mRateRelease{0.0f};
  float mRateRoubo{0.0f};

  float mObxectivo{0.0f};
  float mRateActual{0.0f};
};

} // namespace samplegal
