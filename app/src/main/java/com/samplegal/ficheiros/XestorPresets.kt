package com.samplegal.ficheiros

import android.content.Context
import com.google.gson.Gson
import com.samplegal.utils.AudioBufferUtils
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream

/**
 * Estrutura de datos dun Preset.
 */
data class PresetData(
    val nome: String,
    val adsrAtaque: Float,
    val adsrDecay: Float,
    val adsrSustain: Float,
    val adsrRelease: Float,
    val inicioBucle: Float,
    val finBucle: Float,
    val crossfade: Float,
    val modoBucle: Int,
    val timestretch: Boolean,
    val suavizadoPitch: Float,
    val efectosMezcla: Float,
    val reverbActiva: Boolean,
    val delayActivo: Boolean,
    val delayLoopSync: Boolean,
    val pcmFile: String // Nome do ficheiro .pcm asociado
)

/**
 * Xestiona a gardado e carga de presets (nomeados) no cartafol privado da app.
 */
object XestorPresets {
    private const val PRESETS_DIR = "presets"
    private val gson = Gson()

    private fun obterDir(context: Context): File {
        val dir = File(context.filesDir, PRESETS_DIR)
        if (!dir.exists()) dir.mkdirs()
        return dir
    }

    /** Garda un preset completo (parámetros + audio) */
    fun gardarPreset(context: Context, preset: PresetData, pcm: FloatArray): Boolean {
        return try {
            val dir = obterDir(context)
            val presetDir = File(dir, preset.nome)
            if (!presetDir.exists()) presetDir.mkdirs()

            // 1. Gardar metadatos JSON
            val jsonFile = File(presetDir, "metadata.json")
            jsonFile.writeText(gson.toJson(preset))

            // 2. Gardar audio PCM
            val pcmFile = File(presetDir, preset.pcmFile)
            FileOutputStream(pcmFile).use { out ->
                out.write(AudioBufferUtils.floatArrayToByteArray(pcm))
            }

            true
        } catch (e: Exception) {
            e.printStackTrace()
            false
        }
    }

    /** Lista os nomes dos presets dispoñibles */
    fun listarPresets(context: Context): List<String> {
        val dir = obterDir(context)
        return dir.listFiles()?.filter { it.isDirectory }?.map { it.name } ?: emptyList()
    }

    /** Carga os parámetros e o audio dun preset */
    fun cargarPreset(context: Context, nome: String): Pair<PresetData, FloatArray>? {
        return try {
            val dir = obterDir(context)
            val presetDir = File(dir, nome)
            if (!presetDir.exists()) return null

            // 1. Cargar metadatos
            val jsonFile = File(presetDir, "metadata.json")
            val preset = gson.fromJson(jsonFile.readText(), PresetData::class.java)

            // 2. Cargar audio
            val pcmFile = File(presetDir, preset.pcmFile)
            val bytes = FileInputStream(pcmFile).use { input ->
                input.readBytes()
            }
            
            val pcm = AudioBufferUtils.byteArrayToFloatArray(bytes)
            Pair(preset, pcm)
        } catch (e: Exception) {
            e.printStackTrace()
            null
        }
    }

    /** Elimina un preset */
    fun eliminarPreset(context: Context, nome: String): Boolean {
        val dir = obterDir(context)
        val presetDir = File(dir, nome)
        return presetDir.deleteRecursively()
    }
}
