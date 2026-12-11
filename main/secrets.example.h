// Copiar como secrets.h y completar. secrets.h NO se sube al repositorio.
#pragma once
#define WIFI_SSID        "mi_red"
#define WIFI_PASS        "mi_clave"
// Sin barra final. En la PC: http://<IP-de-la-PC>:8080 ; en AWS: https://dominio
#define SERVIDOR_BASE    "http://192.168.1.100:8080"
// Debe coincidir con el token de la estación en el servidor (MC_TOKEN_E1 en .env)
#define SERVIDOR_TOKEN   "cambiar-por-token-de-la-estacion"
