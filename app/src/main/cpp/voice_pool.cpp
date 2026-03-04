#include "voice_pool.h"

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
  // Prioridade de roubo (menor valor = menor impacto audible):
  // LIBRE=0, ROUBANDO=1, LIBERANDO=2, MANTEMENTO=3, DECAENDO=4, ATACANDO=5
  auto prioridade = [](EstadoVoz e) -> int {
    switch (e) {
    case EstadoVoz::LIBRE:
      return 0;
    case EstadoVoz::ROUBANDO:
      return 1;
    case EstadoVoz::LIBERANDO:
      return 2;
    case EstadoVoz::MANTEMENTO:
      return 3;
    case EstadoVoz::DECAENDO:
      return 4;
    case EstadoVoz::ATACANDO:
      return 5;
    default:
      return 6;
    }
  };

  VozSampler *mellorCandidata = &mVoces[0];
  int mellorPrioridade = prioridade(mellorCandidata->obterEstado());
  float mellorNivel = mellorCandidata->obterNivel();

  for (size_t i = 1; i < mVoces.size(); ++i) {
    int p = prioridade(mVoces[i].obterEstado());
    float n = mVoces[i].obterNivel();
    if (p < mellorPrioridade || (p == mellorPrioridade && n < mellorNivel)) {
      mellorCandidata = &mVoces[i];
      mellorPrioridade = p;
      mellorNivel = n;
    }
  }
  return mellorCandidata;
}

void VoicePool::notaActivada(int nota, float intensidade, float ton,
                             const float *datosMostra, size_t lonxitudeMostra,
                             int32_t frecuenciaMostra, double posicionInicial,
                             bool conBucle) {

  VozSampler *vozSeleccionada = atoparVozLibre();
  if (!vozSeleccionada) {
    vozSeleccionada = atoparVozParaRoubar();
  }

  if (!vozSeleccionada->estaActiva()) {
    vozSeleccionada->activar(nota, intensidade, ton, datosMostra,
                             lonxitudeMostra, frecuenciaMostra, posicionInicial,
                             conBucle);
  } else {
    vozSeleccionada->roubar(nota, intensidade, ton, datosMostra,
                            lonxitudeMostra, frecuenciaMostra, posicionInicial,
                            conBucle);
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
