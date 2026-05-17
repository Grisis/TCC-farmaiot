// ============================================================
//  sim800l.ino — Conectividade GPRS via SIM800L
//  FarmaIoT MVP v1.5
//  Autor: Matheus dos Santos Bueno
//
//  Hardware validado em campo:
//    Módulo   : SIM800L
//    Chip SIM : Claro pré-pago (dados móveis habilitados)
//    Antena   : SMA com cabo IPEX/U.FL
//    Regulador: LM2596 ajustado para 4.0V
//    Capacit. : 2x 1000uF em paralelo no VCC/GND do SIM800L
//
//  Pinagem ESP32 → SIM800L:
//    GPIO26 (TX1) → RX SIM800L
//    GPIO27 (RX1) ← TX SIM800L
//    GND          → GND SIM800L
//    LM2596 4.0V  → VCC SIM800L
//
//  Problemas documentados e resolvidos:
//  - 5V danifica o slot do SIM → usar LM2596 em 4.0V
//  - Reinicio durante GPRS    → 2x 1000uF em paralelo
//  - IP 0.0.0.0               → AT+CGATT=1 antes do SAPBR
//  - Operadora por nome/codigo → deteccao dupla implementada
// ============================================================

#ifdef USAR_GPRS
#if USAR_GPRS

#include <HardwareSerial.h>

// ---- Pinos ----
#define SIM800_TX_PIN  26   // ESP32 TX1 → SIM800L RX
#define SIM800_RX_PIN  27   // ESP32 RX1 ← SIM800L TX
#define SIM800_BAUD    9600

// ---- Serial dedicada ao SIM800L ----
HardwareSerial sim800(1);

// ---- Status global ----
bool   sim800_gprs_ok = false;
String sim800_ip      = "";

// ---- APNs por operadora ----
struct APN { const char* operadora; const char* apn; const char* usuario; const char* senha; };
const APN APNS[] = {
    {"Claro", "claro.com.br",       "claro", "claro"},
    {"Vivo",  "zap.vivo.com.br",    "vivo",  "vivo" },
    {"TIM",   "timbrasil.com.br",   "tim",   "tim"  },
    {"Oi",    "gprs.oi.com.br",     "oi",    "oi"   }
};

// ---- Codigos MCC+MNC por operadora ----
struct OpInfo { const char* codigo; const char* nome; };
const OpInfo OP_LISTA[] = {
    {"72406","Vivo"}, {"72410","Vivo"}, {"72411","Vivo"},
    {"72405","Claro"},{"72412","Claro"},
    {"72402","TIM"},  {"72404","TIM"},
    {"72416","Oi"},   {"72431","Oi"}
};

// ------------------------------------------------------------
//  simSend() — envia comando AT e aguarda resposta
// ------------------------------------------------------------
String simSend(String cmd, int timeout = 2000) {
    sim800.println(cmd);
    Serial.print("[SIM] >> "); Serial.println(cmd);
    String response = "";
    long start = millis();
    while (millis() - start < timeout) {
        while (sim800.available()) response += (char)sim800.read();
    }
    response.trim();
    if (response.length() > 0) {
        Serial.print("[SIM] << "); Serial.println(response);
    }
    return response;
}

// ------------------------------------------------------------
//  sim800DetectaOperadora() — detecta por nome OU codigo
// ------------------------------------------------------------
String sim800DetectaOperadora() {
    String cops = simSend("AT+COPS?", 3000);

    // Tenta por nome textual primeiro
    if (cops.indexOf("Claro") != -1) return "Claro";
    if (cops.indexOf("Vivo")  != -1) return "Vivo";
    if (cops.indexOf("TIM")   != -1) return "TIM";
    if (cops.indexOf("Oi")    != -1) return "Oi";

    // Tenta por codigo numerico
    for (int i = 0; i < 9; i++) {
        if (cops.indexOf(OP_LISTA[i].codigo) != -1) {
            return String(OP_LISTA[i].nome);
        }
    }
    return "";
}

