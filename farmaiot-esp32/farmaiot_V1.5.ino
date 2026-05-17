// ============================================================
//  farmaiot.ino — Arquivo principal
//  FarmaIoT MVP v1.5
//  Autor: Matheus dos Santos Bueno
//
//  Estrutura do projeto (abas Arduino IDE):
//    farmaiot.ino   <- este arquivo (principal)
//    aws_iot.ino    <- WiFi/GPRS, MQTT/HTTP, publicacao
//    modbus.ino     <- RS485, Modbus RTU, leitura C754
//    sim800l.ino    <- SIM800L, GPRS (ativo se USAR_GPRS=true)
//    secrets.h      <- credenciais e flag USAR_GPRS
//
//  Para trocar de modo: edite USAR_GPRS em secrets.h
//    false = WiFi + MQTT direto no AWS IoT Core
//    true  = GPRS (Claro/Vivo/TIM/Oi) + HTTP via API Gateway
// ============================================================

#define MQTT_MAX_PACKET_SIZE 2048

#include <ArduinoJson.h>
#include "secrets.h"

#if USAR_GPRS
    extern bool sim800_gprs_ok;
    extern void sim800Reconnect();
    extern String sim800GetTimestamp();
    extern bool sim800IsGPRSOk();
    extern bool sim800HttpPost(const char*, const char*, int, const char*);
    extern bool sim800NTPSync();
#endif
#if !USAR_GPRS
  #include <WiFi.h>
  #include <WiFiClientSecure.h>
  #include <PubSubClient.h>
  #include <time.h>
  extern WiFiClientSecure wifiClient;
  extern PubSubClient     mqttClient;
#endif

// Declaracoes externas (modbus.ino)
extern void  modbusSetup();
extern bool  modbusRead();
extern bool  modbusWriteSetpoint(float valor);
extern float modbus_pv;
extern float modbus_sp;
extern bool  modbus_pv_ok;
extern bool  modbus_sp_ok;
extern bool  modbus_sp_pendente;
extern float modbus_sp_novo;

// ------------------------------------------------------------
//  Constantes de tempo
// ------------------------------------------------------------
const unsigned long PUBLISH_INTERVAL = 60000; // 60 segundos
const unsigned long RECONNECT_DELAY  = 5000;  // 5 segundos
const unsigned long WIFI_TIMEOUT     = 10000; // 10 segundos

// ------------------------------------------------------------
//  NTP (modo WiFi)
// ------------------------------------------------------------
#define NTP_SERVER          "a.ntp.br"
#define GMT_OFFSET_SEC      -10800
#define DAYLIGHT_OFFSET_SEC 0

// ------------------------------------------------------------
//  Setup
// ------------------------------------------------------------
void setup() {
    Serial.begin(115200);
    delay(1000);

    #if USAR_GPRS
        Serial.println("FarmaIoT v1.5 — Modo GPRS (SIM800L)");
        Serial.println("Operadoras suportadas: Claro, Vivo, TIM, Oi");
    #else
        Serial.println("FarmaIoT v1.5 — Modo WiFi");
    #endif

    // Modbus sempre inicializa primeiro
    modbusSetup();

    #if USAR_GPRS
        sim800Setup();   // inicializa SIM800L e conecta GPRS
        setupAWS();      // configura NTP via celular
    #else
        connectToWiFi();
        setupTime();
        setupAWS();
        connectToAWS();
    #endif

    Serial.println("Setup concluido. Iniciando ciclos de publicacao...");
}

// ------------------------------------------------------------
//  Loop principal
// ------------------------------------------------------------
void loop() {
    static unsigned long lastPublishTime   = 0;
    static unsigned long lastReconnectTime = 0;
    unsigned long currentTime = millis();

    // Reconexao de conectividade
    #if USAR_GPRS
        if (!sim800_gprs_ok) {
            if (currentTime - lastReconnectTime >= RECONNECT_DELAY) {
                lastReconnectTime = currentTime;
                connectToAWS();
            }
        }
    #else
        if (WiFi.status() != WL_CONNECTED) {
            if (currentTime - lastReconnectTime >= RECONNECT_DELAY) {
                lastReconnectTime = currentTime;
                connectToWiFi();
            }
        }
        if (!mqttClient.connected()) {
            if (currentTime - lastReconnectTime >= RECONNECT_DELAY) {
                lastReconnectTime = currentTime;
                connectToAWS();
            }
        }
        mqttClient.loop();
    #endif

    // Executa setpoint pendente IMEDIATAMENTE (sem aguardar 60s)
    if (modbus_sp_pendente) {
        modbusWriteSetpoint(modbus_sp_novo);
        modbus_sp_pendente = false;
    }

    // Publica dados no intervalo definido
    if (currentTime - lastPublishTime >= PUBLISH_INTERVAL) {
        publishData();
        lastPublishTime = currentTime;
    }
}
