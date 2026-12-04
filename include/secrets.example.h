#pragma once
// Skopiuj do include/secrets.h i ustaw własne wartości (secrets.h jest w .gitignore).
// To są wartości domyślne – hasło AP i dane STA można potem zmienić przez WWW (NVS).

#define SECRET_AP_PASSWORD  "zmien-mnie-123"   // min. 8 znaków (WPA2)
#define SECRET_WEB_USER     "admin"
#define SECRET_WEB_PASSWORD "zmien-mnie-456"

// Opcjonalnie domowe WiFi (puste = tylko AP)
#define SECRET_STA_SSID     ""
#define SECRET_STA_PASSWORD ""
