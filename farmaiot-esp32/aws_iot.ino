// ============================================================
//  aws_iot.ino — Comunicacao com AWS IoT Core
//  FarmaIoT MVP v1.5
//  Autor: Matheus dos Santos Bueno
//
//  Modo WiFi:  MQTT/TLS direto no AWS IoT Core (porta 8883)
//  Modo GPRS:  HTTP POST via API Gateway + API Key
//              (SIM800L nao suporta TLS 1.2 para MQTT direto)
// ============================================================

// Declaracoes externas (modbus.ino)
extern bool  modbusRead();
extern float modbus_pv;
extern float modbus_sp;
extern bool  modbus_pv_ok;
extern bool  modbus_sp_ok;

// ============================================================
//  MODO WiFi
// ============================================================
#if !USAR_GPRS

WiFiClientSecure wifiClient;
PubSubClient     mqttClient(wifiClient);

void setupAWS() {
    wifiClient.setCACert(AWS_CERT_CA);
    wifiClient.setCertificate(AWS_CERT_CLIENT);
    wifiClient.setPrivateKey(AWS_CERT_PRIVATE);
    mqttClient.setServer(AWS_IOT_ENDPOINT, AWS_IOT_PORT);
    mqttClient.setCallback(messageCallback);
    Serial.println("[AWS] Modo WiFi configurado.");
}

void connectToWiFi() {
    Serial.printf("[WiFi] Conectando a: %s\n", WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED &&
           millis() - start < WIFI_TIMEOUT) {
        delay(500); Serial.print(".");
    }
    Serial.println();
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[WiFi] Falha! Reiniciando...");
        delay(2000); ESP.restart();
    }
    Serial.printf("[WiFi] Conectado! IP: %s | RSSI: %d dBm\n",
        WiFi.localIP().toString().c_str(), WiFi.RSSI());
}

void setupTime() {
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
    Serial.print("[NTP] Sincronizando");
    time_t now = 0;
    while (now < 24 * 3600) { delay(100); now = time(nullptr); }
    Serial.println(" OK!");
}

void connectToAWS() {
    while (!mqttClient.connected()) {
        Serial.println("[AWS] Conectando ao broker MQTT...");
        if (mqttClient.connect(THINGNAME)) {
            mqttClient.subscribe(AWS_IOT_TOPIC_SUB);
            Serial.printf("[AWS] Conectado! Inscrito em: %s\n",
                          AWS_IOT_TOPIC_SUB);
        } else {
            Serial.printf("[AWS] Falha (estado=%d). Tentando em 5s...\n",
                          mqttClient.state());
            delay(RECONNECT_DELAY);
        }
    }
}

void publishData() {
    bool leituraOk = modbusRead();

    // Timestamp via NTP
    time_t now; time(&now);
    struct tm timeinfo;
    gmtime_r(&now, &timeinfo);
    char timestamp[30];
    strftime(timestamp, sizeof(timestamp),
             "%Y-%m-%dT%H:%M:%S.000Z", &timeinfo);

    StaticJsonDocument<256> jsonDoc;
    jsonDoc["device"]    = THINGNAME;
    jsonDoc["timestamp"] = timestamp;
    if (leituraOk) {
        jsonDoc["temperatura"] = modbus_pv;
        jsonDoc["setpoint"]    = modbus_sp_ok ? modbus_sp : (float)-99.0;
        jsonDoc["fonte"]       = "modbus_real";
        jsonDoc["status"]      = modbus_sp_ok ? "ok" : "sp_erro";
    } else {
        jsonDoc["temperatura"] = (float)-99.0;
        jsonDoc["setpoint"]    = (float)-99.0;
        jsonDoc["fonte"]       = "modbus_real";
        jsonDoc["status"]      = "erro_leitura";
    }

    char jsonBuffer[512];
    serializeJson(jsonDoc, jsonBuffer);

    if (mqttClient.publish(AWS_IOT_TOPIC_PUB, jsonBuffer)) {
        Serial.println("[AWS] Publicado com sucesso!");
        Serial.println(jsonBuffer);
    } else {
        Serial.println("[AWS] Falha ao publicar!");
    }
}

