package com.samplegal.utils

import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream

/**
 * Xestiona a persistencia do estado da aplicación.
 * Gardan os parámetros en SharedPreferences e a onda gravada/cargada nun ficheiro PCM raw.
 */
object PersistenciaEstado {
    private const val PREFS_NAME = "samplegal_prefs"
    private const val PCM_FILENAME = "ultimo_sample.pcm"

    private var sharedPrefs: SharedPreferences? = null

    private fun getPrefs(context: Context): SharedPreferences {
        if (sharedPrefs == null) {
            sharedPrefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
        }
        return sharedPrefs!!
    }

    /**
     * Garda o buffer PCM nun ficheiro privado de xeito asíncrono.
     */
    suspend fun gardarPCM(context: Context, datos: FloatArray?) = withContext(Dispatchers.IO) {
        if (datos == null || datos.isEmpty()) return@withContext

        try {
            val tempFile = File(context.filesDir, "${PCM_FILENAME}.tmp")
            val finalFile = File(context.filesDir, PCM_FILENAME)
            
            FileOutputStream(tempFile).use { out ->
                out.write(AudioBufferUtils.floatArrayToByteArray(datos))
                out.flush()
                out.fd.sync()
            }
            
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

    /**
     * Recupera o último buffer PCM do disco de xeito asíncrono.
     */
    suspend fun recuperarPCM(context: Context): FloatArray? = withContext(Dispatchers.IO) {
        try {
            val file = File(context.filesDir, PCM_FILENAME)
            if (file.exists() && file.length() > 0) {
                FileInputStream(file).use { input ->
                    val bytes = input.readBytes()
                    return@withContext AudioBufferUtils.byteArrayToFloatArray(bytes)
                }
            }
        } catch (e: Exception) {
            e.printStackTrace()
        }
        return@withContext null
    }

    /**
     * Garda os parámetros da UI e do motor de xeito asíncrono.
     */
    suspend fun gardarParametros(
        context: Context,
        ataque: Float, decay: Float, sustain: Float, release: Float,
        inicioBucle: Float, finBucle: Float, crossfade: Float,
        modoBucle: Int, timestretch: Boolean, suavizadoPitch: Float
    ) = withContext(Dispatchers.IO) {
        getPrefs(context).edit().apply {
            putFloat("adsrAtaque", ataque)
            putFloat("adsrDecay", decay)
            putFloat("adsrSustain", sustain)
            putFloat("adsrRelease", release)
            putFloat("inicioBucle", inicioBucle)
            putFloat("finBucle", finBucle)
            putFloat("crossfade", crossfade)
            putInt("modo_bucle", modoBucle)
            putBoolean("timestretch", timestretch)
            putFloat("suavizadoPitch", suavizadoPitch)
            apply()
        }
    }

    // Funcions de recuperación
    fun recuperarAtaque(context: Context) = getPrefs(context).getFloat("adsrAtaque", 0.005f)
    fun recuperarDecay(context: Context) = getPrefs(context).getFloat("adsrDecay", 0.050f)
    fun recuperarSustain(context: Context) = getPrefs(context).getFloat("adsrSustain", 0.8f)
    fun recuperarRelease(context: Context) = getPrefs(context).getFloat("adsrRelease", 0.015f)
    fun recuperarInicioBucle(context: Context) = getPrefs(context).getFloat("inicioBucle", 0.1f)
    fun recuperarFinBucle(context: Context) = getPrefs(context).getFloat("finBucle", 0.9f)
    fun recuperarCrossfade(context: Context) = getPrefs(context).getFloat("crossfade", 0.0f)
    fun recuperarModoBucle(context: Context) = getPrefs(context).getInt("modo_bucle", 0)
    fun recuperarTimestretch(context: Context) = getPrefs(context).getBoolean("timestretch", false)
    fun recuperarTimeStretch(context: Context) = recuperarTimestretch(context) // Alias para compatibilidade
    fun recuperarSuavizadoPitch(context: Context) = getPrefs(context).getFloat("suavizadoPitch", 0.5f)
}
