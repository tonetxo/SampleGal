package com.samplegal.ui.tema

import androidx.compose.material3.Typography
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import com.samplegal.R

// ── Familia de fontes ─────────────────────────────────────────────────────────

/** Fonte vintage galega para o título principal */
val GaliciaFont = FontFamily(
    Font(R.font.galiciadiario1922_regular, FontWeight.Normal)
)

/** Fonte monoespaciada para controis e datos técnicos */
val MonoFont = FontFamily(
    Font(R.font.galiciadiario1922_regular, FontWeight.Normal),
    Font(R.font.galiciadiario1922_regular, FontWeight.Bold)
)

// ── Tipografías da aplicación ─────────────────────────────────────────────────

val TipografiaApp = Typography(
    // Título principal "SampleGal"
    displayLarge = TextStyle(
        fontFamily    = GaliciaFont,
        fontWeight    = FontWeight.Normal,
        fontSize      = 42.sp,
        lineHeight    = 48.sp,
        color         = TextoPrimario
    ),
    // Cabeceiras de sección
    headlineMedium = TextStyle(
        fontFamily    = MonoFont,
        fontWeight    = FontWeight.Bold,
        fontSize      = 16.sp,
        letterSpacing = 2.sp,
        color         = AcentoPrimario
    ),
    // Etiquetas de controis
    labelLarge = TextStyle(
        fontFamily    = MonoFont,
        fontWeight    = FontWeight.Normal,
        fontSize      = 11.sp,
        letterSpacing = 1.5.sp,
        color         = TextoSecundario
    ),
    labelMedium = TextStyle(
        fontFamily    = MonoFont,
        fontWeight    = FontWeight.Normal,
        fontSize      = 9.sp,
        letterSpacing = 1.sp,
        color         = TextoSecundario
    ),
    // Valores numéricos
    bodyMedium = TextStyle(
        fontFamily    = MonoFont,
        fontWeight    = FontWeight.Normal,
        fontSize      = 13.sp,
        color         = TextoPrimario
    ),
    bodySmall = TextStyle(
        fontFamily    = MonoFont,
        fontWeight    = FontWeight.Normal,
        fontSize      = 11.sp,
        color         = TextoSecundario
    )
)
