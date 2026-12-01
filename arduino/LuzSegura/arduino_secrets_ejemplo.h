// arduino_secrets_ejemplo.h - plantilla de los datos secretos de la tarjeta
// Copia este archivo como arduino_secrets.h (en la misma carpeta) y completa tus datos.
// arduino_secrets.h NO se sube al repositorio: está en .gitignore.
// Hotspot de la clase: en su turno, cada grupo le pone a su hotspot este nombre y esta clave,
// en la banda de 2,4 GHz. La tarjeta se conecta sola al que esté encendido.
#define WIFI_SSID   "IoT-INACAP"
#define WIFI_CLAVE  "inacap2026"

// Un token por grupo: el primero es del grupo 1, el segundo del grupo 2, y así.
// Cada grupo pone el suyo en TOKEN_TARJETA de su config.py.
// Para quitarle el acceso a un grupo, cambia o borra su token y vuelve a cargar el sketch.
const char* const TOKENS_GRUPOS[] = {
  "G1-XXXXXXXX",
  "G2-XXXXXXXX",
  "G3-XXXXXXXX",
  "G4-XXXXXXXX",
  "G5-XXXXXXXX",
  "G6-XXXXXXXX",
  "G7-XXXXXXXX",
  "G8-XXXXXXXX",
  "G9-XXXXXXXX",
  "G10-XXXXXXXX"
};
