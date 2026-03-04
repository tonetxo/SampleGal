package com.samplegal.ficheiros

import android.content.ContentResolver
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.MediaStore
import android.webkit.MimeTypeMap
import androidx.activity.result.contract.ActivityResultContracts

/**
 * XestorFicheiros: simplifica o acceso a ficheiros de audio mediante
 * o Storage Access Framework (SAF).
 *
 * Funcionalidades:
 *  - Abrir ficheiros WAV / OGG / MP3 do almacenamento do usuario
 *  - Gardar a mostra gravada como ficheiro WAV
 */
object XestorFicheiros {

    /** Tipos MIME aceptados para importación */
    val TIPOS_MIME_AUDIO = arrayOf(
        "audio/wav",
        "audio/x-wav",
        "audio/ogg",
        "audio/mpeg",
        "audio/*"
    )

    /**
     * Garda os datos PCM float32 como ficheiro WAV no directorio de Música.
     *
     * @param contexto      Contexto da aplicación
     * @param datos         Buffer PCM float32 mono
     * @param frecuencia    Frecuencia de mostra en Hz (normalmente 48000)
     * @param nomeFicheiro  Nome base sen extensión (ex: "mostra_gravada")
     * @return              Uri do ficheiro gardado, ou null se fallou
     */
    fun gardarMostraWav(
        contexto:      Context,
        datos:         FloatArray,
        frecuencia:    Int    = 48000,
        canles:        Int    = 1,
        nomeFicheiro:  String = "samplegal_mostra"
    ): Uri? {
        val resolver = contexto.contentResolver

        val valores = ContentValues().apply {
            put(MediaStore.Audio.Media.DISPLAY_NAME, "$nomeFicheiro.wav")
            put(MediaStore.Audio.Media.MIME_TYPE, "audio/wav")
            put(MediaStore.Audio.Media.RELATIVE_PATH, "Music/SampleGal")
            put(MediaStore.Audio.Media.IS_PENDING, 1)
        }

        val uri = resolver.insert(
            MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, valores
        ) ?: return null

        try {
            resolver.openOutputStream(uri)?.use { fluxo ->
                escribirCabeceirasWav(fluxo, datos.size, frecuencia, canles)
                val bufferBytes = ByteArray(datos.size * 2)
                datos.forEachIndexed { i, mostra ->
                    val pcm = (mostra * 32767f).toInt().coerceIn(-32768, 32767).toShort()
                    bufferBytes[i * 2]     = (pcm.toInt() and 0xFF).toByte()
                    bufferBytes[i * 2 + 1] = ((pcm.toInt() shr 8) and 0xFF).toByte()
                }
                fluxo.write(bufferBytes)
            }

            // Marcar como completado
            valores.clear()
            valores.put(MediaStore.Audio.Media.IS_PENDING, 0)
            resolver.update(uri, valores, null, null)

            return uri
        } catch (e: Exception) {
            resolver.delete(uri, null, null)
            return null
        }
    }

    /**
     * Escribe as cabeceiras dun ficheiro WAV PCM 16-bit.
     */
    private fun escribirCabeceirasWav(
        saida:        java.io.OutputStream,
        numMostras:   Int,
        frecuencia:   Int,
        canles:       Int
    ) {
        val numBytes    = numMostras * 2   // PCM 16-bit = 2 bytes por mostra
        val bytesSegundo = frecuencia * canles * 2  // canles × frecuencia × 2 bytes

        fun int4(v: Int)   = byteArrayOf(
            (v and 0xFF).toByte(), ((v shr 8) and 0xFF).toByte(),
            ((v shr 16) and 0xFF).toByte(), ((v shr 24) and 0xFF).toByte()
        )
        fun int2(v: Int)   = byteArrayOf((v and 0xFF).toByte(), ((v shr 8) and 0xFF).toByte())
        fun ascii(s: String) = s.toByteArray(Charsets.US_ASCII)

        saida.write(ascii("RIFF"))
        saida.write(int4(36 + numBytes))
        saida.write(ascii("WAVE"))
        saida.write(ascii("fmt "))
        saida.write(int4(16))          // tamaño do chunk fmt
        saida.write(int2(1))           // PCM = 1
        saida.write(int2(canles))
        saida.write(int4(frecuencia))
        saida.write(int4(bytesSegundo))
        saida.write(int2(canles * 2))  // bloque aliñado (canles × 16 bit / 8)
        saida.write(int2(16))          // bits por mostra
        saida.write(ascii("data"))
        saida.write(int4(numBytes))
    }

    /**
     * Abre o menú de compartir de Android para un Uri dado.
     */
    fun compartirAudio(contexto: Context, uri: Uri, titulo: String = "Compartir audio") {
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = "audio/wav"
            putExtra(Intent.EXTRA_STREAM, uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        contexto.startActivity(Intent.createChooser(intent, titulo))
    }
}
