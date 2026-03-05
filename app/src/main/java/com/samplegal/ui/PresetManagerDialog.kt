package com.samplegal.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.FileOpen
import androidx.compose.material.icons.filled.Save
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import com.samplegal.ui.tema.*

@Composable
fun PresetManagerDialog(
    presets: List<String>,
    onDismiss: () -> Unit,
    onSave: (String) -> Unit,
    onLoad: (String) -> Unit,
    onDelete: (String) -> Unit,
    onImportFile: () -> Unit
) {
    var nomePreset by remember { mutableStateOf("") }
    var amosarConfirmacionGardar by remember { mutableStateOf(false) }

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = RoundedCornerShape(12.dp),
            color = FondoTarxeta,
            modifier = Modifier
                .fillMaxWidth()
                .padding(16.dp)
                .border(2.dp, BordoSutil, RoundedCornerShape(12.dp))
        ) {
            Column(
                modifier = Modifier.padding(16.dp)
            ) {
                Text(
                    text = "XESTOR DE PRESETS",
                    style = TipografiaApp.displaySmall,
                    color = AcentoPrimario,
                    modifier = Modifier.padding(bottom = 16.dp)
                )

                // Botón para importar ficheiro externo
                OutlinedButton(
                    onClick = { 
                        onImportFile()
                        onDismiss()
                    },
                    modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp),
                    colors = ButtonDefaults.outlinedButtonColors(contentColor = AcentoPrimario),
                    border = BorderStroke(1.dp, AcentoPrimario)
                ) {
                    Icon(Icons.Default.FileOpen, "Importar")
                    Spacer(Modifier.width(8.dp))
                    Text("IMPORTAR FICHEIRO DE AUDIO")
                }

                // Sección para gardar novo preset
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(bottom = 16.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    TextField(
                        value = nomePreset,
                        onValueChange = { nomePreset = it },
                        placeholder = { Text("Nome do preset...", color = TextoSecundario) },
                        modifier = Modifier.weight(1f),
                        colors = TextFieldDefaults.colors(
                            focusedContainerColor = FondoSecundario,
                            unfocusedContainerColor = FondoSecundario,
                            focusedTextColor = TextoPrimario,
                            unfocusedTextColor = TextoPrimario,
                            cursorColor = AcentoPrimario,
                            focusedIndicatorColor = AcentoPrimario
                        ),
                        singleLine = true
                    )
                    Spacer(Modifier.width(8.dp))
                    IconButton(
                        onClick = { 
                            if (nomePreset.isNotBlank()) {
                                onSave(nomePreset)
                                nomePreset = ""
                            }
                        },
                        enabled = nomePreset.isNotBlank(),
                        colors = IconButtonDefaults.iconButtonColors(contentColor = AcentoPrimario)
                    ) {
                        Icon(Icons.Default.Save, "Gardar")
                    }
                }

                HorizontalDivider(color = BordoSutil, thickness = 1.dp, modifier = Modifier.padding(bottom = 16.dp))

                // Lista de presets existentes
                Text(
                    text = "PRESETS GARDADOS",
                    style = TipografiaApp.labelMedium,
                    color = TextoSecundario,
                    modifier = Modifier.padding(bottom = 8.dp)
                )

                LazyColumn(
                    modifier = Modifier.heightIn(max = 300.dp)
                ) {
                    items(presets) { nome ->
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .padding(vertical = 4.dp)
                                .background(FondoSecundario, RoundedCornerShape(4.dp))
                                .clickable { onLoad(nome) }
                                .padding(8.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Text(
                                text = nome,
                                color = TextoPrimario,
                                style = TipografiaApp.bodyLarge,
                                modifier = Modifier.weight(1f)
                            )
                            IconButton(
                                onClick = { onDelete(nome) },
                                modifier = Modifier.size(24.dp)
                            ) {
                                Icon(
                                    Icons.Default.Delete,
                                    contentDescription = "Eliminar",
                                    tint = Alerta,
                                    modifier = Modifier.size(20.dp)
                                )
                            }
                        }
                    }
                    if (presets.isEmpty()) {
                        item {
                            Text(
                                text = "Non hai presets gardados.",
                                color = TextoDesactivado,
                                style = TipografiaApp.bodyMedium,
                                modifier = Modifier.padding(vertical = 8.dp)
                            )
                        }
                    }
                }

                Spacer(Modifier.height(16.dp))

                Button(
                    onClick = onDismiss,
                    modifier = Modifier.align(Alignment.End),
                    colors = ButtonDefaults.buttonColors(containerColor = BordoSutil)
                ) {
                    Text("PECHAR", color = Color.White)
                }
            }
        }
    }
}
