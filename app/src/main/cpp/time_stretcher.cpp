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
          RubberBand::RubberBandStretcher::OptionWindowShort |
          RubberBand::RubberBandStretcher::OptionDetectorCompound |
          RubberBand::RubberBandStretcher::OptionTransientsSmooth,
      1.0, 1.0);

  mBufferTemp.resize(16384 * canles);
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

int TimeStretcher::obterLatenciaInicial() const {
  if (mStretcher && mActivo.load(std::memory_order_relaxed)) {
    // RubberBand indica a latencia en ciclos internos, usámolo
    return static_cast<int>(mStretcher->getStartDelay());
  }
  return 0;
}

int TimeStretcher::dispoñibles() const {
  if (!mActivo.load(std::memory_order_relaxed) || !mStretcher ||
      !mEstáListo.load(std::memory_order_relaxed)) {
    return 0; // en bypass ou non listo non acumulamos internamente
  }
  return static_cast<int>(mStretcher->available());
}

int TimeStretcher::mostrasRequiridas() const {
  if (!mActivo.load(std::memory_order_relaxed) || !mStretcher ||
      !mEstáListo.load(std::memory_order_relaxed)) {
    return 0;
  }
  return static_cast<int>(mStretcher->getSamplesRequired());
}

void TimeStretcher::procesarEntrada(const float *bufferEntrada,
                                    int32_t numFotogramas) {
  if (!mActivo.load(std::memory_order_relaxed) || !mStretcher ||
      !mEstáListo.load(std::memory_order_relaxed)) {
    return;
  }

  // O buffer xa está pre-asignado con 16384 elementos; non realocamos aquí
  std::memcpy(mBufferTemp.data(), bufferEntrada,
              numFotogramas * mCanles * sizeof(float));
  float *entradaPtr = mBufferTemp.data();

  mStretcher->process(&entradaPtr, numFotogramas, false);
}

bool TimeStretcher::recuperarSaida(float *bufferSaida, int32_t numFotogramas) {
  if (!mActivo.load(std::memory_order_relaxed) || !mStretcher ||
      !mEstáListo.load(std::memory_order_relaxed)) {
    std::fill(bufferSaida, bufferSaida + numFotogramas * mCanles, 0.0f);
    return false;
  }

  int dispoñible = static_cast<int>(mStretcher->available());
  if (dispoñible <= 0) {
    std::fill(bufferSaida, bufferSaida + numFotogramas * mCanles, 0.0f);
    return false;
  }

  // Recuperamos o que haxa, ata numFotogramas
  int aRecuperar = std::min(dispoñible, static_cast<int>(numFotogramas));
  float *saidaPtr = bufferSaida;
  mStretcher->retrieve(&saidaPtr, aRecuperar);

  // Encher o resto con ceros se non abonda
  if (aRecuperar < numFotogramas) {
    std::fill(bufferSaida + aRecuperar * mCanles,
              bufferSaida + numFotogramas * mCanles, 0.0f);
  }
  return true;
}

} // namespace samplegal
