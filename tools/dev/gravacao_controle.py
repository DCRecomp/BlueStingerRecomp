"""Gravacao de problema pelo controle: o item do menu, o atalho LB + RB, o aviso na tela e o F5 de sempre, nas duas edicoes.

Cada caso roda o jogo na janela, numa pasta propria dentro de --saida (copia do exe; preferencias e bugs ficam ao lado dele:
nada do usuario e tocado), com o controle virtual (BS_CONTROLE_VIRTUAL) e nenhuma tecla. So os casos do F5 mandam teclas, e
so para a janela daquele processo (PostMessage). Confere quantas gravacoes comecaram e foram salvas, abre cada relatorio
salvo (texto, comandos, captura e imagens), confere que LB + RB nao chegam ao jogo e que ele continua andando. As imagens
apresentadas em cada mudanca do menu e em cada aviso ficam em <saida>/<caso>/telas.

    python tools/dev/gravacao_controle.py --exe <bluestinger.exe> --saida tmp/<pasta> [--data <data>] [--casos O1,R1] [-j 4]
"""
import argparse
import ctypes
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
JUNTOS = ("leftshoulder", "rightshoulder")


def b(*nomes):
    """Um toque em cada botao, em sequencia."""
    return [("toque", n) for n in nomes]


def segurar(ms, *nomes):
    return [("segurar", ms, nomes or JUNTOS)]


def esperar(ms):
    return [("esperar", ms)]


# Original em ingles: Graphics 0, Audio 1, Subtitles 2, Controls 3, Restore 4, Return 5, Record 6, Quit 7
MENU_GRAVAR = b("back", *["dpdown"] * 6, "a")
CONTROLES = b("back", *["dpdown"] * 3, "a")  # Camera 0, Keyboard 1, Gamepad 2, o atalho 3
# Remastered: no menu inicial, Novo jogo; a pausa so existe fora do titulo
JOGO = b("a") + esperar(8000)
# pausa da Remastered sem perfil: Salvar e Carregar desativados (a selecao pula): Resume, Settings, Record
PAUSA_GRAVAR = b("back", "dpdown", "dpdown", "a")

# caso: edicao, inicio (ms), passos, comecos e salvos esperados pelo controle, o que mais conferir
PT = {"legendas.toml": 'ligadas = false\nidioma = "pt-BR"\ntamanho = 100\n'}  # os avisos em portugues, o texto mais longo
CASOS = {
    "O1": dict(nome="menu: comeca e salva", passos=MENU_GRAVAR + esperar(7500) + MENU_GRAVAR, comecos=1, salvos=1, avisos=2),
    "O2": dict(nome="atalho: comeca e salva, duas vezes", passos=(segurar(1900) + esperar(2500)) * 4, comecos=2, salvos=2, sem_menu=True,
               avisos=4, antes=PT),
    "O3": dict(nome="nao dispara: um botao, aperto curto, menu aberto, saindo do menu", comecos=0, salvos=0, avisos=0,
               passos=segurar(3000, "leftshoulder") + segurar(3000, "rightshoulder") + segurar(1200) + [("rapidos", 12)] + b("back") +
               segurar(2500) + [("sair_do_menu_segurando", 2500)]),
    "O4": dict(nome="atalho desligado no menu; o item continua", passos=CONTROLES + b("dpdown", "dpdown", "dpdown", "a", "b", "b") +
               segurar(2500) + esperar(500) + MENU_GRAVAR + esperar(1000) + segurar(2500) + MENU_GRAVAR, comecos=1, salvos=1, avisos=2,
               arquivo="atalho_controle = false"),
    "O5": dict(nome="atalho desligado no arquivo", passos=segurar(3000), comecos=0, salvos=0, avisos=0,
               antes={"gravacao.toml": "atalho_controle = false\n"}),
    "O6": dict(nome="RB ligado a uma acao: o atalho cede", passos=CONTROLES + b("dpdown", "dpdown", "a", "dpdown", "a", "rightshoulder", "b", "b", "b") +
               segurar(3000), comecos=0, salvos=0, avisos=0, log=[r"\[menu\] controles: \d+ acoes gravadas"], lbrb_livres=False),
    "O7": dict(nome="F5 comeca e salva, com a pergunta", passos=esperar(9000), f5=2, comecos=0, salvos=0, avisos=0),
    "O8": dict(nome="atalho comeca, F5 salva", passos=segurar(1900) + esperar(9000), f5=1, comecos=1, salvos=0, avisos=1),
    "R1": dict(nome="pausa: comeca e salva", inicio=30000, pausas=2, passos=JOGO + PAUSA_GRAVAR + esperar(7500) + PAUSA_GRAVAR, comecos=1, salvos=1, avisos=2),
    "R2": dict(nome="atalho no jogo; salva com a pausa aberta", inicio=30000, pausas=1, passos=JOGO + segurar(1900) + esperar(2500) + b("back") + segurar(1900) + esperar(1500) +
               b("b"), comecos=1, salvos=1, avisos=2, antes=PT),
    "R3": dict(nome="atalho no menu inicial", inicio=30000, pausas=0, passos=segurar(1900) + esperar(2500) + segurar(1900), comecos=1, salvos=1,
               avisos=2),
    "R4": dict(nome="nao dispara nas configuracoes nem num aperto curto", inicio=30000, pausas=1, passos=JOGO + segurar(1200) + b("back", "dpdown", "a") + segurar(3000) +
               b("b", "b"), comecos=0, salvos=0, avisos=0),
    "R5": dict(nome="F5 comeca e salva, com a pergunta", passos=esperar(9000), f5=2, comecos=0, salvos=0, avisos=0),
}


