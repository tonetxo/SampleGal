package com.samplegal.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.IconButton
import androidx.compose.material3.Icon
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Sync
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalConfiguration
import android.content.res.Configuration
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.samplegal.MotorAudioNativo
import com.samplegal.ui.tema.*
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * PantallaSampler: layout vertical principal da aplicación.
 *
 * Estrutura (de arriba a abaixo):
 *  1. Título «SampleGal»
 *  2. Barra superior — power, VU meter, iconas de acción
 *  3. Visor de onda central — forma de onda, marcadores de bucle, zoom/pan
 *  4. Controis de bucle — crossfade slider + timestretch toggle
 *  5. Teclado musical — piano multitouch
 */
@Composable
fun PantallaSampler(
    modifier: Modifier = Modifier
) {
    val contexto = LocalContext.current
    val coroutineScope = rememberCoroutineScope()
    
    val configuracion = LocalConfiguration.current
    val esLandscape = configuracion.orientation == Configuration.ORIENTATION_LANDSCAPE

    // ── Teclas do piano dinámicas ──
    var notaBaseMidi by remember { mutableIntStateOf(if (esLandscape) 48 else 60) }
    val rangoMidi = remember(notaBaseMidi, esLandscape) { 
        val numTeclas = if (esLandscape) 24 else 12
        notaBaseMidi..(notaBaseMidi + numTeclas)
    }
    val teclasPiano = remember(rangoMidi) { PianoModel.xerarTeclas(rangoMidi.first, rangoMidi.last) }

    // ── Estado da UI ──────────────────────────────────────────────────────────
    var motorActivo    by remember { mutableStateOf(false) }
    var estaGravando   by remember { mutableStateOf(false) }
    val nivelVU        = remember { androidx.compose.runtime.mutableFloatStateOf(0f) }
    var datosMostra    by remember { mutableStateOf<FloatArray?>(null) }
    var inicioBucle    by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarInicioBucle(contexto)) }
    var finBucle       by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarFinBucle(contexto)) }
    val posicionActual = remember { androidx.compose.runtime.mutableFloatStateOf(-1.0f) }
    var crossfade      by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarCrossfade(contexto)) }
    var soLoop         by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarModoBucle(contexto) == 1) }
    var timestretch    by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarTimestretch(contexto)) }
    var estaGravandoSaida by remember { mutableStateOf(false) }
    var estaReproducindo by remember { mutableStateOf(false) }
    var estaDecodificando by remember { mutableStateOf(false) }
    var adsrAtaque    by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarAtaque(contexto)) }
    var adsrDecay     by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarDecay(contexto)) }
    var adsrSustain   by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarSustain(contexto)) }
    var adsrRelease   by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarRelease(contexto)) }
    var suavizadoPitch by remember { mutableStateOf(com.samplegal.utils.PersistenciaEstado.recuperarSuavizadoPitch(contexto)) }
    
    // ── Estado de Efectos ──
    var efectosMezcla by remember { mutableFloatStateOf(0.2f) }
    var reverbActiva by remember { mutableStateOf(false) }
    var delayActivo by remember { mutableStateOf(false) }
    var delayLoopSync by remember { mutableStateOf(true) }

    // ── Diagnóstico RT ──
    var dbgAvail by remember { mutableIntStateOf(0) }
    var dbgPos by remember { mutableFloatStateOf(0f) }

    val hasFileLoaded = datosMostra != null

    // ── Recuperación de estado ao iniciar/volver (Fix desaparición onda) ──
    // NOTA: O motor iníciase pero o botón de power permanece en OFF ata que
    // o usuario o active manualmente.
    LaunchedEffect(Unit) {
        val inicializadoActual = MotorAudioNativo.estaInicializado()
        if (inicializadoActual) {
            // Motor xa estaba inicializado, só recuperar a mostra se existe
            val mostraExistente = MotorAudioNativo.obterDatosMostra()
            if (mostraExistente != null && mostraExistente.isNotEmpty()) {
                datosMostra = mostraExistente
            } else {
                val mostraGarda = com.samplegal.utils.PersistenciaEstado.recuperarPCM(contexto)
                if (mostraGarda != null) {
                    MotorAudioNativo.cargarMostraPCM(mostraGarda)
                    datosMostra = mostraGarda
                }
            }
        } else {
            // Motor non inicializado, recuperar mostra gardada se existe
            val mostraGarda = com.samplegal.utils.PersistenciaEstado.recuperarPCM(contexto)
            if (mostraGarda != null) {
                MotorAudioNativo.inicializar()
                // Non activar o motor automaticamente
                MotorAudioNativo.cargarMostraPCM(mostraGarda)
                datosMostra = mostraGarda
            }
        }
    }

    // ── Gardar parámetros ao cambiar ──
    LaunchedEffect(adsrAtaque, adsrDecay, adsrSustain, adsrRelease, inicioBucle, finBucle, crossfade, soLoop, timestretch, suavizadoPitch) {
        com.samplegal.utils.PersistenciaEstado.gardarParametros(
            contexto, adsrAtaque, adsrDecay, adsrSustain, adsrRelease,
            inicioBucle, finBucle, crossfade, if (soLoop) 1 else 0, timestretch,
            suavizadoPitch
        )
    }

    // Actualizar VU meter e posición cada ~50ms mentres o motor está activo
    LaunchedEffect(motorActivo) {
        if (motorActivo) {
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
        }
        
        while (motorActivo) {
            val pos = MotorAudioNativo.obterPosicionReproducion()
            nivelVU.floatValue        = MotorAudioNativo.nivelVU()
            posicionActual.floatValue = pos
            estaGravandoSaida         = MotorAudioNativo.estaGravandoSaida()
            
            // Se a posición é -1.0, non hai voces activas -> parar icono play
            if (pos < 0f && estaReproducindo) {
                estaReproducindo = false
            }
            
            if (timestretch) {
                val dbg = MotorAudioNativo.obterDiagnosticoVoz()
                if (dbg != null && dbg.size == 2) {
                    dbgAvail = dbg[0].toInt()
                    dbgPos = dbg[1]
                }
            }
            
            delay(50L)
        }
        nivelVU.floatValue        = 0f
        posicionActual.floatValue = -1.0f
        dbgAvail = 0
        dbgPos = 0f
        estaReproducindo = false
        estaGravandoSaida = false
    }



    // Lanzador para abrir ficheiros de audio e decodificalos a PCM
    val abrirFicheiro = androidx.activity.compose.rememberLauncherForActivityResult(
        androidx.activity.result.contract.ActivityResultContracts.OpenDocument()
    ) { uri ->
        uri?.let { unUri ->
            coroutineScope.launch {
                estaDecodificando = true
                val datosPcm = withContext(Dispatchers.IO) {
                    com.samplegal.ficheiros.DecodificadorAudio.decodificar(contexto, unUri)
                }
                if (datosPcm != null) {
                    MotorAudioNativo.cargarMostraPCM(datosPcm)
                    datosMostra = datosPcm
                    com.samplegal.utils.PersistenciaEstado.gardarPCM(contexto, datosPcm)
                }
                estaDecodificando = false
            }
        }
    }

    val scrollState = rememberScrollState()

    // ── ESTADO PRESETS ──────────────────────────────────────────────────
    var amosarPresetDialog by remember { mutableStateOf(false) }
    var listaPresets by remember { mutableStateOf(emptyList<String>()) }
    
    // Cargar lista inicial de presets
    LaunchedEffect(Unit) {
        listaPresets = com.samplegal.ficheiros.XestorPresets.listarPresets(contexto)
    }

    if (amosarPresetDialog) {
        PresetManagerDialog(
            presets = listaPresets,
            onDismiss = { amosarPresetDialog = false },
            onSave = { nome ->
                val pcm = datosMostra
                if (pcm != null) {
                    val preset = com.samplegal.ficheiros.PresetData(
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
                    if (com.samplegal.ficheiros.XestorPresets.gardarPreset(contexto, preset, pcm)) {
                        listaPresets = com.samplegal.ficheiros.XestorPresets.listarPresets(contexto)
                    }
                }
            },
            onLoad = { nome ->
                val result = com.samplegal.ficheiros.XestorPresets.cargarPreset(contexto, nome)
                if (result != null) {
                    val (p, pcm) = result
                    // Actualizar motor e UI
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
                    // Forzar actualización inmediata no motor
                    MotorAudioNativo.definirADSR(p.adsrAtaque, p.adsrDecay, p.adsrSustain, p.adsrRelease)
                    MotorAudioNativo.definirPuntosBucle(p.inicioBucle, p.finBucle)
                    MotorAudioNativo.definirCrossfade(p.crossfade)
                    MotorAudioNativo.activarTimeStretch(p.timestretch)
                    MotorAudioNativo.activarReverb(p.reverbActiva)
                    MotorAudioNativo.activarDelay(p.delayActivo)
                    MotorAudioNativo.activarDelayLoopSync(p.delayLoopSync)
                    MotorAudioNativo.definirEfectosMezcla(p.efectosMezcla)
                    
                    amosarPresetDialog = false
                }
            },
            onDelete = { nome ->
                if (com.samplegal.ficheiros.XestorPresets.eliminarPreset(contexto, nome)) {
                    listaPresets = com.samplegal.ficheiros.XestorPresets.listarPresets(contexto)
                }
            },
            onImportFile = {
                abrirFicheiro.launch(arrayOf("audio/*"))
            }
        )
    }

    Column(
        modifier = modifier
            .fillMaxSize()
            .background(FondoPrincipal)
            .systemBarsPadding()
    ) {
        // Envolvementos de scroll para a parte superior
        Column(
            modifier = Modifier
                .weight(1f)
                .verticalScroll(scrollState)
        ) {
        // ── 1. Título ─────────────────────────────────────────────────────────
        Text(
            text      = "SampleGal",
            style     = TipografiaApp.displayLarge,
            color     = AcentoPrimario,
            textAlign = TextAlign.Center,
            modifier  = Modifier
                .fillMaxWidth()
                .padding(vertical = 8.dp)
        )

        // ── 2. Barra superior ─────────────────────────────────────────────────
        BarraSuperior(
            motorActivo       = motorActivo,
            nivelVU           = { nivelVU.floatValue },    
            estaGravando      = estaGravando,
            onToggleMotor     = {
                if (motorActivo) {
                    MotorAudioNativo.liberar()
                    motorActivo = false
                } else {
                    MotorAudioNativo.inicializar()
                    motorActivo = true
                }
            },
            onCortar          = {
                MotorAudioNativo.recortarMostra()
                // Actualizar UI cos novos datos (esperamos un pouco a que o motor faga o swap)
                coroutineScope.launch {
                    delay(100L)
                    val novaMostra = MotorAudioNativo.obterDatosMostra()
                    if (novaMostra != null) {
                        datosMostra = novaMostra
                        inicioBucle = 0.0f
                        finBucle    = 1.0f
                        // Persistir a mostra recortada
                        com.samplegal.utils.PersistenciaEstado.gardarPCM(contexto, novaMostra)
                    }
                }
            },
            onToggleGravacion = {
                coroutineScope.launch {
                    if (estaGravando) {
                        MotorAudioNativo.deterGravacion()
                        estaGravando = false
                        
                        // Sincronización robusta: agardamos a que o motor procese a mostra (timeout 2s)
                        var intentos = 0
                        while (MotorAudioNativo.estaMostraPendente() && intentos < 40) {
                            delay(50L)
                            intentos++
                        }
                        
                        val novaMostra = MotorAudioNativo.obterDatosMostra()
                        if (novaMostra != null && novaMostra.isNotEmpty()) {
                            datosMostra = novaMostra
                            com.samplegal.utils.PersistenciaEstado.gardarPCM(contexto, novaMostra)
                        }
                    } else {
                        // Se o motor non está listo REALMENTE, inicializalo
                        if (!MotorAudioNativo.estaInicializado()) {
                            MotorAudioNativo.inicializar()
                            motorActivo = true
                            delay(400L) // Máis marxe para drivers lentos
                        }
                        MotorAudioNativo.iniciarGravacion()
                        estaGravando = true
                    }
                }
            },
            estaGravandoSaida = estaGravandoSaida,
            onToggleGravacionSaida = {
                if (estaGravandoSaida) {
                    MotorAudioNativo.deterGravacionSaida()
                    estaGravandoSaida = false
                    val datos = MotorAudioNativo.obterDatosGravacionSaida()
                    if (datos != null) {
                        // Gardar e compartir (Estéreo)
                        val uri = com.samplegal.ficheiros.XestorFicheiros.gardarMostraWav(
                            contexto, datos, canles = 2, nomeFicheiro = "SampleGal_Render"
                        )
                        if (uri != null) {
                            com.samplegal.ficheiros.XestorFicheiros.compartirAudio(contexto, uri)
                        }
                    }
                } else {
                    if (!motorActivo) {
                        MotorAudioNativo.inicializar()
                        motorActivo = true
                    }
                    MotorAudioNativo.iniciarGravacionSaida()
                    estaGravandoSaida = true
                }
            },
            onAbrirFicheiro   = {
                amosarPresetDialog = true
            },
            estaReproducindo = estaReproducindo,
            onReproducir      = {
                if (motorActivo) {
                    if (estaReproducindo) {
                        MotorAudioNativo.deterNota(60)
                        estaReproducindo = false
                    } else {
                        // Play actuará como reprodutor: de principio a fin SEN bucle
                        MotorAudioNativo.reproducirNota(60, conBucle = false)
                        estaReproducindo = true
                    }
                }
            },
            estaDecodificando = estaDecodificando,
            hasFileLoaded     = hasFileLoaded
        )

        // ── 3. Visor de onda ──────────────────────────────────────────────────
        VisorOnda(
            datosMostra    = datosMostra,
            inicioBucle    = inicioBucle,
            finBucle       = finBucle,
            posicionActual = { posicionActual.floatValue },
            onInicioBucle  = { 
                inicioBucle = it
                MotorAudioNativo.definirPuntosBucle(it, finBucle)
            },
            onFinBucle     = { 
                finBucle = it
                MotorAudioNativo.definirPuntosBucle(inicioBucle, it)
            },
            modifier       = Modifier
                .fillMaxWidth()
                .height(200.dp) // Altura fixa para evitar que colapse no scroll
                .padding(horizontal = 12.dp, vertical = 4.dp)
        )

        // ── 3b. Editor ADSR gráfico ──────────────────────────────────────────
        EditorADSR(
            ataque  = adsrAtaque,
            decay   = adsrDecay,
            sustain = adsrSustain,
            release = adsrRelease,
            onCambio = { a, d, s, r ->
                adsrAtaque  = a
                adsrDecay   = d
                adsrSustain = s
                adsrRelease = r
                MotorAudioNativo.definirADSR(a, d, s, r)
            },
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 12.dp, vertical = 4.dp)
        )

        // ── 3c. Efectos (Reverb e Delay) ───────────────────────────────
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 12.dp, vertical = 4.dp)
                .background(FondoSecundario, RoundedCornerShape(6.dp))
                .border(1.dp, BordoSutil, RoundedCornerShape(6.dp))
                .padding(horizontal = 12.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            // ── Efectos Mix slider ──
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text  = "MEZCLA EFECTOS  ${(efectosMezcla * 100).toInt()}%",
                    color = AcentoPrimario,
                    style = TipografiaApp.labelMedium
                )
                Slider(
                    value         = efectosMezcla,
                    onValueChange = {
                        efectosMezcla = it
                        MotorAudioNativo.definirEfectosMezcla(it)
                    },
                    valueRange = 0f..1f,
                    colors     = SliderDefaults.colors(
                        thumbColor            = AcentoPrimario,
                        activeTrackColor      = AcentoPrimario,
                        inactiveTrackColor    = BordoSutil
                    ),
                    modifier = Modifier.fillMaxWidth()
                )
            }

            Spacer(modifier = Modifier.width(12.dp))

            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(
                    text  = "REVERB",
                    color = if (reverbActiva) AcentoPrimario else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = reverbActiva,
                    onCheckedChange = {
                        reverbActiva = it
                        MotorAudioNativo.activarReverb(it)
                    },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor    = AcentoPrimario,
                        checkedTrackColor    = AcentoPrimario.copy(alpha = 0.5f)
                    )
                )
            }

            Spacer(modifier = Modifier.width(12.dp))

            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(
                    text  = if (delayLoopSync) "DELAY L" else "DELAY",
                    color = if (delayActivo) AcentoPrimario else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = delayActivo,
                    onCheckedChange = {
                        delayActivo = it
                        MotorAudioNativo.activarDelay(it)
                    },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor    = AcentoPrimario,
                        checkedTrackColor    = AcentoPrimario.copy(alpha = 0.5f)
                    )
                )
            }
            
            if (delayActivo) {
                Spacer(modifier = Modifier.width(8.dp))
                IconButton(onClick = { 
                    delayLoopSync = !delayLoopSync
                    MotorAudioNativo.activarDelayLoopSync(delayLoopSync)
                }) {
                    Icon(
                        imageVector = Icons.Default.Sync,
                        contentDescription = "Loop Sync",
                        tint = if (delayLoopSync) AcentoPrimario else TextoSecundario
                    )
                }
            }
        }

        // ── 4. Controis de bucle ──────────────────────────────────────────────
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 12.dp, vertical = 4.dp)
                .background(FondoSecundario, RoundedCornerShape(6.dp))
                .border(1.dp, BordoSutil, RoundedCornerShape(6.dp))
                .padding(horizontal = 12.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            // ── Crossfade slider ──
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text  = "CROSSFADE  ${(crossfade * 100).toInt()}%",
                    color = AcentoPrimario,
                    style = TipografiaApp.labelMedium
                )
                Slider(
                    value         = crossfade,
                    onValueChange = {
                        crossfade = it
                        MotorAudioNativo.definirCrossfade(it)
                    },
                    valueRange = 0f..1f,
                    colors     = SliderDefaults.colors(
                        thumbColor            = AcentoPrimario,
                        activeTrackColor      = AcentoPrimario,
                        inactiveTrackColor    = BordoSutil
                    ),
                    modifier = Modifier.fillMaxWidth()
                )
            }

            Spacer(modifier = Modifier.width(12.dp))

            // ── Loop mode toggle ──
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(
                    text  = if (soLoop) "LOOP" else "ALL",
                    color = if (soLoop) AcentoBrillante else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = soLoop,
                    onCheckedChange = {
                        soLoop = it
                        MotorAudioNativo.definirModoBucle(if (it) 1 else 0)
                    },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor    = AcentoBrillante,
                        checkedTrackColor    = AcentoBrillante.copy(alpha = 0.4f),
                        uncheckedThumbColor  = TextoSecundario,
                        uncheckedTrackColor  = BordoSutil
                    )
                )
            }

            Spacer(modifier = Modifier.width(12.dp))

            // ── Timestretch toggle ──
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(
                    text  = "STRETCH",
                    color = if (timestretch) AcentoPrimario else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = timestretch,
                    onCheckedChange = {
                        timestretch = it
                        MotorAudioNativo.activarTimeStretch(it)
                    },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor    = AcentoPrimario,
                        checkedTrackColor    = AcentoPrimario.copy(alpha = 0.4f),
                        uncheckedThumbColor  = TextoSecundario,
                        uncheckedTrackColor  = BordoSutil
                    )
                )
            } // Peche do Column (Timestretch)
        } // Peche do Row (Controis de bucle)
    } // Peche do Column scrollable

        // ── 5. Teclado musical (Fixo abaixo) ──────────────────────────────────
        TecladoMusical(
            onNotaActivada    = { nota ->
                if (motorActivo) MotorAudioNativo.reproducirNota(nota)
            },
            onNotaDesactivada = { nota ->
                if (motorActivo) MotorAudioNativo.deterNota(nota)
            },
            onDesprazar = { delta ->
                val novaBase = (notaBaseMidi + delta).coerceIn(0, 100)
                notaBaseMidi = novaBase
            },
            teclas = teclasPiano,
            modifier = Modifier.fillMaxWidth()
        )
    } // Peche do Column principal
} // Peche da función PantallaSampler

