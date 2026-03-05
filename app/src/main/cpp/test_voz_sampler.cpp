#include "voz_sampler.h"
#include <gtest/gtest.h>
#include <vector>

using namespace samplegal;

TEST(VozSamplerTest, ActivacionBasica) {
  VozSampler sampler;
  float inBuffer[100] = {0};
  for (int i = 0; i < 100; ++i)
    inBuffer[i] = static_cast<float>(i) * 0.01f;

  sampler.activar(60, 1.0f, 0.0f, inBuffer, 100, 48000, 0.0);

  EXPECT_TRUE(sampler.estaActiva());
  EXPECT_EQ(sampler.obterNota(), 60);
  EXPECT_EQ(sampler.obterEstado(), EstadoEnvelope::ATACANDO);
}

TEST(VozSamplerTest, RenderBoundsSinBucle) {
  VozSampler sampler;
  float inBuffer[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

  // Tempos de envelope a 0 para que termine o son cando acabe a mostra
  sampler.definirADSR(0.0f, 0.0f, 1.0f, 0.0f);
  sampler.activar(60, 1.0f, 0.0f, inBuffer, 10, 48000, 0.0);

  float outBuffer[40] = {0};
  // Solicitar 20 fotogramas (estéreo -> 40 floats)
  // Coa lonxitude de mostra local sendo só de 10 mostras e sen bucle,
  // debería silenciarse a metade e pasar a liberarNota() que como release é 0,
  // debería quedar libre
  sampler.render(outBuffer, 20);

  EXPECT_FALSE(sampler.estaActiva());
}

TEST(VozSamplerTest, BucleActivoConCrossfade) {
  VozSampler sampler;
  std::vector<float> inBuffer(200, 1.0f); // 200 mostras constantes

  sampler.definirPuntosBucle(20, 80); // Lóxica activa o bucle internamente
  sampler.definirCrossfade(0.1f);
  sampler.activar(60, 1.0f, 0.0f, inBuffer.data(), inBuffer.size(), 48000, 0.0);

  float outBuffer[400] = {0};

  // Co bucle activo, reproducir máis mostras que a lonxitude orixinal
  sampler.render(outBuffer, 200);

  // A voz debería seguir activa rodando no bucle internamente
  EXPECT_TRUE(sampler.estaActiva());
}

TEST(VozSamplerTest, SuavizadoPosicionInicialSegura) {
  VozSampler sampler;
  // Buffer con cruces por cero explícitos
  float inBuffer[20] = {-1.0f, -0.5f, 0.2f, 0.5f, 1.0f, 0.3f, -0.1f};

  sampler.activar(60, 1.0f, 0.0f, inBuffer, 20, 48000, 0.0);
  sampler.definirPosicionInicial(
      0.5); // Internamente buscará cruzamento por cero de Neg a Pos

  EXPECT_GE(sampler.obterPosicionRelativa(), 0.0f);
}

TEST(VozSamplerTest, CrossfadeContinuidade) {
  // Xera un sinal sinusoidal longo para probar loops con crossfade.
  // Se o crossfade é correcto, non debería haber saltos grandes
  // entre mostras consecutivas ao cruzar o punto de loop.
  constexpr size_t lonSinal = 20000;
  constexpr float kPi = 3.14159265358979323846f;
  std::vector<float> sinal(lonSinal);
  for (size_t i = 0; i < lonSinal; ++i) {
    // Sinusoide de ~440Hz a 48kHz → período ~109 mostras
    sinal[i] = std::sin(2.0f * kPi * 440.0f * i / 48000.0f);
  }

  VozSampler sampler;
  sampler.definirADSR(0.001f, 0.0f, 1.0f, 0.001f);
  sampler.definirPuntosBucle(1000, 10000);
  sampler.definirCrossfade(0.5f); // 50% de crossfade

  sampler.activar(60, 1.0f, 0.0f, sinal.data(), lonSinal, 48000, 1000.0, true);

  // Renderizar suficientes fotogramas para cruzar o punto de loop varias veces
  // Loop = 9000 mostras, renderizamos 30000 → ~3.3 iteracións
  constexpr int32_t fotogramas = 30000;
  std::vector<float> saida(fotogramas * 2, 0.0f);
  sampler.render(saida.data(), fotogramas);

  // Comprobar continuidade: a diferenza entre mostras consecutivas
  // non debería superar un umbral razoable. Para un sinal sinusoidal de
  // 440Hz a 48kHz, a diferenza máxima natural é ~0.058 (derivada do seno).
  // Un salto > 0.3 indica descontinuidade no crossfade.
  float maxSalto = 0.0f;
  for (int32_t i = 1; i < fotogramas; ++i) {
    float diff = std::fabs(saida[i * 2] - saida[(i - 1) * 2]);
    if (diff > maxSalto)
      maxSalto = diff;
  }

  // Se hai unha descontinuidade, o salto será > 0.3
  EXPECT_LT(maxSalto, 0.3f)
      << "Detectouse descontinuidade no crossfade: salto máximo = " << maxSalto;
}