// ------------------------------------------------------------
//  sim800Setup() — inicializa modulo e conecta GPRS
// ------------------------------------------------------------
void sim800Setup() {
    sim800.begin(SIM800_BAUD, SERIAL_8N1, SIM800_RX_PIN, SIM800_TX_PIN);

    // Aguarda boot completo do modulo (validado em campo: 15s)
    Serial.println("[SIM] Aguardando boot do SIM800L (15s)...");
    delay(15000);

    Serial.println("[SIM] Inicializando SIM800L...");

    // Testa comunicacao
    int tentativas = 0;
    while (simSend("AT").indexOf("OK") == -1 && tentativas < 10) {
        tentativas++;
        Serial.printf("[SIM] AT tentativa %d/10...\n", tentativas);
        delay(1000);
    }
    if (tentativas >= 10) {
        Serial.println("[SIM] ERRO: SIM800L nao responde. Verifique cabeamento.");
        return;
    }

    simSend("ATE0"); // desativa echo

    // Verifica chip SIM
    Serial.println("[SIM] Verificando chip SIM...");
    String cpin = simSend("AT+CPIN?", 3000);
    if (cpin.indexOf("READY") == -1) {
        Serial.println("[SIM] ERRO: Chip SIM nao detectado!");
        Serial.println("[SIM] Verifique: chip inserido, dados moveis habilitados.");
        return;
    }
    Serial.println("[SIM] Chip SIM OK!");

    // Aguarda registro na rede
    Serial.println("[SIM] Aguardando registro na rede...");
    bool registrado = false;
    for (int i = 0; i < 15; i++) {
        String creg = simSend("AT+CREG?", 2000);
        if (creg.indexOf("0,1") != -1 || creg.indexOf("0,5") != -1) {
            Serial.println("[SIM] Registrado na rede!");
            registrado = true;
            break;
        }
        Serial.printf("[SIM] Tentativa %d/15 - aguardando...\n", i + 1);
        delay(3000);
    }
    if (!registrado) {
        Serial.println("[SIM] ERRO: Nao registrou na rede!");
        return;
    }

    // Qualidade do sinal
    simSend("AT+CSQ");

    // Detecta operadora e seleciona APN
    Serial.println("[SIM] Detectando operadora...");
    String operadora = sim800DetectaOperadora();

    String apn = "", usuario = "", senha = "";
    for (int i = 0; i < 4; i++) {
        if (operadora == APNS[i].operadora) {
            apn      = APNS[i].apn;
            usuario  = APNS[i].usuario;
            senha    = APNS[i].senha;
            break;
        }
    }

    if (apn == "") {
        Serial.println("[SIM] ERRO: Operadora nao reconhecida!");
        return;
    }

    Serial.printf("[SIM] Operadora: %s | APN: %s\n",
                  operadora.c_str(), apn.c_str());

    // Configura e abre GPRS
    sim800ConnectGPRS(apn, usuario, senha);
}

// ------------------------------------------------------------
//  sim800ConnectGPRS() — abre conexao de dados GPRS
//  Usa AT+SAPBR (metodo validado em campo com chip Claro)
// ------------------------------------------------------------
void sim800ConnectGPRS(String apn, String usuario, String senha) {
    Serial.println("[SIM] Conectando GPRS...");
    sim800_gprs_ok = false;

    // Fecha conexao anterior se houver
    simSend("AT+SAPBR=0,1", 3000);
    delay(1000);

    // Configura APN
    simSend("AT+SAPBR=3,1,\"Contype\",\"GPRS\"");
    simSend("AT+SAPBR=3,1,\"APN\",\""  + apn     + "\"");
    simSend("AT+SAPBR=3,1,\"USER\",\"" + usuario  + "\"");
    simSend("AT+SAPBR=3,1,\"PWD\",\""  + senha     + "\"");

    // Forca anexo GPRS — necessario com chips pre-pagos Claro
    simSend("AT+CGATT=1", 5000);
    delay(2000);

    // Abre conexao de dados
    simSend("AT+SAPBR=1,1", 10000);
    delay(5000); // aguarda atribuicao de IP

    // Verifica IP — tenta ate 3 vezes
    String ip = "";
    for (int i = 0; i < 3; i++) {
        String resp = simSend("AT+SAPBR=2,1", 2000);
        if (resp.indexOf("0.0.0.0") == -1 && resp.indexOf("ERROR") == -1
            && resp.indexOf("1,1,\"") != -1) {
            // Extrai IP da resposta: +SAPBR: 1,1,"10.x.x.x"
            int ini = resp.indexOf("\"") + 1;
            int fim = resp.lastIndexOf("\"");
            ip = resp.substring(ini, fim);
            break;
        }
        Serial.printf("[SIM] IP invalido, tentativa %d/3...\n", i + 1);
        delay(3000);
    }

    if (ip.length() > 0) {
        sim800_gprs_ok = true;
        sim800_ip      = ip;
        Serial.printf("[SIM] GPRS conectado! IP: %s\n", ip.c_str());
    } else {
        Serial.println("[SIM] ERRO: IP nao obtido. Verifique cobertura e dados moveis.");
    }
}

