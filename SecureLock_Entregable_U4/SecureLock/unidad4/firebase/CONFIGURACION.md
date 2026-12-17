# Configuración de Firebase para SecureLock

Esta guía deja funcionando la app Android y el ESP32 contra el mismo proyecto de Firebase. Tiempo estimado: 20-30 minutos. Todo el uso cabe en el plan gratuito (Spark).

La app decide sola qué backend usar: si existe `app/google-services.json` usa Firebase; si no existe, funciona en modo demo. Por eso el proyecto compila y se prueba igual antes de completar esta guía.

## 1. Crear el proyecto

1. Entrar a https://console.firebase.google.com con tu cuenta de Google y elegir **Agregar proyecto**.
2. Nombre sugerido: `securelock`. Desactivar Google Analytics (no se usa).
3. En el menú **Compilación → Authentication → Comenzar → Método de acceso**, habilitar **Correo electrónico/contraseña**.
4. En **Compilación → Realtime Database → Crear base de datos**, elegir la ubicación más cercana y **modo bloqueado** (las reglas se cargan en el paso 3).

## 2. Registrar la app Android

1. En **Configuración del proyecto → Tus apps → Android**, usar el nombre de paquete `cl.inacap.securelock`.
2. Descargar `google-services.json` y copiarlo a `unidad2/SecureLockApp/app/google-services.json`.
3. El archivo está en `.gitignore`: no se sube a GitHub. Quien clone el repositorio debe repetir este paso con su propio proyecto o recibir el archivo por otro medio.

## 3. Cargar las reglas y los datos iniciales

1. En **Realtime Database → Reglas**, pegar el contenido de `unidad2/firebase/database.rules.json` y **Publicar**.
2. En **Realtime Database → Datos**, menú de tres puntos → **Importar JSON** y elegir `unidad2/firebase/datos_iniciales.json`. Crea el locker `L1`.

## 4. Crear usuarios y asignar lockers

Hay dos formas de asignar un locker a un usuario.

**A. Desde la app, con código de vinculación (botón «Agregar dispositivo»)**

1. En **Realtime Database → Datos**, crear el nodo `codigos/<ID_DEL_LOCKER>` con un **texto secreto** como valor (por ejemplo `codigos/L1` = un código de 8 caracteres). Nadie puede leer ni escribir `codigos` desde la app; solo el administrador desde la consola.
2. Entregar el ID (`L1`) y el código al usuario.
3. En la app, pestaña **Lockers → Agregar dispositivo**, el usuario escribe el ID y el código. La app escribe en una sola operación `usuarios/<UID>/vinculos/L1 = <código>` y `usuarios/<UID>/lockers/L1 = true`. Las reglas solo aceptan la escritura si el código coincide con `codigos/L1`; si no, la app muestra «ID o código de vinculación incorrecto».
4. Para impedir nuevas vinculaciones, basta con cambiar o borrar `codigos/L1`. Los usuarios ya vinculados no se ven afectados.

**B. Desde la consola (administrador)**

1. Abrir la app y **crear una cuenta** (nombre, correo, contraseña, repetir contraseña).
2. En **Authentication → Usuarios**, copiar el **UID** de la cuenta.
3. En **Realtime Database → Datos**, dentro de `usuarios/<UID>`, agregar el hijo `lockers` con el valor `{ "L1": true }`.

En ambos casos la app muestra el locker en cuanto se agrega, sin reiniciar. En el modo demo (sin Firebase) los códigos son `L1` → `111111`, `L2` → `222222` y `L3` → `333333`.

## 5. Crear la cuenta del ESP32

El ESP32 inicia sesión como un usuario propio, para que las reglas puedan distinguirlo de las personas.

1. En **Authentication → Usuarios → Agregar usuario**, crear `esp32-locker1@securelock.cl` con una contraseña larga y aleatoria.
2. Copiar su UID y, en **Realtime Database → Datos**, crear el nodo `dispositivos/<UID_DEL_ESP32>` con el **ID del locker que controla** como valor de texto (por ejemplo `L1`). Cada ESP32 solo puede escribir en su propio locker.

## 6. Cargar el firmware del ESP32

1. Copiar `unidad2/esp32_locker_cloud/cloud_config.example.h` como `cloud_config.h` en la misma carpeta y completar:
   - `WIFI_SSID` y `WIFI_PASSWORD`.
   - `FIREBASE_API_KEY`: en `google-services.json`, campo `current_key` (o Configuración del proyecto → Clave de API web).
   - `FIREBASE_DB_HOST`: la URL de la base sin `https://` ni barra final (aparece en la pestaña Datos).
   - `DEVICE_EMAIL` y `DEVICE_PASSWORD` del paso 5.
   - `LOCKER_ID`: `L1`.
   - `CLOUD_CA_CERT`: es obligatorio; sin él el firmware no compila (así el ESP32 nunca habla con la nube sin verificar al servidor). Descargar `https://pki.goog/roots.pem` (repositorio oficial de Google Trust Services), quedarse con los cuatro certificados **GTS Root R1, R2, R3 y R4** (alcanzan para los servidores de Firebase y pesan unos 6 KB) y pegarlos entre `R"PEM(` y `)PEM"`. Para confirmar que la cadena de Firebase termina en una de esas raíces: `openssl s_client -connect identitytoolkit.googleapis.com:443 -showcerts`.
2. Abrir `esp32_locker_cloud.ino` en Arduino IDE (mismas librerías de la Unidad 1: MFRC522 y ESP32Servo) y cargarlo a la placa.
3. `cloud_config.h` está en `.gitignore`.
4. En el monitor serie (115200) deben aparecer `WiFi conectado`, `Firebase: dispositivo autenticado.` y, en la consola de Firebase, `lockers/L1/ultimoLatido` actualizándose cada 10 segundos.

## 7. Prueba con dos teléfonos

| Paso | Resultado esperado |
|---|---|
| Iniciar sesión con la cuenta A en un teléfono y la cuenta B en otro (ambas con `L1` asignado) | Ambos ven `L1` como **Conectado** |
| Tocar **Abrir** en el teléfono A | El servo gira, el estado pasa a Abierto en ambos teléfonos y a los 3 s vuelve a Cerrado |
| Revisar Historial en el teléfono B | Aparece el evento de tipo App con el nombre de A |
| Pasar la tarjeta RFID autorizada | El servo abre y el evento Tarjeta RFID aparece en ambos teléfonos |
| Abrir la tapa sin tarjeta ni app (reed switch) | Suena el buzzer y llega la notificación de alarma a ambos teléfonos mientras la app siga en ejecución (abierta o en segundo plano reciente) |
| Desconectar el ESP32 | A los 30 s ambos teléfonos muestran **Sin conexión** y el botón Abrir se bloquea |

## Limitaciones conocidas

- Las notificaciones de alarma las genera la app mientras su proceso está vivo. Con la app cerrada del todo no llegan, porque eso requiere Firebase Cloud Messaging y una Cloud Function (plan de pago); queda como mejora de la Unidad 3.
- El ESP32 verifica el certificado del servidor con los certificados raíz que pegues en `CLOUD_CA_CERT`. Si Google cambia de raíz, hay que actualizar ese texto y volver a cargar el firmware.
- Ni el firmware de la nube ni las reglas de seguridad se han probado contra un proyecto real de Firebase; la app Android sí se compiló y se arrancó en un emulador en modo nube con una configuración de prueba, y los tests unitarios pasan.
