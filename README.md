# Ordenador de buceo

Ordenador de buceo casero con ESP32-S3: profundidad, descompresión (Bühlmann ZHL-16C), brújula, registro en microSD y
portal web por WiFi.

> **No lo uses como único ordenador de buceo.** Es un proyecto casero sin certificar. Lleva siempre uno comercial y hazle caso a ese.

## Qué hace

- Profundidad, tiempo, temperatura, límite sin descompresión y paradas
- Aire o nitrox (22–40 %), con su profundidad máxima y el oxígeno acumulado
- Tiempo que falta para poder volar
- Avisos: subida rápida, parada de seguridad, techo de descompresión, demasiado oxígeno, fallo del sensor, agua dentro y batería baja
- Con la placa v4: guarda la hora apagado, y en superficie se duerme solo y despierta al entrar en el agua
- Recuerda el nitrógeno al apagarlo y sigue la misma inmersión si se reinicia bajo el agua
- Registro de cada inmersión, con exportación a UDDF (Subsurface, DiveDrop → MySSI…)

## Montarlo

```sh
pio run -t upload    # compilar y grabar
pio test -e pc       # pruebas en el ordenador, sin placa
```

Pines, estructura del código y API: [CLAUDE.md](CLAUDE.md).

## Con la placa v4

- **La primera vez:** abre la web para ponerlo en hora y da **dos golpecitos** en la carcasa. En *Equipo* debe poner
  «Funcionan». Hasta que no los note una vez, ni la pantalla ni el WiFi se apagan. Si la imagen sale del revés, ahí
  mismo se gira.
- **En superficie:** el WiFi se apaga a los 5 minutos de dejar de usarlo y la pantalla un minuto después. Dos golpecitos
  encienden la pantalla; otros dos, el WiFi.
- **Al entrar en el agua** se enciende solo. Buceando la pantalla no se apaga nunca.
- **Para grabar el programa** tiene que estar despierto: dos golpecitos, o apagar y encender.

## Antes de bucear

1. Enciéndelo fuera del agua: al arrancar mide la presión de superficie.
2. Conéctate a la WiFi `Brujula-Calib` y abre http://192.168.4.1 en el navegador. El móvil le da la hora y con ella
   descuenta el tiempo que has pasado en superficie. En la placa v4 basta con hacerlo la primera vez y al cambiar de hora.
3. Comprueba que en *Resumen* no hay ningún aviso y que la pantalla no pone `SIMULACION`.
4. Si llevas nitrox, analiza la botella y ponlo en *Gas*. Hay que hacerlo antes de cada inmersión: siempre vuelve a aire.

## Llevar una inmersión a MySSI, con su perfil

1. Conectado a `Brujula-Calib`, abre http://192.168.4.1 en Chrome, no en la ventana que se abre sola al conectarte: ahí no se
   puede descargar.
2. *Inmersiones* → la inmersión → *Exportar (UDDF)*.
3. Vuelve a tu internet y abre el fichero con [DiveDrop](https://divedrop.app), que lo sube a MySSI. También lo abre
   Subsurface.
