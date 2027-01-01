# 🐕 Watchdog ESP32

> 🐕 **Nuevo: Watchdog Mini**, el de reserva con un **ESP8266** (NodeMCU o LoLin V3). Está en la carpeta [`watchdog_mini`](watchdog_mini/README.md), con su propio programa. El Watchdog grande no lo necesita para nada.

Vigilante de red autónomo. Su misión es comprobar que tus dispositivos (cámaras, pantallas, tableros...) siguen vivos y, si no lo están, reiniciarlos cortando y devolviendo la corriente al enchufe que los alimenta.

## 🆕 Versión 2.0 (28/12/2026)

- **No se deja engañar:** repite cada comprobación, hace ping, mira si el router contesta y lo vuelve a comprobar justo antes de cortar la corriente.
- **Si falla la red, no reinicia nada.** Si caen varios aparatos a la vez, espera 10 minutos y luego va de uno en uno.
- **El enchufe confirma** (receptores v2.3 o más nuevos). Si no confirma, repite la orden.
- **Nunca deja un aparato apagado:** si se va la luz a mitad de un reinicio, al volver le devuelve la corriente.
- **⬆️ Actualizar desde el navegador** (`/update`). Rechaza el programa de una cámara.
- **Panel nuevo** con botones 🔄 Reiniciar y ⏸️ Pausar, y cuadros de texto más anchos.
- **✈️ Avisos por Telegram** (opcional) y registro que se conserva al reiniciar (unos 170 sucesos, se puede descargar).
- Se puede vigilar por página web, por ping o por puerto, y poner un código RF distinto para encender.

La configuración de la versión anterior se conserva, y las copias `.json` antiguas se pueden importar.

**v2.0.1:** botones ➕ Añadir aparato (en el panel y en 📡 Aparatos) y 🗑️ Quitar.

**v2.1:** caben **50 aparatos** (antes 16) y el número de botón del enchufe llega hasta 255 (antes 18).

**v4.9:** 🔍 **Comparar los tableros.** Página nueva con los 36 botones de hasta 8 tableros, uno al lado del otro, con su nombre y lo que mandan. Una bolita roja que parpadea avisa de un código repetido en el mismo tablero y, al ponerse encima, dice en qué botones; naranja, algo que mirar; azul, el mismo enchufe desde varios tableros. «✅ Es a propósito» calla un aviso. Se descarga en JSON (se abre con `guias/Comparador_de_tableros.html`, que además compara dos fechas) y en TXT. Los códigos de infrarrojo necesitan los tableros V_31_14_5 y V_31_5_13_5-223.

🏷️ **Títulos en el Panel:** crear, cambiar, mover y quitar, y meter en ellos también los botones de los tableros. 🔃 **Está al revés:** corrige lo que pone un botón sin mandar ninguna orden, aquí y en los tableros. 💬 **Explicaciones** al dejar el ratón sobre cualquier botón.

**v4.8:** 📡 **En Aparatos, solo lo tuyo.** Los botones ya no crean aparatos solos: lámparas y soldadores se quedan en 🎛️ Botones, con su horario, sus escenas y sus vacaciones. En 👁️ Qué se vigila salen también los botones sin ficha: al escribirles una IP se les hace. 🗑️ Papelera en cada fila de Aparatos, «Quitar los que no tienen IP» y «Quitar todos». Quitar un aparato ya no borra los botones de los tableros. En Vacaciones, un botón atenuado dice de qué aparato es su enchufe. En la 📖 Ayuda, 👑 Quién manda más, con un diagrama de flechas.

🏠 **Todo en una sola lista.** El menú ya no tiene Aparatos, Botones ni Qué se vigila: el Panel lo enseña todo y, al tocar una cosa, **⚙️ Ajustes** reúne lo suyo (encender, horario, siempre encendido o apagado, pausa, escenas, vacaciones y vigilancia). Las tres páginas siguen abajo, en 🧰 Herramientas. 👑 **Prioritario:** esa regla gana a todo menos a la pausa. 🗺️ **Mapa** de quién manda ahora en cada cosa. ⏸️ Un solo botón de pausar todo.

**v4.7:** 🗄️ **Sitio para guardar.** Al guardar una escena podía salir «No se ha podido guardar en la memoria»: la memoria de ajustes del ESP32 solo tiene 20 KB y la comparten aparatos, luces, horarios, cuentas de Salud y escenas. Escenas, vacaciones, luces y cuentas de Salud van ahora a la flash (`WatchdogCajon.cpp`), cada una en su sitio y con copia de lo anterior por si se va la luz al guardar. Lo que ya estaba guardado se pasa solo al arrancar. 🩺 Salud dice cuánto está ocupada la memoria de ajustes. El registro pasa de unos 240 sucesos a unos 170.

