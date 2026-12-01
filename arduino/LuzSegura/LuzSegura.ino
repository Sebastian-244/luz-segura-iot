/*
  Luz Segura - tarjeta del profesor (Arduino UNO R4 WiFi)
  Aplicaciones Móviles para IoT (TI3V42) - INACAP Coyhaique

  Enciende una luz SOLO si la orden trae el token de un grupo.
  Las órdenes llegan desde el intermediario FastAPI de cada grupo, por HTTP, dentro del hotspot.

  Turnos: la tarjeta se conecta al hotspot que tenga el nombre y la clave de la clase
  (arduino_secrets.h). Cuando un grupo apaga su hotspot y el siguiente enciende el suyo
  con ese mismo nombre, la tarjeta se reconecta sola y muestra su nueva IP.

  Matriz LED:
    "..."        buscando el hotspot
    IP completa  se desplaza una vez al conectarse
    "57"         último número de la IP: la IP de la tarjeta es la de tu PC con ese último número
    "G3"         el grupo 3 acaba de cambiar la luz (unos segundos)

  Rutas (todas GET y todas exigen el encabezado X-Token con el token de un grupo):
    /estado          -> {"encendida":false,"grupo":0}
    /luz?estado=1    -> enciende la luz    (estado=0 la apaga)

  Requisitos: placa "Arduino UNO R4 WiFi" y la biblioteca ArduinoGraphics
  (Herramientas > Administrar bibliotecas > ArduinoGraphics). Sin esa biblioteca, pon USAR_MATRIZ en 0.
*/
#define USAR_MATRIZ 1

#if USAR_MATRIZ
#include "ArduinoGraphics.h"      // debe ir ANTES de Arduino_LED_Matrix.h
#include "Arduino_LED_Matrix.h"
#endif
#include <WiFiS3.h>
#include "arduino_secrets.h"      // nombre y clave del hotspot de la clase, y tokens de los grupos

const int PIN_LUZ = 13;                         // LED en el pin 13 (también enciende el LED "L" de la placa)
const int MAX_ENCABEZADOS = 20;                 // no leemos peticiones con encabezados infinitos
const unsigned long REVISAR_WIFI_CADA = 3000;   // ms entre revisiones de la conexión
const unsigned long MOSTRAR_GRUPO_MS = 4000;    // ms que se ve "G3" en la matriz
const int TOTAL_GRUPOS = sizeof(TOKENS_GRUPOS) / sizeof(TOKENS_GRUPOS[0]);

WiFiServer servidor(80);
#if USAR_MATRIZ
ArduinoLEDMatrix matriz;
#endif

bool encendida = false;
int ultimoGrupo = 0;
IPAddress ipActual(0, 0, 0, 0);
unsigned long ultimaRevision = 0;
unsigned long volverAMostrarIP = 0;

// ---------- matriz LED ----------

void mostrar(const char* texto) {               // texto fijo y centrado (hasta 3 caracteres)
#if USAR_MATRIZ
  int ancho = strlen(texto) * 4;                // Font_4x6: 4 columnas por carácter
  int x = ancho < 12 ? (12 - ancho) / 2 : 0;
  matriz.clear();
  matriz.beginDraw();
  matriz.stroke(0xFFFFFFFF);
  matriz.textFont(Font_4x6);
  matriz.beginText(x, 1, 0xFFFFFF);
  matriz.print(texto);
  matriz.endText();
  matriz.endDraw();
#endif
}

void desplazar(const String& texto) {           // texto que corre de derecha a izquierda (bloquea unos segundos)
#if USAR_MATRIZ
  matriz.clear();
  matriz.beginDraw();
  matriz.stroke(0xFFFFFFFF);
  matriz.textScrollSpeed(60);
  matriz.textFont(Font_5x7);
  matriz.beginText(0, 1, 0xFFFFFF);
  matriz.print(texto);
  matriz.endText(SCROLL_LEFT);
  matriz.endDraw();
#endif
}

void mostrarUltimoNumero() {
  String numero = String(ipActual[3]);
  mostrar(numero.c_str());
}

// ---------- Wi-Fi: conectar, reconectar y avisar la IP ----------

void anunciarConexion(IPAddress ip) {
  ipActual = ip;
  servidor.end();                               // si ya existía, se reinicia en la red nueva
  servidor.begin();
  Serial.print("Conectada al hotspot. IP de la tarjeta: ");
  Serial.println(ip);
  desplazar("  " + ip.toString() + "  ");
  mostrarUltimoNumero();
}

void conectarWiFi() {
  mostrar("...");
  Serial.print("Buscando el hotspot \"");
  Serial.print(WIFI_SSID);
  Serial.println("\" (debe estar en 2,4 GHz)");
  while (WiFi.begin(WIFI_SSID, WIFI_CLAVE) != WL_CONNECTED) {   // cada intento espera hasta 10 s
    Serial.println("  No aparece todavía. Reintentando...");
  }
  IPAddress ip = WiFi.localIP();
  unsigned long inicio = millis();
  while (ip == IPAddress(0, 0, 0, 0) && millis() - inicio < 10000) {
    delay(250);
    ip = WiFi.localIP();
  }
  anunciarConexion(ip);
}

void revisarWiFi() {
  if (millis() - ultimaRevision < REVISAR_WIFI_CADA) return;
  ultimaRevision = millis();
  if (WiFi.status() == WL_CONNECTED) {
    IPAddress ip = WiFi.localIP();
    if (!(ip == ipActual) && !(ip == IPAddress(0, 0, 0, 0))) {
      anunciarConexion(ip);                     // se reconectó sola, con otra IP
    }
    return;
  }
  Serial.println("Se perdió el hotspot (cambio de turno o se apagó).");
  ipActual = IPAddress(0, 0, 0, 0);
  conectarWiFi();
}