void messageCallback(char* topic, byte* payload, unsigned int length) {
    char message[length + 1];
    memcpy(message, payload, length);
    message[length] = '\0';
    Serial.printf("[AWS] Comando recebido: %s\n", message);

    StaticJsonDocument<200> doc;
    if (deserializeJson(doc, message)) return;

    const char* comando = doc["comando"] | "nenhum";
    if (strcmp(comando, "setpoint") == 0) {
        float novoSP = doc["valor"] | -1.0f;
        if (novoSP >= 15.0 && novoSP <= 60.0) {
            modbus_sp_novo     = novoSP;
            modbus_sp_pendente = true;
            Serial.printf("[AWS] Novo SP agendado: %.1f graus\n", novoSP);
        } else {
            Serial.printf("[AWS] SP %.1f fora do range. Ignorado.\n", novoSP);
        }
    }
}

// ============================================================
//  MODO GPRS
// ============================================================
#else

// Declaracoes externas (sim800l.ino)
extern bool   sim800_gprs_ok;
extern void   sim800Reconnect();
extern String sim800GetTimestamp();
extern bool   sim800IsGPRSOk();
extern bool   sim800HttpPost(const char*, const char*, int, const char*);
extern bool   sim800NTPSync();
extern String simSend(String cmd, int timeout);  // adicione esta linha
extern HardwareSerial sim800; 


void setupAWS() {
    Serial.println("[AWS] Modo GPRS configurado.");
    sim800NTPSync();
    
    // ---- TESTE TEMPORARIO ----
    Serial.println("[TESTE] Testando httpbin.org...");
    simSend("AT+HTTPINIT", 2000);
    simSend("AT+HTTPPARA=\"CID\",1", 2000);
    simSend("AT+HTTPPARA=\"URL\",\"http://httpbin.org/post\"", 2000);
    simSend("AT+HTTPPARA=\"CONTENT\",\"application/json\"", 2000);
    simSend("AT+HTTPPARA=\"REDIR\",1", 2000);
    simSend("AT+HTTPDATA=15,5000", 5000);
    delay(500);
    sim800.print("{\"teste\":\"ok\"}");
    delay(500);
    simSend("AT+HTTPACTION=1", 15000);
    delay(3000);  // aguarda resposta completa
    simSend("AT+HTTPREAD", 5000);
    simSend("AT+HTTPTERM", 2000);
    delay(2000);  // aguarda fechamento completo
    // ---- FIM DO TESTE ----

    Serial.println("[AWS] Pronto para publicar via API Gateway.");
}

void connectToAWS() {
    if (!sim800IsGPRSOk()) {
        Serial.println("[AWS] GPRS perdido. Reconectando...");
        sim800Reconnect();
    } else {
        Serial.println("[AWS] GPRS OK.");
    }
}

void publishData() {
    bool leituraOk = modbusRead();
    String timestamp = sim800GetTimestamp();

    StaticJsonDocument<256> jsonDoc;
    jsonDoc["device"]    = THINGNAME;
    jsonDoc["timestamp"] = timestamp;
    if (leituraOk) {
        jsonDoc["temperatura"] = modbus_pv;
        jsonDoc["setpoint"]    = modbus_sp_ok ? modbus_sp : (float)-99.0;
        jsonDoc["fonte"]       = "modbus_real";
        jsonDoc["status"]      = modbus_sp_ok ? "ok" : "sp_erro";
    } else {
        jsonDoc["temperatura"] = (float)-99.0;
        jsonDoc["setpoint"]    = (float)-99.0;
        jsonDoc["fonte"]       = "modbus_real";
        jsonDoc["status"]      = "erro_leitura";
    }

    char jsonBuffer[512];
    serializeJson(jsonDoc, jsonBuffer);

    bool ok = sim800HttpPost(API_HOST, API_PATH_DADOS,
                             API_PORT_HTTP, jsonBuffer);
    if (ok) {
        Serial.println("[AWS] Publicado via GPRS!");
        Serial.println(jsonBuffer);
    } else {
        Serial.println("[AWS] Falha ao publicar via GPRS.");
    }
}

// Nao utilizado no modo GPRS
void messageCallback(char* t, byte* p, unsigned int l) {}

#endif
