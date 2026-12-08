/*
 ================================================================
   CONTROLE DE NIVEL - NO DA BOMBA
   Heltec WiFi LoRa 32 V3 + DYP-A02 + VESC (Autoro V6.7) em modo DC
 ================================================================

 Este no e AUTONOMO: sensor, PID, protecoes e acionamento do motor
 rodam aqui. O no remoto so mostra o site e envia parametros.
 Se o LoRa cair, o modo automatico continua funcionando.

 LIGACOES (ESP32-S3: nenhum pino tolera 5 V)
   DYP-A02  TX  -> GPIO7   (alimentar o DYP em 3,3 V)
   VESC     TX  -> GPIO6
   VESC     RX  <- GPIO5
   GND comum entre Heltec, DYP-A02 e VESC

 BOTAO PRG (GPIO0) = PARADA LOCAL
   Coloca em manual 0 % e trava a bomba ate "Reconhecer alarmes"
   no site.

 Bibliotecas: RadioLib (jgromes), VescUart (SolidGeek), U8g2 (olikraus)
 ================================================================
*/

#include <Arduino.h>
#include <Preferences.h>
#include <VescUart.h>
#include <U8g2lib.h>

#include "protocolo.h"

// ================================================================
// PINOS
// Livres no Heltec V3: 1, 2, 4, 5, 6, 7, 19, 20, 47, 48
// ================================================================

#define PIN_DYP_RX   7
#define PIN_VESC_RX  6   // recebe do TX do VESC
#define PIN_VESC_TX  5   // envia para o RX do VESC
#define PIN_BOTAO    0   // botao PRG da placa

// ================================================================
// UARTs
// ================================================================

HardwareSerial DYPSerial(1);
HardwareSerial VESCSerial(2);

#define DYP_BAUD   9600
#define VESC_BAUD  115200

// ================================================================
// OBJETOS
// ================================================================

VescUart    vesc;
Preferences preferences;
EnlaceLoRa  lora;

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, OLED_RST, OLED_SCL, OLED_SDA);

// ================================================================
// SENSOR
// ================================================================

float distanciaBrutaMM = 0;
float distanciaMM      = 0;

bool sensorOK = false;

unsigned long ultimoDadoSensor = 0;

// ================================================================
// FILTRO
// ================================================================

#define TAMANHO_FILTRO 7

float bufferFiltro[TAMANHO_FILTRO];

uint8_t indiceFiltro     = 0;
uint8_t quantidadeFiltro = 0;

// ================================================================
// RESERVATORIO
// ================================================================

float distanciaCheioMM = 50.0;
float distanciaVazioMM = 250.0;

float nivelAtual = 0.0;

float capacidadeReservatorioML = 1200.0;

// ================================================================
// CONTROLE
// ================================================================

enum ModoControle
{
  AUTOMATICO,
  MANUAL
};

ModoControle modoControle = AUTOMATICO;

float setpointNivel = 70.0;

float potenciaBomba  = 0.0;   // % efetivamente aplicado ao motor
float potenciaManual = 0.0;

// ================================================================
// PID
// ================================================================

float Kp = 2.0;
float Ki = 0.05;
float Kd = 0.30;

float integralPID  = 0.0;
float erroAnterior = 0.0;

float valorP = 0.0;
float valorI = 0.0;
float valorD = 0.0;

float saidaPID = 0.0;

float pwmMinimo = 20.0;
float pwmMaximo = 100.0;

float zonaMorta = 0.5;

unsigned long ultimoPID = 0;

const unsigned long INTERVALO_PID = 1000;

// ================================================================
// SEGURANCA
// ================================================================

float nivelMaximoSeguranca = 98.0;

bool alarmeNivelAlto = false;

// Parada local pelo botao PRG (travada ate reconhecer no site)
bool paradaLocal = false;

// Protecao contra bomba a seco (corrente do motor baixa demais)
float secoLimiarA = 0.0;   // 0 = desativada
float secoTempoS  = 5.0;

bool alarmeSeco = false;

unsigned long inicioBombaLigada   = 0;
unsigned long inicioCondicaoSeco  = 0;

#define PARTIDA_SECO_MS 3000

// Sem pacotes do remoto por este tempo: modo manual e zerado
#define TIMEOUT_REMOTO_MS 15000

unsigned long ultimoPacoteRemoto = 0;
bool          remotoOK           = false;
int8_t        rssiRemoto         = 0;

// ================================================================
// VESC
// ================================================================

// Deve ser igual ao "Maximum Duty Cycle" configurado no VESC Tool
#define VESC_DUTY_MAX               0.95f

#define INTERVALO_VESC_COMANDO      100    // mantem o timeout do VESC alimentado
#define INTERVALO_VESC_LEITURA      250
#define INTERVALO_VESC_LEITURA_ERRO 1000
#define VESC_TIMEOUT_RESPOSTA       1000

