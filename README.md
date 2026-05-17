# FarmaIoT

Sistema de monitoramento e controle de temperatura para farmácias, desenvolvido como Trabalho de Conclusão de Curso (TCC).

Um ESP32 lê a temperatura de um controlador Novus C754 via Modbus RTU/RS485 e publica os dados na AWS a cada 60 segundos. Um dashboard web exibe o histórico e permite alterar o setpoint remotamente.

---

## Arquitetura

```
[Controlador Novus C754]
        │ RS485 / Modbus RTU
        ▼
    [ESP32]
        │
        ├─ Modo WiFi ──► MQTT/TLS (porta 8883) ──► AWS IoT Core
        │                                                │
        └─ Modo GPRS ──► HTTP POST ──► API Gateway ─────┘
                         (SIM800L)                       │
                                                    Lambda + DynamoDB
                                                         │
                                              [Dashboard Web] ◄── API Gateway ◄── Cognito Auth
```

**Modos de conectividade** (selecionado por flag em `secrets.h`):

| Modo | Tecnologia | Quando usar |
|------|-----------|-------------|
| `USAR_GPRS false` | WiFi + MQTT/TLS direto no IoT Core | Rede WiFi disponível |
| `USAR_GPRS true` | GPRS via SIM800L + HTTP para API Gateway | Sem WiFi (farmácias sem infra de TI) |

---

## Hardware

### Componentes

| Componente | Função |
|---|---|
| ESP32 (qualquer variante 38 pinos) | Microcontrolador principal |
| Novus C754 | Controlador de temperatura (RS485 Modbus RTU) |
| Módulo MAX485 | Transceiver RS485 |
| SIM800L | Módulo GPRS (modo sem WiFi) |
| LM2596 | Regulador de tensão para o SIM800L (ajustar para **4,0 V**) |
| 2x Capacitor 1000 µF | Estabilização do SIM800L (em paralelo no VCC/GND) |

### Pinagem

**ESP32 → MAX485 (Modbus RS485)**

| ESP32 | MAX485 | Novus C754 |
|-------|--------|-----------|
| GPIO 4 | DE + RE | — |
| GPIO 16 (RX2) | RO | — |
| GPIO 17 (TX2) | DI | — |
| — | A / B | Borne 17 (D+) / Borne 18 (D−) |

**ESP32 → SIM800L (apenas modo GPRS)**

| ESP32 | SIM800L |
|-------|---------|
| GPIO 26 (TX1) | RX |
| GPIO 27 (RX1) | TX |
| GND | GND |
| LM2596 (4,0 V) | VCC |

> **Atenção:** 5 V danifica o slot do SIM. Use o LM2596 regulado para exatamente 4,0 V.

### Configuração do Novus C754

No menu `ConF` do controlador:

```
Addr = 1
bAud = 19.2  (19200 bps)
PAr  = oFF
```

---

## Estrutura do projeto

```
TCC-farmaiot/
├── farmaiot-esp32/
│   ├── farmaiot_V1.5.ino   # Loop principal e setup
│   ├── aws_iot.ino          # Comunicação WiFi/GPRS com a AWS
│   ├── modbus.ino           # Leitura/escrita Modbus RTU no C754
│   ├── sim800l.ino          # Conectividade GPRS via SIM800L
│   ├── secrets.h            # ⚠ CREDENCIAIS — não versionado (ver .gitignore)
│   └── secrets.h.example    # Template de configuração
│
└── farmaiot-web/
    ├── index.html
    ├── css/style.css
    ├── js/
    │   ├── auth.js          # Autenticação Cognito
    │   ├── dashboard.js     # Dashboard e gráficos
    │   ├── config.js        # ⚠ CREDENCIAIS — não versionado (ver .gitignore)
    │   └── config.example.js # Template de configuração
    └── lampda/
        ├── lambda_function.py   # Lambda: leitura de dados (GET)
        └── lambda_comandos.py   # Lambda: envio de comandos (POST)
```

---

## Serviços AWS utilizados

| Serviço | Uso |
|---|---|
| **IoT Core** | Broker MQTT (modo WiFi), topics `farmaiot/dados` e `farmaiot/comandos` |
| **API Gateway** | Endpoints HTTP para o dashboard e para o ESP32 (modo GPRS) |
| **Lambda** | `lambda_function.py` (leitura DynamoDB) e `lambda_comandos.py` (publica no IoT Core) |
| **DynamoDB** | Tabela `farmaiot-dados` (PK: `device`, SK: `timestamp`) |
| **Cognito** | Autenticação do dashboard web |

---

## Configuração

### 1. Firmware (ESP32)

Copie o template e preencha com suas credenciais:

