package com.samplegal.ui

import android.content.res.Configuration
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Sync
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import com.samplegal.MotorAudioNativo
import com.samplegal.ficheiros.XestorFicheiros
import com.samplegal.ui.tema.*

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
    modifier: Modifier = Modifier,
    viewModel: SamplerViewModel = viewModel()
) {
    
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
    val hasFileLoaded = viewModel.datosMostra != null

    // ── Gardar parámetros ao cambiar ──
    LaunchedEffect(
        viewModel.adsrAtaque, viewModel.adsrDecay, viewModel.adsrSustain, viewModel.adsrRelease,
        viewModel.inicioBucle, viewModel.finBucle, viewModel.crossfade, viewModel.soLoop,
        viewModel.timestretch, viewModel.suavizadoPitch,
        viewModel.efectosMezcla, viewModel.reverbActiva, viewModel.delayActivo, viewModel.delayLoopSync
    ) {
        viewModel.aplicarParametrosAoMotor()
        viewModel.gardarParametrosPersistentes()
    }



    // Lanzador para abrir ficheiros de audio e decodificalos a PCM
    val abrirFicheiro = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri ->
        uri?.let { viewModel.cargarFicheiro(it) }
    }

    val scrollState = rememberScrollState()

    if (viewModel.amosarPresetDialog) {
        PresetManagerDialog(
            presets = viewModel.listaPresets,
            onDismiss = { viewModel.amosarPresetDialog = false },
            onSave = { nome -> viewModel.gardarPreset(nome) },
            onLoad = { nome ->
                viewModel.cargarPreset(nome)
                viewModel.amosarPresetDialog = false
            },
            onDelete = { nome -> viewModel.eliminarPreset(nome) },
            onImportFile = { abrirFicheiro.launch(arrayOf("audio/*")) }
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
            motorActivo = viewModel.motorActivo,
            nivelVU = { viewModel.nivelVU },
            estaGravando = viewModel.estaGravando,
            onToggleMotor = { viewModel.toggleMotor() },
            onCortar = { viewModel.recortarMostra() },
            onToggleGravacion = { viewModel.toggleGravacionMic() },
            onToggleGravacionSaida = { viewModel.toggleGravacionSaida() },
            estaGravandoSaida = viewModel.estaGravandoSaida,
            onAbrirFicheiro = { viewModel.amosarPresetDialog = true },
            onReproducir = {
                if (viewModel.estaReproducindo) viewModel.deterReproducion()
                else viewModel.reproducir()
            },
            estaReproducindo = viewModel.estaReproducindo,
            estaDecodificando = viewModel.estaDecodificando,
            hasFileLoaded = hasFileLoaded
        )

        // ── 3. Visor de onda ──────────────────────────────────────────────────
        VisorOnda(
            datosMostra    = viewModel.datosMostra,
            inicioBucle    = viewModel.inicioBucle,
            finBucle       = viewModel.finBucle,
            posicionActual = { viewModel.posicionActual },
            onInicioBucle  = { viewModel.inicioBucle = it },
            onFinBucle     = { viewModel.finBucle = it },
            modifier       = Modifier
                .fillMaxWidth()
                .height(200.dp) // Altura fixa para evitar que colapse no scroll
                .padding(horizontal = 12.dp, vertical = 4.dp)
        )

        // ── 3b. Editor ADSR gráfico ──────────────────────────────────────────
        EditorADSR(
            ataque  = viewModel.adsrAtaque,
            decay   = viewModel.adsrDecay,
            sustain = viewModel.adsrSustain,
            release = viewModel.adsrRelease,
            onCambio = { a, d, s, r ->
                viewModel.adsrAtaque  = a
                viewModel.adsrDecay   = d
                viewModel.adsrSustain = s
                viewModel.adsrRelease = r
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
                    text  = "MEZCLA EFECTOS  ${(viewModel.efectosMezcla * 100).toInt()}%",
                    color = AcentoPrimario,
                    style = TipografiaApp.labelMedium
                )
                Slider(
                    value         = viewModel.efectosMezcla,
                    onValueChange = { viewModel.efectosMezcla = it },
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
                    color = if (viewModel.reverbActiva) AcentoPrimario else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = viewModel.reverbActiva,
                    onCheckedChange = { viewModel.reverbActiva = it },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor    = AcentoPrimario,
                        checkedTrackColor    = AcentoPrimario.copy(alpha = 0.5f)
                    )
                )
            }

            Spacer(modifier = Modifier.width(12.dp))

            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(
                    text  = if (viewModel.delayLoopSync) "DELAY L" else "DELAY",
                    color = if (viewModel.delayActivo) AcentoPrimario else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = viewModel.delayActivo,
                    onCheckedChange = { viewModel.delayActivo = it },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor    = AcentoPrimario,
                        checkedTrackColor    = AcentoPrimario.copy(alpha = 0.5f)
                    )
                )
            }
            
            if (viewModel.delayActivo) {
                Spacer(modifier = Modifier.width(8.dp))
                IconButton(onClick = { viewModel.delayLoopSync = !viewModel.delayLoopSync }) {
                    Icon(
                        imageVector = Icons.Default.Sync,
                        contentDescription = "Loop Sync",
                        tint = if (viewModel.delayLoopSync) AcentoPrimario else TextoSecundario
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
                    text  = "CROSSFADE  ${(viewModel.crossfade * 100).toInt()}%",
                    color = AcentoPrimario,
                    style = TipografiaApp.labelMedium
                )
                Slider(
                    value         = viewModel.crossfade,
                    onValueChange = { viewModel.crossfade = it },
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
                    text  = if (viewModel.soLoop) "LOOP" else "ALL",
                    color = if (viewModel.soLoop) AcentoBrillante else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = viewModel.soLoop,
                    onCheckedChange = { viewModel.soLoop = it },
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
                    color = if (viewModel.timestretch) AcentoPrimario else TextoSecundario,
                    style = TipografiaApp.labelMedium
                )
                Switch(
                    checked         = viewModel.timestretch,
                    onCheckedChange = { viewModel.timestretch = it },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor    = AcentoPrimario,
                        checkedTrackColor    = AcentoPrimario.copy(alpha = 0.4f),
                        uncheckedThumbColor  = TextoSecundario,
                        uncheckedTrackColor  = BordoSutil
                    )
                )
            }
 // Peche do Column (Timestretch)
        } // Peche do Row (Controis de bucle)
    } // Peche do Column scrollable

        // ── 5. Teclado musical (Fixo abaixo) ──────────────────────────────────
        TecladoMusical(
            onNotaActivada    = { nota ->
                if (viewModel.motorActivo) MotorAudioNativo.reproducirNota(nota)
            },
            onNotaDesactivada = { nota ->
                if (viewModel.motorActivo) MotorAudioNativo.deterNota(nota)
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