bool vescOK = false;

unsigned long ultimaRespostaVESC = 0;
unsigned long ultimoComandoVESC  = 0;
unsigned long ultimaLeituraVESC  = 0;

float   vescTensao   = 0;
float   vescIMotor   = 0;
float   vescIEntrada = 0;
float   vescTempFet  = 0;
float   vescDuty     = 0;
uint8_t vescFalha    = 0;

// ================================================================
// VAZAO
// ================================================================

bool testeVazaoAtivo = false;

unsigned long inicioTesteVazao  = 0;
unsigned long tempoTesteVazaoMS = 30000;

float distanciaInicialTeste = 0;
float distanciaFinalTeste   = 0;
float quedaTesteMM          = 0;

float volumeColetadoML = 0;

float fatorMLporMM = 0;

float vazaoCalibradaLMin = 0;
float vazaoEstimadaLMin  = 0;

// ================================================================
// VAZAO CONTINUA
// ================================================================

float distanciaAnteriorVazao = 0;
unsigned long ultimoCalculoVazao = 0;

#define INTERVALO_VAZAO 5000

// ================================================================
// RADIO
// ================================================================

#define INTERVALO_TELEMETRIA 1000
#define INTERVALO_CONFIG     10000

uint8_t seqTelemetria = 0;

unsigned long ultimoEnvioTelemetria = 0;
unsigned long ultimoEnvioConfig     = 0;

bool configPendente = true;

// Ultimo comando e seu ACK (reenviado se o remoto repetir o comando)
PacoteAck     ackBuffer;
PacoteComando ultimoComando;
bool          ackPendente  = false;
bool          temUltimoCmd = false;

// ================================================================
// SERIAL / OLED
// ================================================================

unsigned long ultimoSerial = 0;
#define INTERVALO_SERIAL 1000

unsigned long ultimoOLED = 0;
#define INTERVALO_OLED 500

// ================================================================
// SALVAR / CARREGAR CONFIGURACOES
// ================================================================

void salvarConfiguracao()
{
  preferences.begin("nivel", false);

  preferences.putFloat("cheio", distanciaCheioMM);
  preferences.putFloat("vazio", distanciaVazioMM);

  preferences.putFloat("cap", capacidadeReservatorioML);

  preferences.putFloat("kp", Kp);
  preferences.putFloat("ki", Ki);
  preferences.putFloat("kd", Kd);

  preferences.putFloat("pmin", pwmMinimo);
  preferences.putFloat("pmax", pwmMaximo);

  preferences.putFloat("zona", zonaMorta);

  preferences.putFloat("nmax", nivelMaximoSeguranca);

  preferences.putFloat("fator", fatorMLporMM);

  preferences.putFloat("sp", setpointNivel);

  preferences.putFloat("secoA", secoLimiarA);
  preferences.putFloat("secoT", secoTempoS);

  preferences.end();
}

void carregarConfiguracao()
{
  preferences.begin("nivel", true);

  distanciaCheioMM         = preferences.getFloat("cheio", 50.0);
  distanciaVazioMM         = preferences.getFloat("vazio", 250.0);
  capacidadeReservatorioML = preferences.getFloat("cap", 1200.0);

  Kp = preferences.getFloat("kp", 2.0);
  Ki = preferences.getFloat("ki", 0.05);
  Kd = preferences.getFloat("kd", 0.30);

  pwmMinimo = preferences.getFloat("pmin", 20.0);
  pwmMaximo = preferences.getFloat("pmax", 100.0);
  zonaMorta = preferences.getFloat("zona", 0.5);

  nivelMaximoSeguranca = preferences.getFloat("nmax", 98.0);

  fatorMLporMM = preferences.getFloat("fator", 0.0);

  setpointNivel = preferences.getFloat("sp", 70.0);

  secoLimiarA = preferences.getFloat("secoA", 0.0);
  secoTempoS  = preferences.getFloat("secoT", 5.0);

  preferences.end();
}

// ================================================================
// FILTRO (mediana)
// ================================================================

float calcularMediana()
{
  if(quantidadeFiltro == 0)
  {
    return distanciaBrutaMM;
  }

  float copia[TAMANHO_FILTRO];

  for(uint8_t i = 0; i < quantidadeFiltro; i++)
  {
    copia[i] = bufferFiltro[i];
  }

  for(uint8_t i = 0; i < quantidadeFiltro; i++)
  {
    for(uint8_t j = i + 1; j < quantidadeFiltro; j++)
    {
      if(copia[j] < copia[i])
      {
        float temp = copia[i];
        copia[i] = copia[j];
        copia[j] = temp;
      }
    }
  }

  return copia[quantidadeFiltro / 2];
}

