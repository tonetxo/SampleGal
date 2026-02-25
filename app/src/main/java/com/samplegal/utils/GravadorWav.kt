package com.samplegal.utils

import android.content.Context
import android.os.Environment
import android.util.Log
import java.io.File
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.text.SimpleDateFormat
import java.util.*

/**
 * GravadorWav: utilidade para gardar buffers de audio PCM Float32
 * nun ficheiro .wav estándar (RIFF) compatible con calquera reprodutor.
 */
object GravadorWav {
    private const val TAG = "GravadorWav"
    private const val SAMPLE_RATE = 48000
    private const val CHANNELS = 2 // Saída estéreo

    /**
     * Garda un buffer de audio no cartafol de Descargas.
     * @return O ficheiro gardado ou null en caso de erro.
     */
    fun gardarWav(context: Context, datos: FloatArray): File? {
        if (datos.isEmpty()) return null

        val timestamp = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.getDefault()).format(Date())
        val nomeFicheiro = "SampleGal_Debug_$timestamp.wav"
        
        // Usar a carpeta de Descargas pública para que sexa fácil de atopar
        val cartafol = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS)
        val ficheiro = File(cartafol, nomeFicheiro)

        try {
            FileOutputStream(ficheiro).use { out ->
                escribirHeader(out, datos.size)
                
                // Converter Float32 (-1.0 a 1.0) a PCM 16-bit (máis compatible)
                val bufferShort = ShortArray(datos.size)
                for (i in datos.indices) {
                    val sample = (datos[i] * 32767).toInt().coerceIn(-32768, 32767)
                    bufferShort[i] = sample.toShort()
                }

                // Escribir bytes en Little Endian
                val byteBuffer = ByteBuffer.allocate(bufferShort.size * 2)
                byteBuffer.order(ByteOrder.LITTLE_ENDIAN)
                for (s in bufferShort) byteBuffer.putShort(s)
                
                out.write(byteBuffer.array())
            }
            Log.i(TAG, "Ficheiro gardado: ${ficheiro.absolutePath}")
            return ficheiro
        } catch (e: Exception) {
            Log.e(TAG, "Erro ao gardar WAV", e)
            return null
        }
    }

    private fun escribirHeader(out: FileOutputStream, totalSamples: Int) {
        val bytesPerSample = 2
        val subChunk1Size = 16
        val byteRate = SAMPLE_RATE * CHANNELS * bytesPerSample
        val blockAlign = CHANNELS * bytesPerSample
        val dataSize = totalSamples * bytesPerSample
        val chunkSize = 36 + dataSize

        val header = ByteBuffer.allocate(44).apply {
            order(ByteOrder.LITTLE_ENDIAN)
            put("RIFF".toByteArray())
            putInt(chunkSize)
            put("WAVE".toByteArray())
            put("fmt ".toByteArray())
            putInt(subChunk1Size)
            putShort(1.toShort()) // PCM
            putShort(CHANNELS.toShort())
            putInt(SAMPLE_RATE)
            putInt(byteRate)
            putShort(blockAlign.toShort())
            putShort((bytesPerSample * 8).toShort())
            put("data".toByteArray())
            putInt(dataSize)
        }
        out.write(header.array())
    }
}
