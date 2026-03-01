package com.samplegal.utils

import android.content.Context
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Xestiona a persistencia do estado da aplicación.
 * Gardan os parámetros en SharedPreferences e a onda gravada/cargada nun ficheiro PCM raw.
 */
object PersistenciaEstado {
    private const val PREFS_NAME = "samplegal_prefs"
    private const val PCM_FILENAME = "ultimo_sample.pcm"

    /** Gardar a mostra actual en background para que sobreviva a peches da app */
    fun gardarPCM(context: Context, datos: FloatArray?) {
        if (datos == null || datos.isEmpty()) return
        CoroutineScope(Dispatchers.IO).launch {
            try {
                val tempFile = File(context.filesDir, "$PCM_FILENAME.tmp")
                val finalFile = File(context.filesDir, PCM_FILENAME)
                
                val out = FileOutputStream(tempFile)
                val byteBuffer = ByteBuffer.allocate(datos.size * 4)
                byteBuffer.order(ByteOrder.LITTLE_ENDIAN)
                byteBuffer.asFloatBuffer().put(datos)
                out.write(byteBuffer.array())
                out.flush()
                out.fd.sync() // Ensure write to disk
                out.close()
                
                if (finalFile.exists()) {
                    finalFile.delete()
                }
                tempFile.renameTo(finalFile)
            } catch (e: Exception) {
                e.printStackTrace()
                val tempFile = File(context.filesDir, "$PCM_FILENAME.tmp")
                if (tempFile.exists()) tempFile.delete()
            }
        }
    }

    /** Recuperar a última mostra gardada (se existe) */
    suspend fun recuperarPCM(context: Context): FloatArray? = withContext(Dispatchers.IO) {
        try {
            val file = File(context.filesDir, PCM_FILENAME)
            if (file.exists() && file.length() > 0) {
                val input = FileInputStream(file)
                val bytes = input.readBytes()
                input.close()
                val byteBuffer = ByteBuffer.wrap(bytes)
                byteBuffer.order(ByteOrder.LITTLE_ENDIAN)
                val floatBuffer = byteBuffer.asFloatBuffer()
                val datos = FloatArray(floatBuffer.remaining())
                floatBuffer.get(datos)
                return@withContext datos
            }
        } catch (e: Exception) {
            e.printStackTrace()
        }
        return@withContext null
    }

    /** Gardar os parámetros da UI e do motor */
    fun gardarParametros(
        context: Context,
        ataque: Float, decay: Float, sustain: Float, release: Float,
        inicioBucle: Float, finBucle: Float, crossfade: Float,
        modoBucle: Int, timestretch: Boolean, suavizadoPitch: Float
    ) {
        val prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
        prefs.edit().apply {
            putFloat("adsrAtaque", ataque)
            putFloat("adsrDecay", decay)
            putFloat("adsrSustain", sustain)
            putFloat("adsrRelease", release)
            putFloat("inicioBucle", inicioBucle)
            putFloat("finBucle", finBucle)
            putFloat("crossfade", crossfade)
            putInt("modoBucle", modoBucle)
            putBoolean("timestretch", timestretch)
            putFloat("suavizadoPitch", suavizadoPitch)
            apply()
        }
    }

    fun recuperarAtaque(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("adsrAtaque", 0.005f)
    fun recuperarDecay(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("adsrDecay", 0.050f)
    fun recuperarSustain(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("adsrSustain", 0.8f)
    fun recuperarRelease(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("adsrRelease", 0.015f)
    fun recuperarInicioBucle(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("inicioBucle", 0.1f)
    fun recuperarFinBucle(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("finBucle", 0.9f)
    fun recuperarCrossfade(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("crossfade", 0.0f)
    fun recuperarModoBucle(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getInt("modoBucle", 0)
    fun recuperarTimestretch(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getBoolean("timestretch", false)
    fun recuperarSuavizadoPitch(context: Context) = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getFloat("suavizadoPitch", 0.5f)
}
