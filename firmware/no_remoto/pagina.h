#pragma once

// ================================================================
// PAGINA WEB DO NO REMOTO
// ================================================================

const char paginaHTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pt-BR">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Controle de Nível</title>
<style>
*{box-sizing:border-box;}
body{margin:0;background:#0d1117;color:#f2f2f2;font-family:Arial,Helvetica,sans-serif;}
header{background:#161b22;padding:18px;text-align:center;font-size:22px;font-weight:bold;border-bottom:1px solid #30363d;}
.banner{display:none;background:#da3633;color:white;padding:10px;text-align:center;font-weight:bold;}
.menu{display:flex;overflow:auto;background:#161b22;}
.menu button{flex:1;min-width:95px;border:none;border-radius:0;padding:14px;background:#161b22;color:white;font-size:14px;cursor:pointer;}
.pagina{display:none;padding:15px;max-width:750px;margin:auto;}
.paginaAtiva{display:block;}
.desatualizado .valor,.desatualizado .numeroGrande,.desatualizado .numeroMedio,.desatualizado .tanque{opacity:.4;}
.card{background:#161b22;border:1px solid #30363d;border-radius:12px;padding:18px;margin-bottom:15px;}
h2,h3{margin-top:5px;}
.numeroGrande{font-size:55px;font-weight:bold;text-align:center;}
.numeroMedio{font-size:30px;font-weight:bold;}
.textoCentro{text-align:center;}
.barraFundo{height:28px;width:100%;background:#30363d;border-radius:20px;overflow:hidden;margin-top:15px;margin-bottom:15px;}
.barraNivel{width:0%;height:100%;background:#2ea043;transition:width .5s;}
.barraBomba{width:0%;height:100%;background:#1f6feb;transition:width .5s;}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:10px;}
.grid3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:10px;}
.caixaInfo{background:#21262d;padding:12px;border-radius:8px;}
.tituloPequeno{font-size:12px;color:#8b949e;margin-bottom:5px;}
.valor{font-size:22px;font-weight:bold;}
.nota{font-size:13px;color:#8b949e;}
input{width:100%;padding:11px;font-size:16px;background:#0d1117;color:white;border:1px solid #484f58;border-radius:7px;margin-top:5px;margin-bottom:12px;}
input[type=range]{padding:0;}
button{padding:12px;background:#1f6feb;border:0;border-radius:7px;color:white;font-weight:bold;cursor:pointer;}
.botaoLargo{width:100%;margin-top:5px;margin-bottom:5px;}
.verde{background:#238636;}
.vermelho{background:#da3633;}
.cinza{background:#484f58;}
.laranja{background:#d29922;color:black;}
.ativo{outline:3px solid #f2f2f2;}
.statusOK{color:#3fb950;font-weight:bold;}
.statusErro{color:#f85149;font-weight:bold;}
.statusAviso{color:#d29922;font-weight:bold;}
.tanque{width:120px;height:250px;margin:auto;border:5px solid #8b949e;border-top:0;border-radius:0 0 12px 12px;position:relative;overflow:hidden;background:#0d1117;}
.agua{position:absolute;bottom:0;width:100%;height:0%;background:#1f6feb;transition:height .6s;}
.valorTanque{position:absolute;width:100%;top:45%;text-align:center;font-size:22px;font-weight:bold;z-index:2;}
hr{border:0;border-top:1px solid #30363d;margin:20px 0;}
</style>
</head>
<body>

<header>CONTROLE DE NÍVEL</header>

<div id="bannerLink" class="banner">SEM COMUNICAÇÃO COM A BOMBA</div>

<div class="menu">
<button onclick="abrirPagina('principal')">Principal</button>
<button onclick="abrirPagina('calibracao')">Calibração</button>
<button onclick="abrirPagina('pid')">PID</button>
<button onclick="abrirPagina('vazao')">Vazão</button>
<button onclick="abrirPagina('sistema')">ESC / LoRa</button>
</div>

<div id="conteudo">

<!-- ======================= PRINCIPAL ======================= -->

<div id="principal" class="pagina paginaAtiva">

<div class="card">
<div class="grid2">
<div>
<div class="tanque">
<div class="agua" id="aguaTanque"></div>
<div class="valorTanque" id="nivelTanque">--%</div>
</div>
</div>
<div>
<div class="tituloPequeno">NÍVEL ATUAL</div>
<div class="numeroGrande"><span id="nivelAtual">--</span>%</div>
<div class="tituloPequeno">VOLUME ESTIMADO</div>
<div class="numeroMedio"><span id="volumeAtual">--</span> mL</div>
</div>
</div>
<div class="barraFundo"><div id="barraNivel" class="barraNivel"></div></div>
</div>

<div class="card">
<h3>Nível desejado</h3>
<input type="range" min="0" max="100" step="1" id="sliderSetpoint"
oninput="alterarSetpointVisual(this.value)" onchange="salvarSetpoint(this.value)">
<div class="textoCentro numeroMedio"><span id="setpoint">--</span>%</div>
</div>

<div class="card">
<h3>Bomba</h3>
<div class="numeroMedio textoCentro"><span id="potenciaBomba">0</span>%</div>
<div class="barraFundo"><div id="barraBomba" class="barraBomba"></div></div>
<div class="grid2">
<div class="caixaInfo">
<div class="tituloPequeno">CORRENTE DO MOTOR</div>
<div class="valor"><span id="correnteResumo">--</span> A</div>
</div>
<div class="caixaInfo">
<div class="tituloPequeno">ESC</div>
<div id="statusEscResumo" class="valor">--</div>
</div>
</div>
</div>

<div class="card">
<div class="grid2">
<button id="botaoAuto" class="verde" onclick="modoAutomatico()">AUTOMÁTICO</button>
<button id="botaoManual" class="cinza" onclick="modoManual()">MANUAL</button>
</div>
<br>
Modo atual: <strong id="modoAtual">--</strong>
</div>

<div class="card">
<h3>Controle manual da bomba</h3>
<input type="range" min="0" max="100" step="1" id="sliderManual" value="0"
oninput="alterarManualVisual(this.value)" onchange="alterarManual(this.value)">
<div class="textoCentro numeroMedio"><span id="manualValor">0</span>%</div>
<p class="nota">No modo manual, se o nó da bomba ficar 15 s sem receber nada deste
site, ele zera a potência manual.</p>
<button class="botaoLargo vermelho" onclick="desligarBomba()">DESLIGAR BOMBA</button>
</div>

<div class="card">
<h3>Informações</h3>
<div class="grid2">
<div class="caixaInfo">
<div class="tituloPequeno">DISTÂNCIA</div>
<div class="valor"><span id="distancia">--</span> mm</div>
</div>
<div class="caixaInfo">
<div class="tituloPequeno">VAZÃO ESTIMADA</div>
<div class="valor"><span id="vazaoEstimada">--</span> L/min</div>
</div>
<div class="caixaInfo">
<div class="tituloPequeno">SENSOR</div>
<div id="statusSensor" class="valor">--</div>
</div>
<div class="caixaInfo">
<div class="tituloPequeno">SEGURANÇA</div>
<div id="statusSeguranca" class="valor">--</div>
</div>
</div>
<button class="botaoLargo laranja" onclick="reconhecerAlarmes()">RECONHECER ALARMES</button>
<p class="nota">Limpa o alarme de bomba a seco e a parada local (botão PRG do nó da bomba).</p>
</div>

</div>

<!-- ======================= CALIBRACAO ======================= -->

<div id="calibracao" class="pagina">

<div class="card">
<h2>Calibração do nível</h2>
<div class="textoCentro">
Distância atual
<div class="numeroGrande"><span id="distanciaCalibracao">--</span>
<small style="font-size:18px">mm</small></div>
</div>
<hr>
<h3>Reservatório cheio</h3>
<button class="botaoLargo verde" onclick="calibrarCheio()">DEFINIR COMO CHEIO</button>
<p>Salvo: <strong><span id="calCheio">--</span> mm</strong></p>
<hr>
<h3>Reservatório vazio</h3>
<button class="botaoLargo" onclick="calibrarVazio()">DEFINIR COMO VAZIO</button>
<p>Salvo: <strong><span id="calVazio">--</span> mm</strong></p>
</div>

<div class="card">
<h3>Capacidade do reservatório</h3>
<label>Capacidade em mL</label>
<input type="number" id="capacidadeML" step="1">
<button class="botaoLargo" onclick="salvarCapacidade()">SALVAR CAPACIDADE</button>
</div>

<div class="card">
<h3>Proteção contra transbordamento</h3>
<label>Desligar bomba acima de (%):</label>
<input type="number" id="nivelMaximo" step="0.1" min="50" max="100">
<button class="botaoLargo laranja" onclick="salvarNivelMaximo()">SALVAR PROTEÇÃO</button>
</div>

<div class="card">
<h3>Proteção contra bomba a seco</h3>
<p class="nota">Desliga a bomba se a corrente do motor ficar abaixo do limiar
por mais tempo que o definido. 0 A = desativada. Meça a corrente com água no
PWM mínimo (aba ESC / LoRa) e use um valor abaixo dela.</p>
<label>Limiar de corrente (A)</label>
<input type="number" id="secoLimiar" step="0.01" min="0" max="50">
<label>Tempo abaixo do limiar (s)</label>
<input type="number" id="secoTempo" step="0.5" min="1" max="60">
<button class="botaoLargo laranja" onclick="salvarProtecaoSeco()">SALVAR PROTEÇÃO</button>
</div>

</div>

<!-- ======================= PID ======================= -->

<div id="pid" class="pagina">

<div class="card">
<h2>Ajuste PID</h2>
<label>Kp</label><input type="number" id="kp" step="0.01">
<label>Ki</label><input type="number" id="ki" step="0.001">
<label>Kd</label><input type="number" id="kd" step="0.01">
<label>PWM mínimo (%)</label><input type="number" id="pwmMin" min="0" max="100">
<label>PWM máximo (%)</label><input type="number" id="pwmMax" min="0" max="100">
<label>Zona morta (%)</label><input type="number" id="zonaMorta" step="0.1">
<button class="botaoLargo verde" onclick="salvarPID()">SALVAR PID</button>
</div>

<div class="card">
<h3>PID em tempo real</h3>
<div class="grid3">
<div class="caixaInfo"><div class="tituloPequeno">P</div><div class="valor"><span id="pidP">0</span></div></div>
<div class="caixaInfo"><div class="tituloPequeno">I</div><div class="valor"><span id="pidI">0</span></div></div>
<div class="caixaInfo"><div class="tituloPequeno">D</div><div class="valor"><span id="pidD">0</span></div></div>
</div>
<br>
<div class="textoCentro">Saída PID
<div class="numeroMedio"><span id="saidaPID">0</span>%</div>
</div>
</div>

</div>

<!-- ======================= VAZAO ======================= -->

<div id="vazao" class="pagina">

<div class="card">
<h2>Teste de vazão</h2>
<label>Tempo do teste em segundos</label>
<input type="number" id="tempoTeste" value="30" min="5" max="300">
<button class="botaoLargo verde" onclick="iniciarTesteVazao()">INICIAR TESTE</button>
<hr>
Status: <strong id="statusTeste">Parado</strong>
<br><br>
Distância inicial: <strong><span id="distInicial">0</span> mm</strong><br>
Distância final: <strong><span id="distFinal">0</span> mm</strong><br>
Queda: <strong><span id="quedaTeste">0</span> mm</strong>
</div>

<div class="card">
<h3>Volume coletado</h3>
<label>Quantidade coletada em mL</label>
<input type="number" id="volumeColetado" placeholder="Exemplo: 250">
<button class="botaoLargo" onclick="calibrarVazao()">CALCULAR VAZÃO</button>
<hr>
<div class="grid2">
<div class="caixaInfo">
<div class="tituloPequeno">VAZÃO MEDIDA</div>
<div class="valor"><span id="vazaoMedida">0</span> L/min</div>
</div>
<div class="caixaInfo">
<div class="tituloPequeno">FATOR DO TANQUE</div>
<div class="valor"><span id="fatorTanque">0</span> mL/mm</div>
</div>
</div>
</div>

</div>

<!-- ======================= ESC / LORA ======================= -->

<div id="sistema" class="pagina">

<div class="card">
<h2>ESC (VESC Autoro V6.7)</h2>
<div class="grid3">
<div class="caixaInfo"><div class="tituloPequeno">TENSÃO</div><div class="valor"><span id="vescTensao">--</span> V</div></div>
<div class="caixaInfo"><div class="tituloPequeno">CORRENTE MOTOR</div><div class="valor"><span id="vescIMotor">--</span> A</div></div>
<div class="caixaInfo"><div class="tituloPequeno">CORRENTE ENTRADA</div><div class="valor"><span id="vescIEntrada">--</span> A</div></div>
<div class="caixaInfo"><div class="tituloPequeno">TEMP. MOSFET</div><div class="valor"><span id="vescTemp">--</span> °C</div></div>
<div class="caixaInfo"><div class="tituloPequeno">DUTY REAL</div><div class="valor"><span id="vescDuty">--</span> %</div></div>
<div class="caixaInfo"><div class="tituloPequeno">COMUNICAÇÃO</div><div id="vescStatus" class="valor">--</div></div>
</div>
<br>
Falha reportada pelo VESC: <strong id="vescFalha">--</strong>
</div>

<div class="card">
<h2>Enlace LoRa</h2>
<div class="grid3">
<div class="caixaInfo"><div class="tituloPequeno">RSSI (BOMBA→REMOTO)</div><div class="valor"><span id="loraRssi">--</span> dBm</div></div>
<div class="caixaInfo"><div class="tituloPequeno">SNR</div><div class="valor"><span id="loraSnr">--</span> dB</div></div>
<div class="caixaInfo"><div class="tituloPequeno">PERDA DE PACOTES</div><div class="valor"><span id="loraPerda">--</span> %</div></div>
<div class="caixaInfo"><div class="tituloPequeno">ÚLTIMO PACOTE</div><div class="valor"><span id="loraIdade">--</span> s</div></div>
<div class="caixaInfo"><div class="tituloPequeno">BOMBA OUVE O REMOTO</div><div id="loraVolta" class="valor">--</div></div>
<div class="caixaInfo"><div class="tituloPequeno">BOMBA LIGADA HÁ</div><div class="valor"><span id="uptime">--</span></div></div>
</div>
<p class="nota" id="avisoVersao" style="display:none;color:#f85149">
Pacotes com versão de protocolo diferente estão chegando: grave as duas placas
com o mesmo protocolo.h.</p>
</div>

</div>

</div>

<script>

// ===============================================================
// PAGINAS
// ===============================================================

function abrirPagina(nome){
  document.querySelectorAll(".pagina").forEach(function(p){
    p.classList.remove("paginaAtiva");
  });
  document.getElementById(nome).classList.add("paginaAtiva");
  if(nome === "calibracao" || nome === "pid"){
    carregarConfiguracoes();
  }
}

// ===============================================================
// API
// ===============================================================

async function enviar(url){
  try{
    let resposta = await fetch(url);
    let texto = await resposta.text();
    return {ok: resposta.ok, texto: texto};
  }catch(e){
    return {ok:false, texto:"Erro de comunicação com o remoto"};
  }
}

function alertarSeErro(r){
  if(!r.ok){ alert(r.texto); }
}

// ===============================================================
// CONFIGURACOES (so preenche depois que a bomba enviou a config)
// ===============================================================

let configCarregada = false;

function preencherConfiguracoes(j){
  document.getElementById("capacidadeML").value = j.capacidade;
  document.getElementById("nivelMaximo").value = j.nivelMaximo;
  document.getElementById("kp").value = j.kp;
  document.getElementById("ki").value = j.ki;
  document.getElementById("kd").value = j.kd;
  document.getElementById("pwmMin").value = j.pwmMin;
  document.getElementById("pwmMax").value = j.pwmMax;
  document.getElementById("zonaMorta").value = j.zona;
  document.getElementById("secoLimiar").value = j.secoLimiar;
  document.getElementById("secoTempo").value = j.secoTempo;
  configCarregada = true;
}

async function carregarConfiguracoes(){
  try{
    let resposta = await fetch("/status", {cache:"no-store"});
    let j = await resposta.json();
    if(j.configOK){ preencherConfiguracoes(j); }
  }catch(e){
    console.log(e);
  }
}

// ===============================================================
// SETPOINT / MODO / MANUAL
// ===============================================================

function alterarSetpointVisual(v){
  document.getElementById("setpoint").innerText = v;
}

async function salvarSetpoint(v){
  alertarSeErro(await enviar("/setpoint?v="+encodeURIComponent(v)));
}

async function modoAutomatico(){
  alertarSeErro(await enviar("/modo?v=auto"));
}

async function modoManual(){
  alertarSeErro(await enviar("/modo?v=manual"));
}

function alterarManualVisual(v){
  document.getElementById("manualValor").innerText = v;
}

async function alterarManual(v){
  alertarSeErro(await enviar("/manual?v="+encodeURIComponent(v)));
}

async function desligarBomba(){
  document.getElementById("sliderManual").value = 0;
  document.getElementById("manualValor").innerText = 0;
  alertarSeErro(await enviar("/parar"));
}

async function reconhecerAlarmes(){
  let r = await enviar("/reconhecer");
  alert(r.texto);
}

// ===============================================================
// CALIBRACAO
// ===============================================================

async function calibrarCheio(){
  if(!confirm("Salvar posição atual como 100%?")){ return; }
  let r = await enviar("/calibrarCheio");
  alert(r.texto);
}

async function calibrarVazio(){
  if(!confirm("Salvar posição atual como 0%?")){ return; }
  let r = await enviar("/calibrarVazio");
  alert(r.texto);
}

async function salvarCapacidade(){
  let valor = document.getElementById("capacidadeML").value;
  if(valor === "" || Number(valor) <= 0){
    alert("Informe uma capacidade válida.");
    return;
  }
  let r = await enviar("/capacidade?v="+encodeURIComponent(valor));
  alert(r.texto);
}

async function salvarNivelMaximo(){
  let valor = document.getElementById("nivelMaximo").value;
  if(valor === "" || Number(valor) < 50 || Number(valor) > 100){
    alert("Informe um valor entre 50 e 100%.");
    return;
  }
  let r = await enviar("/nivelMax?v="+encodeURIComponent(valor));
  alert(r.texto);
}

async function salvarProtecaoSeco(){
  let a = document.getElementById("secoLimiar").value;
  let t = document.getElementById("secoTempo").value;
  if(a === "" || t === "" || Number(a) < 0 || Number(t) < 1){
    alert("Informe limiar >= 0 A e tempo >= 1 s.");
    return;
  }
  let r = await enviar("/protecaoSeco?a="+encodeURIComponent(a)+"&t="+encodeURIComponent(t));
  alert(r.texto);
}

// ===============================================================
// PID
// ===============================================================

async function salvarPID(){
  let campos = ["kp","ki","kd","pwmMin","pwmMax","zonaMorta"];
  let v = {};
  for(let c of campos){
    v[c] = document.getElementById(c).value;
    if(v[c] === ""){
      alert("Preencha todos os campos.");
      return;
    }
  }
  let url = "/pid?kp="+encodeURIComponent(v.kp)
          + "&ki="+encodeURIComponent(v.ki)
          + "&kd="+encodeURIComponent(v.kd)
          + "&min="+encodeURIComponent(v.pwmMin)
          + "&max="+encodeURIComponent(v.pwmMax)
          + "&zona="+encodeURIComponent(v.zonaMorta);
  let r = await enviar(url);
  alert(r.texto);
}

// ===============================================================
// VAZAO
// ===============================================================

async function iniciarTesteVazao(){
  let tempo = document.getElementById("tempoTeste").value;
  if(tempo === "" || Number(tempo) < 5){
    alert("Tempo mínimo de 5 segundos.");
    return;
  }
  let r = await enviar("/iniciarVazao?t="+encodeURIComponent(tempo));
  alert(r.texto);
}

async function calibrarVazao(){
  let ml = document.getElementById("volumeColetado").value;
  if(ml === "" || Number(ml) <= 0){
    alert("Informe os mL coletados.");
    return;
  }
  let r = await enviar("/calibrarVazao?ml="+encodeURIComponent(ml));
  alert(r.texto);
}

// ===============================================================
// ATUALIZACAO EM TEMPO REAL
// (nao mexe nos campos de configuracao depois de preenchidos)
// ===============================================================

const FALHAS_VESC = [
  "Nenhuma", "Sobretensão", "Subtensão", "DRV", "Sobrecorrente absoluta",
  "Sobretemperatura MOSFET", "Sobretemperatura motor", "Sobretensão gate driver",
  "Subtensão gate driver", "Subtensão MCU", "Reset por watchdog"
];

function texto(id, v){ document.getElementById(id).innerText = v; }

function status(id, t, classe){
  let e = document.getElementById(id);
  e.innerText = t;
  e.className = "valor " + classe;
}

function formatarTempo(s){
  let h = Math.floor(s/3600), m = Math.floor((s%3600)/60);
  return h > 0 ? (h+" h "+m+" min") : (m+" min "+(s%60)+" s");
}

async function atualizar(){
  try{
    let resposta = await fetch("/status", {cache:"no-store"});
    let j = await resposta.json();

    // LINK
    let banner = document.getElementById("bannerLink");
    if(j.loraErro !== 0){
      banner.style.display = "block";
      banner.innerText = "ERRO NO RÁDIO LoRa DO REMOTO (código " + j.loraErro + ") — reinicie a placa";
    }else if(!j.link){
      banner.style.display = "block";
      banner.innerText = j.temDados
        ? "SEM COMUNICAÇÃO COM A BOMBA — último dado há " + j.idade.toFixed(0) + " s"
        : "AGUARDANDO O NÓ DA BOMBA...";
    }else{
      banner.style.display = "none";
    }
    document.getElementById("conteudo").classList.toggle("desatualizado", !j.link);

    if(j.configOK && !configCarregada){ preencherConfiguracoes(j); }

    // NIVEL
    texto("nivelAtual", j.nivel.toFixed(1));
    texto("nivelTanque", j.nivel.toFixed(0)+"%");
    document.getElementById("aguaTanque").style.height = j.nivel+"%";
    document.getElementById("barraNivel").style.width = j.nivel+"%";
    texto("volumeAtual", j.volume.toFixed(0));

    // DISTANCIA
    texto("distancia", j.distancia.toFixed(1));
    texto("distanciaCalibracao", j.distancia.toFixed(1));

    // BOMBA
    texto("potenciaBomba", j.bomba.toFixed(1));
    document.getElementById("barraBomba").style.width = j.bomba+"%";
    texto("correnteResumo", j.vescIMotor.toFixed(2));

    // SETPOINT
    let slider = document.getElementById("sliderSetpoint");
    if(document.activeElement !== slider){
      slider.value = j.setpoint;
      texto("setpoint", j.setpoint.toFixed(0));
    }

    // MANUAL
    let sliderManual = document.getElementById("sliderManual");
    if(document.activeElement !== sliderManual){
      sliderManual.value = j.manual;
      texto("manualValor", j.manual.toFixed(0));
    }

    // MODO
    texto("modoAtual", j.modo);
    document.getElementById("botaoAuto").classList.toggle("ativo", j.modo !== "MANUAL");
    document.getElementById("botaoManual").classList.toggle("ativo", j.modo === "MANUAL");

    // VAZAO
    texto("vazaoEstimada", j.vazaoEstimada.toFixed(3));

    // SENSOR
    if(j.sensor){ status("statusSensor", "OK", "statusOK"); }
    else{ status("statusSensor", "ERRO", "statusErro"); }

    // SEGURANCA (mostra o alarme mais importante)
    if(j.paradaLocal){ status("statusSeguranca", "PARADA LOCAL", "statusErro"); }
    else if(j.alarmeSeco){ status("statusSeguranca", "BOMBA A SECO", "statusErro"); }
    else if(j.alarmeNivel){ status("statusSeguranca", "NÍVEL ALTO", "statusErro"); }
    else if(!j.vescOK){ status("statusSeguranca", "ESC SEM COMUNICAÇÃO", "statusErro"); }
    else{ status("statusSeguranca", "OK", "statusOK"); }

    // ESC
    let nomeFalha = j.vescFalha < FALHAS_VESC.length ? FALHAS_VESC[j.vescFalha] : ("Código " + j.vescFalha);
    if(!j.vescOK){ status("statusEscResumo", "SEM COMUNICAÇÃO", "statusErro"); }
    else if(j.vescFalha !== 0){ status("statusEscResumo", nomeFalha, "statusErro"); }
    else{ status("statusEscResumo", "OK", "statusOK"); }

    texto("vescTensao", j.vescTensao.toFixed(2));
    texto("vescIMotor", j.vescIMotor.toFixed(2));
    texto("vescIEntrada", j.vescIEntrada.toFixed(2));
    texto("vescTemp", j.vescTemp.toFixed(1));
    texto("vescDuty", (j.vescDuty*100).toFixed(1));
    if(j.vescOK){ status("vescStatus", "OK", "statusOK"); }
    else{ status("vescStatus", "ERRO", "statusErro"); }
    texto("vescFalha", nomeFalha);

    // LORA
    texto("loraRssi", j.rssi.toFixed(0));
    texto("loraSnr", j.snr.toFixed(1));
    texto("loraPerda", j.perda.toFixed(0));
    texto("loraIdade", j.temDados ? j.idade.toFixed(1) : "--");
    if(j.remotoOK){ status("loraVolta", j.rssiBomba + " dBm", "statusOK"); }
    else{ status("loraVolta", "NÃO", "statusErro"); }
    texto("uptime", formatarTempo(j.uptime));
    document.getElementById("avisoVersao").style.display = j.versaoErro ? "block" : "none";

    // CHEIO / VAZIO
    texto("calCheio", j.cheio.toFixed(1));
    texto("calVazio", j.vazio.toFixed(1));

    // PID
    texto("pidP", j.P.toFixed(2));
    texto("pidI", j.I.toFixed(2));
    texto("pidD", j.D.toFixed(2));
    texto("saidaPID", j.saidaPID.toFixed(1));

    // TESTE DE VAZAO
    texto("statusTeste", j.testeAtivo ? "Medindo..." : "Parado");
    texto("distInicial", j.distInicial.toFixed(1));
    texto("distFinal", j.distFinal.toFixed(1));
    texto("quedaTeste", j.queda.toFixed(1));
    texto("vazaoMedida", j.vazaoMedida.toFixed(3));
    texto("fatorTanque", j.fator.toFixed(3));

  }catch(e){
    console.log(e);
  }
}

// ===============================================================
// INICIO
// ===============================================================

carregarConfiguracoes();
setInterval(atualizar, 1000);
atualizar();

</script>
</body>
</html>
)rawliteral";
