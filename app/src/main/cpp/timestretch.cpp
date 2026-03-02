#include "timestretch.h"
#include <algorithm>
#include <cstring>
#include <rubberband/RubberBandStretcher.h>

namespace samplegal {

TimeStretch::TimeStretch() = default;

TimeStretch::~TimeStretch() = default;

void TimeStretch::configurar(int32_t frecuenciaMostra) {
  if (mFrecuenciaMostra == frecuenciaMostra && mStretcher) {
    return;
  }
  mFrecuenciaMostra = frecuenciaMostra;

  // RubberBand R2 (Faster) engine - Mellor rendemento en tempo real para
  // Android.
  //
  // R2 é máis lixeiro que R3 e suficiente para pitch shift de voces
  // individuais.
  //
  // Opcións seleccionadas:
  //   - OptionProcessRealTime: Modo real-time (latencia fixa).
  //   - OptionEngineFaster: Motor R2 (máis eficiente).
  //   - OptionPitchHighQuality: Alta calidade no cambio de ton.
  //   - OptionSmoothingOff: Desactiva suavizado para reducir picos de CPU.
  //
  RubberBand::RubberBandStretcher::Options options =
      RubberBand::RubberBandStretcher::OptionProcessRealTime |
      RubberBand::RubberBandStretcher::OptionEngineFaster |
      RubberBand::RubberBandStretcher::OptionPitchHighQuality |
      RubberBand::RubberBandStretcher::OptionSmoothingOff;

  mStretcher = std::make_unique<RubberBand::RubberBandStretcher>(
      mFrecuenciaMostra, 1, options, 1.0, 1.0);
}

void TimeStretch::definirRate(float rate) {
  mRate = std::clamp(rate, 0.25f, 4.0f);
  if (mStretcher) {
    mStretcher->setTimeRatio(1.0);
    mStretcher->setPitchScale(mRate);
  }
}

void TimeStretch::activar(bool activo) {
  mActivo = activo;
  if (activo) {
    reiniciar();
  }
}

void TimeStretch::reiniciar() {
  if (!mStretcher)
    return;

  mStretcher->reset();

  // Asegurar que o buffer de descarte ten espazo alocado antes de usalo
  if (mScratchBuffer.empty()) {
    mScratchBuffer.assign(4096, 0.0f);
  }

  // CLAVE ANTI-CLIC: Non procesamos silence nin descartamos delay de forma
  // síncrona para non bloquear a CPU, pero SI gardamos as mostras de latencia
  // inicial para purgalas asíncronamente no render() e evitar que soe o lixo
  // inicial do buffer de RubberBand.
  mMostrasDescartar = static_cast<int32_t>(mStretcher->getStartDelay());
  mActivo = true;
}

int32_t TimeStretch::obterMostrasRequeridas() const {
  if (mStretcher) {
    return mStretcher->getSamplesRequired();
  }
  return 0;
}

int32_t TimeStretch::disponibles() const {
  if (mStretcher) {
    return mStretcher->available();
  }
  return 0;
}

// ── Helper: descartar mostras de latencia do stretcher ──────────────────────
void TimeStretch::descartarLatencia(int &recuperables) {
  if (mMostrasDescartar <= 0)
    return;

  int aDescartar = std::min(mMostrasDescartar, recuperables);
  int procesadas = 0;
  while (procesadas < aDescartar) {
    int chunk = std::min(aDescartar - procesadas, (int)mScratchBuffer.size());
    float *punteirosLixo[1] = {mScratchBuffer.data()};
    mStretcher->retrieve(punteirosLixo, chunk);
    procesadas += chunk;
  }
  mMostrasDescartar -= aDescartar;
  recuperables -= aDescartar;
}

// ── Procesar entrada e escribir saída no buffer do chamador ─────────────────

int32_t TimeStretch::procesar(const float *entrada, int32_t numMostrasEntrada,
                              float *bufferSaida, int32_t capacidadeSaida) {
  if (!mActivo || !mStretcher) {
    return 0;
  }

  // Alimentar entrada a RubberBand (só se hai datos reais)
  if (entrada != nullptr && numMostrasEntrada > 0) {
    const float *punterosEntrada[1] = {entrada};
    mStretcher->process(punterosEntrada, numMostrasEntrada, false);
  }

  // Recuperar TODAS as mostras dispoñibles
  int recuperables = mStretcher->available();
  if (recuperables <= 0)
    return 0;

  // Descartar latencia inicial
  descartarLatencia(recuperables);
  if (recuperables <= 0)
    return 0;

  // Escribir directamente no buffer do chamador, limitado pola capacidade
  int32_t aEscribir = std::min(recuperables, capacidadeSaida);
  if (aEscribir <= 0)
    return 0;

  float *punterosSaida[1] = {bufferSaida};
  mStretcher->retrieve(punterosSaida, aEscribir);
  return aEscribir;
}

// ── Recuperar mostras xa procesadas sen alimentar novas entradas ─────────────

int32_t TimeStretch::recuperar(float *bufferSaida, int32_t maxMostras) {
  if (!mActivo || !mStretcher) {
    return 0;
  }

  int recuperables = mStretcher->available();
  if (recuperables <= 0)
    return 0;

  // Descartar latencia se aínda queda
  descartarLatencia(recuperables);
  if (recuperables <= 0)
    return 0;

  int32_t aRecuperar = std::min(static_cast<int32_t>(maxMostras), recuperables);
  if (aRecuperar <= 0)
    return 0;

  float *punterosSaida[1] = {bufferSaida};
  mStretcher->retrieve(punterosSaida, aRecuperar);
  return aRecuperar;
}

} // namespace samplegal