void adicionarFiltro(float valor)
{
  if(valor < 25 || valor > 4500)
  {
    return;
  }

  bufferFiltro[indiceFiltro] = valor;

  indiceFiltro++;

  if(indiceFiltro >= TAMANHO_FILTRO)
  {
    indiceFiltro = 0;
  }

  if(quantidadeFiltro < TAMANHO_FILTRO)
  {
    quantidadeFiltro++;
  }

  distanciaMM = calcularMediana();
}

// ================================================================
// SENSOR DYP-A02
// ================================================================

void lerSensorDYP()
{
  static uint8_t pacote[4];
  static uint8_t posicao = 0;

  while(DYPSerial.available())
  {
    uint8_t recebido = DYPSerial.read();

    if(posicao == 0 && recebido != 0xFF)
    {
      continue;
    }

    pacote[posicao] = recebido;
    posicao++;

    if(posicao >= 4)
    {
      posicao = 0;

      uint8_t checksum = (pacote[0] + pacote[1] + pacote[2]) & 0xFF;

      if(checksum == pacote[3])
      {
        uint16_t distancia = (((uint16_t)pacote[1]) << 8) | pacote[2];

        if(distancia >= 25 && distancia <= 4500)
        {
          distanciaBrutaMM = distancia;

          adicionarFiltro(distanciaBrutaMM);

          sensorOK = true;

          ultimoDadoSensor = millis();
        }
      }
    }
  }

  if(millis() - ultimoDadoSensor > 3000)
  {
    sensorOK = false;
  }
}

// ================================================================
// CALCULO DO NIVEL
// ================================================================

void calcularNivel()
{
  // Sem leitura, nivelAtual fica com o ultimo valor, mas
  // definirPotenciaBomba() desliga o motor em qualquer modo.
  if(!sensorOK)
  {
    return;
  }

  float faixa = distanciaVazioMM - distanciaCheioMM;

  if(fabs(faixa) < 5.0)
  {
    return;
  }

  nivelAtual = (distanciaVazioMM - distanciaMM) / faixa * 100.0;
  nivelAtual = constrain(nivelAtual, 0.0, 100.0);

  alarmeNivelAlto = nivelAtual >= nivelMaximoSeguranca;
}

float calcularVolumeAtual()
{
  return capacidadeReservatorioML * (nivelAtual / 100.0);
}

// ================================================================
// BOMBA (todas as protecoes passam por aqui)
// ================================================================

void definirPotenciaBomba(float porcentagem)
{
  porcentagem = constrain(porcentagem, 0.0, 100.0);

  // Sensor sem leitura: desliga em QUALQUER modo.
  // (Na versao anterior o manual continuava ligado com nivel congelado.)
  if(!sensorOK)
  {
    porcentagem = 0;
  }

  if(nivelAtual >= nivelMaximoSeguranca)
  {
    porcentagem = 0;
  }

  if(alarmeSeco || paradaLocal)
  {
    porcentagem = 0;
  }

  // Sem comunicacao com o VESC o motor ja para pelo timeout dele;
  // zerar aqui evita que o PID acumule e mantem a tela honesta.
  if(!vescOK)
  {
    porcentagem = 0;
  }

  potenciaBomba = porcentagem;
}

// Reaplica as protecoes a cada loop (o PID so roda a cada 1 s)
void verificarIntertravamentos()
{
  if(potenciaBomba > 0)
  {
    definirPotenciaBomba(potenciaBomba);
  }
}

// ================================================================
// VESC
// ================================================================

void comandarVESC()
{
  if(millis() - ultimoComandoVESC < INTERVALO_VESC_COMANDO)
  {
    return;
  }

  ultimoComandoVESC = millis();

  if(potenciaBomba < 0.5f)
  {
    // Corrente zero = motor liberado (sem frenagem, sem regeneracao)
    vesc.setCurrent(0.0f);
  }
  else
  {
    vesc.setDuty((potenciaBomba / 100.0f) * VESC_DUTY_MAX);
  }
}

void lerVESC()
{
  unsigned long intervalo =
    vescOK ? INTERVALO_VESC_LEITURA : INTERVALO_VESC_LEITURA_ERRO;

  if(millis() - ultimaLeituraVESC < intervalo)
  {
    return;
  }

  ultimaLeituraVESC = millis();

  // Bloqueia no maximo ~100 ms se o VESC nao responder
  if(vesc.getVescValues())
  {
    vescTensao   = vesc.data.inpVoltage;
    vescIMotor   = vesc.data.avgMotorCurrent;
    vescIEntrada = vesc.data.avgInputCurrent;
    vescTempFet  = vesc.data.tempMosfet;
    vescDuty     = vesc.data.dutyCycleNow;
    vescFalha    = (uint8_t)vesc.data.error;

    ultimaRespostaVESC = millis();
    vescOK = true;
  }

  if(millis() - ultimaRespostaVESC > VESC_TIMEOUT_RESPOSTA)
  {
    vescOK = false;
  }
}

// ================================================================
// RESET PID
// ================================================================