def roteiro(passos, inicio):
    """O texto do controle virtual e os trechos em que so LB e/ou RB estiveram apertados."""
    t, linhas = inicio, ["0 conectar"]

    def ev(ms, n, v):
        linhas.append("%d %s %d" % (ms, n, v))

    for p in passos:
        if p[0] == "toque":
            ev(t, p[1], 1), ev(t + 100, p[1], 0)
            t += 400
        elif p[0] == "segurar":
            for n in p[2]:
                ev(t, n, 1), ev(t + p[1], n, 0)
            t += p[1] + 300
        elif p[0] == "rapidos":  # os dois juntos, varias vezes, mais de 1,5 s no total
            for _ in range(p[1]):
                for n in JUNTOS:
                    ev(t, n, 1), ev(t + 150, n, 0)
                t += 250
        elif p[0] == "sair_do_menu_segurando":
            for n in JUNTOS:
                ev(t, n, 1)
            ev(t + 200, "back", 1), ev(t + 300, "back", 0)
            for n in JUNTOS:
                ev(t + 200 + p[1], n, 0)
            t += p[1] + 500
        else:
            t += p[1]
    linhas = linhas[:1] + sorted(linhas[1:], key=lambda s: int(s.split()[0]))
    linhas.append("%d sair" % (t + 2500))
    return "\n".join(linhas) + "\n"


# ---- teclas para a janela de um processo (so os casos do F5) ----
def janelas(pid):
    u, achadas = ctypes.windll.user32, []

    def ver(h, _):
        dono = ctypes.c_ulong()
        u.GetWindowThreadProcessId(ctypes.c_void_p(h), ctypes.byref(dono))
        if dono.value == pid and u.IsWindowVisible(ctypes.c_void_p(h)):
            t = ctypes.create_unicode_buffer(300)
            u.GetWindowTextW(ctypes.c_void_p(h), t, 300)
            achadas.append((h, t.value))
        return True

    u.EnumWindows(ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)(ver), None)
    return achadas


def tecla(h, vk, scan):
    post = ctypes.windll.user32.PostMessageW
    post(ctypes.c_void_p(h), 0x100, vk, 1 | scan << 16)
    time.sleep(0.08)
    post(ctypes.c_void_p(h), 0x101, vk, 1 | scan << 16 | 0xC0000000)


def esperar_janela(pid, texto, segundos=10):
    fim = time.time() + segundos
    while time.time() < fim:
        for h, t in janelas(pid):
            if texto in t:
                return h
        time.sleep(0.05)
    return None


def focar(h):
    """A caixa da descricao so aceita teclas em foco; o Windows so deixa trocar o foco quem ja o tem (AttachThreadInput)."""
    u = ctypes.windll.user32
    for _ in range(20):
        frente = u.GetForegroundWindow()
        if frente == h:
            return True
        eu, dele = ctypes.windll.kernel32.GetCurrentThreadId(), u.GetWindowThreadProcessId(ctypes.c_void_p(frente), None)
        u.AttachThreadInput(eu, dele, True)
        u.BringWindowToTop(ctypes.c_void_p(h)), u.SetForegroundWindow(ctypes.c_void_p(h))
        u.AttachThreadInput(eu, dele, False)
        time.sleep(0.1)
    return False


FOCO = threading.Lock()  # um caso do F5 por vez na caixa da descricao