```bash
cp farmaiot-esp32/secrets.h.example farmaiot-esp32/secrets.h
```

Edite `secrets.h`:

```c
// Modo de conectividade
#define USAR_GPRS  true   // true = GPRS (SIM800L) | false = WiFi

// WiFi (apenas se USAR_GPRS = false)
#define WIFI_SSID     "nome_da_sua_rede"
#define WIFI_PASSWORD "senha_da_sua_rede"

// AWS IoT Core
#define THINGNAME         "nome-do-seu-thing"
#define AWS_IOT_ENDPOINT  "xxxxxxxxxxxx-ats.iot.sa-east-1.amazonaws.com"

// Certificados TLS (obter no console AWS IoT Core > Security > Certificates)
static const char AWS_CERT_CA[]      PROGMEM = R"EOF(...)EOF";
static const char AWS_CERT_CLIENT[]  PROGMEM = R"EOF(...)EOF";
static const char AWS_CERT_PRIVATE[] PROGMEM = R"EOF(...)EOF";

// API Gateway / Lambda URL (apenas se USAR_GPRS = true)
#define API_HOST  "xxxxxxxx.lambda-url.sa-east-1.on.aws"
```

#### Onde obter os certificados

1. Acesse **AWS Console → IoT Core → Security → Certificates**
2. Crie um novo certificado (ou use um existente)
3. Faça download de:
   - `AmazonRootCA1.pem` → `AWS_CERT_CA`
   - `*-certificate.pem.crt` → `AWS_CERT_CLIENT`
   - `*-private.pem.key` → `AWS_CERT_PRIVATE`
4. Associe a policy e o Thing ao certificado

#### Bibliotecas necessárias (Arduino Library Manager)

- **ArduinoJson** (Benoit Blanchon)
- **ModbusMaster** (Doc Walker)
- **PubSubClient** (Nick O'Leary) — apenas modo WiFi

#### Como gravar

1. Abra a pasta `farmaiot-esp32/` no **Arduino IDE** (abre todas as abas automaticamente)
2. Selecione a placa: **ESP32 Dev Module** (ou equivalente)
3. Compile e grave

---

### 2. Dashboard Web

Copie o template e preencha:

```bash
cp farmaiot-web/js/config.example.js farmaiot-web/js/config.js
```

Edite `config.js`:

```js
const CONFIG = {
  cognito: {
    UserPoolId: 'sa-east-1_XXXXXXXXX',      // AWS Console → Cognito → User Pools
    ClientId:   'XXXXXXXXXXXXXXXXXXXXXXXXXX', // App clients do User Pool
    region:     'sa-east-1'
  },
  api: {
    url:      'https://XXXXXXXXXX.execute-api.sa-east-1.amazonaws.com/default/farmaiot-get-dados',
    comandos: 'https://XXXXXXXXXX.execute-api.sa-east-1.amazonaws.com/default/farmaiot-comandos'
  }
};
```

O dashboard é uma SPA estática — basta abrir `index.html` no navegador ou hospedar em qualquer servidor (S3 Static Website, GitHub Pages, etc.).

---

### 3. Funções Lambda

As duas funções em `farmaiot-web/lampda/` são implantadas diretamente no AWS Lambda:

| Arquivo | Evento | Método |
|---|---|---|
| `lambda_function.py` | API Gateway (GET `/farmaiot-get-dados`) | Consulta DynamoDB |
| `lambda_comandos.py` | API Gateway (POST `/farmaiot-comandos`) | Publica no IoT Core |

**Permissões necessárias (IAM Role das Lambdas):**
- `dynamodb:Query` na tabela `farmaiot-dados`
- `iot:Publish` no tópico `farmaiot/comandos`

---

## Formato das mensagens

**Dados publicados pelo ESP32** (tópico `farmaiot/dados` / POST à Lambda):

```json
{
  "device":      "farmaiot-esp32",
  "timestamp":   "2026-05-17T14:30:00.000Z",
  "temperatura": 25.3,
  "setpoint":    22.0,
  "fonte":       "modbus_real",
  "status":      "ok"
}
```

**Comando de setpoint** (tópico `farmaiot/comandos` / POST ao endpoint de comandos):

```json
{
  "comando": "setpoint",
  "valor":   25.0
}
```

> O valor deve estar entre **15 °C e 60 °C**.

---

## Operadoras GPRS suportadas (modo SIM800L)

A detecção de operadora é automática (por nome textual e código MCC+MNC):

| Operadora | APN |
|---|---|
| Claro | `claro.com.br` |
| Vivo | `zap.vivo.com.br` |
| TIM | `timbrasil.com.br` |
| Oi | `gprs.oi.com.br` |

---

## Autor

**Matheus dos Santos Bueno** — TCC, 2026
