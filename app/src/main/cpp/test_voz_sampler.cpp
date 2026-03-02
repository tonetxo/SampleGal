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