void resetPID()
{
  integralPID  = 0;
  erroAnterior = 0;

  valorP = 0;
  valorI = 0;
  valorD = 0;

  saidaPID = 0;
}

// ================================================================
// PID (mesma logica da versao anterior)
// ================================================================

void atualizarPID()
{
  if(modoControle != AUTOMATICO)
  {
    return;
  }

  if(!sensorOK || !vescOK)
  {
    resetPID();
    definirPotenciaBomba(0);
    return;
  }

  unsigned long agora = millis();

  if(agora - ultimoPID < INTERVALO_PID)
  {
    return;
  }

  float dt = (agora - ultimoPID) / 1000.0;

  ultimoPID = agora;

  if(dt <= 0 || dt > 5)
  {
    dt = 1.0;
  }

  float erro = setpointNivel - nivelAtual;

  if(erro <= zonaMorta)
  {
    saidaPID = 0;
    valorP   = 0;
    valorD   = 0;

    integralPID *= 0.85;
    valorI = integralPID;

    definirPotenciaBomba(0);

    erroAnterior = erro;
    return;
  }

  valorP = Kp * erro;

  float derivada = (erro - erroAnterior) / dt;

  valorD = Kd * derivada;

  float previsao = valorP + integralPID + valorD;

  if(previsao < pwmMaximo)
  {
    integralPID += Ki * erro * dt;
  }

  integralPID = constrain(integralPID, 0.0, pwmMaximo);

  valorI = integralPID;

  saidaPID = valorP + valorI + valorD;
  saidaPID = constrain(saidaPID, 0.0, pwmMaximo);

  if(saidaPID > 0 && saidaPID < pwmMinimo)
  {
    saidaPID = pwmMinimo;
  }

  definirPotenciaBomba(saidaPID);

  erroAnterior = erro;
}

// ================================================================
// MANUAL
// ================================================================

void atualizarManual()
{
  if(modoControle != MANUAL)
  {
    return;
  }

  definirPotenciaBomba(potenciaManual);
}

// ================================================================
// PROTECAO CONTRA BOMBA A SECO
// ================================================================

void verificarBombaSeco()
{
  if(potenciaBomba < 0.5f)
  {
    inicioBombaLigada  = 0;
    inicioCondicaoSeco = 0;
    return;
  }

  if(inicioBombaLigada == 0)
  {
    inicioBombaLigada = millis();
  }

  if(secoLimiarA <= 0.0f || !vescOK)
  {
    inicioCondicaoSeco = 0;
    return;
  }

  if(millis() - inicioBombaLigada < PARTIDA_SECO_MS)
  {
    return;
  }

  if(fabsf(vescIMotor) < secoLimiarA)
  {
    if(inicioCondicaoSeco == 0)
    {
      inicioCondicaoSeco = millis();
    }
    else if(millis() - inicioCondicaoSeco >= (unsigned long)(secoTempoS * 1000.0f))
    {
      alarmeSeco = true;

      resetPID();
      definirPotenciaBomba(0);

      Serial.println("ALARME: bomba a seco (corrente abaixo do limiar)");
    }
  }
  else
  {
    inicioCondicaoSeco = 0;
  }
}

// ================================================================
// BOTAO PRG = PARADA LOCAL
// ================================================================

void verificarBotao()
{
  static bool          estadoAnterior = HIGH;
  static unsigned long ultimaMudanca  = 0;

  bool leitura = digitalRead(PIN_BOTAO);

  if(leitura == estadoAnterior || millis() - ultimaMudanca < 50)
  {
    return;
  }

  ultimaMudanca  = millis();
  estadoAnterior = leitura;

  if(leitura == LOW)
  {
    paradaLocal    = true;
    modoControle   = MANUAL;
    potenciaManual = 0;

    resetPID();
    definirPotenciaBomba(0);

    Serial.println("PARADA LOCAL (botao PRG)");
  }
}

// ================================================================
// LINK COM O REMOTO
// ================================================================

void verificarLinkRemoto()
{
  remotoOK = millis() - ultimoPacoteRemoto < TIMEOUT_REMOTO_MS;

  // Manual depende de alguem acompanhando pelo site.
  // Sem o site, o manual e zerado. O automatico continua.
  if(!remotoOK && modoControle == MANUAL && potenciaManual > 0)
  {
    potenciaManual = 0;

    Serial.println("Sem comunicacao com o remoto: manual zerado");
  }
}

// ================================================================
// TESTE DE VAZAO
// ================================================================

void iniciarTeste()
{
  modoControle   = MANUAL;
  potenciaManual = 0;

  definirPotenciaBomba(0);

  testeVazaoAtivo  = true;
  inicioTesteVazao = millis();

  distanciaInicialTeste = distanciaMM;
  distanciaFinalTeste   = distanciaMM;

  quedaTesteMM       = 0;
  vazaoCalibradaLMin = 0;
}

