/*
 ================================================================
   CONTROLE DE NIVEL - NO REMOTO (SITE + GATEWAY LoRa)
   Heltec WiFi LoRa 32 V3
 ================================================================

 Este no NAO controla nada sozinho: ele hospeda o site, recebe a
 telemetria da bomba e envia os comandos/parametros por LoRa,
 esperando a confirmacao (ACK) de cada um.

 WIFI
   SSID:  Controle_Nivel
   SENHA: 12345678
   http://192.168.4.1

 Bibliotecas: RadioLib (jgromes), U8g2 (olikraus)
 ================================================================
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

#include "protocolo.h"
#include "pagina.h"

// ================================================================
// OLED
// A tela desta placa esta quebrada: OLED desativado e sem energia
// (Vext desligado). Mude para 1 se usar uma placa com tela boa.
// ================================================================

#define USAR_OLED 0

#if USAR_OLED
#include <U8g2lib.h>
#endif

// ================================================================
// WIFI / SERVIDOR
// ================================================================

const char* WIFI_SSID  = "Controle_Nivel";
const char* WIFI_SENHA = "12345678";

WebServer  server(80);
EnlaceLoRa lora;

// Resultado da inicializacao do LoRa (sem tela, o erro aparece no site)
int16_t estadoLoRa = RADIOLIB_ERR_NONE;

#if USAR_OLED
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, OLED_RST, OLED_SCL, OLED_SDA);
#endif

// ================================================================
// ESTADO RECEBIDO DA BOMBA
// ================================================================

PacoteTelemetria telemetria;
bool             temTelemetria = false;
unsigned long    telemetriaEm  = 0;
uint8_t          ultimoSeqTelemetria = 0;
uint32_t         ultimoUptime  = 0;

float rssiTelemetria = 0;
float snrTelemetria  = 0;
float perdaPct       = 0;   // media movel da perda de pacotes

PacoteConfig config;
bool         temConfig = false;

bool          versaoErro   = false;
unsigned long versaoErroEm = 0;

#define TIMEOUT_LINK_MS 5000

// ================================================================
// COMANDOS
// ================================================================

uint8_t   seqComando = 0;
PacoteAck ultimoAck;
bool      ackRecebido = false;

#define TENTATIVAS_COMANDO  3
#define ESPERA_ACK_MS       800

#define INTERVALO_HEARTBEAT 5000
unsigned long ultimoHeartbeat = 0;

unsigned long ultimoOLED = 0;

// ================================================================
// RADIO
// ================================================================

void processarPacote(const uint8_t* buffer, int tamanho)
{
  if(tamanho < (int)sizeof(Cabecalho))
  {
    return;
  }

  Cabecalho cab;
  memcpy(&cab, buffer, sizeof(cab));

  if(cab.rede != REDE_ID)
  {
    return;
  }

  if(cab.versao != PROTOCOLO_VERSAO)
  {
    versaoErro   = true;
    versaoErroEm = millis();
    return;
  }

  switch(cab.tipo)
  {
    case PKT_TELEMETRIA:
    {
      if(tamanho != (int)sizeof(PacoteTelemetria))
      {
        return;
      }

      PacoteTelemetria nova;
      memcpy(&nova, buffer, sizeof(nova));

      // Estimativa de perda pelos numeros de sequencia
      if(temTelemetria && nova.uptime_s >= ultimoUptime)
      {
        uint8_t salto = (uint8_t)(nova.cab.seq - ultimoSeqTelemetria);

        if(salto == 0)
        {
          return;   // duplicado
        }

        if(salto <= 30)
        {
          for(uint8_t i = 1; i < salto; i++)
          {
            perdaPct = perdaPct * 0.97f + 3.0f;   // pacote perdido
          }
        }
      }

      perdaPct = perdaPct * 0.97f;               // pacote recebido

      telemetria          = nova;
      ultimoSeqTelemetria = nova.cab.seq;
      ultimoUptime        = nova.uptime_s;
      temTelemetria       = true;
      telemetriaEm        = millis();
      rssiTelemetria      = lora.rssi;
      snrTelemetria       = lora.snr;
      break;
    }

    case PKT_CONFIG:
      if(tamanho == (int)sizeof(PacoteConfig))
      {
        memcpy(&config, buffer, sizeof(config));
        temConfig = true;
      }
      break;

    case PKT_ACK:
      if(tamanho == (int)sizeof(PacoteAck))
      {
        memcpy(&ultimoAck, buffer, sizeof(ultimoAck));
        ultimoAck.texto[sizeof(ultimoAck.texto) - 1] = '\0';
        ackRecebido = true;
      }
      break;

    default:
      break;
  }
}

void atenderRadio()
{
  static uint8_t buffer[256];

  int n = lora.processar(buffer, sizeof(buffer));

  if(n > 0)
  {
    processarPacote(buffer, n);
  }
}

// Envia um comando e espera o ACK da bomba (com repeticao).
// Retorna o codigo HTTP: 200 ok, 409 recusado pela bomba, 504 sem resposta.
int enviarComando(uint8_t codigo, const float* valores, uint8_t quantidade, String& resposta)
{
  PacoteComando p;
  memset(&p, 0, sizeof(p));

  seqComando++;

  preencherCabecalho(p.cab, PKT_COMANDO, seqComando);

  p.cmd = codigo;

  for(uint8_t i = 0; i < quantidade && i < 6; i++)
  {
    p.v[i] = valores[i];
  }

  for(uint8_t tentativa = 0; tentativa < TENTATIVAS_COMANDO; tentativa++)
  {
    // Espera terminar alguma transmissao em andamento (heartbeat)
    unsigned long t0 = millis();

    while(lora.ocupado() && millis() - t0 < 1000)
    {
      atenderRadio();
      delay(1);
    }

    ackRecebido = false;

    if(!lora.enviar(&p, sizeof(p)))
    {
      delay(50);
      continue;
    }

    t0 = millis();

    while(millis() - t0 < ESPERA_ACK_MS)
    {
      atenderRadio();

      if(ackRecebido && ultimoAck.cab.seq == seqComando)
      {
        resposta = String(ultimoAck.texto);
        return ultimoAck.ok ? 200 : 409;
      }

      delay(1);
    }

    // Espera aleatoria para nao colidir de novo com a telemetria
    delay(random(30, 150));
  }

  resposta = "SEM RESPOSTA DA BOMBA";
  return 504;
}

void enviarHeartbeat()
{
  if(millis() - ultimoHeartbeat < INTERVALO_HEARTBEAT || lora.ocupado())
  {
    return;
  }

  Cabecalho c;
  preencherCabecalho(c, PKT_HEARTBEAT, 0);

  if(lora.enviar(&c, sizeof(c)))
  {
    ultimoHeartbeat = millis();
  }
}

bool linkOK()
{
  return temTelemetria && (millis() - telemetriaEm < TIMEOUT_LINK_MS);
}

// ================================================================
// SERVIDOR - AUXILIARES
// ================================================================

bool lerArgumento(const char* nome, float& valor)
{
  if(!server.hasArg(nome))
  {
    return false;
  }

  String s = server.arg(nome);
  s.trim();

  if(s.length() == 0)
  {
    return false;
  }

  valor = s.toFloat();

  return isfinite(valor);
}

void responderComando(uint8_t codigo, const float* valores = nullptr, uint8_t quantidade = 0)
{
  String resposta;

  int http = enviarComando(codigo, valores, quantidade, resposta);

  server.send(http, "text/plain", resposta);
}

void faltandoParametro()
{
  server.send(400, "text/plain", "PARAMETRO INVALIDO");
}

// ================================================================
// JSON DE STATUS
// ================================================================

void jNum(String& j, const char* chave, double valor, int decimais)
{
  if(!isfinite(valor))
  {
    valor = 0;
  }

  j += '"';
  j += chave;
  j += "\":";
  j += String(valor, decimais);
  j += ',';
}

void jInt(String& j, const char* chave, long valor)
{
  j += '"';
  j += chave;
  j += "\":";
  j += String(valor);
  j += ',';
}

void jBool(String& j, const char* chave, bool valor)
{
  j += '"';
  j += chave;
  j += "\":";
  j += valor ? "true" : "false";
  j += ',';
}

void jStr(String& j, const char* chave, const char* valor)
{
  j += '"';
  j += chave;
  j += "\":\"";
  j += valor;
  j += "\",";
}

void enviarStatus()
{
  const PacoteTelemetria& t = telemetria;

  bool link = linkOK();

  float nivel = t.nivel_x100 / 100.0f;

  String j;
  j.reserve(1800);
  j = "{";

  // Enlace
  jInt (j, "loraErro", estadoLoRa);
  jBool(j, "link", link);
  jBool(j, "temDados", temTelemetria);
  jNum (j, "idade", temTelemetria ? (millis() - telemetriaEm) / 1000.0 : 0, 1);
  jNum (j, "rssi", rssiTelemetria, 0);
  jNum (j, "snr", snrTelemetria, 1);
  jNum (j, "perda", perdaPct, 0);
  jBool(j, "versaoErro", versaoErro && millis() - versaoErroEm < 30000);
  jBool(j, "remotoOK", t.flags & FL_REMOTO_OK);
  jInt (j, "rssiBomba", t.rssiRemoto);
  jInt (j, "uptime", (long)t.uptime_s);

  // Processo
  jNum (j, "nivel", nivel, 2);
  jNum (j, "volume", temConfig ? config.capacidadeML * nivel / 100.0f : 0, 1);
  jNum (j, "distancia", t.distancia_x10 / 10.0f, 1);
  jNum (j, "bomba", t.bomba_x10 / 10.0f, 1);
  jNum (j, "setpoint", t.setpoint_x10 / 10.0f, 1);
  jNum (j, "manual", t.manual_x10 / 10.0f, 1);
  jStr (j, "modo", (t.flags & FL_MODO_AUTO) ? "AUTOMÁTICO" : "MANUAL");

  jBool(j, "sensor", t.flags & FL_SENSOR_OK);
  jBool(j, "alarmeNivel", t.flags & FL_ALARME_NIVEL);
  jBool(j, "alarmeSeco", t.flags & FL_ALARME_SECO);
  jBool(j, "paradaLocal", t.flags & FL_PARADA_LOCAL);
  jBool(j, "testeAtivo", t.flags & FL_TESTE_ATIVO);

  jNum (j, "P", t.pidP, 2);
  jNum (j, "I", t.pidI, 2);
  jNum (j, "D", t.pidD, 2);
  jNum (j, "saidaPID", t.saidaPID_x10 / 10.0f, 1);

  jNum (j, "vazaoEstimada", t.vazaoEst_x1000 / 1000.0f, 3);
  jNum (j, "distInicial", t.distIni_x10 / 10.0f, 1);
  jNum (j, "distFinal", t.distFim_x10 / 10.0f, 1);
  jNum (j, "queda", t.queda_x10 / 10.0f, 1);
  jNum (j, "vazaoMedida", t.vazaoMedida_x1000 / 1000.0f, 3);

  // VESC
  jBool(j, "vescOK", t.flags & FL_VESC_OK);
  jNum (j, "vescTensao", t.vescTensao_x100 / 100.0f, 2);
  jNum (j, "vescIMotor", t.vescIMotor_x100 / 100.0f, 2);
  jNum (j, "vescIEntrada", t.vescIEntrada_x100 / 100.0f, 2);
  jNum (j, "vescTemp", t.vescTempFet_x10 / 10.0f, 1);
  jNum (j, "vescDuty", t.vescDuty_x1000 / 1000.0f, 3);
  jInt (j, "vescFalha", t.vescFalha);

  // Configuracao (ultima recebida da bomba)
  jBool(j, "configOK", temConfig);
  jNum (j, "cheio", config.cheioMM, 1);
  jNum (j, "vazio", config.vazioMM, 1);
  jNum (j, "capacidade", config.capacidadeML, 1);
  jNum (j, "nivelMaximo", config.nivelMax, 1);
  jNum (j, "kp", config.kp, 3);
  jNum (j, "ki", config.ki, 3);
  jNum (j, "kd", config.kd, 3);
  jNum (j, "pwmMin", config.pwmMin, 1);
  jNum (j, "pwmMax", config.pwmMax, 1);
  jNum (j, "zona", config.zona, 2);
  jNum (j, "fator", config.fatorMLporMM, 3);
  jNum (j, "secoLimiar", config.secoLimiarA, 2);
  jNum (j, "secoTempo", config.secoTempoS, 1);

  // Troca a ultima virgula por "}"
  j.setCharAt(j.length() - 1, '}');

  server.send(200, "application/json", j);
}

// ================================================================
// SERVIDOR - ROTAS
// ================================================================

void configurarServidor()
{
  server.on("/", HTTP_GET, []()
  {
    server.send(200, "text/html", paginaHTML);
  });

  server.on("/status", HTTP_GET, []()
  {
    enviarStatus();
  });

  server.on("/setpoint", HTTP_GET, []()
  {
    float v[1];
    if(!lerArgumento("v", v[0])) { faltandoParametro(); return; }
    responderComando(CMD_SETPOINT, v, 1);
  });

  server.on("/modo", HTTP_GET, []()
  {
    if(!server.hasArg("v")) { faltandoParametro(); return; }
    float v[1] = { server.arg("v") == "auto" ? 1.0f : 0.0f };
    responderComando(CMD_MODO, v, 1);
  });

  server.on("/manual", HTTP_GET, []()
  {
    float v[1];
    if(!lerArgumento("v", v[0])) { faltandoParametro(); return; }
    responderComando(CMD_MANUAL, v, 1);
  });

  server.on("/parar", HTTP_GET, []()
  {
    responderComando(CMD_PARAR);
  });

  server.on("/reconhecer", HTTP_GET, []()
  {
    responderComando(CMD_RECONHECER);
  });

  server.on("/calibrarCheio", HTTP_GET, []()
  {
    responderComando(CMD_CAL_CHEIO);
  });

  server.on("/calibrarVazio", HTTP_GET, []()
  {
    responderComando(CMD_CAL_VAZIO);
  });

  server.on("/capacidade", HTTP_GET, []()
  {
    float v[1];
    if(!lerArgumento("v", v[0]) || v[0] <= 0) { faltandoParametro(); return; }
    responderComando(CMD_CAPACIDADE, v, 1);
  });

  server.on("/nivelMax", HTTP_GET, []()
  {
    float v[1];
    if(!lerArgumento("v", v[0])) { faltandoParametro(); return; }
    responderComando(CMD_NIVEL_MAX, v, 1);
  });

  server.on("/pid", HTTP_GET, []()
  {
    float v[6];

    if(!lerArgumento("kp", v[0]) || !lerArgumento("ki", v[1]) ||
       !lerArgumento("kd", v[2]) || !lerArgumento("min", v[3]) ||
       !lerArgumento("max", v[4]) || !lerArgumento("zona", v[5]))
    {
      faltandoParametro();
      return;
    }

    responderComando(CMD_PID, v, 6);
  });

  server.on("/iniciarVazao", HTTP_GET, []()
  {
    float v[1] = { 30.0f };
    lerArgumento("t", v[0]);
    responderComando(CMD_INICIAR_VAZAO, v, 1);
  });

  server.on("/calibrarVazao", HTTP_GET, []()
  {
    float v[1];
    if(!lerArgumento("ml", v[0])) { faltandoParametro(); return; }
    responderComando(CMD_CALIBRAR_VAZAO, v, 1);
  });

  server.on("/protecaoSeco", HTTP_GET, []()
  {
    float v[2];
    if(!lerArgumento("a", v[0]) || !lerArgumento("t", v[1])) { faltandoParametro(); return; }
    responderComando(CMD_PROTECAO_SECO, v, 2);
  });

  server.begin();
}

// ================================================================
// OLED
// ================================================================

#if USAR_OLED

void atualizarOLED()
{
  if(millis() - ultimoOLED < 500)
  {
    return;
  }

  ultimoOLED = millis();

  char linha[32];

  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);

  oled.drawStr(0, 10, "REMOTO 192.168.4.1");

  snprintf(linha, sizeof(linha), "WiFi: %d cliente(s)", WiFi.softAPgetStationNum());
  oled.drawStr(0, 21, linha);

  if(linkOK())
  {
    const PacoteTelemetria& t = telemetria;

    snprintf(linha, sizeof(linha), "Nivel %5.1f%% SP %3.0f%%",
             t.nivel_x100 / 100.0f, t.setpoint_x10 / 10.0f);
    oled.drawStr(0, 32, linha);

    snprintf(linha, sizeof(linha), "Bomba %5.1f%% %s",
             t.bomba_x10 / 10.0f, (t.flags & FL_MODO_AUTO) ? "AUTO" : "MAN");
    oled.drawStr(0, 43, linha);

    snprintf(linha, sizeof(linha), "LoRa %4.0fdBm %4.1fdB", rssiTelemetria, snrTelemetria);
    oled.drawStr(0, 54, linha);

    if(t.flags & FL_PARADA_LOCAL)                snprintf(linha, sizeof(linha), "PARADA LOCAL");
    else if(t.flags & FL_ALARME_SECO)            snprintf(linha, sizeof(linha), "ALARME BOMBA A SECO");
    else if(t.flags & FL_ALARME_NIVEL)           snprintf(linha, sizeof(linha), "ALARME NIVEL ALTO");
    else if(!(t.flags & FL_SENSOR_OK))           snprintf(linha, sizeof(linha), "SENSOR SEM LEITURA");
    else if(!(t.flags & FL_VESC_OK))             snprintf(linha, sizeof(linha), "ESC SEM COMUNICACAO");
    else                                         snprintf(linha, sizeof(linha), "Perda %2.0f%%  OK", perdaPct);
    oled.drawStr(0, 64, linha);
  }
  else
  {
    oled.drawStr(0, 37, "SEM LINK COM A BOMBA");

    if(temTelemetria)
    {
      snprintf(linha, sizeof(linha), "Ultimo dado ha %lus",
               (millis() - telemetriaEm) / 1000);
      oled.drawStr(0, 50, linha);
    }
    else
    {
      oled.drawStr(0, 50, "Aguardando...");
    }
  }

  oled.sendBuffer();
}

#else

void atualizarOLED() {}

#endif

// ================================================================
// SETUP
// ================================================================

void setup()
{
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_VEXT, OUTPUT);

#if USAR_OLED
  digitalWrite(PIN_VEXT, LOW);    // liga a alimentacao do OLED
  delay(50);

  oled.begin();
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 10, "No remoto");
  oled.drawStr(0, 24, "Iniciando...");
  oled.sendBuffer();
#else
  digitalWrite(PIN_VEXT, HIGH);   // corta a alimentacao do OLED quebrado
#endif

  memset(&telemetria, 0, sizeof(telemetria));
  memset(&config, 0, sizeof(config));

  // Sequencia inicial aleatoria: evita que a bomba confunda o primeiro
  // comando apos um reboot do remoto com um comando repetido
  seqComando = (uint8_t)esp_random();
  randomSeed(esp_random());

  // LoRa
  estadoLoRa = lora.iniciar();

  if(estadoLoRa != RADIOLIB_ERR_NONE)
  {
    Serial.printf("ERRO LoRa: %d\n", estadoLoRa);
#if USAR_OLED
    oled.drawStr(0, 38, "ERRO NO LORA");
    oled.sendBuffer();
    delay(3000);
#endif
  }
  else
  {
    Serial.println("LoRa OK");
  }

  // WiFi
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_SENHA);

  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());

  configurarServidor();
}

// ================================================================
// LOOP
// ================================================================

void loop()
{
  server.handleClient();

  atenderRadio();

  enviarHeartbeat();

  atualizarOLED();

  delay(2);
}
