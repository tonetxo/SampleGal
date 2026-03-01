#include "envelope.h"

namespace samplegal {

void Envelope::configurar(float ataque, float decay, float sustain,
                          float release, float roubo, float sampleRate) {
  // Mínimo absoluto para evitar clics
  float atkEfectivo = std::max(0.0015f, ataque);
  float relEfectivo = std::max(0.005f, release);

  mRateAtaque = 1.0f / (atkEfectivo * sampleRate);
  mRateDecay = (decay > 0.0f) ? 1.0f / (decay * sampleRate) : 1.0f;
  mNivelSustain = std::clamp(sustain, 0.0f, 1.0f);
  mRateRelease = 1.0f / (relEfectivo * sampleRate);
  mRateRoubo = 1.0f / (roubo * sampleRate);
}

void Envelope::gatillo(bool activo) {
  if (activo) {
    if (mEstado == EstadoEnvelope::LIBRE) {
      mNivel = 0.0f; // Asegurar que empeza dende cero absoluto
    }
    mEstado = EstadoEnvelope::ATACANDO;
    mObxectivo = 1.0f;
    mRateActual = mRateAtaque;
  } else {
    if (mEstado != EstadoEnvelope::LIBRE) {
      mEstado = EstadoEnvelope::LIBERANDO;
      mObxectivo = 0.0f;
      mRateActual = mRateRelease;
    }
  }
}

void Envelope::roubar() {
  if (mEstado != EstadoEnvelope::LIBRE && mNivel > 0.0f) {
    mEstado = EstadoEnvelope::ROUBANDO;
    mObxectivo = 0.0f;
    mRateActual = mRateRoubo;
  } else {
    mEstado = EstadoEnvelope::LIBRE;
    mNivel = 0.0f;
  }
}

float Envelope::procesar() {
  if (mEstado == EstadoEnvelope::LIBRE)
    return 0.0f;

  // Actualizar nivel cara ao obxectivo
  if (mNivel < mObxectivo) {
    mNivel = std::min(mNivel + mRateActual, mObxectivo);
  } else if (mNivel > mObxectivo) {
    mNivel = std::max(mNivel - mRateActual, mObxectivo);
  }

  // Transicións de estado
  switch (mEstado) {
  case EstadoEnvelope::ATACANDO:
    if (mNivel >= 1.0f) {
      mEstado = EstadoEnvelope::DECAENDO;
      mObxectivo = mNivelSustain;
      mRateActual = mRateDecay;
    }
    break;
  case EstadoEnvelope::DECAENDO:
    if (mNivel <= mNivelSustain) {
      mEstado = EstadoEnvelope::MANTEMENTO;
      mRateActual = 0.0f;
    }
    break;
  case EstadoEnvelope::LIBERANDO:
  case EstadoEnvelope::ROUBANDO:
    if (mNivel <= 0.0f) {
      mEstado = EstadoEnvelope::LIBRE;
    }
    break;
  default:
    break;
  }

  return mNivel;
}

} // namespace samplegal
