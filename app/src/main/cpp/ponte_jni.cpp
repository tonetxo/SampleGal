#include "motor_audio.h"
#include <android/log.h>
#include <jni.h>
#include <memory>

#define LOG_TAG "PonteJNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// Instancia global do motor de audio (singleton con propiedade clara)
static std::unique_ptr<samplegal::MotorAudio> gMotor;

extern "C" {

// ── Ciclo de vida
// ─────────────────────────────────────────────────────────────

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_inicializar(
    JNIEnv * /*env*/, jobject /*obj*/) {
  if (!gMotor) {
    gMotor = std::make_unique<samplegal::MotorAudio>();
  }
  if (!gMotor->inicializar()) {
    LOGE("Fallou a inicialización do MotorAudio");
  }
}

JNIEXPORT void JNICALL
Java_com_samplegal_MotorAudioNativo_liberar(JNIEnv * /*env*/, jobject /*obj*/) {
  if (gMotor) {
    gMotor->liberar();
    // Non destruímos gMotor para manter o estado (mostras e parámetros)
    // ao ir ao segundo plano. Sólo paramos o stream en gMotor->liberar().
  }
}

JNIEXPORT jboolean JNICALL Java_com_samplegal_MotorAudioNativo_estaInicializado(
    JNIEnv * /*env*/, jobject /*obj*/) {
  if (!gMotor)
    return JNI_FALSE;
  return gMotor->estaInicializado() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_samplegal_MotorAudioNativo_estaMostraPendente(JNIEnv * /*env*/,
                                                       jobject /*obj*/) {
  if (!gMotor)
    return JNI_FALSE;
  return gMotor->estaMostraPendente() ? JNI_TRUE : JNI_FALSE;
}

// ── Reprodución
// ───────────────────────────────────────────────────────────────

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_reproducirNota(
    JNIEnv * /*env*/, jobject /*obj*/, jint nota, jboolean conBucle) {
  if (gMotor)
    gMotor->notaActivada(static_cast<int>(nota), conBucle == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_deterNota(
    JNIEnv * /*env*/, jobject /*obj*/, jint nota) {
  if (gMotor)
    gMotor->notaDesactivada(static_cast<int>(nota));
}

// ── Gravación
// ─────────────────────────────────────────────────────────────────

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_iniciarGravacion(
    JNIEnv * /*env*/, jobject /*obj*/) {
  if (gMotor)
    gMotor->iniciarGravacion();
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_deterGravacion(
    JNIEnv * /*env*/, jobject /*obj*/) {
  if (gMotor)
    gMotor->deterGravacion();
}

// ── Gravación de Saída (Debug)
// ────────────────────────────────────────────────

JNIEXPORT void JNICALL
Java_com_samplegal_MotorAudioNativo_iniciarGravacionSaida(JNIEnv * /*env*/,
                                                          jobject /*obj*/) {
  if (gMotor)
    gMotor->iniciarGravacionSaida();
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_deterGravacionSaida(
    JNIEnv * /*env*/, jobject /*obj*/) {
  if (gMotor)
    gMotor->deterGravacionSaida();
}

JNIEXPORT jboolean JNICALL
Java_com_samplegal_MotorAudioNativo_estaGravandoSaida(JNIEnv * /*env*/,
                                                      jobject /*obj*/) {
  if (!gMotor)
    return JNI_FALSE;
  return gMotor->estaGravandoSaida() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloatArray JNICALL
Java_com_samplegal_MotorAudioNativo_obterDatosGravacionSaida(JNIEnv *env,
                                                             jobject /*obj*/) {
  if (!gMotor)
    return nullptr;
  const float *datos = nullptr;
  size_t lonxitude = 0;
  gMotor->obterDatosGravacionSaida(&datos, &lonxitude);
  if (!datos || lonxitude == 0)
    return nullptr;
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(lonxitude));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(lonxitude), datos);
  return array;
}

// ── Parámetros
// ────────────────────────────────────────────────────────────────

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirVolume(
    JNIEnv * /*env*/, jobject /*obj*/, jfloat volume) {
  if (gMotor)
    gMotor->definirVolume(volume);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirTon(
    JNIEnv * /*env*/, jobject /*obj*/, jfloat semitonos) {
  if (gMotor)
    gMotor->definirTon(semitonos);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirIntensidade(
    JNIEnv * /*env*/, jobject /*obj*/, jfloat intensidade) {
  if (gMotor)
    gMotor->definirIntensidade(intensidade);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirPuntosBucle(
    JNIEnv * /*env*/, jobject /*obj*/, jfloat inicio, jfloat fin) {
  if (gMotor)
    gMotor->definirPuntosBucle(inicio, fin);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirCrossfade(
    JNIEnv * /*env*/, jobject /*obj*/, jfloat valor) {
  if (gMotor)
    gMotor->definirCrossfade(valor);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirModoBucle(
    JNIEnv * /*env*/, jobject /*obj*/, jint modo) {
  if (gMotor)
    gMotor->definirModoBucle(modo);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_activarTimeStretch(
    JNIEnv * /*env*/, jobject /*obj*/, jboolean activo) {
  if (gMotor)
    gMotor->activarTimeStretch(activo == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirADSR(
    JNIEnv * /*env*/, jobject /*obj*/, jfloat ataque, jfloat decay,
    jfloat sustain, jfloat release) {
  if (gMotor)
    gMotor->definirADSR(ataque, decay, sustain, release);
}

JNIEXPORT void JNICALL
Java_com_samplegal_MotorAudioNativo_definirSuavizadoPitch(JNIEnv * /*env*/,
                                                          jobject /*obj*/,
                                                          jfloat rate) {
  if (gMotor)
    gMotor->definirSuavizadoPitch(rate);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_resetearMotor(
    JNIEnv * /*env*/, jobject /*obj*/) {
  if (gMotor)
    gMotor->resetearMotor();
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_recortarMostra(
    JNIEnv * /*env*/, jobject /*obj*/) {
  if (gMotor)
    gMotor->recortarMostra();
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_definirEfectosMezcla(
    JNIEnv * /*env*/, jobject /*obj*/, jfloat valor) {
  if (gMotor)
    gMotor->definirEfectosMezcla(valor);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_activarReverb(
    JNIEnv * /*env*/, jobject /*obj*/, jboolean activo) {
  if (gMotor)
    gMotor->activarReverb(activo == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_activarDelay(
    JNIEnv * /*env*/, jobject /*obj*/, jboolean activo) {
  if (gMotor)
    gMotor->activarDelay(activo == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_samplegal_MotorAudioNativo_activarDelayLoopSync(
    JNIEnv * /*env*/, jobject /*obj*/, jboolean activo) {
  if (gMotor)
    gMotor->activarDelayLoopSync(activo == JNI_TRUE);
}

// ── Ficheiros ─────────────────────────────────────────────────────────────

JNIEXPORT jboolean JNICALL Java_com_samplegal_MotorAudioNativo_cargarMostra(
    JNIEnv *env, jobject /*obj*/, jstring ruta) {
  if (!gMotor)
    return JNI_FALSE;
  const char *rutaC = env->GetStringUTFChars(ruta, nullptr);
  bool ok = gMotor->cargarMostra(rutaC);
  env->ReleaseStringUTFChars(ruta, rutaC);
  return ok ? JNI_TRUE : JNI_FALSE;
}

// Recibe datos PCM float32 mono xa decodificados desde Kotlin (MediaCodec)
// Permite soportar MP3, OGG, AAC e calquera formato compatible con Android
JNIEXPORT jboolean JNICALL Java_com_samplegal_MotorAudioNativo_cargarMostraPCM(
    JNIEnv *env, jobject /*obj*/, jfloatArray datos) {
  if (!gMotor || !datos)
    return JNI_FALSE;
  jsize lonxitude = env->GetArrayLength(datos);
  if (lonxitude <= 0)
    return JNI_FALSE;
  // Obter punteiro directo ao array Java (evita copias innecesarias)
  jfloat *ptr = env->GetFloatArrayElements(datos, nullptr);
  bool ok = gMotor->cargarMostraPCM(ptr, static_cast<size_t>(lonxitude));
  env->ReleaseFloatArrayElements(datos, ptr,
                                 JNI_ABORT); // JNI_ABORT: non copiar de volta
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloatArray JNICALL
Java_com_samplegal_MotorAudioNativo_obterDatosMostra(JNIEnv *env,
                                                     jobject /*obj*/) {
  if (!gMotor)
    return nullptr;
  const float *datos = nullptr;
  size_t lonxitude = 0;
  gMotor->obterDatosMostra(&datos, &lonxitude);
  if (!datos || lonxitude == 0)
    return nullptr;
  jfloatArray array = env->NewFloatArray(static_cast<jsize>(lonxitude));
  env->SetFloatArrayRegion(array, 0, static_cast<jsize>(lonxitude), datos);
  return array;
}

JNIEXPORT jfloat JNICALL
Java_com_samplegal_MotorAudioNativo_nivelVU(JNIEnv * /*env*/, jobject /*obj*/) {
  if (!gMotor)
    return 0.0f;
  return gMotor->nivelVU();
}

JNIEXPORT jfloat JNICALL
Java_com_samplegal_MotorAudioNativo_obterPosicionReproducion(JNIEnv * /*env*/,
                                                             jobject /*obj*/) {
  if (!gMotor)
    return -1.0f;
  return gMotor->obterPosicionReproducion();
}

JNIEXPORT jfloatArray JNICALL
Java_com_samplegal_MotorAudioNativo_obterDiagnosticoVoz(JNIEnv *env, jobject) {
  if (!gMotor)
    return nullptr;

  int avail = 0;
  float pos = 0.0f;
  gMotor->obterDiagnostico(avail, pos);

  jfloatArray array = env->NewFloatArray(2);
  if (!array)
    return nullptr;

  jfloat out[2];
  out[0] = static_cast<jfloat>(avail);
  out[1] = pos;

  env->SetFloatArrayRegion(array, 0, 2, out);
  return array;
}

} // extern "C"