// ------------------------------------------------------------
//  sim800IsGPRSOk() — verifica se GPRS ainda esta ativo
// ------------------------------------------------------------
bool sim800IsGPRSOk() {
    String resp = simSend("AT+SAPBR=2,1", 2000);
    return (resp.indexOf("1,1,\"") != -1 &&
            resp.indexOf("0.0.0.0") == -1);
}

// ------------------------------------------------------------
//  sim800Reconnect() — reconecta detectando operadora
// ------------------------------------------------------------
void sim800Reconnect() {
    Serial.println("[SIM] Reconectando GPRS...");
    String operadora = sim800DetectaOperadora();
    String apn = "", usuario = "", senha = "";
    for (int i = 0; i < 4; i++) {
        if (operadora == APNS[i].operadora) {
            apn     = APNS[i].apn;
            usuario = APNS[i].usuario;
            senha   = APNS[i].senha;
            break;
        }
    }
    if (apn != "") sim800ConnectGPRS(apn, usuario, senha);
}

// ------------------------------------------------------------
//  sim800NTPSync() — sincroniza horario via NTP celular
// ------------------------------------------------------------
bool sim800NTPSync() {
    simSend("AT+CNTPCID=1");
    simSend("AT+CNTP=\"a.ntp.br\",-12");
    String resp = simSend("AT+CNTP", 10000);
    if (resp.indexOf("+CNTP: 1") != -1) {
        Serial.println("[SIM] NTP sincronizado!");
        return true;
    }
    Serial.println("[SIM] NTP falhou. Usando millis() como fallback.");
    return false;
}

// ------------------------------------------------------------
//  sim800GetTimestamp() — retorna ISO8601 via relogio interno
// ------------------------------------------------------------
String sim800GetTimestamp() {
    sim800.println("AT+CCLK?");
    delay(500);
    String resp = "";
    unsigned long start = millis();
    while (millis() - start < 1500) {
        while (sim800.available()) resp += (char)sim800.read();
    }
    // Formato: +CCLK: "YY/MM/DD,HH:MM:SS-12"
    int q = resp.indexOf("\"");
    if (q == -1) {
        // Fallback: millis como string
        return String(millis());
    }
    String dt = resp.substring(q + 1, q + 18);
    return "20" + dt.substring(0,2) + "-" + dt.substring(3,5) + "-" +
           dt.substring(6,8) + "T" + dt.substring(9,17) + ".000Z";
}

// ------------------------------------------------------------
//  sim800HttpPost() — HTTP POST via AT+HTTP (SAPBR)
//  Metodo validado em campo com chip Claro
// ------------------------------------------------------------
bool sim800HttpPost(const char* host, const char* path,
                    int port, const char* body) {

    // Força fechamento de sessão anterior
    simSend("AT+HTTPTERM", 2000);
    delay(500);

    // Verifica GPRS
    if (!sim800IsGPRSOk()) {
        sim800Reconnect();
        if (!sim800_gprs_ok) return false;
    }

    simSend("AT+HTTPINIT", 2000);
    simSend("AT+HTTPPARA=\"CID\",1", 2000);

    String url = "http://" + String(host) + String(path);
    simSend("AT+HTTPPARA=\"URL\",\"" + url + "\"", 2000);
    simSend("AT+HTTPPARA=\"CONTENT\",\"application/json\"", 2000);
    simSend("AT+HTTPPARA=\"REDIR\",1", 2000);

    // Envia body
    int bodyLen = strlen(body);
    String dataCmd = "AT+HTTPDATA=" + String(bodyLen) + ",5000";
    if (simSend(dataCmd, 5000).indexOf("DOWNLOAD") == -1) {
        simSend("AT+HTTPTERM", 2000);
        return false;
    }

    sim800.print(body);
    delay(1000);

    // Executa POST e aguarda 2xx
    String acao = simSend("AT+HTTPACTION=1", 15000);
    delay(3000);
    if (acao.indexOf("+HTTPACTION: 1,20") == -1) {
        Serial.println("[SIM] HTTP POST falhou.");
        simSend("AT+HTTPTERM", 2000);
        return false;
    }

    simSend("AT+HTTPREAD", 5000);
    simSend("AT+HTTPTERM", 2000);
    delay(2000);
    return true;
}

#endif // USAR_GPRS
#endif // defined USAR_GPRS
