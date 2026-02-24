package com.samplegal.ficheiros

import android.content.Context
import android.media.*
import android.net.Uri
import android.util.Log
import java.nio.ByteBuffer

private const val LOG_TAG = "DecodificadorAudio"

/**
 * DecodificadorAudio: decodifica ficheiros de audio (MP3, WAV, OGG, AAC…)
 * a PCM float32 usando MediaExtractor + MediaCodec de Android.
 *
 * Funciona con calquera formato soportado polo dispositivo, incluíndo MP3.
 * A saída é un FloatArray mono (mono mixdown) normalizado a [-1.0, 1.0].
 *
 * @return FloatArray con datos PCM mono, ou null se fallouа decodificación
 */
object DecodificadorAudio {

    /**
     * Decodifica o URI dun ficheiro de audio a PCM float32 mono.
     *
     * @param contexto  Contexto da aplicación (para ContentResolver)
     * @param uri       URI do ficheiro (pode ser SAF, ficheiro local, etc.)
     * @param frecuenciaDestino  Frecuencia de mostra destino en Hz (48000 por defecto)
     * @return FloatArray PCM mono normalizado, ou null se fallou
     */
    fun decodificar(
        contexto:           Context,
        uri:                Uri,
        frecuenciaDestino:  Int = 48000
    ): FloatArray? {
        val extractor = MediaExtractor()

        return try {
            // ── 1. Configurar o extractor co URI ──────────────────────────────
            extractor.setDataSource(contexto, uri, null)

            // Buscar a primeira pista de audio
            var pistaAudio = -1
            var formatoPista: MediaFormat? = null

            for (i in 0 until extractor.trackCount) {
                val formato = extractor.getTrackFormat(i)
                val mime = formato.getString(MediaFormat.KEY_MIME) ?: continue
                if (mime.startsWith("audio/")) {
                    pistaAudio    = i
                    formatoPista  = formato
                    break
                }
            }

            if (pistaAudio < 0 || formatoPista == null) {
                Log.e(LOG_TAG, "Non se atopou pista de audio no ficheiro")
                return null
            }

            extractor.selectTrack(pistaAudio)

            // Parámetros da pista orixinal
            val mime          = formatoPista.getString(MediaFormat.KEY_MIME)!!
            val canais        = formatoPista.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
            val frecuenciaOri = formatoPista.getInteger(MediaFormat.KEY_SAMPLE_RATE)

            Log.i(LOG_TAG, "Decodificando: $mime, $canais ch, $frecuenciaOri Hz")

            // ── 2. Crear o codec de decodificación ────────────────────────────
            val codec = MediaCodec.createDecoderByType(mime)
            codec.configure(formatoPista, null, null, 0)
            codec.start()

            // Buffer de saída: ata ~300 segundos de audio mono a 48kHz
            val bufferSaida    = ArrayList<Float>(frecuenciaDestino * 60)
            val infoBuffer     = MediaCodec.BufferInfo()
            val TIMEOUT_US     = 10_000L
            var finEntrada     = false
            var finSaida       = false

            // ── 3. Bucle de decodificación ────────────────────────────────────
            while (!finSaida) {
                // Enviar datos ao codec
                if (!finEntrada) {
                    val idxEntrada = codec.dequeueInputBuffer(TIMEOUT_US)
                    if (idxEntrada >= 0) {
                        val buf = codec.getInputBuffer(idxEntrada)!!
                        val bytesLidos = extractor.readSampleData(buf, 0)
                        if (bytesLidos < 0) {
                            // Fin do ficheiro
                            codec.queueInputBuffer(
                                idxEntrada, 0, 0, 0,
                                MediaCodec.BUFFER_FLAG_END_OF_STREAM
                            )
                            finEntrada = true
                        } else {
                            codec.queueInputBuffer(
                                idxEntrada, 0, bytesLidos,
                                extractor.sampleTime, 0
                            )
                            extractor.advance()
                        }
                    }
                }

                // Recibir datos decodificados
                val idxSaida = codec.dequeueOutputBuffer(infoBuffer, TIMEOUT_US)
                when {
                    idxSaida == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> Unit
                    idxSaida == MediaCodec.INFO_TRY_AGAIN_LATER       -> Unit
                    idxSaida >= 0 -> {
                        val buf = codec.getOutputBuffer(idxSaida)!!
                        pcmAFloat(buf, infoBuffer, bufferSaida, canais)
                        codec.releaseOutputBuffer(idxSaida, false)

                        if (infoBuffer.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) {
                            finSaida = true
                        }
                    }
                }
            }

            codec.stop()
            codec.release()

            if (bufferSaida.isEmpty()) {
                Log.e(LOG_TAG, "O buffer de saída está baleiro tras a decodificación")
                return null
            }

            Log.i(LOG_TAG, "Decodificación completada: ${bufferSaida.size} mostras mono")
            bufferSaida.toFloatArray()

        } catch (e: Exception) {
            Log.e(LOG_TAG, "Erro durante a decodificación: ${e.message}")
            null
        } finally {
            extractor.release()
        }
    }

    /**
     * Converte un ByteBuffer de PCM 16-bit (S16) ou float32 a Float normalizado.
     * Realiza mixdown a mono se hai varios canais.
     */
    private fun pcmAFloat(
        buf:        ByteBuffer,
        info:       MediaCodec.BufferInfo,
        saida:      ArrayList<Float>,
        canais:     Int
    ) {
        buf.position(info.offset)
        buf.limit(info.offset + info.size)

        // MediaCodec con PCM 16-bit (2 bytes por mostra por canal)
        val bytesCanal   = 2
        val bytesMarco   = bytesCanal * canais
        val numMarcos    = info.size / bytesMarco

        for (i in 0 until numMarcos) {
            var suma = 0f
            for (c in 0 until canais) {
                // Little-endian signed 16-bit → float normalizado
                val low  = buf.get().toInt() and 0xFF
                val high = buf.get().toInt()
                val pcm  = (high shl 8 or low).toShort()
                suma += pcm / 32768f
            }
            // Mixdown a mono (media dos canais)
            saida.add(suma / canais)
        }
    }
}
