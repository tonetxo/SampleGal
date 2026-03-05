#pragma once
#include "voz_sampler.h"
#include <vector>

namespace samplegal {

class VoicePool {
public:
  VoicePool(int numVoces);

  void notaActivada(int nota, float intensidade, float ton,
                    const float *datosMostra, size_t lonxitudeMostra,
                    int32_t frecuenciaMostra, double posicionInicial,
                    bool conBucle = true);

  void notaDesactivada(int nota);

  void render(float *bufferSaida, int32_t numFotogramas);

  void definirADSRAll(float ataque, float decay, float sustain, float release);
  void definirPuntosBucleAll(size_t inicio, size_t fin);
  void definirCrossfadeAll(float percentaxe);
  void definirSuavizadoPitchAll(float rate);
  void activarTimeStretchAll(bool activo);

  float obterPosicionRelativa() const;

  void obterDiagnostico(int &oAvail, float &oPos) const {
    for (const auto &voz : mVoces) {
      if (voz.estaActiva()) {
        voz.obterDiagnostico(oAvail, oPos);
        return;
      }
    }
    oAvail = 0;
    oPos = 0.0f;
  }

  void forzarLibre() {
    for (auto &voz : mVoces)
      voz.forzarLibre();
  }

private:
  VozSampler *atoparVozLibre();
  VozSampler *atoparVozParaRoubar();

  std::vector<VozSampler> mVoces;
};

} // namespace samplegal