**v4.6:** ✈️ **Memoria para Telegram.** La conexión segura pide unos 53-58 KB y con 91 KB «libres» no salía: unos 36 de esos solo valen para números enteros. Se liberan unos 20 KB (listas que solo se usan un momento y un certificado cada vez, no tres). El error y 🩺 Salud dicen ahora la memoria que vale de verdad. En la 📖 Ayuda, montar el Watchdog de reserva paso a paso, con sus pantallas.

📄 La misma guía en un solo archivo: `guias/Guia_Watchdog_de_reserva.html`.

**v4.5:** ✈️ **El Telegram de prueba.** Con «hacer caso a lo que yo le escriba al bot» marcado, la prueba podía fallar por falta de memoria: abría una segunda conexión segura. Ahora la manda la misma tarea de los avisos, con una sola conexión, y si falla dice el motivo en la página y en 📋 Registro. La ayuda explica cada fallo y cuenta el Watchdog Mini.

**v4.4:** la 📖 Ayuda, rehecha y mucho más larga: 37 temas, con las pantallas de ejemplo numeradas (21), dibujos animados, ejemplos paso a paso, todos los mensajes explicados y 🔊 lectura en voz alta (la voz del navegador). Los números de botón, separados y en ámbar. Las páginas ya no se quedan con el diseño de la versión anterior. «👁️ Qué se vigila» ya no se sale del cuadro en ventanas medianas. Sin el aviso «volatile» al compilar.
Las pantallas de la ayuda son `paginas/capturas/pantallas.html`, y lo que se explica de cada una, `paginas/capturas/pasos.txt`; `paginas/comprimir.py` las junta.

**v4.3:** 🎛️ **Los 36 botones de cada tablero** en Escenas y en Vacaciones, por tableros, con su número y buscador (los que no se pueden usar dicen por qué). 🏖️ Vacaciones: hasta 60 luces, hasta 4 tramos al día en cada una y duración en días desde hoy. 🎬 Escenas de hasta 40 cosas. 🎤 «Botón 33» encuentra el que ocupa ese sitio del tablero aunque su nombre no lleve el número, y «vacaciones diez días». La app de voz (1.4) puede pedir los botones con su estado y encenderlos o apagarlos uno a uno, por el mismo puerto y con la misma firma.

**v4.2:** 📖 La ayuda de la voz, completa y en cuatro apartados: qué se puede decir, cómo poner la app, qué puertos abrir en el router para los dos Watchdog y qué mirar si falla. La casilla del Panel y ⚙️ Config llevan al suyo.

**v4.1:** 🎤 **Mandar con la voz** (`WatchdogVoz.cpp`): la app Watchdog Voz del móvil (repositorio `apps-android`) manda frases como «apaga el botón 15» a un puerto aparte (8250), que se puede abrir en el router para usarla fuera. Por ese puerto no entra nada más, y cada orden va firmada y vale una sola vez. Se activa en ⚙️ Config. En el Panel hay una casilla para escribir o dictar la orden (Windows + H). Ahora también se entienden «botón 15» y los números dichos con letras, por la app, el Panel y Telegram.

**v4.0:** 🐕🐕 **Watchdog de reserva** (`WatchdogReserva.cpp`): el mismo programa en otra placa. Copia la configuración del principal, se queda callado y toma el mando si pasa 5 minutos sin contestar. Se elige en ⚙️ Config. Una placa recién grabada no le quita la IP al Watchdog que ya funciona: se pone la siguiente libre.

**v3.9:** 🎬 **Escenas** (`WatchdogEscenas.cpp`): un botón que hace varias cosas («Buenas noches»), hasta 10 escenas de 15 cosas. En el Panel, por Telegram o a una hora.

**v3.8:** 🏖️ **Modo vacaciones** (`WatchdogVacaciones.cpp`): enciende y apaga hasta 12 luces a horas parecidas, pero distintas cada día. Con último día opcional, y también por Telegram («vacaciones sí / no»).

**v3.7:** 📱 **Mandar desde Telegram** (`WatchdogOrdenes.cpp`): «estado», «apaga salón», «reinicia 101», «pausa todo 1 h»... Se activa en ⚙️ Config y solo obedece al Chat ID guardado. Si el nombre no está claro, pregunta y no toca nada.

