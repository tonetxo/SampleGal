package com.samplegal.utils

import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Utilidades para a conversión de buffers de audio entre formatos.
 * Unifica a lóxica de serialización binaria para persistencia e presets.
 */
object AudioBufferUtils {

    /**
     * Converte un FloatArray (PCM 32-bit float) a un ByteArray (Little Endian).
     */
    fun floatArrayToByteArray(datos: FloatArray): ByteArray {
        val byteBuffer = ByteBuffer.allocate(datos.size * 4)
        byteBuffer.order(ByteOrder.LITTLE_ENDIAN)
        byteBuffer.asFloatBuffer().put(datos)
        return byteBuffer.array()
    }

    /**
     * Converte un ByteArray (PCM 32-bit float Little Endian) de volta a FloatArray.
     */
    fun byteArrayToFloatArray(bytes: ByteArray): FloatArray {
        val byteBuffer = ByteBuffer.wrap(bytes)
        byteBuffer.order(ByteOrder.LITTLE_ENDIAN)
        val floatBuffer = byteBuffer.asFloatBuffer()
        val datos = FloatArray(floatBuffer.remaining())
        floatBuffer.get(datos)
        return datos
    }
    
    /**
     * Converte un FloatArray (-1.0f a 1.0f) a PCM 16-bit (Little Endian)
     * usado para cabeceiras WAV estándar.
     */
    fun floatToPcm16Bytes(datos: FloatArray): ByteArray {
        val bufferBytes = ByteArray(datos.size * 2)
        for (i in datos.indices) {
            val pcm = (datos[i] * 32767f).toInt().coerceIn(-32768, 32767).toShort()
            bufferBytes[i * 2]     = (pcm.toInt() and 0xFF).toByte()
            bufferBytes[i * 2 + 1] = ((pcm.toInt() shr 8) and 0xFF).toByte()
        }
        return bufferBytes
    }
}
