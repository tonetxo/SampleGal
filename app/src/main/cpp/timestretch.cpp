#include "timestretch.h"
#include <rubberband/RubberBandStretcher.h>
#include <algorithm>

namespace samplegal {

TimeStretch::TimeStretch() = default;

TimeStretch::~TimeStretch() = default;

void TimeStretch::configurar(int32_t frecuenciaMostra) {
    if (mFrecuenciaMostra == frecuenciaMostra && mStretcher) {
        return;
    }
    mFrecuenciaMostra = frecuenciaMostra;
    
    // RubberBand config for real-time low latency sampler use
    RubberBand::RubberBandStretcher::Options options = 
        RubberBand::RubberBandStretcher::OptionProcessRealTime |
        RubberBand::RubberBandStretcher::OptionPitchHighQuality;
        
    mStretcher = std::make_unique<RubberBand::RubberBandStretcher>(
        mFrecuenciaMostra, 1, options, 1.0, 1.0);
}

void TimeStretch::definirRate(float rate) {
    mRate = std::clamp(rate, 0.25f, 4.0f);
    if (mStretcher) {
        // En lugar de estirar o tempo despois do resampling da nosa clase VozSampler,
        // pedímoslle a RubberBand que faga el mesmo o pitch-shift mantendo o tempo 1:1.
        // Isto produce resultados profesionais impecables.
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
    if (mStretcher) {
        mStretcher->reset();
    }
}

int32_t TimeStretch::obterMostrasRequeridas() const {
    if (mStretcher) {
        return mStretcher->getSamplesRequired();
    }
    return 0;
}

void TimeStretch::procesar(const float* entrada, int32_t numMostrasEntrada, std::vector<float>& saida, int32_t mostrasDesexadas) {
    if (!mActivo || !mStretcher) {
        return;
    }

    // Proporcionar as mostras de entrada a RubberBand
    const float* punterosEntrada[1] = { entrada };
    mStretcher->process(punterosEntrada, numMostrasEntrada, false);

    // Recuperar mostras se nos pide
    if (mostrasDesexadas > 0) {
        int recuperables = mStretcher->available();
        int aRecuperar = std::min(mostrasDesexadas, recuperables);
        
        size_t inicio = saida.size();
        saida.resize(inicio + aRecuperar);
        
        float* punterosSaida[1] = { saida.data() + inicio };
        mStretcher->retrieve(punterosSaida, aRecuperar);
    }
}

} // namespace samplegal
