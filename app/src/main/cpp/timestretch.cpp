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

  // RubberBand R2 (Faster) engine.
  //
  // NOTA: Cambiamos ao motor R2 (Faster) porque R3 é demasiado pesado
  // para o fío de audio deste hardware, causando clics de CPU.
  //
  // Opcións seleccionadas (baseadas na análise do código fonte de R2):
  //
  //   - PitchHighSpeed (defecto, 0x0): O pitch non cambia durante a nota,
  //     non necesitamos HighConsistency (que engade CPU extra a ratio 1.0).
  //
  //   - TransientsSmooth: Desactiva os resets de fase nos transitorios.
  //     Sen isto, StretchCalculator detecta transitorios (incluído o crossfade
  //     no bucle) e forza phase resets que producen clics.
  //
  //   - PhaseIndependent: Desactiva o seguimento de fase laminar entre bins
  //     (modifyChunk L763). O modo laminar (defecto) tenta manter relacións
  //     de fase entre bins veciños, pero na transición do crossfade do bucle
  //     esas relacións rompen, causando artefactos. PhaseIndependent procesa
  //     cada bin independentemente, o que é máis robusto ante o crossfade.
  //
  //   - NON usar SmoothingOn: R2Stretcher.cpp L508-514 mostra que duplica
  //     o tamaño da ventana FFT (aWindowSize * 2), o que incrementa a
  //     latencia e "espalma" (smear) os transitorios, convertendo o crossfade
  //     do bucle nun artefacto audible.
  //
  RubberBand::RubberBandStretcher::Options options =
      RubberBand::RubberBandStretcher::OptionProcessRealTime |
      RubberBand::RubberBandStretcher::OptionEngineFaster |
      RubberBand::RubberBandStretcher::OptionTransientsSmooth |
      RubberBand::RubberBandStretcher::OptionPhaseIndependent |
      RubberBand::RubberBandStretcher::OptionPitchHighConsistency;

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

  // ── Padding e compensación de latencia automática ──────────────────
  // CLAVE ANTI-CLIC: Alimentamos RubberBand con silencio e recuperamos
  // as mostras de atraso (latency) de forma inmediata. Isto asegura que
  // a primeira mostra real que enviemos despois dende o render() saia
  // sen ser descartada nin producir "swish".
  size_t padding = mStretcher->getPreferredStartPad();
  size_t delay = mStretcher->getStartDelay();

  if (mScratchBuffer.empty()) {
    mScratchBuffer.assign(4096, 0.0f);
  }

  // Alimentar silencio
  if (padding > 0) {
    size_t batch = std::min(padding, mScratchBuffer.size());
    std::fill(mScratchBuffer.begin(), mScratchBuffer.begin() + batch, 0.0f);
    const float *punteiros[1] = {mScratchBuffer.data()};
    mStretcher->process(punteiros, batch, false);
  }

  // Recuperar e descartar o delay de forma inmediata para "quecer" o motor
  if (delay > 0) {
    size_t recuperadasTotal = 0;
    while (recuperadasTotal < delay) {
      float *saidaPunteiros[1] = {mScratchBuffer.data()};
      size_t bits = std::min(delay - recuperadasTotal, mScratchBuffer.size());
      size_t n = mStretcher->retrieve(saidaPunteiros, bits);
      if (n == 0)
        break; // Non hai máis por agora
      recuperadasTotal += n;
    }
  }

  // Despois de "quecer" o motor, o atraso residual debe ser cero ou mínimo
  mMostrasDescartar = 0;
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
