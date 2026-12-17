#pragma once
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "cloud_util.h"
// ISO/IEC 27001:2022 A.5.17 Informacion de autenticacion y A.8.9 Gestion de la configuracion:
// las claves del WiFi y del dispositivo estan en cloud_config.h, que no se sube al repositorio.
#include "cloud_config.h"

#ifndef CLOUD_CA_CERT
#error "Define CLOUD_CA_CERT en cloud_config.h con los certificados raiz de Google Trust Services (ver unidad2/firebase/CONFIGURACION.md, paso 6)"
#endif

namespace CloudClient {

// ISO/IEC 27001:2022 A.8.5 Autenticacion segura: el token de sesion se renueva antes de que venza.
const unsigned long TOKEN_LIFETIME_MS = 50UL * 60UL * 1000UL;

static String idToken;
static unsigned long tokenObtainedAt = 0;

inline bool request(const char* method, const String& url, const String& body, String& response, int& code) {
    WiFiClientSecure client;
    // ISO/IEC 27001:2022 A.8.24 Uso de criptografia y A.8.20 Seguridad de redes: todo viaja por HTTPS (TLS)
    // y se verifica el certificado del servidor con las raices de Google (GTS Root R1 a R4).
    client.setCACert(CLOUD_CA_CERT);
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, url)) return false;
    http.addHeader("Content-Type", "application/json");
    code = http.sendRequest(method, body);
    response = code > 0 ? http.getString() : String();
    http.end();
    return code > 0;
}

// ISO/IEC 27001:2022 A.5.16 Gestion de identidades y A.8.5 Autenticacion segura: el ESP32 inicia sesion
// con su propia cuenta de dispositivo en Firebase Authentication.
inline bool signIn() {
    String url = String("https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=") + FIREBASE_API_KEY;
    String body = String("{\"email\":\"") + DEVICE_EMAIL + "\",\"password\":\"" + DEVICE_PASSWORD + "\",\"returnSecureToken\":true}";
    String response;
    int code = 0;
    if (!request("POST", url, body, response, code) || code != 200) {
        Log.printf("Firebase: fallo el inicio de sesion del dispositivo, HTTP %d (memoria libre %u, bloque max %u)\n",
                   code, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
        return false;
    }
    std::string token;
    if (!CloudUtil::jsonGetString(std::string(response.c_str()), "idToken", token)) return false;
    idToken = token.c_str();
    tokenObtainedAt = millis();
    Log.println("Firebase: dispositivo autenticado.");
    return true;
}

inline bool ensureAuth() {
    bool expired = idToken.length() == 0 || (millis() - tokenObtainedAt) > TOKEN_LIFETIME_MS;
    return expired ? signIn() : true;
}

inline String dbUrl(const String& path) {
    return String("https://") + FIREBASE_DB_HOST + "/" + path + ".json?auth=" + idToken;
}

inline bool db(const char* method, const String& path, const String& body, String& response) {
    int code = 0;
    if (!request(method, dbUrl(path), body, response, code)) return false;
    // ISO/IEC 27001:2022 A.5.15 Control de acceso: si Firebase rechaza el token, se descarta y se vuelve a autenticar.
    if (code == 401) {
        idToken = "";
        return false;
    }
    return code >= 200 && code < 300;
}

inline bool dbGet(const String& path, String& response) { return db("GET", path, "", response); }
inline bool dbPut(const String& path, const String& body) { String r; return db("PUT", path, body, r); }
inline bool dbPatch(const String& path, const String& body) { String r; return db("PATCH", path, body, r); }
inline bool dbPost(const String& path, const String& body) { String r; return db("POST", path, body, r); }

}
