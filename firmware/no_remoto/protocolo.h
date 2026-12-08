#pragma once
/*
 ================================================================
   PROTOCOLO LoRa - CONTROLE DE NIVEL (no da bomba <-> no remoto)

   ESTE ARQUIVO E IDENTICO NAS PASTAS no_bomba/ E no_remoto/.
   Se alterar um, copie para o outro e grave as DUAS placas.
 ================================================================
*/

#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>

// ================================================================
// RADIO (Brasil: faixa de 915 a 928 MHz)
// ================================================================

#define LORA_FREQ_HZ       915000000UL
#define LORA_BW_HZ         125000UL
#define LORA_SF            7
#define LORA_CR            5        // 4/5
#define LORA_SYNC_WORD     0x12     // rede privada
#define LORA_PREAMBULO     8
#define LORA_TCXO_V        1.8f     // TCXO do Heltec V3

// Bancada: potencia baixa. Para distancias maiores, ate 22 dBm.
// NUNCA ligue a placa sem a antena LoRa conectada.
#define LORA_POTENCIA_DBM  2

// Identifica o par de placas. Troque se houver outro sistema igual por perto.
#define REDE_ID            0x4E56

// Mude sempre que alterar o formato de algum pacote.
#define PROTOCOLO_VERSAO   1

// ================================================================
// PINOS INTERNOS - HELTEC WIFI LORA 32 V3 (ESP32-S3 + SX1262)
// ================================================================

#define LORA_NSS   8
#define LORA_SCK   9
#define LORA_MOSI  10
#define LORA_MISO  11
#define LORA_RST   12
#define LORA_BUSY  13
#define LORA_DIO1  14

#define OLED_SDA   17
#define OLED_SCL   18
#define OLED_RST   21
#define PIN_VEXT   36   // LOW = liga a alimentacao do OLED

// ================================================================
// TIPOS DE PACOTE E COMANDOS
// ================================================================

enum TipoPacote : uint8_t
{
  PKT_TELEMETRIA = 1,   // bomba -> remoto, 1x por segundo
  PKT_CONFIG     = 2,   // bomba -> remoto, a cada 10 s e apos mudancas
  PKT_COMANDO    = 3,   // remoto -> bomba
  PKT_ACK        = 4,   // bomba -> remoto, resposta a um comando
  PKT_HEARTBEAT  = 5    // remoto -> bomba, a cada 5 s
};

enum CodigoComando : uint8_t
{
  CMD_SETPOINT       = 1,   // v[0] = setpoint (%)
  CMD_MODO           = 2,   // v[0] = 1 automatico, 0 manual
  CMD_MANUAL         = 3,   // v[0] = potencia manual (%)
  CMD_PARAR          = 4,   // manual + 0 %
  CMD_CAL_CHEIO      = 5,
  CMD_CAL_VAZIO      = 6,
  CMD_CAPACIDADE     = 7,   // v[0] = mL
  CMD_NIVEL_MAX      = 8,   // v[0] = %
  CMD_PID            = 9,   // kp, ki, kd, pwmMin, pwmMax, zona
  CMD_INICIAR_VAZAO  = 10,  // v[0] = segundos
  CMD_CALIBRAR_VAZAO = 11,  // v[0] = mL coletados
  CMD_PROTECAO_SECO  = 12,  // v[0] = limiar (A), v[1] = tempo (s)
  CMD_RECONHECER     = 13   // limpa alarme de bomba a seco e parada local
};

// Bits do campo "flags" da telemetria
#define FL_SENSOR_OK     (1u << 0)
#define FL_ALARME_NIVEL  (1u << 1)
#define FL_TESTE_ATIVO   (1u << 2)
#define FL_MODO_AUTO     (1u << 3)
#define FL_VESC_OK       (1u << 4)
#define FL_ALARME_SECO   (1u << 5)
#define FL_PARADA_LOCAL  (1u << 6)
#define FL_REMOTO_OK     (1u << 7)

// ================================================================
// ESTRUTURAS (empacotadas, little-endian nos dois lados)
// ================================================================

struct __attribute__((packed)) Cabecalho
{
  uint16_t rede;
  uint8_t  versao;
  uint8_t  tipo;
  uint8_t  seq;
};

// Valores inteiros escalonados para reduzir o tempo no ar.
// Ex.: nivel_x100 = 4537 -> 45,37 %
struct __attribute__((packed)) PacoteTelemetria
{
  Cabecalho cab;

  uint16_t flags;

  uint16_t nivel_x100;         // %
  uint16_t distancia_x10;      // mm
  uint16_t bomba_x10;          // % aplicado ao motor
  uint16_t setpoint_x10;       // %
  uint16_t manual_x10;         // % do modo manual

  float    pidP;
  float    pidI;
  float    pidD;
  uint16_t saidaPID_x10;       // %

  uint16_t vazaoEst_x1000;     // L/min
  uint16_t distIni_x10;        // mm
  uint16_t distFim_x10;        // mm
  uint16_t queda_x10;          // mm
  uint16_t vazaoMedida_x1000;  // L/min

  uint16_t vescTensao_x100;    // V
  int16_t  vescIMotor_x100;    // A
  int16_t  vescIEntrada_x100;  // A
  int16_t  vescTempFet_x10;    // graus C
  int16_t  vescDuty_x1000;     // -1000 a 1000
  uint8_t  vescFalha;          // mc_fault_code do VESC

  int8_t   rssiRemoto;         // dBm do ultimo pacote do remoto, visto pela bomba
  uint32_t uptime_s;
};

