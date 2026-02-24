# Regras ProGuard para SampleGal
# As clases JNI non deben ser ofuscadas
-keep class com.samplegal.MotorAudioNativo { *; }

# Manter as anotacións de Compose
-keepattributes *Annotation*