**v3.6:** 🩺 **Salud** (`WatchdogSalud.cpp`): cada 5 minutos pregunta a las cámaras (`/get_rssi`) su señal, su memoria, cuánto llevan encendidas y por qué arrancaron. Avisa si se reinician 3 veces en un día por su cuenta, si les queda poca memoria o si les llega poca señal. Nunca corta la corriente por esto. 📰 **Parte diario por Telegram** a la hora que se elija.

**v3.5:** ⏰ **Horarios** (`WatchdogHorario.cpp`): cada botón puede tener su franja de encendido o de apagado, con días, y con «🔒 Obligatorio» se corrige al minuto si alguien lo cambia. 📋 Un horario se copia a varios botones de una vez. ⏲️ Temporizador de una sola vez. ⏸️ La pausa dura lo que se elija (hasta 7 días, o hasta quitarla) y se recuerda aunque se vaya la luz. El horario va con el enchufe, no con el botón, y manda sobre «Siempre encendido». Caben 60. 🔧 Si un aparato tiene el relé puesto al revés en su ficha (se encendía y a los 5 s se apagaba), se corrige solo.

**v3.4:** 🔒 **Siempre encendido** (en 👁️ Qué se vigila y en la ficha). Si alguien apaga ese aparato desde un tablero, la Alexa o un botón, el Watchdog lo vuelve a encender al minuto, lo apunta y avisa por Telegram. Sin marcar, sigue respetando lo apagado a propósito. En pausa no lo enciende. Hace falta ESP-NOW o dos códigos RF. En la ayuda, cómo probar que el Watchdog funciona.

**v3.3:** las luces van con el **enchufe** (nº ESP-NOW o código RF), no con el número del botón (`WatchdogSincro.cpp`; el reparto, en `EstadoCompartido.h`, es el mismo archivo que llevan los tableros V_31_14_4 y V_31_5_13_4-223). Si el B1 de un tablero y el B14 de otro mandan lo mismo, se encienden los dos. Vale para los 36 botones y va por el WiFi (UDP 4215, a toda la red) y por ESP-NOW. Hay que actualizar también los tableros: los mensajes antiguos (0xB1/0xB2) ya no se usan. Se instala por OTA si ya está puesta la v3.2; si no, la primera vez por USB (ver v3.2).

**v3.2:** los botones de cada tablero, en su pestaña (hasta 4 tableros y 50 botones hechos a mano). Al pulsar uno lo hace SU tablero, que es el que tiene cerca el enchufe; si está apagado, otro que tenga ese enchufe o el Watchdog. Si el enchufe de un aparato colgado no contesta al Watchdog, el reinicio se pide también al tablero que lo tenga. Las luces de los botones 1 a 18 no se mezclan si los tableros son distintos. ⚠️ **Nuevo reparto de memoria: Herramientas → Partition Scheme → «Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)», y la primera vez hay que grabar por USB** con «Erase All Flash Before Sketch Upload» en *Disabled*. El programa ocupa 1,32 MB de 1,97 MB (67 %). El registro pasa de 750 a unos 240 sucesos; las listas de los tableros van en la zona de ficheros (`WatchdogFoto.cpp`).

**v3.1:** 📥 En 🎛️ Botones se copian los 36 botones de un tablero (`WatchdogTablero.cpp`; el tablero los da en `/botonesLista`, versión del 29/12/2026). Manda el tablero: nombre, nº y códigos. Enseña antes qué va a cambiar y conserva los aparatos con IP y los botones hechos a mano. Botón nuevo de ESP-NOW y RF a la vez. Pestaña 👁️ Qué se vigila, con todas las casillas juntas. Caben 64 aparatos. Dibujo de cómo se relacionan Panel, Aparatos, Botones y Tablero en la Ayuda. ⚠️ No llegó a instalarse: no cabía con las librerías ESP32 3.3.10.

También: 📖 Ayuda ampliada y ordenada por apartados que se abren, con buscador. En el registro, los botones con un solo código dicen cómo quedan y qué tablero lo ha emitido. La ficha avisa si un aparato es el propio Watchdog.

**v3.0:** 📡 Aparatos y 🎛️ Botones unidos (`WatchdogEnlace.cpp`). Cada enchufe se crea una vez y sale en las tres pestañas; la primera vez se juntan los repetidos (sin IP y con el mismo enchufe). La ficha avisa si el enchufe de un aparato vigilado es el del botón de otra cosa. Los aparatos sin IP se encienden con su botón, también por RF o a través de un tablero.

