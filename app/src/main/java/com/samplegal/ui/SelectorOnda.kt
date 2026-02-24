package com.samplegal.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.samplegal.R
import com.samplegal.ui.tema.*

/** Tipos de forma de onda dispoñibles */
enum class TipoOnda(val indice: Int, val etiquetaRes: Int, val simbolo: String) {
    SERRA     (0, R.string.onda_serra,     "⋀"),
    CADRADA   (1, R.string.onda_cadrada,   "⊓"),
    TRIANGULO (2, R.string.onda_triangulo, "△"),
    SENO      (3, R.string.onda_seno,      "∿"),
    MOSTRA    (4, R.string.onda_mostra,    "📁")
}

/**
 * SelectorOnda: fila de 5 botóns para elixir a forma de onda activa.
 */
@Composable
fun SelectorOnda(
    ondaActiva: TipoOnda,
    onSeleccionar: (TipoOnda) -> Unit,
    modifier: Modifier = Modifier
) {
    Row(
        modifier            = modifier
            .fillMaxWidth()
            .background(FondoSecundario, RoundedCornerShape(6.dp))
            .border(1.dp, BordoSutil, RoundedCornerShape(6.dp))
            .padding(4.dp),
        horizontalArrangement = Arrangement.SpaceEvenly,
        verticalAlignment     = Alignment.CenterVertically
    ) {
        TipoOnda.values().forEach { onda ->
            BotонOnda(
                onda     = onda,
                activa   = onda == ondaActiva,
                onClick  = { onSeleccionar(onda) },
                modifier = Modifier.weight(1f)
            )
        }
    }
}

@Composable
private fun BotонOnda(
    onda:     TipoOnda,
    activa:   Boolean,
    onClick:  () -> Unit,
    modifier: Modifier = Modifier
) {
    val fondoCor = if (activa) FondoTarxeta else FondoSecundario
    val bordoCor = if (activa) AcentoPrimario else BordoSutil
    val textoCor = if (activa) AcentoPrimario else TextoSecundario

    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = modifier
            .padding(2.dp)
            .clip(RoundedCornerShape(4.dp))
            .background(fondoCor)
            .border(1.dp, bordoCor, RoundedCornerShape(4.dp))
            .clickable(onClick = onClick)
            .padding(vertical = 8.dp, horizontal = 4.dp)
    ) {
        Text(
            text      = onda.simbolo,
            color     = textoCor,
            style     = TipografiaApp.headlineMedium,
            textAlign = TextAlign.Center
        )
        Text(
            text      = stringResource(onda.etiquetaRes).uppercase(),
            color     = textoCor,
            style     = TipografiaApp.labelMedium,
            textAlign = TextAlign.Center
        )
    }
}