void atualizarTesteVazao()
{
  if(!testeVazaoAtivo)
  {
    return;
  }

  definirPotenciaBomba(0);

  distanciaFinalTeste = distanciaMM;

  unsigned long decorrido = millis() - inicioTesteVazao;

  if(decorrido >= tempoTesteVazaoMS)
  {
    testeVazaoAtivo = false;

    distanciaFinalTeste = distanciaMM;

    quedaTesteMM = distanciaFinalTeste - distanciaInicialTeste;

    if(quedaTesteMM < 0)
    {
      quedaTesteMM = 0;
    }
  }
}

// ================================================================
// VAZAO ESTIMADA (saida do tanque com a bomba parada)
// ================================================================

void atualizarVazaoEstimada()
{
  if(fatorMLporMM <= 0)
  {
    vazaoEstimadaLMin = 0;
    return;
  }

  unsigned long agora = millis();

  if(ultimoCalculoVazao == 0)
  {
    ultimoCalculoVazao     = agora;
    distanciaAnteriorVazao = distanciaMM;
    return;
  }

  if(agora - ultimoCalculoVazao < INTERVALO_VAZAO)
  {
    return;
  }

  float segundos = (agora - ultimoCalculoVazao) / 1000.0;

  float deltaDistancia = distanciaMM - distanciaAnteriorVazao;

  if(potenciaBomba < 1.0 && deltaDistancia > 0.3)
  {
    float volumeSaiuML = deltaDistancia * fatorMLporMM;
    float mlPorMinuto  = (volumeSaiuML / segundos) * 60.0;
    float novaVazao    = mlPorMinuto / 1000.0;

    vazaoEstimadaLMin = (vazaoEstimadaLMin * 0.6) + (novaVazao * 0.4);
  }
  else
  {
    vazaoEstimadaLMin *= 0.85;
  }

  distanciaAnteriorVazao = distanciaMM;
  ultimoCalculoVazao     = agora;
}

// ================================================================
// COMANDOS RECEBIDOS DO REMOTO
// ================================================================

bool executarComando(const PacoteComando& c, char* texto, size_t tamTexto)
{
  bool mudouConfig = false;
  bool ok = true;

  for(uint8_t i = 0; i < 6; i++)
  {
    if(!isfinite(c.v[i]))
    {
      snprintf(texto, tamTexto, "VALOR INVALIDO");
      return false;
    }
  }

  switch(c.cmd)
  {
    case CMD_SETPOINT:
      setpointNivel = constrain(c.v[0], 0.0f, 100.0f);
      resetPID();
      mudouConfig = true;
      snprintf(texto, tamTexto, "SETPOINT OK");
      break;

    case CMD_MODO:
      if(c.v[0] > 0.5f)
      {
        modoControle = AUTOMATICO;
        resetPID();
        ultimoPID = millis();
      }
      else
      {
        modoControle = MANUAL;
      }
      snprintf(texto, tamTexto, "MODO OK");
      break;

    case CMD_MANUAL:
      potenciaManual = constrain(c.v[0], 0.0f, 100.0f);
      snprintf(texto, tamTexto, "MANUAL OK");
      break;

    case CMD_PARAR:
      modoControle   = MANUAL;
      potenciaManual = 0;
      resetPID();
      definirPotenciaBomba(0);
      snprintf(texto, tamTexto, "BOMBA DESLIGADA");
      break;

    case CMD_CAL_CHEIO:
      if(sensorOK)
      {
        distanciaCheioMM = distanciaMM;
        mudouConfig = true;
        snprintf(texto, tamTexto, "CHEIO SALVO");
      }
      else
      {
        ok = false;
        snprintf(texto, tamTexto, "SENSOR SEM LEITURA");
      }
      break;

    case CMD_CAL_VAZIO:
      if(sensorOK)
      {
        distanciaVazioMM = distanciaMM;
        mudouConfig = true;
        snprintf(texto, tamTexto, "VAZIO SALVO");
      }
      else
      {
        ok = false;
        snprintf(texto, tamTexto, "SENSOR SEM LEITURA");
      }
      break;

    case CMD_CAPACIDADE:
      if(c.v[0] > 0)
      {
        capacidadeReservatorioML = c.v[0];
        mudouConfig = true;
        snprintf(texto, tamTexto, "CAPACIDADE SALVA");
      }
      else
      {
        ok = false;
        snprintf(texto, tamTexto, "CAPACIDADE INVALIDA");
      }
      break;

    case CMD_NIVEL_MAX:
      nivelMaximoSeguranca = constrain(c.v[0], 50.0f, 100.0f);
      mudouConfig = true;
      snprintf(texto, tamTexto, "PROTECAO SALVA");
      break;

    case CMD_PID:
      if(c.v[0] < 0 || c.v[1] < 0 || c.v[2] < 0)
      {
        ok = false;
        snprintf(texto, tamTexto, "GANHOS NEGATIVOS");
        break;
      }

      Kp = c.v[0];
      Ki = c.v[1];
      Kd = c.v[2];

      pwmMinimo = constrain(c.v[3], 0.0f, 100.0f);
      pwmMaximo = constrain(c.v[4], 0.0f, 100.0f);
      zonaMorta = constrain(c.v[5], 0.0f, 20.0f);

      if(pwmMinimo > pwmMaximo)
      {
        pwmMinimo = pwmMaximo;
      }

      resetPID();
      mudouConfig = true;
      snprintf(texto, tamTexto, "PID SALVO");
      break;

    case CMD_INICIAR_VAZAO:
      if(!sensorOK)
      {
        ok = false;
        snprintf(texto, tamTexto, "SENSOR SEM LEITURA");
        break;
      }

      tempoTesteVazaoMS =
        (unsigned long)(constrain(c.v[0], 5.0f, 300.0f) * 1000.0f);

      iniciarTeste();
      snprintf(texto, tamTexto, "TESTE INICIADO");
      break;

    case CMD_CALIBRAR_VAZAO:
      if(testeVazaoAtivo)
      {
        ok = false;
        snprintf(texto, tamTexto, "AGUARDE O TESTE TERMINAR");
        break;
      }

      if(c.v[0] <= 0 || quedaTesteMM <= 0.1)
      {
        ok = false;
        snprintf(texto, tamTexto, "DADOS INVALIDOS");
        break;
      }

      volumeColetadoML   = c.v[0];
      fatorMLporMM       = volumeColetadoML / quedaTesteMM;
      vazaoCalibradaLMin = (volumeColetadoML / 1000.0) / (tempoTesteVazaoMS / 60000.0);

      mudouConfig = true;
      snprintf(texto, tamTexto, "VAZAO CALIBRADA");
      break;

    case CMD_PROTECAO_SECO:
      secoLimiarA = constrain(c.v[0], 0.0f, 50.0f);
      secoTempoS  = constrain(c.v[1], 1.0f, 60.0f);
      inicioCondicaoSeco = 0;
      mudouConfig = true;
      snprintf(texto, tamTexto, "PROTECAO SALVA");
      break;

    case CMD_RECONHECER:
      alarmeSeco         = false;
      paradaLocal        = false;
      inicioCondicaoSeco = 0;
      snprintf(texto, tamTexto, "ALARMES RECONHECIDOS");
      break;

    default:
      ok = false;
      snprintf(texto, tamTexto, "COMANDO DESCONHECIDO");
      break;
  }

  if(mudouConfig)
  {
    salvarConfiguracao();
    configPendente = true;
  }

  return ok;
}

