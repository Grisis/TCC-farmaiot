// ============================================================
//  modbus.ino — Leitura e Escrita Modbus RTU via RS485
//  FarmaIoT MVP v1.3
//  Autor: Matheus dos Santos Bueno
//
//  Controlador: Novus C754
//  Manual: Comunicação Serial RS485-MODBUS (seção 16.1)
//  Bornes C754: D+ = borne 17 | D- = borne 18
//
//  Pinagem ESP32 → MAX485:
//    GPIO4  (D4)  → DE + RE  (controle de direção)
//    GPIO16 (RX2) → RO       (recebe do RS485)
//    GPIO17 (TX2) → DI       (envia ao RS485)
//
//  Configurar no C754 (ConF):
//    Addr = 1  |  bAud = 19.2  |  PAr = oFF
//
//  Biblioteca: ModbusMaster by Doc Walker
//  Instalar via Arduino Library Manager: "ModbusMaster"
// ============================================================

#include <ModbusMaster.h>

// ---- Pinos ----
#define RS485_DE_RE_PIN  4
#define RS485_RX_PIN    16
#define RS485_TX_PIN    17

// ---- Configuração Modbus ----
#define MODBUS_BAUD  19200
#define MODBUS_ADDR  1

// ---- Registradores C754 ----
#define REG_PV        0x0000  // Process Variable (temperatura lida) — FC04
#define REG_SP        0x0001  // Setpoint — FC03 (leitura) / FC06 (escrita)
#define MODBUS_SCALE  10.0f   // C754 usa fator x10 (ex: 250 = 25.0°C)

// ---- Range permitido para o setpoint ----
#define SP_MIN  15.0f
#define SP_MAX  60.0f

// ---- Objeto ModbusMaster ----
ModbusMaster node;

// ---- Variáveis públicas ----
float modbus_pv        = 0.0;
float modbus_sp        = 0.0;
bool  modbus_pv_ok     = false;
bool  modbus_sp_ok     = false;

// ---- Flag: novo setpoint pendente de envio ao C754 ----
bool  modbus_sp_pendente = false;
float modbus_sp_novo     = 0.0;

// ------------------------------------------------------------
//  Callbacks DE/RE — ativam o transceiver MAX485
// ------------------------------------------------------------
void preTransmission()  { digitalWrite(RS485_DE_RE_PIN, HIGH); }
void postTransmission() { digitalWrite(RS485_DE_RE_PIN, LOW);  }

// ------------------------------------------------------------
//  modbusSetup() — chamar no setup() do farmaiot.ino
// ------------------------------------------------------------
void modbusSetup() {
    pinMode(RS485_DE_RE_PIN, OUTPUT);
    digitalWrite(RS485_DE_RE_PIN, LOW);

    Serial2.begin(MODBUS_BAUD, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);

    node.begin(MODBUS_ADDR, Serial2);
    node.preTransmission(preTransmission);
    node.postTransmission(postTransmission);

    Serial.println("[Modbus] Inicializado. Addr=1 | Baud=19200 | Pinos: DE/RE=4, RX=16, TX=17");
}

// ------------------------------------------------------------
//  modbusRead() — lê PV e SP do C754
//  Retorna true se PV lido com sucesso
// ------------------------------------------------------------
bool modbusRead() {
    uint8_t result;

    // --- Leitura do PV via FC04 (Input Registers) ---
    result = node.readInputRegisters(REG_PV, 1);
    if (result == node.ku8MBSuccess) {
        modbus_pv    = node.getResponseBuffer(0) / MODBUS_SCALE;
        modbus_pv_ok = true;
        Serial.printf("[Modbus] PV=%.1f°C (FC04 OK)\n", modbus_pv);
    } else {
        modbus_pv_ok = false;
        Serial.printf("[Modbus] PV erro FC04: %s\n", modbusErrorStr(result));
    }

    delay(50);

    // --- Leitura do SP via FC03 (Holding Registers) ---
    result = node.readHoldingRegisters(REG_SP, 1);
    if (result == node.ku8MBSuccess) {
        modbus_sp    = node.getResponseBuffer(0) / MODBUS_SCALE;
        modbus_sp_ok = true;
        Serial.printf("[Modbus] SP=%.1f°C (FC03 OK)\n", modbus_sp);
    } else {
        modbus_sp_ok = false;
        Serial.printf("[Modbus] SP erro FC03: %s\n", modbusErrorStr(result));
    }

    return modbus_pv_ok;
}

// ------------------------------------------------------------
//  modbusWriteSetpoint() — escreve novo SP no C754 via FC06
//  Chamado quando modbus_sp_pendente = true
// ------------------------------------------------------------
bool modbusWriteSetpoint(float valor) {
    if (valor < SP_MIN || valor > SP_MAX) {
        Serial.printf("[Modbus] SP %.1f fora do range (%.0f-%.0f°C). Ignorado.\n",
                      valor, SP_MIN, SP_MAX);
        return false;
    }

    uint16_t raw = (uint16_t)(valor * MODBUS_SCALE);
    uint8_t result = node.writeSingleRegister(REG_SP, raw);

    if (result == node.ku8MBSuccess) {
        modbus_sp    = valor;
        modbus_sp_ok = true;
        Serial.printf("[Modbus] SP escrito: %.1f°C (raw=%d) OK\n", valor, raw);
        return true;
    } else {
        Serial.printf("[Modbus] Erro ao escrever SP: %s\n", modbusErrorStr(result));
        return false;
    }
}

// ------------------------------------------------------------
//  modbusErrorStr() — decodifica código de erro para debug
// ------------------------------------------------------------
const char* modbusErrorStr(uint8_t code) {
    switch (code) {
        case ModbusMaster::ku8MBIllegalFunction:     return "Funcao ilegal (FC nao suportada)";
        case ModbusMaster::ku8MBIllegalDataAddress:  return "Endereco invalido";
        case ModbusMaster::ku8MBIllegalDataValue:    return "Valor invalido";
        case ModbusMaster::ku8MBSlaveDeviceFailure:  return "Falha no escravo";
        case ModbusMaster::ku8MBResponseTimedOut:    return "Timeout (verifique cabeamento/endereco)";
        case ModbusMaster::ku8MBInvalidCRC:          return "CRC invalido (verifique baud rate)";
        default:                                     return "Erro desconhecido";
    }
}
