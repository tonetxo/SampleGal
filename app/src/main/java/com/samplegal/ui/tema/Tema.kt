package com.samplegal.ui.tema

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable

// ── Esquema de cores Material3 (modo escuro vintage) ─────────────────────────

private val EsquemaCoresVintage = darkColorScheme(
    primary          = AcentoPrimario,
    onPrimary        = FondoSecundario,
    primaryContainer = FondoTarxeta,
    secondary        = AcentoSecundario,
    onSecondary      = FondoPrincipal,
    background       = FondoPrincipal,
    onBackground     = TextoPrimario,
    surface          = FondoTarxeta,
    onSurface        = TextoPrimario,
    surfaceVariant   = FondoSecundario,
    onSurfaceVariant = TextoSecundario,
    outline          = BordoActivo,
    error            = Alerta,
    onError          = FondoPrincipal
)

/**
 * Tema principal de SampleGal.
 * Aplica a paleta vintage e as tipografías retro a todos os compoñentes Compose.
 */
@Composable
fun TemaVintage(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = EsquemaCoresVintage,
        typography  = TipografiaApp,
        content     = content
    )
}
