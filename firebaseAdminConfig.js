// firebaseAdminConfig.js
const admin = require("firebase-admin");

// Carga la clave de servicio desde el archivo JSON
const serviceAccount = require("./serviceAccountKey.json"); 

admin.initializeApp({
  credential: admin.credential.cert(serviceAccount),
  databaseURL: "https://hidralia-proyecto.firebaseio.com", 
});

const db = admin.firestore();

module.exports = { db };