void tratarPacote(const uint8_t* buffer, int tamanho, float rssi)
{
  if(tamanho < (int)sizeof(Cabecalho))
  {
    return;
  }

  Cabecalho cab;
  memcpy(&cab, buffer, sizeof(cab));

  if(cab.rede != REDE_ID || cab.versao != PROTOCOLO_VERSAO)
  {
    return;
  }

  ultimoPacoteRemoto = millis();
  rssiRemoto = (int8_t)constrain(rssi, -127.0f, 0.0f);

  if(cab.tipo == PKT_HEARTBEAT)
  {
    return;
  }

  if(cab.tipo != PKT_COMANDO || tamanho != (int)sizeof(PacoteComando))
  {
    return;
  }

  PacoteComando cmd;
  memcpy(&cmd, buffer, sizeof(cmd));

  // Comando repetido (o ACK anterior se perdeu): so reenvia o ACK.
  // Compara o pacote inteiro, nao so o seq, para nao confundir um
  // comando novo depois de um reboot do remoto.
  if(temUltimoCmd && memcmp(&cmd, &ultimoComando, sizeof(cmd)) == 0)
  {
    ackPendente = true;
    return;
  }

  memset(&ackBuffer, 0, sizeof(ackBuffer));
  preencherCabecalho(ackBuffer.cab, PKT_ACK, cab.seq);

  ackBuffer.ok = executarComando(cmd, ackBuffer.texto, sizeof(ackBuffer.texto)) ? 1 : 0;

  ultimoComando = cmd;
  temUltimoCmd  = true;
  ackPendente   = true;

  Serial.print("Comando ");
  Serial.print(cmd.cmd);
  Serial.print(": ");
  Serial.println(ackBuffer.texto);
}

// ================================================================
// ENVIO DE TELEMETRIA E CONFIGURACAO
// ================================================================

