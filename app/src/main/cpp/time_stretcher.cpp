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

void TimeStretcher::inicializar(const float *datosMostra, size_t lonxitudeMostra) {
  mDatosMostra = datosMostra;
  mLonxitudeMostra = lonxitudeMostra;
  
  mStretcher->reset();
  
  mPosicionEntrada.store(0.0, std::memory_order_relaxed);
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
  if (mStretcher) mStretcher->reset();
  mPosicionEntrada.store(0.0, std::memory_order_relaxed);
  mEstáListo.store(true, std::memory_order_relaxed);
}

void TimeStretcher::activar(bool activo) {
  mActivo.store(activo, std::memory_order_relaxed);
}

void TimeStretcher::definirPosicion(double posicion) {
  mPosicionEntrada.store(posicion, std::memory_order_relaxed);
}

bool TimeStretcher::procesar(const float *bufferEntrada, float *bufferSaida,
                             int32_t numFotogramas) {
  // Se NON está activo, pasar entrada directamente á saída (bypass)
  if (!mActivo.load(std::memory_order_relaxed)) {
    if (bufferEntrada && bufferSaida) {
      std::memcpy(bufferSaida, bufferEntrada, numFotogramas * mCanles * sizeof(float));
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

  // Preparar punteiros para RubberBand
  std::vector<float *> entrada(1);
  std::vector<float *> saida(1);

  std::memcpy(mBufferTemp.data(), bufferEntrada, numFotogramas * mCanles * sizeof(float));
  entrada[0] = mBufferTemp.data();
  saida[0] = bufferSaida;

  // Procesar con RubberBand
  mStretcher->process(entrada.data(), numFotogramas, false);

  size_t dispoñible = mStretcher->available();
  
  if (dispoñible >= static_cast<size_t>(numFotogramas)) {
    mStretcher->retrieve(saida.data(), numFotogramas);
    
    double novaPos = mPosicionEntrada.load(std::memory_order_relaxed) + numFotogramas;
    mPosicionEntrada.store(novaPos, std::memory_order_relaxed);
    return true;
  } else {
    // Non hai datos abondo (warm-up)
    std::fill(bufferSaida, bufferSaida + numFotogramas * mCanles, 0.0f);
    return false;
  }
}

float TimeStretcher::obterPosicionRelativa() const {
  if (mLonxitudeMostra == 0) return 0.0f;
  return static_cast<float>(mPosicionEntrada.load(std::memory_order_relaxed) /
                            static_cast<double>(mLonxitudeMostra));
}

} // namespace samplegal
