#!/usr/bin/env python3
"""Conta os encerramentos que travam: abre um programa curto muitas vezes e espera cada um sair.

    python tools/dev/encerramento.py build/app/bluestinger.exe [--vezes 4000] [--paralelo 7] [-- argumentos]

Sem argumentos, usa --version. Confere tambem o codigo de saida e a saida de todas as execucoes. A falha e rara (cerca de 1
em 1000 antes da correcao de 2026-12-24): menos de 4000 aberturas nao prova nada. Sai com 1 se alguma travou ou diferiu.
"""
import argparse
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("exe")
ap.add_argument("--vezes", type=int, default=4000)
ap.add_argument("--paralelo", type=int, default=7)
ap.add_argument("--limite", type=float, default=15, help="segundos ate contar como travado")
corte = sys.argv.index("--") if "--" in sys.argv else len(sys.argv)
a = ap.parse_args(sys.argv[1:corte])
argumentos = sys.argv[corte + 1:] or ["--version"]


def uma(_):
    try:
        r = subprocess.run([a.exe, *argumentos], capture_output=True, timeout=a.limite)
        return r.returncode, r.stdout, r.stderr
    except subprocess.TimeoutExpired:
        return "travou", b"", b""


with ThreadPoolExecutor(a.paralelo) as p:
    conta = Counter(p.map(uma, range(a.vezes)))
for (codigo, saida, erro), n in conta.most_common(5):
    print(f"{n:6} x codigo {codigo}, {len(saida)} bytes na saida, {len(erro)} no erro")
travou = sum(n for (codigo, _, _), n in conta.items() if codigo == "travou")
print(f"travou {travou} de {a.vezes}; resultados diferentes: {len(conta)}")
sys.exit(1 if len(conta) != 1 or travou else 0)