def apertar_f5(pid, vezes, erros):
    h = esperar_janela(pid, "Blue Stinger")
    if not h:
        return erros.append("sem a janela do jogo")
    if vezes == 2:
        tecla(h, 0x74, 0x3F)
        if not esperar_janela(pid, "F5 encerra", 3):
            erros.append("o titulo nao mostrou a gravacao do F5")
        time.sleep(1.5)
    tecla(h, 0x74, 0x3F)
    p = esperar_janela(pid, "Descreva o problema")
    if not p:
        return erros.append("a pergunta do F5 nao abriu")
    with FOCO:
        if not focar(p):
            erros.append("a caixa da descricao nao ganhou o foco")
        time.sleep(0.3)
        for c in "teste F5":
            ctypes.windll.user32.PostMessageW(ctypes.c_void_p(p), 0x102, ord(c), 1)
        time.sleep(0.3)
        tecla(p, 0x0D, 0x1C)
        m = esperar_janela(pid, "Relatorio salvo")
    if not m:
        return erros.append("o aviso do F5 nao abriu")
    ctypes.windll.user32.PostMessageW(ctypes.c_void_p(m), 0x10, 0, 0)


def abrir_relatorio(d, motivo, lbrb_livres, erros):
    """Le o que quem investiga leria: tudo tem de existir e fazer sentido."""
    nome = os.path.basename(d)
    try:
        texto = open(os.path.join(d, "relatorio.txt"), encoding="utf-8").read()
        for t in ["Motivo / Reason: " + motivo] + (["teste F5"] if motivo == "F5" else ["gravado pelo controle"]):
            if t not in texto:
                erros.append("%s: relatorio sem %r" % (nome, t))
        linhas = [l.split("\t") for l in open(os.path.join(d, "controles.tsv"), encoding="utf-8").read().splitlines()]
        if len(linhas) < 60:
            erros.append("%s: so %d amostras" % (nome, len(linhas)))
        if lbrb_livres and len({l[2] for l in linhas[1:]}) != 1:  # nenhum outro botao e apertado com o jogo andando
            erros.append("%s: o jogo recebeu botoes: %s" % (nome, sorted({l[2] for l in linhas[1:]})))
        with open(os.path.join(d, "captura.bmp"), "rb") as f:
            c = f.read()
        w, h = struct.unpack_from("<ii", c, 18)
        if c[:2] != b"BM" or w < 320 or abs(h) < 200 or len(c) < w * abs(h) * 3:
            erros.append("%s: captura invalida (%dx%d, %d bytes)" % (nome, w, h, len(c)))
    except (OSError, IndexError, struct.error) as e:
        erros.append("%s: nao abre: %s" % (nome, e))


# leve: sem graficos.toml a Remastered usaria o maximo, e varias janelas juntas passariam do que a placa aguenta
GRAFICOS = """preset = "personalizado"
[imagem]
resolucao = "original"
[tela]
modo = "janela"
largura = 1280
altura = 720
proporcao = "16:9"
renderizador = "vulkan"
"""


