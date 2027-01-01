# OpenDive: placa base v4 (2026-12-30)

La v3 adaptada a tus piezas (pantalla negra, batería 102540, sensor GY-MS5837 30BA), con reloj propio y menos consumo.
Mide lo mismo: 58,8 × 40 mm. Es un diseño sin probar: no se ha fabricado ninguna.

**No la pidas hasta hacer estas dos comprobaciones.** Si falla alguna, hay que cambiar la placa o la pieza.

1. **Batería.** Métela de pie en la carcasa vacía. Las 102540 miden entre 40 y 42 mm de largo según el fabricante, y el
   cuerpo de la SJ4000 mide 41. Si no entra sin forzar, no vale: una LiPo no se puede doblar ni apretar.
   Con ella dentro, **pulsa el botón de arriba**: queda justo encima y no debe tocarla. Si la toca, hay que anular el botón.
2. **Carcasa.** Un taco de cartón de 59 × 41 × 22 mm tiene que cerrar sin forzar.

Los pines de la pantalla ya están comprobados con tu foto: `GND VCC SCL SDA RST DC CS BLK`, como en la placa.

El ESP32 tiene que ser un **ESP32-S3 Super Mini** (9 pines por lado). El C3 no vale.

## Qué cambia respecto a la v3

| Cambio | Para qué |
|---|---|
| Reloj RV-3028-C7 (U4) | Guarda la hora con el interruptor en OFF. Se alimenta de la batería, sin pila |
| La luz de la pantalla se controla desde el GPIO 44 (Q2, Q4) | Bajar el brillo o apagarla. En la v3 estaba siempre encendida |
| El acelerómetro avisa al ESP32 (Q3) | Encender la pantalla con dos golpecitos en la carcasa |
| Zócalo de la pantalla en otro orden | Tu pantalla lleva los pines al revés que la roja. **En la v3 se quemaría** |
| Borna del sensor `3V3 GND SCL SDA` | Mismo orden que tu módulo: los cables van rectos |
| Hueco para la batería de 1100 mAh | Más del doble que los 500 mAh de antes |
| Dibujo y nombre OpenDive en la cara de atrás | Se ve por delante, a través de la carcasa. La tabla de pines pasa debajo de la batería |
| Dos agujeros de 1,15 mm en las esquinas | Los pide JLCPCB para sujetar la placa al montarla |
| Dos agujeros `+` y `−` y una resistencia (R19) en la esquina | Para soldar un filamento LED de 3 V: se enciende con el LED rojo |
| Los dos LED del borde comparten el GPIO 43 | Deja libre el 44 para la luz de la pantalla |

## Montaje

- **Batería:** de pie a la derecha, sobre el lector de tarjetas, con los cables hacia arriba (lado del USB) y una espuma
  fina debajo. Máximo 25,5 × 41 × 10,2 mm.
- **Conector:** la tuya parece venir con cables sueltos. Necesita un conector JST-PH de 2 mm. **`+` a la izquierda.** Suelda
  y aísla un cable cada vez: si se tocan, hay un cortocircuito.
- **Primera vez:** enchufa la batería sin el USB puesto y comprueba que enciende.
- **Trenza los dos cables de la batería** y aléjalos de la brújula (U3). Calibra la brújula con todo montado.
- **ESP32:** recorta unos 2 mm las puntas de sus pines para que entre hasta el fondo.
- **Tapa las soldaduras de detrás** con kapton: los botones de la carcasa son metálicos.
- **Filamento LED (opcional):** pruébalo antes con dos pilas AA en serie, en los dos sentidos. Si no se enciende, no vale.
  Suelda dos cables finos a `+` y `−`, en la esquina de arriba a la izquierda, y aísla sus dos puntas. No dobles la barra en seco.
  Si no lo pones, los agujeros se quedan vacíos y no pasa nada.
- **Orden:** cables del sensor, filamento, microSD, ESP32, batería y, al final, la pantalla.
- **Para cargar:** interruptor en OFF y USB al ESP32. Tarda unas 5 horas.
- Tu módulo de brújula o giróscopo no hace falta: la placa ya lleva el suyo.

## Conexiones

