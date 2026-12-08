# ReservatorioPID

Controle PID do nível de um reservatório de 1,2 L. Uma bomba CC de 12 V é acionada por um controlador VESC (Autoro V6.7, em modo DC), e a supervisão é feita por uma interface web, com comunicação LoRa em 915 MHz entre duas placas Heltec WiFi LoRa 32 V3 (ESP32-S3).

Projeto da disciplina **Controle de Sistemas Dinâmicos** do curso de Engenharia Elétrica do Centro Universitário FAG (Cascavel/PR), com o professor João Paulo Man Kit Sio.
Autor: Rafael Schoffer Florencio.

![Arquitetura do sistema](docs/img/fig_arquitetura.png)

## Situação

| Parte | Resultado |
|---|---|
| Sensor ultrassônico (UART) | ✅ Erro máximo de 2 mm em relação à trena |
| Acionamento da bomba pelo ESP32 via VESC | ✅ Bomba girou; 13 V e 2,5 A no motor |
| Enlace LoRa | ✅ Comunicação a 15 m |
| Malha fechada, sintonia do PID, proteções, teste de vazão | ⚠️ **Não ensaiados** |

Durante a integração, o GPIO7 (entrada do sensor) encostou na fase A do VESC e a placa do nó da bomba queimou. Além disso, o conector da antena do nó remoto quebrou. O relatório em [`docs/`](docs/) traz os detalhes e um roteiro de ensaios para concluir a validação.

## Estrutura

| Caminho | Conteúdo |
|---|---|
| `firmware/no_bomba/` | Nó da bomba: sensor, PID, proteções e comando do VESC |
| `firmware/no_remoto/` | Nó remoto: servidor web e ponte LoRa |
| `simulacao/simulacao_pid.py` | Simulação da malha (modelo integrador com o algoritmo do firmware) |
| `docs/` | Relatório técnico (`.docx` e `.pdf`) e imagens |

O `protocolo.h` é **idêntico** nas duas pastas de firmware. Se alterar um, copie para o outro e grave as duas placas.

## Funcionamento

- **O nó da bomba é autônomo.** Sensor, PID, proteções e comando do VESC rodam nele. Se o LoRa cair, o modo automático continua funcionando.
- **O nó remoto é só interface.** Cada comando do site vai por LoRa e só é considerado executado quando a bomba devolve a confirmação. Sem confirmação em 800 ms, o envio é repetido até 3 vezes.
- **Acesso ao site:** rede Wi-Fi `Controle_Nivel` (senha `12345678`), endereço `http://192.168.4.1`.

<p align="center"><img src="docs/img/fig_ui_principal.png" width="480" alt="Interface web"></p>

## Bibliotecas (Arduino IDE)

Placa: **Heltec WiFi LoRa 32(V3)**, no pacote ESP32 da Espressif.

- **RadioLib** (Jan Gromes): funciona com a 7.x e com a 8.x.
- **U8g2** (olikraus): display do nó da bomba.
- **VescUart** (SolidGeek): só no nó da bomba. Não está no Gerenciador de Bibliotecas. Baixe o ZIP em https://github.com/SolidGeek/VescUart (**Code → Download ZIP**) e instale em **Sketch → Include Library → Add .ZIP Library…**.

O display do nó remoto está desativado (`#define USAR_OLED 0` no `no_remoto.ino`), porque a tela da placa está quebrada.

## Ligações

![Diagrama de ligações](docs/img/fig_ligacoes.png)

| Sinal | De | Para |
|---|---|---|
| Potência | Bateria 3S2P (18650) | VESC B+ e B− |
| Motor | VESC, fases A e C | Bomba CC (fase B livre) |
| 5 V | Conector COMM do VESC | Pino 5V do Heltec da bomba |
| 3,3 V | 3V3 do Heltec | VCC do sensor |
| Distância | TX do sensor | GPIO7 (9600 bps) |
| Comando | GPIO5 | RX do VESC (115200 bps) |
| Telemetria | TX do VESC | GPIO6 (115200 bps) |
| GND | GND do Heltec | GND do VESC e do sensor |

> ⚠️ Os pinos do ESP32-S3 operam em **3,3 V**. Isole os terminais do motor e da bateria e mantenha os fios de sinal afastados deles. Recomenda-se:
> - resistores de 330 Ω a 1 kΩ em série nas linhas de UART;
> - fusível e chave geral entre a bateria e o VESC.

## Configuração do VESC (VESC Tool)

| Parâmetro | Valor |
|---|---|
| Motor Type | DC (motor nas fases A e C) |
| App to Use / Baudrate | UART / 115200 bps |
| Timeout / Timeout Brake Current | 500 ms / 0 A |
| Maximum Duty Cycle | 0,95 (igual a `VESC_DUTY_MAX` no firmware) |

## Proteções implementadas

| Condição | Ação |
|---|---|
| Sensor sem leitura por mais de 3 s | Motor a 0 % em qualquer modo |
| Nível ≥ nível máximo | Motor a 0 % |
| Corrente abaixo do limiar (bomba a seco) | Motor a 0 % e alarme até reconhecer no site |
| Botão PRG | Manual a 0 % até reconhecer no site |
| Sem resposta do VESC por 1 s | Motor a 0 % e PID reiniciado |
| ESP32 travado ou cabo da UART solto | O VESC para o motor em 500 ms |
| Remoto em silêncio por 15 s, em manual | Potência manual zerada (o automático continua) |

## Simulação

```bash
cd simulacao
python3 simulacao_pid.py   # gera docs/img/fig_simulacao.png
```

O reservatório é modelado como um integrador, *G*(s) = *K*b/s, com V = 1,2 L e bomba de 4 L/min. No degrau de 30 % para 70 %, o nível chega a 68 % em cerca de 15 s, sem sobressinal. Com consumo de 0,4 L/min, porém, a bomba alterna entre 0 % e 20 % a cada segundo, por falta de histerese.

![Simulação](docs/img/fig_simulacao.png)

## Próximos passos

1. Proteger as entradas do ESP32 e isolar os terminais de potência.
2. Substituir a placa do nó da bomba e o conector da antena do nó remoto.
3. Incluir histerese no controlador: religar a bomba em SP − zona e desligá-la em SP.
4. Medir a curva da bomba e executar o roteiro de ensaios do relatório (degrau, perturbação, sintonia e intertravamentos).