def rodar(a, caso):
    c, erros = CASOS[caso], []
    d = os.path.join(a.saida, caso)
    os.makedirs(os.path.join(d, "telas"))
    exe = os.path.join(d, "bluestinger.exe")
    shutil.copy2(a.exe, exe)
    if caso[0] == "R":
        open(os.path.join(d, "instalacao.toml"), "w").write('[edicao]\nperfil = "remastered"\n')
        open(os.path.join(d, "graficos.toml"), "w").write(GRAFICOS)
    for n, t in c.get("antes", {}).items():
        open(os.path.join(d, n), "w", encoding="utf-8").write(t)
    pad = os.path.join(d, "pad.txt")
    texto = roteiro(c["passos"], c.get("inicio", 8000))
    open(pad, "w", encoding="utf-8").write(texto)
    limite = int(texto.split()[-2]) / 1000 + 25  # o roteiro fecha o jogo; passou disso, travou
    env = {k: v for k, v in os.environ.items() if not k.startswith("BS_")}
    env.update({"BS_CONTROLE_VIRTUAL": pad, "BS_RELOGIO_FIXO": "1700000000", "BS_MENU_CAPTURA": os.path.join(d, "telas")})
    with open(os.path.join(d, "jogo.txt"), "w", encoding="utf-8") as f:
        p = subprocess.Popen([exe, "--data", a.data, "--saves-pasta", os.path.join(d, "saves")], stdout=f, stderr=subprocess.STDOUT,
                             env=env, cwd=d)
        try:
            if c.get("f5"):
                fim = time.time() + 20  # o O8 aperta F5 com a gravacao do atalho em curso; os outros, com o jogo andando
                while c["comecos"] and time.time() < fim and "gravacao iniciada pelo controle" not in open(f.name, encoding="utf-8", errors="replace").read():
                    time.sleep(0.2)
                time.sleep(2 if c["comecos"] else 11)
                apertar_f5(p.pid, c["f5"], erros)
            rc = p.wait(limite)
        except subprocess.TimeoutExpired:
            p.kill()
            rc = "nao fechou"
    log = open(os.path.join(d, "jogo.txt"), encoding="utf-8", errors="replace").read()
    if rc != 0:
        erros.append("saida: %s" % rc)
    comecos, salvos = log.count("gravacao iniciada pelo controle"), re.findall(r"gravacao salva pelo controle: (\S+)", log)
    if (comecos, len(salvos)) != (c["comecos"], c["salvos"]):
        erros.append("comecos %d (esperado %d), salvos %d (esperado %d)" % (comecos, c["comecos"], len(salvos), c["salvos"]))
    pastas = sorted(glob.glob(os.path.join(d, "bugs", "*")))
    esperadas = c["salvos"] + (1 if c.get("f5") else 0)
    if len(pastas) != esperadas or any(x.endswith(".tmp") for x in pastas):
        erros.append("pastas em bugs: %s (esperado %d)" % ([os.path.basename(x) for x in pastas], esperadas))
    for x in pastas:
        abrir_relatorio(x, "F5" if c.get("f5") else "controle / gamepad", c.get("lbrb_livres", True), erros)
    if c.get("sem_menu") and "[menu] aberto" in log:
        erros.append("o menu abriu")
    for r in c.get("log", []):
        if not re.search(r, log):
            erros.append("log sem %r" % r)
    if "arquivo" in c:
        g = os.path.join(d, "gravacao.toml")
        if not os.path.exists(g) or c["arquivo"] not in open(g, encoding="utf-8").read():
            erros.append("gravacao.toml sem %r" % c["arquivo"])
    if caso[0] == "O":  # o jogo nao ficou pausado
        ev = [m.group(1) for m in re.finditer(r"\[menu\] (aberto|fechado)", log)]
        if ev != ["aberto", "fechado"] * (len(ev) // 2):
            erros.append("menu: %s" % ev)
    if "pausas" in c:
        if "[remaster] menu inicial" not in log:
            erros.append("o menu inicial nao abriu")
        if log.count("[remaster] pausa no VBlank") != c["pausas"]:
            erros.append("pausas: %d (esperado %d)" % (log.count("[remaster] pausa no VBlank"), c["pausas"]))
    m = re.search(r"desempenho: (\d+) VBlanks", log)
    telas = len(glob.glob(os.path.join(d, "telas", "*.bmp")))
    avisos = log.count("[aviso] ")
    if avisos != c["avisos"]:
        erros.append("avisos na tela: %d (esperado %d)" % (avisos, c["avisos"]))
    print("[%s] %s %s: comecos %d, salvos %d, avisos %d, telas %d, VBlanks %s%s" % (
        "ok" if not erros else "FALHA", caso, c["nome"], comecos, len(salvos), avisos, telas, m.group(1) if m else "?",
        "".join("\n        " + e for e in erros)), flush=True)
    return not erros


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--saida", required=True)
    ap.add_argument("--data", default=os.path.join(REPO, "dist", "BlueStinger-Preview", "data"))
    ap.add_argument("--casos", default=",".join(CASOS))
    ap.add_argument("-j", type=int, default=4)
    a = ap.parse_args()
    a.exe, a.saida, a.data = map(os.path.abspath, (a.exe, a.saida, a.data))
    if not os.path.isfile(os.path.join(a.data, "disc.manifest")):  # sem os dados o jogo so mostraria a janela de erro
        sys.exit("sem disc.manifest em %s: passe --data" % a.data)
    casos = a.casos.split(",")
    casos.sort(key=lambda c: -int(roteiro(CASOS[c]["passos"], CASOS[c].get("inicio", 8000)).split()[-2]))  # os longos primeiro
    with ThreadPoolExecutor(a.j) as ex:
        ok = list(ex.map(lambda c: rodar(a, c), casos))
    print("%d casos, %d falhas (%s)" % (len(ok), ok.count(False), a.saida))
    return 0 if all(ok) else 1


if __name__ == "__main__":
    sys.exit(main())