bool enviarTelemetria()
{
  PacoteTelemetria p;
  memset(&p, 0, sizeof(p));

  preencherCabecalho(p.cab, PKT_TELEMETRIA, seqTelemetria);

  uint16_t flags = 0;

  if(sensorOK)                     flags |= FL_SENSOR_OK;
  if(alarmeNivelAlto)              flags |= FL_ALARME_NIVEL;
  if(testeVazaoAtivo)              flags |= FL_TESTE_ATIVO;
  if(modoControle == AUTOMATICO)   flags |= FL_MODO_AUTO;
  if(vescOK)                       flags |= FL_VESC_OK;
  if(alarmeSeco)                   flags |= FL_ALARME_SECO;
  if(paradaLocal)                  flags |= FL_PARADA_LOCAL;
  if(remotoOK)                     flags |= FL_REMOTO_OK;

  p.flags = flags;

  p.nivel_x100    = paraU16(nivelAtual, 100);
  p.distancia_x10 = paraU16(distanciaMM, 10);
  p.bomba_x10     = paraU16(potenciaBomba, 10);
  p.setpoint_x10  = paraU16(setpointNivel, 10);
  p.manual_x10    = paraU16(potenciaManual, 10);

  p.pidP = valorP;
  p.pidI = valorI;
  p.pidD = valorD;
  p.saidaPID_x10 = paraU16(saidaPID, 10);

  p.vazaoEst_x1000    = paraU16(vazaoEstimadaLMin, 1000);
  p.distIni_x10       = paraU16(distanciaInicialTeste, 10);
  p.distFim_x10       = paraU16(distanciaFinalTeste, 10);
  p.queda_x10         = paraU16(quedaTesteMM, 10);
  p.vazaoMedida_x1000 = paraU16(vazaoCalibradaLMin, 1000);

  p.vescTensao_x100   = paraU16(vescTensao, 100);
  p.vescIMotor_x100   = paraS16(vescIMotor, 100);
  p.vescIEntrada_x100 = paraS16(vescIEntrada, 100);
  p.vescTempFet_x10   = paraS16(vescTempFet, 10);
  p.vescDuty_x1000    = paraS16(vescDuty, 1000);
  p.vescFalha         = vescFalha;

  p.rssiRemoto = remotoOK ? rssiRemoto : 0;
  p.uptime_s   = millis() / 1000;

  if(lora.enviar(&p, sizeof(p)))
  {
    seqTelemetria++;
    return true;
  }

  return false;
}

bool enviarConfig()
{
  PacoteConfig p;
  memset(&p, 0, sizeof(p));

  preencherCabecalho(p.cab, PKT_CONFIG, 0);

  p.kp     = Kp;
  p.ki     = Ki;
  p.kd     = Kd;
  p.pwmMin = pwmMinimo;
  p.pwmMax = pwmMaximo;
  p.zona   = zonaMorta;

  p.capacidadeML = capacidadeReservatorioML;
  p.nivelMax     = nivelMaximoSeguranca;
  p.cheioMM      = distanciaCheioMM;
  p.vazioMM      = distanciaVazioMM;
  p.fatorMLporMM = fatorMLporMM;

  p.secoLimiarA = secoLimiarA;
  p.secoTempoS  = secoTempoS;

  return lora.enviar(&p, sizeof(p));
}

void atualizarRadio()
{
  static uint8_t buffer[256];

  int n = lora.processar(buffer, sizeof(buffer));

  if(n > 0)
  {
    tratarPacote(buffer, n, lora.rssi);
  }

  if(lora.ocupado())
  {
    return;
  }

  // Prioridade: ACK > configuracao > telemetria
  if(ackPendente)
  {
    if(lora.enviar(&ackBuffer, sizeof(ackBuffer)))
    {
      ackPendente = false;
    }
    return;
  }

  if(configPendente)
  {
    if(enviarConfig())
    {
      configPendente    = false;
      ultimoEnvioConfig = millis();
    }
    return;
  }

  if(millis() - ultimoEnvioTelemetria >= INTERVALO_TELEMETRIA)
  {
    if(enviarTelemetria())
    {
      ultimoEnvioTelemetria = millis();
    }
    return;
  }

  if(millis() - ultimoEnvioConfig >= INTERVALO_CONFIG)
  {
    configPendente = true;
  }
}

// ================================================================
// OLED
// ================================================================

