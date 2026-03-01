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
  // Prioridade: voces en ROUBANDO > LIBERANDO > calquera (voz 0 como fallback)
  for (auto &voz : mVoces) {
    if (voz.obterEstado() == EstadoVoz::ROUBANDO)
      return &voz;
  }
  for (auto &voz : mVoces) {
    if (voz.obterEstado() == EstadoVoz::LIBERANDO)
      return &voz;
  }
  return &mVoces[0];
}

void VoicePool::notaActivada(int nota, float intensidade, float ton,
                             const float *datosMostra, size_t lonxitudeMostra,
                             int32_t frecuenciaMostra, double posicionInicial,
                             bool timeStretchActivo) {

  VozSampler *vozSeleccionada = atoparVozLibre();
  if (!vozSeleccionada) {
    vozSeleccionada = atoparVozParaRoubar();
  }

  int notaTransposta = std::clamp(nota + static_cast<int>(ton), 0, 127);

  vozSeleccionada->activarTimeStretch(timeStretchActivo);

  if (!vozSeleccionada->estaActiva()) {
    vozSeleccionada->activar(notaTransposta, intensidade, datosMostra,
                             lonxitudeMostra, frecuenciaMostra,
                             posicionInicial);
  } else {
    vozSeleccionada->roubar(notaTransposta, intensidade, datosMostra,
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

void VoicePool::definirCrossfadeAll(int32_t mostras) {
  for (auto &voz : mVoces)
    voz.definirCrossfade(mostras);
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
