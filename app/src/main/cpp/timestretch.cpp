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

  // RubberBand R3 (Finer) engine en modo "Clean".
  //
  // NOTA: Volvemos ao motor R3 pola súa estabilidade e falta de clics,
  // pero desactivamos a preservación de formantes para recuperar o
  // brillo natural da mostra e evitar o son "abafado" ou a "vinilo".
  // - OptionEngineFiner: Motor R3 de alta calidade.
  // - OptionPitchHighConsistency: Estabilidade en cambios térmicos/dinámicos.
  // - OptionPitchHighQuality: Máxima calidade de procesamento.
  //
  RubberBand::RubberBandStretcher::Options options =
      RubberBand::RubberBandStretcher::OptionProcessRealTime |
      RubberBand::RubberBandStretcher::OptionEngineFiner |
      RubberBand::RubberBandStretcher::OptionPitchHighQuality |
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

  // ── Padding e compensación de latencia ────────────────────────────
  // A documentación de RubberBand di:
  //   "Most applications using RealTime mode should solve this by
  //    calling getPreferredStartPad() and supplying the returned
  //    number of (silent) samples at the start of their input...
  //    and then also calling getStartDelay() and trimming the
  //    returned number of samples from the start of their output."
  //
  // Sen isto, as primeiras mostras de saída saen atenuadas / corrompidas,
  // causando un efecto de "disco antigo" ou pérdida de frecuencias altas.

  size_t padding = mStretcher->getPreferredStartPad();
  if (padding > 0) {
    std::vector<float> silencio(padding, 0.0f);
    const float *punteiros[1] = {silencio.data()};
    mStretcher->process(punteiros, padding, false);
  }

  mMostrasDescartar = static_cast<int32_t>(mStretcher->getStartDelay());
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

void TimeStretch::procesar(const float *entrada, int32_t numMostrasEntrada,
                           std::vector<float> &saida,
                           int32_t /*mostrasDesexadas*/) {
  if (!mActivo || !mStretcher) {
    return;
  }

  // Alimentar entrada a RubberBand (só se hai datos reais)
  if (entrada != nullptr && numMostrasEntrada > 0) {
    const float *punterosEntrada[1] = {entrada};
    mStretcher->process(punterosEntrada, numMostrasEntrada, false);
  }

  // Recuperar TODAS as mostras dispoñibles
  int recuperables = mStretcher->available();
  if (recuperables <= 0)
    return;

  // Se aínda estamos descartando a latencia inicial, consumimos sen engadir á
  // saída
  if (mMostrasDescartar > 0) {
    int aDescartar = std::min(mMostrasDescartar, recuperables);
    std::vector<float> lixo(aDescartar);
    float *punteirosLixo[1] = {lixo.data()};
    mStretcher->retrieve(punteirosLixo, aDescartar);
    mMostrasDescartar -= aDescartar;
    recuperables -= aDescartar;
    if (recuperables <= 0)
      return;
  }

  size_t inicio = saida.size();
  saida.resize(inicio + recuperables);

  float *punterosSaida[1] = {saida.data() + inicio};
  mStretcher->retrieve(punterosSaida, recuperables);
}

int32_t TimeStretch::recuperar(std::vector<float> &saida, int32_t maxMostras) {
  if (!mActivo || !mStretcher) {
    return 0;
  }

  int recuperables = mStretcher->available();
  if (recuperables <= 0)
    return 0;

  // Descartar latencia se aínda queda
  if (mMostrasDescartar > 0) {
    int aDescartar = std::min(mMostrasDescartar, recuperables);
    std::vector<float> lixo(aDescartar);
    float *punteirosLixo[1] = {lixo.data()};
    mStretcher->retrieve(punteirosLixo, aDescartar);
    mMostrasDescartar -= aDescartar;
    recuperables -= aDescartar;
    if (recuperables <= 0)
      return 0;
  }

  int aRecuperar = std::min(static_cast<int>(maxMostras), recuperables);
  size_t inicio = saida.size();
  saida.resize(inicio + aRecuperar);

  float *punterosSaida[1] = {saida.data() + inicio};
  mStretcher->retrieve(punterosSaida, aRecuperar);
  return aRecuperar;
}

} // namespace samplegal