**v2.9:** radiofrecuencia a través de los tableros (`/rfCodigo?c=CODIGO&on=0|1`, tableros con la versión del 28/12/2026). Si el código es de un botón del tablero, el tablero contesta cuál es: su luz cambia y el Watchdog sabe si está encendido o apagado. En los botones hay cinco opciones y cada una dice quién manda (Watchdog o tablero) y qué manda.

**v2.8:** la luz de los botones del tablero ya no se apaga sola a los 4 segundos. El tablero espera la confirmación del enchufe y a veces se la perdía, sobre todo si la orden salía del Watchdog; entonces apagaba su luz y el Watchdog lo copiaba. Ahora las copias de la orden van seguidas (cada 8 ms), el Watchdog repite a los tableros la confirmación del enchufe (nunca una inventada) y corrige al tablero que diga «apagado» sin que nadie lo haya apagado. En la Ayuda, apartado nuevo sobre el bloqueo de la placa.

**v2.7:** el panel dice si el dato es seguro («¿Es seguro?»). Si no lo es, pone ❔ y el motivo: un solo fallo, WiFi flojo que va y viene, router caído, dato antiguo, algo encendido con esa IP que no contesta, o un enchufe que no ha confirmado la orden.

**v2.6:** en 📡 Aparatos la bolita dice si el aparato está encendido de verdad (antes solo decía si se vigilaba). Botón 🔎 Comprobar ahora (ping, página y ARP, con la MAC). Forma nueva de comprobar «Que esté en la red», para ordenadores con cortafuegos. Los que llevan mucho apagados se miran deprisa y no retrasan a los demás. Si se apaga un aparato a propósito y sigue contestando, avisa.

**v2.5:** un solo botón Encender/Apagar según el estado. El Watchdog comparte con los tableros (V_31_14) el estado de los botones 1-18 («gana el cambio más reciente», mensajes 0xB1/0xB2 de 14 bytes) y lo guarda si no hay ninguno encendido. Los aparatos sin IP salen en el panel con luz azul y su botón, y también los botones encendidos que no están en Aparatos.

**v2.4:** pestaña 🧩 Periféricos: emisor RF (FS1000A o CC1101), emisor y receptor IR y sensor DHT22/DHT11, todos opcionales. Sin emisor RF, se lo pide a los tableros por orden de prioridad (`GET /rfCodigo?c=CODIGO`, que el tablero tiene que saber atender). 30 botones ya creados, hasta 50. Si se apaga un aparato vigilado desde un tablero y el enchufe lo confirma, no se vuelve a encender.

**v2.3:** títulos de grupo, pestaña 🎛️ Botones (30 botones ESP-NOW o RF para encender y apagar a mano; lo que apagas tú no se vuelve a encender solo), aparatos que se arrastran también en el panel y foto en el panel. Las páginas van comprimidas: se cambian en `paginas/paginas.h` y luego se ejecuta `python paginas/comprimir.py`.
**v2.2:** casilla **Ordenar por IP** en el panel. En 📡 Aparatos se colocan a mano (arrastrando ☰ o con ▲ ▼) o todos por IP con un botón.

## Cómo funciona

1. Cada 30 s (configurable) comprueba cada aparato: página `http://IP:puerto/status`, ping o puerto. Si falla, espera 1,5 s y repite.
2. Con 3 fallos seguidos (configurable) **actúa**. Si contesta al ping pero no su página, le da el doble de margen.
3. Manda APAGAR por **ESP-NOW** y/o **RF 433 MHz**, espera los segundos de apagado (el 2.º intento, el doble; el 3.º, el triple) y manda ENCENDER.
4. No lo vigila mientras arranca (60 s de fábrica).
5. Tras **3 reinicios** sin éxito descansa 30 min, 1 h, 2 h... hasta 6 h.
6. No reinicia nada los 2 primeros minutos tras encenderse o tras recuperar la red.

Todo se configura desde su página web (usuario `admin`).

## Primera instalación

1. Copia `secrets.h.example` como **`secrets.h`** y pon tu WiFi y la contraseña de la web.
   `secrets.h` está en `.gitignore`: **nunca se sube a GitHub**.
2. Librería necesaria: **rc-switch** (Gestor de librerías del IDE de Arduino).
3. Placa: **ESP32 Dev Module**, core **esp32 3.3.x**.
4. Compila y sube por USB. Entra en `http://192.168.1.250` (o la IP que hayas puesto).

> Si el ESP32 ya tenía redes guardadas en su memoria (NVS), primero prueba esas. Si ninguna funciona, prueba también la red de `secrets.h` y, si conecta, la guarda con la contraseña nueva.

