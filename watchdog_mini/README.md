# 🐕 Watchdog Mini v1.0: el de reserva, con un ESP8266

Hace de **Watchdog de reserva** con un ESP8266 barato, para no gastar un ESP32. El Watchdog grande (ESP32) sigue igual y no hay que tocarlo; tiene que llevar la v4.0 o más nueva.

**Vale para** el NodeMCU normal, el LoLin NodeMCU V3 (el ancho) y otros ESP8266 de 4 MB. **No vale** para el ESP-01, el pequeñito de 8 patas.

## Qué hace
- Copia solo la configuración del grande y la vuelve a copiar cuando cambia.
- Si el grande lleva 5 minutos sin contestar, y el router sí contesta, sigue él: vigila y reinicia por ESP-NOW o a través de los tableros, 🔒 siempre encendido, ⏰ horarios, 🎬 escenas con hora, 🏖️ vacaciones y avisos por Telegram.
- Cuando el grande vuelve, le devuelve el mando en 1 minuto.
- Si se va la luz con un aparato a medio reiniciar, al volver le devuelve la corriente.

## Qué no hace
- Órdenes por voz (la app) ni por Telegram, 🩺 salud, parte diario ni infrarrojos.
- No tiene emisor de radiofrecuencia: la pide a los tableros.

⚠️ **Un solo Watchdog de reserva a la vez:** o el Mini o un segundo ESP32. Con los dos, tomarían el mando ambos.

## Grabarlo (la primera vez, por USB)
1. Arduino → **Archivo → Preferencias → URLs adicionales de gestor de placas**. Añade, sin borrar la que haya (en otra línea):
   `https://arduino.esp8266.com/stable/package_esp8266com_index.json`
2. **Herramientas → Placa → Gestor de placas**: busca **esp8266** (de ESP8266 Community) e instálalo.
3. Abre `watchdog_mini/watchdog_mini.ino`.
4. **Herramientas → Placa → ESP8266 → NodeMCU 1.0 (ESP-12E Module)**. Vale para las dos placas.
5. **Flash Size: 4MB (FS:2MB OTA:~1019KB)**. Lo demás, como viene.
6. Elige el puerto COM y pulsa **Subir**. Si no sale ningún puerto, falta el controlador del chip USB: en el LoLin V3 suele ser el **CH340**.

No hay que escribir ninguna contraseña en el código.

## Configurarlo
1. Con el móvil, conéctate a la red **Watchdog-Mini**, clave **watchdog32**.
2. Abre http://192.168.4.1
3. Pon tu WiFi y su contraseña, la IP del Mini (192.168.1.252 si está libre), la del router, la del Watchdog principal (192.168.1.250) y la contraseña con la que entras en el principal.
4. **Guardar y reiniciar**. Vuelve a tu WiFi y entra en http://192.168.1.252 (usuario `admin` y la contraseña del principal).
5. En un par de minutos debe poner **✅ copiado y pendiente del principal**.

**Probarlo:** desenchufa el grande y espera algo más de 5 minutos. Tiene que poner «🐕 mando yo».

**La luz azul:** un destello cada 3 segundos, de reserva y bien; parpadeo lento, tiene el mando; parpadeo rápido, sin WiFi o sin ajustes.

**Versiones siguientes:** por WiFi, en su página → ⬆️ Poner una versión nueva → `watchdog_mini.ino.bin`.

> Para la próxima versión del Watchdog grande: contar el Mini en su Ayuda, en el tema de la reserva.
