# Domótica BT — App Android para el sistema domótico (Arduino Mega 2560 + HC-05)

App para el celular que controla la maqueta por Bluetooth: luces, sensores, accesos con clave,
riego, horario de la luz exterior y antincendios. Funciona con Android 5.0 o superior.

```
DomoticaBT/
├── app/                      Código de la app (Java, sin librerías externas)
├── firmware/domotica_bt/     Firmware del Arduino con el protocolo Bluetooth ampliado
├── .github/workflows/        Compilación automática del APK en GitHub
└── README.md
```

## 1. Cargar el firmware nuevo en el Arduino

El firmware original solo entendía los comandos de luces (`L1ON`, `L1OFF`…). La app también usa
`STATUS`, riego, antincendios, horarios y apertura con clave, así que **hay que cargar
`firmware/domotica_bt/domotica_bt.ino`** (Arduino IDE → placa *Arduino Mega 2560* → Subir).

Cambios respecto del código original:

- `procesarBT()` reescrita con el protocolo de la tabla de abajo; responde `OK:` o `ERR:` a cada comando.
- Abrir puerta y portón por Bluetooth **exige la clave**, con el mismo contador de 3 intentos y bloqueo
  de 1 minuto que el teclado.
- El portón se detiene 300 ms antes de invertir el giro (antes pasaba de abrir a cerrar de golpe).
  También se corrigió en el acceso por teclado.

## 2. Generar el APK

### Opción A — Android Studio (en la PC)

1. Instalar [Android Studio](https://developer.android.com/studio).
2. *File → Open* y elegir la carpeta `DomoticaBT`. Esperar a que termine la sincronización de Gradle
   (la primera vez descarga varias cosas; hace falta internet).
3. *Build → Build App Bundle(s) / APK(s) → Build APK(s)*.
4. Al terminar, *locate* abre la carpeta con `app-debug.apk`
   (`app/build/outputs/apk/debug/app-debug.apk`).

También se puede conectar el celular por USB con la depuración USB activada y apretar ▶ *Run*.

### Opción B — GitHub (sin instalar nada)

1. Crear un repositorio en GitHub y subir el contenido de la carpeta `DomoticaBT`.
2. Ir a la pestaña *Actions*: el flujo **Compilar APK** se ejecuta solo (o con *Run workflow*).
3. Cuando termine (unos 3–5 minutos), entrar a la ejecución y descargar el artefacto
   **DomoticaBT-apk**. Adentro está `app-debug.apk`.

## 3. Instalar y usar

1. Pasar `app-debug.apk` al celular y abrirlo. Android pedirá permitir
   *instalar apps de origen desconocido* para el navegador o el administrador de archivos.
2. **Emparejar el HC-05** desde *Ajustes → Bluetooth* (PIN `1234` o `0000`). La app solo muestra
   dispositivos ya emparejados.
3. Abrir *Domótica BT*, aceptar el permiso de *dispositivos cercanos*, elegir el HC-05 y tocar **Conectar**.
4. Con la conexión activa, la app pide el estado cada 4 segundos y actualiza sensores, luces y switches.

## 4. Protocolo Bluetooth

Texto, 9600 baudios, cada comando termina en salto de línea (`\n`).

| Comando | Acción | Respuesta |
|---|---|---|
| `STATUS` | Pide el estado completo | `ST;T=24.5;H=48;CO2=612;R=1;RA=0;I=1;F=0;L=0000010;B=100,100,100,100,100,100,100;EXT=18-6;RG=06:00-06:10` |
| `L1ON` … `L7ON` | Enciende la luz 1 a 7 | `OK:L1 ON` |
| `L1OFF` … `L7OFF` | Apaga la luz | `OK:L1 OFF` |
| `L1+` / `L1-` | Sube / baja el brillo 5 % (solo luces PWM) | `OK:L1 ON` |
| `RIEGOON` / `RIEGOOFF` | Habilita / deshabilita el riego | `OK:RIEGO ON` |
| `INCON` / `INCOFF` | Habilita / deshabilita el antincendios | `OK:INCENDIO ON` |
| `SET_EXT=18,6` | Horario de la luz exterior (horas 0–23) | `OK:EXTERIOR` |
| `SET_RIEGO=06:00,06:10` | Horario de riego | `OK:RIEGO HORARIO` |
| `PUERTA=1234` | Abre la puerta de la sala con su clave | `OK:PUERTA ABIERTA` |
| `PORTON=4321` | Abre y cierra el portón con su clave | `OK:PORTON ABRIENDO` |

Luces: 1 Habitación · 2 Sala · 3 Cocina · 4 Cochera · 5 Baño · 6 Sala de control · 7 Exterior.

Campos de `ST`: `T` temperatura, `H` humedad, `CO2` ppm estimadas, `R` riego habilitado,
`RA` relé de riego activo, `I` antincendios habilitado, `F` relé antincendios activo,
`L` estado de las 7 luces, `B` brillo en %, `EXT` horario exterior, `RG` horario de riego.

El Arduino también envía por su cuenta `SALA: Intento fallido N`, `ALERTA: Sala bloqueada`, etc.;
la app los muestra en la consola y como aviso emergente.

## 5. Limitaciones conocidas

- Mientras alguien escribe una clave en el teclado de la maqueta, o durante la alarma y el bloqueo,
  el Arduino no atiende el Bluetooth (esas funciones usan esperas bloqueantes).
- La luz exterior la vuelve a fijar el horario en cada ciclo, así que `L7ON` fuera de horario dura un instante.
- El APK de depuración sirve para instalar en el celular; para publicarlo en Google Play habría que firmarlo
  con una clave propia (*Build → Generate Signed Bundle / APK*).