| Señal | GPIO | | Señal | GPIO |
|---|---|---|---|---|
| Brújula, acelerómetro y reloj, SDA / SCL (`Wire`) | 1 / 2 | | Pantalla CS | 11 |
| Sensor de presión SDA / SCL (`Wire1`) | 8 / 13 | | Pantalla DC | 10 |
| MOSI / SCLK | 3 / 4 | | Pantalla RST | 9 |
| microSD MISO / CS | 5 / 6 | | Batería (mitad de la tensión) | 7 |
| **Agua o golpecitos** (nivel bajo) | 12 | | **LED del borde y filamento** | 43 |
| | | | **Luz de la pantalla** (nivel bajo = encendida) | 44 |

Direcciones I2C: brújula 0x1E, acelerómetro 0x19, reloj 0x52, presión 0x76.

## El programa

Usa el de https://github.com/antoni-heredia/OpenDive (desde el 30-12-2026). Los anteriores **no sirven**: apagarían la pantalla a 30 m. Reconoce solo qué placa lleva.

- **La primera vez:** abre la web para ponerlo en hora y da **dos golpecitos** en la carcasa. En *Equipo* debe poner
  «Funcionan». Hasta entonces no se apaga ni la pantalla ni el WiFi.
- Si la imagen sale del revés, gírala en *Equipo*.
- Si no nota los golpecitos, o los nota sin darlos, hay que ajustar el umbral en `setupTaps()` (`src/main.cpp`).

## Pedirla en JLCPCB

Nombres de la web en español, vistos el 2026-12-30 en https://cart.jlcpcb.com/es/quote. Lo que no aparece aquí se deja como está.

**1. La placa.** Sube `1-gerber-OpenDive-DEFINITIVO.zip`. No uses los archivos de envíos anteriores.

| Campo | Pon |
|---|---|
| Dimensiones | 58.8 × 40 mm (sale solo) |
| Capas | 2 |
| Cantidad | 5 (el mínimo) |
| Grosor de PCB | 1.6mm |
| Color de PCB | **Negro** |
| Acabado superficial | **HASL sin plomo** (viene en OSP: hay que cambiarlo) |
| Marca en PCB | Eliminar marca |

**2. El montaje.** Activa *Ensamblaje de PCB*.

| Campo | Pon |
|---|---|
| Tipo PCBA | **Económico** |
| Lado de montaje | Lado superior |
| Cantidad de PCBA | **2** |
| Agujeros de herramientas | **Añadido por el cliente** (ya están en el diseño) |
| Confirmar la colocación de piezas | **Sí** |
| Selección de Componentes | Por el cliente (autoservicio) |

*Plantilla* se queda apagada.

Si el taco de cartón no cierra por menos de medio milímetro, el grosor también puede ser de 1.0 mm por el mismo precio. Solo gana sitio si además
se recortan las puntas de las soldaduras de detrás.

**3. Las piezas.** Sube `2-piezas-BOM-OpenDive.csv` y `3-posiciones-CPL-OpenDive.csv`. Tienen que salir **24 líneas y 50 piezas por placa**, todas con
existencias y marcadas, también J1 a J5, que van soldadas a mano. No aceptes cambios de pieza sin comprobarlos.

**4. La vista previa.** Compárala con `4-comparar-con-la-vista-previa-OpenDive.png`: el punto o la muesca de U1, U2, U3 y U4, los Q, los LED y hacia dónde miran
los conectores. En la imagen la placa sale verde; es solo el dibujo.

**5. Antes de pagar.** Coste estimado de dos placas: 75–105 € con envío, IVA y aduana. No es un presupuesto.

## Antes de mojarlo

- La carcasa original de la SJ4000 se anuncia para **30 m**, y al taladrarla pierde esa garantía. Pruébala primero vacía, con
  papel dentro, y bajando poco a poco.
- **Nunca como único ordenador.** Lleva siempre uno comercial.

## Qué está comprobado y qué no

- **Sí:** ninguna conexión suelta ni cruce según KiCad; cada patilla nueva, contra su hoja de datos; los pines del ESP32, contra
  el programa; giro de todas las piezas; archivos de fabricación releídos aparte. El programa, en una placa simulada.
- **No:** una placa real, las medidas de tu pantalla y tu batería, tu carcasa, el filamento, los golpecitos a través de ella y el consumo real.
