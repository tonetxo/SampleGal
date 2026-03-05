package com.samplegal.ui

import android.app.Application
import android.content.Context
import android.net.Uri
import androidx.compose.runtime.*
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.samplegal.MotorAudioNativo
import com.samplegal.ficheiros.DecodificadorAudio
import com.samplegal.ficheiros.PresetData
import com.samplegal.ficheiros.XestorPresets
import com.samplegal.utils.PersistenciaEstado
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

class SamplerViewModel(application: Application) : AndroidViewModel(application) {

    private val contexto = application.applicationContext

    // ── ESTADO DO MOTOR ──
    var motorActivo by mutableStateOf(false)
    var estaReproducindo by mutableStateOf(false)
    var estaGravando by mutableStateOf(false)
    var nivelVU by mutableFloatStateOf(0f)
    var posicionActual by mutableFloatStateOf(-1.0f)
    var estaGravandoSaida by mutableStateOf(false)
    var estaDecodificando by mutableStateOf(false)

    // ── ESTADO DA MOSTRA ──
    var datosMostra by mutableStateOf<FloatArray?>(null)

    // ── PARÁMETROS ADSR ──
    var adsrAtaque by mutableFloatStateOf(PersistenciaEstado.recuperarAtaque(contexto))
    var adsrDecay by mutableFloatStateOf(PersistenciaEstado.recuperarDecay(contexto))
    var adsrSustain by mutableFloatStateOf(PersistenciaEstado.recuperarSustain(contexto))
    var adsrRelease by mutableFloatStateOf(PersistenciaEstado.recuperarRelease(contexto))

    // ── PARÁMETROS BUCLE ──
    var inicioBucle by mutableFloatStateOf(PersistenciaEstado.recuperarInicioBucle(contexto))
    var finBucle by mutableFloatStateOf(PersistenciaEstado.recuperarFinBucle(contexto))
    var crossfade by mutableFloatStateOf(PersistenciaEstado.recuperarCrossfade(contexto))
    var soLoop by mutableStateOf(PersistenciaEstado.recuperarModoBucle(contexto) == 1)

    // ── OUTROS PARÁMETROS ──
    var timestretch by mutableStateOf(PersistenciaEstado.recuperarTimeStretch(contexto))
    var suavizadoPitch by mutableFloatStateOf(PersistenciaEstado.recuperarSuavizadoPitch(contexto))
    var volume by mutableFloatStateOf(0.8f)
    var intensidade by mutableFloatStateOf(1.0f)

    // ── EFECTOS ──
    var efectosMezcla by mutableFloatStateOf(0.2f)
    var reverbActiva by mutableStateOf(false)
    var delayActivo by mutableStateOf(false)
    var delayLoopSync by mutableStateOf(true)

    // ── PRESETS ──
    var listaPresets by mutableStateOf(emptyList<String>())
    var amosarPresetDialog by mutableStateOf(false)

    init {
        inicializarMotor()
        cargarUltimaMostra()
        cargarListaPresets()
    }

    private fun inicializarMotor() {
        if (!MotorAudioNativo.estaInicializado()) {
            MotorAudioNativo.inicializar()
        }
    }

    private fun cargarUltimaMostra() {
        viewModelScope.launch {
            val mostra = PersistenciaEstado.recuperarPCM(contexto)
            if (mostra != null) {
                MotorAudioNativo.cargarMostraPCM(mostra)
                datosMostra = mostra
            }
        }
    }

    fun cargarListaPresets() {
        viewModelScope.launch {
            listaPresets = XestorPresets.listarPresets(contexto)
        }
    }

    // ── ACCIÓNS ──

    fun toggleMotor() {
        motorActivo = !motorActivo
        if (motorActivo) {
            aplicarParametrosAoMotor()
            iniciarPolling()
        }
    }

    fun reproducir() {
        if (!motorActivo) motorActivo = true
        estaReproducindo = true
        MotorAudioNativo.reproducirNota(60, false)
    }

    fun deterReproducion() {
        estaReproducindo = false
        MotorAudioNativo.deterNota(60)
        MotorAudioNativo.resetearMotor()
    }

    fun toggleGravacionMic() {
        estaGravando = !estaGravando
        if (estaGravando) {
            MotorAudioNativo.iniciarGravacion()
        } else {
            MotorAudioNativo.deterGravacion()
            // Tras deter, a mostra cárgase automaticamente no motor C++
            // pero temos que actualizala aquí para a UI
            viewModelScope.launch {
                delay(200) // Agardar a que remate a transferencia C++
                val novosDatos = MotorAudioNativo.obterDatosMostra()
                if (novosDatos != null) {
                    datosMostra = novosDatos
                    PersistenciaEstado.gardarPCM(contexto, novosDatos)
                }
            }
        }
    }

    fun toggleGravacionSaida() {
        if (estaGravandoSaida) {
            MotorAudioNativo.deterGravacionSaida()
            estaGravandoSaida = false
            // Opcional: compartir ou gardar automaticamente
        } else {
            MotorAudioNativo.iniciarGravacionSaida()
            estaGravandoSaida = true
        }
    }