// ---------- seguridad: ¿de qué grupo es este token? ----------

// Compara revisando siempre todos los caracteres, para no dar pistas por el tiempo de respuesta
bool mismoToken(const String& recibido, const char* esperado) {
  unsigned int largo = strlen(esperado);
  if (recibido.length() != largo) return false;
  int diferencia = 0;
  for (unsigned int i = 0; i < largo; i++) {
    diferencia |= recibido[i] ^ esperado[i];
  }
  return diferencia == 0;
}

int grupoDelToken(const String& token) {        // 0 = ningún grupo
  for (int i = 0; i < TOTAL_GRUPOS; i++) {
    if (mismoToken(token, TOKENS_GRUPOS[i])) return i + 1;
  }
  return 0;
}

// ---------- HTTP ----------

String jsonEstado() {
  String json = "{\"encendida\":";
  json += encendida ? "true" : "false";
  json += ",\"grupo\":";
  json += ultimoGrupo;
  json += "}";
  return json;
}

void responder(WiFiClient& cliente, int codigo, const String& json) {
  const char* texto = "OK";
  if (codigo == 400) texto = "Bad Request";
  else if (codigo == 401) texto = "Unauthorized";
  else if (codigo == 404) texto = "Not Found";
  else if (codigo == 405) texto = "Method Not Allowed";
  cliente.print("HTTP/1.1 ");
  cliente.print(codigo);
  cliente.print(" ");
  cliente.println(texto);
  cliente.println("Content-Type: application/json");
  cliente.print("Content-Length: ");
  cliente.println(json.length());
  cliente.println("Connection: close");
  cliente.println();
  cliente.print(json);
}

void atenderCliente(WiFiClient& cliente) {
  cliente.setTimeout(1000);

  // Primera línea: "GET /ruta HTTP/1.1"
  String linea = cliente.readStringUntil('\n');
  int espacio1 = linea.indexOf(' ');
  int espacio2 = linea.indexOf(' ', espacio1 + 1);
  if (espacio1 < 0 || espacio2 < 0) {
    responder(cliente, 400, "{\"error\":\"peticion invalida\"}");
    return;
  }
  String metodo = linea.substring(0, espacio1);
  String ruta = linea.substring(espacio1 + 1, espacio2);

  // Encabezados: solo nos interesa X-Token. El nombre de un encabezado no distingue
  // mayúsculas (Python lo envía como "X-token"), así que lo comparamos en minúsculas.
  String token = "";
  for (int i = 0; i < MAX_ENCABEZADOS && cliente.connected(); i++) {
    String encabezado = cliente.readStringUntil('\n');
    if (encabezado.length() <= 1) break;        // línea vacía: terminaron los encabezados
    int dosPuntos = encabezado.indexOf(':');
    if (dosPuntos > 0) {
      String nombre = encabezado.substring(0, dosPuntos);
      nombre.toLowerCase();
      if (nombre == "x-token") {
        token = encabezado.substring(dosPuntos + 1);
        token.trim();
      }
    }
  }

  // 1. Debe traer el token de un grupo
  int grupo = grupoDelToken(token);
  if (grupo == 0) {
    Serial.print("Rechazada: token incorrecto desde ");
    Serial.println(cliente.remoteIP());
    responder(cliente, 401, "{\"error\":\"no autorizado\"}");
    return;
  }

  // 2. Solo GET
  if (metodo != "GET") {
    responder(cliente, 405, "{\"error\":\"metodo no permitido\"}");
    return;
  }

  // 3. Lista blanca de rutas: nada más se acepta
  if (ruta == "/estado") {
    responder(cliente, 200, jsonEstado());
  } else if (ruta == "/luz?estado=1" || ruta == "/luz?estado=0") {
    encendida = ruta.endsWith("1");
    ultimoGrupo = grupo;
    digitalWrite(PIN_LUZ, encendida ? HIGH : LOW);
    Serial.print("G");
    Serial.print(grupo);
    Serial.println(encendida ? " encendió la luz" : " apagó la luz");
    String etiqueta = "G" + String(grupo);
    mostrar(etiqueta.c_str());
    volverAMostrarIP = millis() + MOSTRAR_GRUPO_MS;
    responder(cliente, 200, jsonEstado());
  } else if (ruta.startsWith("/luz")) {
    responder(cliente, 400, "{\"error\":\"usa /luz?estado=1 o /luz?estado=0\"}");
  } else {
    responder(cliente, 404, "{\"error\":\"ruta no existe\"}");
  }
}

// ---------- programa ----------

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LUZ, OUTPUT);
  digitalWrite(PIN_LUZ, LOW);
#if USAR_MATRIZ
  matriz.begin();
#endif
  if (WiFi.status() == WL_NO_MODULE) {
    Serial.println("No se encontró el módulo Wi-Fi");
    mostrar("ERR");
    while (true) {}
  }
  conectarWiFi();
}

void loop() {
  revisarWiFi();

  if (volverAMostrarIP != 0 && millis() > volverAMostrarIP) {
    volverAMostrarIP = 0;
    mostrarUltimoNumero();
  }

  WiFiClient cliente = servidor.available();
  if (cliente) {
    atenderCliente(cliente);
    delay(1);
    cliente.stop();
  }
}
