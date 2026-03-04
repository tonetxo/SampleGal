#include "time_stretcher.h"
#include <algorithm>
#include <cstring>

namespace samplegal {

TimeStretcher::TimeStretcher(int32_t frecuenciaMostra, size_t canles)
    : mFrecuenciaMostra(frecuenciaMostra), mCanles(canles) {
  mStretcher = std::make_unique<RubberBand::RubberBandStretcher>(
      frecuenciaMostra, canles,
      RubberBand::RubberBandStretcher::OptionProcessRealTime |
          RubberBand::RubberBandStretcher::OptionEngineFaster |
          RubberBand::RubberBandStretcher::OptionTransientsCrisp |
          RubberBand::RubberBandStretcher::OptionDetectorCompound |
          RubberBand::RubberBandStretcher::OptionPhaseLaminar |
          RubberBand::RubberBandStretcher::OptionPitchHighQuality,
      1.0, 1.0);

  mBufferTemp.resize(1024 * canles);
}

TimeStretcher::~TimeStretcher() = default;

void TimeStretcher::inicializar(const float *datosMostra,
                                size_t lonxitudeMostra) {
  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;

  mStretcher->reset();
  mEstáListo.store(true, std::memory_order_relaxed);
}

void TimeStretcher::definirRatioPitch(float ratio) {
  ratio = std::clamp(ratio, 0.25f, 4.0f);
  mRatioPitch.store(ratio, std::memory_order_relaxed);
  if (mStretcher) {
    mStretcher->setPitchScale(ratio);
  }
}

void TimeStretcher::reiniciar() {
  if (mStretcher)
    mStretcher->reset();
  mEstáListo.store(true, std::memory_order_relaxed);
}

void TimeStretcher::activar(bool activo) {
  mActivo.store(activo, std::memory_order_relaxed);
}

bool TimeStretcher::procesar(const float *bufferEntrada, float *bufferSaida,
                             int32_t numFotogramas) {
  // Se NON está activo, pasar entrada directamente á saída (bypass)
  if (!mActivo.load(std::memory_order_relaxed)) {
    if (bufferEntrada && bufferSaida) {
      std::memcpy(bufferSaida, bufferEntrada,
                  numFotogramas * mCanles * sizeof(float));
    } else if (bufferSaida) {
      std::fill(bufferSaida, bufferSaida + numFotogramas * mCanles, 0.0f);
    }
    return false;
  }

  if (!mEstáListo.load(std::memory_order_relaxed) || !mStretcher) {
    if (bufferSaida) {
      std::fill(bufferSaida, bufferSaida + numFotogramas * mCanles, 0.0f);
    }
    return false;
  }

  // Copiar entrada ao buffer temporal pre-alocado
  if (static_cast<size_t>(numFotogramas * mCanles) > mBufferTemp.size()) {
    mBufferTemp.resize(numFotogramas * mCanles);
  }
  std::memcpy(mBufferTemp.data(), bufferEntrada,
              numFotogramas * mCanles * sizeof(float));

  // Punteiros en stack (evita malloc de std::vector no fío RT)
  float *entradaPtr = mBufferTemp.data();
  float *saidaPtr = bufferSaida;

  // Procesar con RubberBand
  mStretcher->process(&entradaPtr, numFotogramas, false);

  size_t dispoñible = mStretcher->available();

  if (dispoñible >= static_cast<size_t>(numFotogramas)) {
    mStretcher->retrieve(&saidaPtr, numFotogramas);
    return true;
  } else {
    // Non hai datos abondo (warm-up)
    std::fill(bufferSaida, bufferSaida + numFotogramas * mCanles, 0.0f);
    return false;
  }
}

} // namespace samplegal