    fun cargarFicheiro(uri: Uri) {
        viewModelScope.launch {
            estaDecodificando = true
            val datosPcm = withContext(Dispatchers.IO) {
                com.samplegal.ficheiros.DecodificadorAudio.decodificar(contexto, uri)
            }
            if (datosPcm != null) {
                MotorAudioNativo.cargarMostraPCM(datosPcm)
                datosMostra = datosPcm
                PersistenciaEstado.gardarPCM(contexto, datosPcm)
            }
            estaDecodificando = false
        }
    }

    fun eliminarPreset(nome: String) {
        viewModelScope.launch {
            if (XestorPresets.eliminarPreset(contexto, nome)) {
                cargarListaPresets()
            }
        }
    }

    fun recortarMostra() {
        if (datosMostra == null) return
        MotorAudioNativo.recortarMostra()
        // Actualizar datosMostra desde o motor
        val novosDatos = MotorAudioNativo.obterDatosMostra()
        if (novosDatos != null) {
            datosMostra = novosDatos
            viewModelScope.launch {
                PersistenciaEstado.gardarPCM(contexto, novosDatos)
            }
            inicioBucle = 0f
            finBucle = 1f
        }
    }

    fun gardarPreset(nome: String) {
        val pcm = datosMostra ?: return
        val preset = PresetData(
            nome = nome,
            adsrAtaque = adsrAtaque,
            adsrDecay = adsrDecay,
            adsrSustain = adsrSustain,
            adsrRelease = adsrRelease,
            inicioBucle = inicioBucle,
            finBucle = finBucle,
            crossfade = crossfade,
            modoBucle = if (soLoop) 1 else 0,
            timestretch = timestretch,
            suavizadoPitch = suavizadoPitch,
            efectosMezcla = efectosMezcla,
            reverbActiva = reverbActiva,
            delayActivo = delayActivo,
            delayLoopSync = delayLoopSync,
            pcmFile = "$nome.pcm"
        )
        viewModelScope.launch {
            if (XestorPresets.gardarPreset(contexto, preset, pcm)) {
                cargarListaPresets()
            }
        }
    }

    fun cargarPreset(nome: String) {
        viewModelScope.launch {
            val result = XestorPresets.cargarPreset(contexto, nome)
            if (result != null) {
                val (p, pcm) = result
                actualizarDesdePreset(p, pcm)
            }
        }
    }

    private fun actualizarDesdePreset(p: PresetData, pcm: FloatArray) {
        adsrAtaque = p.adsrAtaque
        adsrDecay = p.adsrDecay
        adsrSustain = p.adsrSustain
        adsrRelease = p.adsrRelease
        inicioBucle = p.inicioBucle
        finBucle = p.finBucle
        crossfade = p.crossfade
        soLoop = p.modoBucle == 1
        timestretch = p.timestretch
        suavizadoPitch = p.suavizadoPitch
        efectosMezcla = p.efectosMezcla
        reverbActiva = p.reverbActiva
        delayActivo = p.delayActivo
        delayLoopSync = p.delayLoopSync
        
        datosMostra = pcm
        MotorAudioNativo.cargarMostraPCM(pcm)
        aplicarParametrosAoMotor()
        
        viewModelScope.launch {
            PersistenciaEstado.gardarPCM(contexto, pcm)
            gardarParametrosPersistentes()
        }
    }

    // ── LÓXICA INTERNA ──

    fun aplicarParametrosAoMotor() {
        if (!motorActivo) return
        MotorAudioNativo.definirPuntosBucle(inicioBucle, finBucle)
        MotorAudioNativo.definirCrossfade(crossfade)
        MotorAudioNativo.definirModoBucle(if (soLoop) 1 else 0)
        MotorAudioNativo.activarTimeStretch(timestretch)
        MotorAudioNativo.definirADSR(adsrAtaque, adsrDecay, adsrSustain, adsrRelease)
        MotorAudioNativo.definirSuavizadoPitch(suavizadoPitch)
        MotorAudioNativo.definirEfectosMezcla(efectosMezcla)
        MotorAudioNativo.activarReverb(reverbActiva)
        MotorAudioNativo.activarDelay(delayActivo)
        MotorAudioNativo.activarDelayLoopSync(delayLoopSync)
        MotorAudioNativo.definirVolume(volume)
    }

    private fun iniciarPolling() {
        viewModelScope.launch {
            while (motorActivo) {
                val pos = MotorAudioNativo.obterPosicionReproducion()
                nivelVU = MotorAudioNativo.nivelVU()
                posicionActual = pos
                estaGravandoSaida = MotorAudioNativo.estaGravandoSaida()
                
                if (pos < 0f && estaReproducindo) {
                    estaReproducindo = false
                }
                delay(50L)
            }
            nivelVU = 0f
            posicionActual = -1.0f
            estaReproducindo = false
            estaGravandoSaida = false
        }
    }

    fun gardarParametrosPersistentes() {
        viewModelScope.launch {
            PersistenciaEstado.gardarParametros(
                contexto, adsrAtaque, adsrDecay, adsrSustain, adsrRelease,
                inicioBucle, finBucle, crossfade, if (soLoop) 1 else 0, timestretch,
                suavizadoPitch
            )
        }
    }
}