struct __attribute__((packed)) PacoteConfig
{
  Cabecalho cab;

  float kp;
  float ki;
  float kd;
  float pwmMin;
  float pwmMax;
  float zona;

  float capacidadeML;
  float nivelMax;
  float cheioMM;
  float vazioMM;
  float fatorMLporMM;

  float secoLimiarA;
  float secoTempoS;
};

struct __attribute__((packed)) PacoteComando
{
  Cabecalho cab;
  uint8_t   cmd;
  float     v[6];
};

struct __attribute__((packed)) PacoteAck
{
  Cabecalho cab;       // cab.seq = seq do comando que esta sendo respondido
  uint8_t   ok;        // 1 = executado, 0 = recusado
  char      texto[28];
};

static_assert(sizeof(PacoteTelemetria) <= 255, "telemetria grande demais");
static_assert(sizeof(PacoteConfig)     <= 255, "config grande demais");

// ================================================================
// AUXILIARES
// ================================================================

static inline void preencherCabecalho(Cabecalho& c, uint8_t tipo, uint8_t seq)
{
  c.rede   = REDE_ID;
  c.versao = PROTOCOLO_VERSAO;
  c.tipo   = tipo;
  c.seq    = seq;
}

static inline uint16_t paraU16(float valor, float escala)
{
  float x = valor * escala;

  if(!(x > 0.0f))   return 0;      // tambem trata NaN
  if(x > 65535.0f)  return 65535;

  return (uint16_t)(x + 0.5f);
}

static inline int16_t paraS16(float valor, float escala)
{
  float x = valor * escala;

  if(isnan(x))       return 0;
  if(x > 32767.0f)   return 32767;
  if(x < -32768.0f)  return -32768;

  return (int16_t)lroundf(x);
}

// ================================================================
// ENLACE LoRa (nao bloqueante, por interrupcao no DIO1)
// ================================================================

static SX1262 g_radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);

static volatile bool g_flagRadio = false;

static void IRAM_ATTR isrRadio()
{
  g_flagRadio = true;
}

class EnlaceLoRa
{
public:

  float rssi = 0;
  float snr  = 0;

  int16_t iniciar()
  {
    SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);

#if RADIOLIB_VERSION_MAJOR >= 8
    // RadioLib 8.x: configuracao por estrutura, frequencias em Hz
    ConfigLoRa_t cfg;
    cfg.frequency       = LORA_FREQ_HZ;
    cfg.bandwidth       = LORA_BW_HZ;
    cfg.spreadingFactor = LORA_SF;
    cfg.codingRate      = LORA_CR;
    cfg.syncWord        = LORA_SYNC_WORD;
    cfg.power           = LORA_POTENCIA_DBM;
    cfg.preambleLength  = LORA_PREAMBULO;

    g_radio.tcxoVoltage     = Voltage1V8;
    g_radio.useRegulatorLDO = false;

    int16_t estado = g_radio.begin(cfg);
#else
    // RadioLib 7.x e anteriores: frequencia em MHz, banda em kHz
    int16_t estado = g_radio.begin(
      LORA_FREQ_HZ / 1000000.0f,
      LORA_BW_HZ / 1000.0f,
      LORA_SF,
      LORA_CR,
      LORA_SYNC_WORD,
      LORA_POTENCIA_DBM,
      LORA_PREAMBULO,
      LORA_TCXO_V,
      false
    );
#endif

    if(estado != RADIOLIB_ERR_NONE)
    {
      return estado;
    }

    g_radio.setDio2AsRfSwitch(true);   // chave de RF do Heltec V3 no DIO2
    g_radio.setDio1Action(isrRadio);

    transmitindo = false;
    g_flagRadio  = false;

    return g_radio.startReceive();
  }

  bool ocupado()
  {
    return transmitindo;
  }

  // Inicia uma transmissao. Retorna false se o radio estiver ocupado.
  bool enviar(const void* dados, size_t tamanho)
  {
    if(transmitindo)
    {
      return false;
    }

    int16_t estado = g_radio.startTransmit((uint8_t*)dados, tamanho);

    if(estado != RADIOLIB_ERR_NONE)
    {
      g_radio.startReceive();
      return false;
    }

    transmitindo = true;
    inicioTx     = millis();

    return true;
  }

  // Chamar em todo loop. Retorna o tamanho do pacote recebido (0 se nada).
  int processar(uint8_t* buffer, size_t maximo)
  {
    // Protecao: interrupcao de fim de transmissao perdida
    if(transmitindo && millis() - inicioTx > 3000)
    {
      g_radio.finishTransmit();
      transmitindo = false;
      g_flagRadio  = false;
      g_radio.startReceive();
      return 0;
    }

    if(!g_flagRadio)
    {
      return 0;
    }

    g_flagRadio = false;

    if(transmitindo)
    {
      g_radio.finishTransmit();
      transmitindo = false;
      g_radio.startReceive();
      return 0;
    }

    size_t tamanho = g_radio.getPacketLength();

    if(tamanho == 0 || tamanho > maximo)
    {
      g_radio.startReceive();
      return 0;
    }

    int16_t estado = g_radio.readData(buffer, tamanho);

    rssi = g_radio.getRSSI();
    snr  = g_radio.getSNR();

    g_radio.startReceive();

    if(estado != RADIOLIB_ERR_NONE)
    {
      return 0;   // CRC invalido etc.
    }

    return (int)tamanho;
  }

private:

  bool          transmitindo = false;
  unsigned long inicioTx     = 0;
};
