#include "voice_pool.h"
#include <algorithm>

namespace samplegal {

VoicePool::VoicePool(int numVoces) : mVoces(numVoces) {}

VozSampler *VoicePool::atoparVozLibre() {
  for (auto &voz : mVoces) {
    if (!voz.estaActiva())
      return &voz;
  }
  return nullptr;
}

VozSampler *VoicePool::atoparVozParaRoubar() {
  // Prioridade de roubo (de menor a maior impacto audible):
  // 1. Voces xa LIBRE (deberían estar en silencio)
  // 2. Voces en ROUBANDO (xa están sendo roubadas)
  // 3. Voces en LIBERANDO (release en curso)
  // 4. Voces en MANTEMENTO (sustain, menos perceptible)
  // 5. Voces en DECAENDO
  // 6. Voces en ATACANDO (evitar sempre que sexa posible)

  for (auto &voz : mVoces) {
    if (voz.obterEstado() == EstadoVoz::LIBRE)
      return &voz;
  }
  for (auto &voz : mVoces) {
    if (voz.obterEstado() == EstadoVoz::ROUBANDO)
      return &voz;
  }
  for (auto &voz : mVoces) {
    if (voz.obterEstado() == EstadoVoz::LIBERANDO)
      return &voz;
  }
  for (auto &voz : mVoces) {
    if (voz.obterEstado() == EstadoVoz::MANTEMENTO)
      return &voz;
  }
  for (auto &voz : mVoces) {
    if (voz.obterEstado() == EstadoVoz::DECAENDO)
      return &voz;
  }
  // Fallback: atopar a voz con menor nivel de volume actual para minimizar o clic
  VozSampler *mellorCandidata = &mVoces[0];
  float minNivel = 2.0f; // Máximo é 1.0
  for (auto &voz : mVoces) {
    float nivel = voz.obterNivel();
    if (nivel < minNivel) {
      minNivel = nivel;
      mellorCandidata = &voz;
    }
  }
  return mellorCandidata;
}

void VoicePool::notaActivada(int nota, float intensidade, float ton,
                             const float *datosMostra, size_t lonxitudeMostra,
                             int32_t frecuenciaMostra, double posicionInicial,
                             bool timeStretchActivo) {

  VozSampler *vozSeleccionada = atoparVozLibre();
  if (!vozSeleccionada) {
    vozSeleccionada = atoparVozParaRoubar();
  }

  vozSeleccionada->activarTimeStretch(timeStretchActivo);

  if (!vozSeleccionada->estaActiva()) {
    vozSeleccionada->activar(nota, intensidade, ton, datosMostra,
                             lonxitudeMostra, frecuenciaMostra,
                             posicionInicial);
  } else {
    vozSeleccionada->roubar(nota, intensidade, ton, datosMostra,
                            lonxitudeMostra, frecuenciaMostra, posicionInicial);
  }
}

void VoicePool::notaDesactivada(int nota) {
  for (auto &voz : mVoces) {
    if (voz.estaActiva() && voz.obterNota() == nota) {
      voz.liberarNota();
    }
  }
}

void VoicePool::render(float *bufferSaida, int32_t numFotogramas) {
  for (auto &voz : mVoces) {
    if (voz.estaActiva()) {
      voz.render(bufferSaida, numFotogramas);
    }
  }
}

void VoicePool::definirADSRAll(float ataque, float decay, float sustain,
                               float release) {
  for (auto &voz : mVoces)
    voz.definirADSR(ataque, decay, sustain, release);
}

void VoicePool::definirPuntosBucleAll(size_t inicio, size_t fin) {
  for (auto &voz : mVoces)
    voz.definirPuntosBucle(inicio, fin);
}

void VoicePool::definirCrossfadeAll(float percentaxe) {
  for (auto &voz : mVoces)
    voz.definirCrossfade(percentaxe);
}

void VoicePool::definirSuavizadoPitchAll(float rate) {
  for (auto &voz : mVoces)
    voz.definirSuavizadoPitch(rate);
}

void VoicePool::activarTimeStretchAll(bool activo) {
  for (auto &voz : mVoces)
    voz.activarTimeStretch(activo);
}

float VoicePool::obterPosicionRelativa() const {
  for (const auto &voz : mVoces) {
    if (voz.estaActiva())
      return voz.obterPosicionRelativa();
  }
  return -1.0f;
}

} // namespace samplegal
