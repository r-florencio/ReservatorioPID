"""
Simulacao simplificada da malha de nivel (Controle de Sistemas Dinamicos - FAG).

Modelo do reservatorio (balanco de massa, nivel em %):
    dL/dt = (100 / V) * (q_e - q_s),   q_e = Qmax * u / 100
=>  L(s)/U(s) = Kb / s,  Kb = Qmax / V   [(%/s) por % de potencia]

O controlador reproduz o algoritmo de atualizarPID() do no da bomba:
periodo de 1 s, zona morta, PWM minimo, anti-windup condicional e
derivada sobre o erro. A vazao da bomba e suposta proporcional a potencia.
"""
from pathlib import Path

import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

# ---------------- Parametros ----------------
V     = 1200.0          # mL: reservatorio superior de 1,2 L
QMAX  = 4000.0 / 60.0   # mL/s: vazao nominal da bomba em 12 V (4 L/min)
QS    = 400.0 / 60.0    # mL/s: consumo usado no segundo caso (0,4 L/min)
KB    = QMAX / V        # (%/s) por %

# Ganhos e limites padrao do firmware
KP, KI, KD = 2.0, 0.05, 0.30
PWM_MIN, PWM_MAX, ZONA = 20.0, 100.0, 0.5
NIVEL_MAX = 98.0
TS  = 1.0               # periodo do PID (s)
DT  = 0.05              # passo de integracao do modelo (s)


def simular(sp=70.0, l0=30.0, qs_ml_s=0.0, t_final=120.0):
    n = int(t_final / DT)
    t = np.arange(n) * DT
    nivel = np.zeros(n)
    bomba = np.zeros(n)

    L = l0
    integral, erro_ant, u = 0.0, 0.0, 0.0
    passos_pid = int(round(TS / DT))

    for k in range(n):
        if k % passos_pid == 0:                      # atualizarPID() a cada 1 s
            erro = sp - L
            if erro <= ZONA:
                u = 0.0
                integral *= 0.85
                erro_ant = erro
            else:
                p = KP * erro
                d = KD * (erro - erro_ant) / TS
                if p + integral + d < PWM_MAX:
                    integral += KI * erro * TS
                integral = min(max(integral, 0.0), PWM_MAX)
                saida = min(max(p + integral + d, 0.0), PWM_MAX)
                if 0.0 < saida < PWM_MIN:
                    saida = PWM_MIN
                u = saida
                erro_ant = erro
        if L >= NIVEL_MAX:                           # intertravamento
            u = 0.0

        q_e = QMAX * u / 100.0
        L += (q_e - qs_ml_s) / V * 100.0 * DT
        L = min(max(L, 0.0), 100.0)

        nivel[k] = L
        bomba[k] = u

    return t, nivel, bomba


if __name__ == "__main__":
    sp, l0 = 70.0, 30.0
    tau = 1.0 / (KP * KB)

    t, n_a, b_a = simular(sp, l0, qs_ml_s=0.0)
    _, n_b, b_b = simular(sp, l0, qs_ml_s=QS)               # consumo de 0,4 L/min
    teorico = sp - (sp - l0) * np.exp(-t / tau)             # malha P linear

    print(f"Kb = {KB:.5f} (%/s)/%   tau (so P) = {tau:.1f} s   ts(2%) ~ {4*tau:.0f} s")
    for nome, niv in (("sem consumo", n_a), ("com consumo", n_b)):
        idx = np.argmax(niv >= sp - 2.0)
        print(f"{nome}: chega a 68 % em {t[idx]:.0f} s; nivel final {niv[-1]:.2f} %")
    # liga/desliga no fim do caso com consumo
    fim = t > 60
    trocas = np.sum(np.abs(np.diff((b_b[fim] > 0).astype(int))))
    print(f"com consumo: nivel entre {n_b[fim].min():.2f} e {n_b[fim].max():.2f} %; "
          f"{trocas} mudancas liga/desliga entre 60 s e 120 s")

    plt.rcParams.update({"font.family": "DejaVu Serif", "font.size": 10})
    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(7.2, 5.4), sharex=True,
                                   gridspec_kw={"height_ratios": [3, 2]})
    ax1.plot(t, teorico, color="#9aa59f", lw=1.2, ls=":", label=f"Modelo linear, só P (τ = {tau:.0f} s)")
    ax1.plot(t, n_a, color="#1F5C3A", lw=1.8, label="Algoritmo do firmware, sem consumo")
    ax1.plot(t, n_b, color="#C0392B", lw=1.4, ls="--", label="Algoritmo do firmware, consumo de 0,4 L/min")
    ax1.axhline(sp, color="black", lw=0.8)
    ax1.text(4, sp + 1.2, "Setpoint 70 %", fontsize=9)
    ax1.set_ylabel("Nível (%)")
    ax1.set_ylim(25, 80)
    ax1.grid(alpha=0.3)
    ax1.legend(loc="lower right", fontsize=8.5, frameon=True)

    ax2.plot(t, b_a, color="#1F5C3A", lw=1.4, label="Sem consumo")
    ax2.plot(t, b_b, color="#C0392B", lw=1.0, ls="--", label="Com consumo de 0,4 L/min")
    ax2.set_ylabel("Potência da bomba (%)")
    ax2.set_xlabel("Tempo (s)")
    ax2.set_ylim(-3, 105)
    ax2.grid(alpha=0.3)
    ax2.legend(loc="upper right", fontsize=8.5)

    fig.tight_layout()
    saida = Path(__file__).resolve().parent.parent / "docs" / "img" / "fig_simulacao.png"
    saida.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(saida, dpi=200)
    print("figura salva em", saida)