void atualizarOLED()
{
  if(millis() - ultimoOLED < INTERVALO_OLED)
  {
    return;
  }

  ultimoOLED = millis();

  char linha[32];

  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);

  snprintf(linha, sizeof(linha), "BOMBA  %s",
           modoControle == AUTOMATICO ? "AUTOMATICO" : "MANUAL");
  oled.drawStr(0, 10, linha);

  if(sensorOK)
  {
    snprintf(linha, sizeof(linha), "Nivel %5.1f%% SP %3.0f%%",
             nivelAtual, setpointNivel);
  }
  else
  {
    snprintf(linha, sizeof(linha), "Nivel: SENSOR ERRO");
  }
  oled.drawStr(0, 21, linha);

  snprintf(linha, sizeof(linha), "Motor %5.1f%% %5.2fA",
           potenciaBomba, vescIMotor);
  oled.drawStr(0, 32, linha);

  if(vescOK)
  {
    snprintf(linha, sizeof(linha), "ESC %4.1fV %3.0fC F%u",
             vescTensao, vescTempFet, vescFalha);
  }
  else
  {
    snprintf(linha, sizeof(linha), "ESC SEM COMUNICACAO");
  }
  oled.drawStr(0, 43, linha);

  if(paradaLocal)
  {
    snprintf(linha, sizeof(linha), "PARADA LOCAL (PRG)");
  }
  else if(alarmeSeco)
  {
    snprintf(linha, sizeof(linha), "ALARME: BOMBA A SECO");
  }
  else if(alarmeNivelAlto)
  {
    snprintf(linha, sizeof(linha), "ALARME: NIVEL ALTO");
  }
  else if(testeVazaoAtivo)
  {
    snprintf(linha, sizeof(linha), "TESTE DE VAZAO...");
  }
  else
  {
    snprintf(linha, sizeof(linha), "Seguranca OK");
  }
  oled.drawStr(0, 54, linha);

  if(remotoOK)
  {
    snprintf(linha, sizeof(linha), "Remoto OK %d dBm", rssiRemoto);
  }
  else
  {
    snprintf(linha, sizeof(linha), "Remoto SEM LINK");
  }
  oled.drawStr(0, 64, linha);

  oled.sendBuffer();
}

// ================================================================
// SERIAL
// ================================================================

void mostrarSerial()
{
  if(millis() - ultimoSerial < INTERVALO_SERIAL)
  {
    return;
  }

  ultimoSerial = millis();

  Serial.println("---------------------------");

  Serial.printf("Distancia: %.1f mm  Sensor: %s\n",
                distanciaMM, sensorOK ? "OK" : "ERRO");

  Serial.printf("Nivel: %.1f %%  Setpoint: %.1f %%  Modo: %s\n",
                nivelAtual, setpointNivel,
                modoControle == AUTOMATICO ? "AUTO" : "MANUAL");

  Serial.printf("Bomba: %.1f %%  PID: P=%.2f I=%.2f D=%.2f\n",
                potenciaBomba, valorP, valorI, valorD);

  Serial.printf("VESC: %s  %.2f V  Imotor %.2f A  Ientrada %.2f A  %.1f C  duty %.3f  falha %u\n",
                vescOK ? "OK" : "SEM COMUNICACAO",
                vescTensao, vescIMotor, vescIEntrada, vescTempFet, vescDuty, vescFalha);

  Serial.printf("Volume: %.0f mL  Vazao: %.3f L/min\n",
                calcularVolumeAtual(), vazaoEstimadaLMin);

  Serial.printf("Remoto: %s  RSSI %d dBm  Alarmes: nivel=%d seco=%d parada=%d\n",
                remotoOK ? "OK" : "SEM LINK", rssiRemoto,
                alarmeNivelAlto, alarmeSeco, paradaLocal);
}

// ================================================================
// SETUP
// ================================================================

void setup()
{
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_BOTAO, INPUT_PULLUP);

  // OLED
  pinMode(PIN_VEXT, OUTPUT);
  digitalWrite(PIN_VEXT, LOW);
  delay(50);

  oled.begin();
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 10, "No da bomba");
  oled.drawStr(0, 24, "Iniciando...");
  oled.sendBuffer();

  carregarConfiguracao();

  // Sensor DYP-A02 (so RX)
  DYPSerial.begin(DYP_BAUD, SERIAL_8N1, PIN_DYP_RX, -1);

  // VESC
  VESCSerial.begin(VESC_BAUD, SERIAL_8N1, PIN_VESC_RX, PIN_VESC_TX);
  vesc.setSerialPort(&VESCSerial);
  vesc.setCurrent(0.0f);

  // LoRa
  int16_t estadoLoRa = lora.iniciar();

  if(estadoLoRa != RADIOLIB_ERR_NONE)
  {
    Serial.printf("ERRO LoRa: %d\n", estadoLoRa);

    oled.drawStr(0, 38, "ERRO NO LORA");
    oled.sendBuffer();
    delay(3000);
  }
  else
  {
    Serial.println("LoRa OK");
  }

  ultimoPID          = millis();
  ultimoPacoteRemoto = millis();
}

// ================================================================
// LOOP
// ================================================================

void loop()
{
  atualizarRadio();

  lerSensorDYP();
  calcularNivel();

  lerVESC();

  verificarBotao();
  verificarLinkRemoto();

  atualizarTesteVazao();

  if(!testeVazaoAtivo)
  {
    if(modoControle == AUTOMATICO)
    {
      atualizarPID();
    }
    else
    {
      atualizarManual();
    }
  }

  verificarIntertravamentos();
  verificarBombaSeco();

  comandarVESC();

  atualizarVazaoEstimada();

  atualizarOLED();
  mostrarSerial();

  delay(2);
}