## Si no conecta a ninguna red: MODO RESCATE 🆘

Si cambias la contraseña del router, las redes guardadas en el ESP32 dejan de funcionar. En ese caso el Watchdog:

1. Escribe en el monitor serie **por qué** falla cada red (por ejemplo: `CONTRASEÑA INCORRECTA` o `no se encuentra esa red`).
2. Crea su propia WiFi: **`Watchdog32-Config`**, con la clave **`watchdog32`**.
3. Conéctate a ella con el móvil y entra en **http://192.168.4.1** → **📶 WIFI**.
4. Vuelve a guardar tu red, en el mismo slot y con la contraseña nueva. En unos segundos lo vuelve a intentar.

Cuando consigue conectar al router, apaga su WiFi de rescate.

## Actualizar por WiFi

**Desde el navegador (desde la v2.0):**
1. En el IDE de Arduino: **Programa → Exportar binario compilado**.
2. Abre `http://192.168.1.250/update`, elige el fichero que acaba en `watchdog32.ino.bin` (ni `bootloader`, ni `partitions`, ni `merged`) y pulsa **Actualizar**.

**Desde el IDE por «puerto de red»:** quitado en la v2.4 para dejar sitio (40 KB). Se recupera con `CON_OTA_ARDUINO 1` en `WatchdogWeb.h`.

⚠️ En el IDE, **Herramientas → Partition Scheme → «Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)»**. Con otra opción no compila. Al venir de la v3.0 o anterior, la primera vez se graba por USB: la actualización por WiFi no puede cambiar el reparto de la memoria.

## Hardware

| Pin | Uso |
|---|---|
| GPIO 4 | DATA del FS1000A, o GDO0 del CC1101 |
| GPIO 5 / 18 / 19 / 23 | CC1101: CSN / SCK / MISO / MOSI (a 3,3 V) |
| GPIO 27 | Emisor infrarrojo (con transistor) |
| GPIO 26 | Receptor infrarrojo de 38 kHz (3,3 V) |
| GPIO 25 | Sensor DHT22 / DHT11 (3,3 V) |
| GPIO 2 | LED de estado |

- La web y la vigilancia son tareas separadas: la web responde aunque se esté comprobando un aparato.
- **Watchdog hardware**: si el programa se cuelga más de 2 minutos, el ESP32 se reinicia solo.

## Backup

En **⚙️ CONFIG → BACKUP** puedes descargar `watchdog_config.json` con toda la configuración (dispositivos, red y las redes WiFi guardadas) y volver a cargarlo, por ejemplo para clonar la configuración en otra placa.

⚠️ **Ese fichero contiene tus contraseñas.** No lo subas a GitHub (el `.gitignore` ya lo evita).

## Ficheros

| Fichero | Qué contiene |
|---|---|
| `watchdog32.ino` | `setup()`, `loop()`, tarea de vigilancia, órdenes a los enchufes, OTA |
| `WatchdogWeb.h` | Configuración, estructuras y prototipos |
| `WatchdogWeb.cpp` | Páginas web, backup e importación, WiFi multi-red |
| `WatchdogPerifericos.cpp` / `WatchdogHardware.cpp/.h` | Periféricos y tableros / lo que toca los pines |
| `WatchdogSincro.cpp` | Estado compartido con los tableros |
| `WatchdogPaginas.h` | Páginas nuevas: panel, aparatos, actualizar y ayuda |
| `WatchdogPing.cpp` | Comprobaciones, ciclo de vigilancia y registro |
| `WatchdogDecision.h` | Las reglas: cuándo se corta la corriente y cuándo no |
| `WatchdogRegistro.cpp/.h` | Registro en la flash |
| `WatchdogAvisos.cpp` | Telegram |
| `WatchdogNVS.cpp` | Guardar/cargar la configuración en la memoria flash (NVS) |
| `watchdog_documentacion.html` | Documentación detallada |

## Avisos

- **ESP-NOW usa el mismo canal que el WiFi.** Si el Watchdog cambia a un router que está en otro canal, los enchufes pueden dejar de recibir las órdenes. Lo más fiable es que todos los routers guardados usen el mismo canal.
- Mientras escanea redes WiFi (página 📶 WIFI) la web tarda un par de segundos en responder.
- **Contraseñas de fábrica:** la web (`1234`) y la red de rescate (`watchdog32`) se ven en este repositorio, que es público. Cambia la de la web en ⚙️ Config.
- Antes de grabar el programa de una cámara, pulsa **⏸️ Pausar** en el panel.
