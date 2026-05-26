// openssl permite que el cliente MQTT se autentique con el broker utilizando certificados TLS/SSL, lo que garantiza una comunicación segura entre el cliente y el broker. Esto es especialmente importante para proteger los datos sensibles que se transmiten a través de MQTT, como los datos de los sensores en este caso. Al utilizar certificados, se puede verificar la identidad del broker y cifrar la comunicación para evitar interceptaciones no autorizadas.

//mosquitto permite configurar un broker MQTT que soporte conexiones seguras utilizando TLS/SSL. Esto es crucial para proteger la integridad y confidencialidad de los datos transmitidos entre los clientes MQTT y el broker. Al configurar mosquitto con certificados TLS/SSL, se puede garantizar que solo los clientes autorizados puedan conectarse al broker y que la comunicación esté cifrada, lo que es esencial para aplicaciones que manejan datos sensibles, como en el caso de Hidralia.

// ====================== SERVER HIDRALIA (MQTT + HTTP + FIREBASE) ======================
require("dotenv").config(); 

// Se importan las bibliotecas necesarias para crear un servidor HTTP con Express, manejar solicitudes CORS, parsear el cuerpo de las solicitudes y conectarse a Firebase Firestore. Estas bibliotecas son fundamentales para la funcionalidad del servidor, permitiendo la comunicación con los clientes y el almacenamiento de datos en la nube.
const express = require("express");
const cors = require("cors");
const bodyParser = require("body-parser");
const { db } = require("./firebaseAdminConfig");

// MQTT

// Se importa la biblioteca MQTT para manejar la comunicación con el broker MQTT, y el módulo fs para leer los archivos de certificados necesarios para establecer una conexión segura utilizando TLS/SSL.
const mqtt = require("mqtt");
const fs = require("fs");

// ====================== CONFIGURACIÓN ======================
const app = express();
const PORT = process.env.PORT || 5000;

const MQTT_CONFIG = {
  host: "mqtts://192.168.1.67:8883",  // Cambia a tu IP local y puerto MQTT seguro
  username: "hidralia",
  password: "2048",
  topic: "hidralia/device1",
  caPath: "C:/mosquitto/certs/ca.crt"
};

// ====================== MIDDLEWARE ======================
app.use(cors());
app.use(bodyParser.json());
app.use(bodyParser.urlencoded({ extended: false })); // mejora la compatibilidad con formularios HTML

// ====================== MQTT ======================
let mqttClient;
// Aqui se establece la conexión MQTT segura utilizando TLS/SSL. Se leen los certificados necesarios para la autenticación y se configuran las opciones de conexión. El cliente MQTT se suscribe al tema especificado para recibir los datos de los sensores.
mqttClient = mqtt.connect(MQTT_CONFIG.host, {
  username: MQTT_CONFIG.username,
  password: MQTT_CONFIG.password,
  ca: fs.readFileSync(MQTT_CONFIG.caPath),
  rejectUnauthorized: true,
  reconnectPeriod: 5000
});

//al establecer la conexión MQTT, se imprime un mensaje de confirmación. Si hay un error durante la conexión, se captura y se muestra en la consola. Cuando se recibe un mensaje en el tema suscrito, se procesa el mensaje JSON, se extraen los datos relevantes y se guardan en Firebase Firestore. Cualquier error durante el procesamiento del mensaje también se captura y se muestra en la consola.
mqttClient.on("connect", () => {
  console.log("MQTT SEGURO CONECTADO");

  mqttClient.subscribe(MQTT_CONFIG.topic, (err) => {
    if (err) {
      console.error("Error suscripción:", err.message);
    } else {
      console.log("Suscrito a:", MQTT_CONFIG.topic);
    }
  });
});
// si ocurre un error en la conexión MQTT, se captura y se muestra un mensaje de error en la consola. Esto ayuda a identificar problemas de conexión o configuración con el broker MQTT.
mqttClient.on("error", (err) => {
  console.error("MQTT ERROR:", err.message);
});

// ====================== RECEPCIÓN MQTT ======================

//el siguiente flujo se encarga de manejar los mensajes entrantes del broker MQTT. Cuando se recibe un mensaje, se intenta parsear el contenido como JSON y se extraen los datos relevantes. Luego, se crea un nuevo objeto con la información del sensor y se guarda en la colección "DatosSensores" de Firebase Firestore. Si ocurre algún error durante este proceso, se captura y se muestra un mensaje de error en la consola.
mqttClient.on("message", async (topic, message) => {
  try {
    console.log("📥 MQTT:", message.toString());

    const data = JSON.parse(message.toString());

    const newData = {
      nivel_agua: data.nivel_agua,
      caudal: data.caudal,
      precipitacion: data.precipitacion,
      vibraciones: data.vibraciones,
      estado_riesgo: data.estado_riesgo,
      compuerta_abierta: data.compuerta_abierta,
      nombre: data.nombre || "HIDRALIA",
      dispositivo_id: data.dispositivo_id || "device1",
      timestamp: new Date().toISOString()
    };
// Se guarda el nuevo objeto con los datos del sensor en la colección "DatosSensores" de Firebase Firestore. Si la operación es exitosa, se imprime un mensaje de confirmación con el ID del documento guardado. Si ocurre un error durante el proceso, se captura y se muestra un mensaje de error en la consola.
    const docRef = await db.collection("DatosSensores").add(newData);

    console.log("Guardado en Firebase:", docRef.id);

  } catch (error) {
    console.error("Error procesando MQTT:", error.message);
  }
});

// ====================== API ======================

// Se define una ruta GET en la raíz del servidor que responde con un mensaje simple indicando que la API de Hidralia está activa. Esto sirve como una verificación básica de que el servidor HTTP está funcionando correctamente.
app.get("/", (req, res) => {
  res.send("API HIDRALIA ACTIVA");
});

app.listen(PORT, () => {
  console.log("Servidor en http://localhost:" + PORT);
});




