"""As fontes japonesa e chinesa do menu e das legendas: so os caracteres usados, tirados da Noto Sans JP/SC (OFL 1.1).

    python -P tools/dev/fontes_cjk.py <NotoSansJP[wght].ttf> <NotoSansSC[wght].ttf> [pasta dos pacotes de legendas]

(-P: nao importa nada da pasta do script.) Junta os caracteres de app/ui_text.cpp e settings_menu.cpp com os dos pacotes legendas-ja e legendas-zh* e grava
third_party/fonts/noto-sans-cjk/BSMenu{JP,SC}-{Regular,SemiBold}.ttf. Precisa do fontTools. Rode de novo quando um texto
japones ou chines mudar (o teste remaster_desenho acusa o caractere que faltar).
"""
import hashlib
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "third_party/fonts/noto-sans-cjk"


def chars(files):
    return {c for f in files for c in f.read_text(encoding="utf8") if ord(c) >= 0x2E80}


def main():
    src = {"JP": sys.argv[1], "SC": sys.argv[2]}
    packs = Path(sys.argv[3]) if len(sys.argv) > 3 else ROOT / "mods-padrao"
    base = chars([ROOT / "app/ui_text.cpp", ROOT / "app/settings_menu.cpp"])
    missing = {}
    OUT.mkdir(parents=True, exist_ok=True)
    for lang, pat in (("JP", "legendas-ja*"), ("SC", "legendas-zh*")):
        use = base | chars([f for d in sorted(packs.glob(pat)) for f in sorted(d.rglob("*.toml"))])
        for name, weight in (("Regular", 400), ("SemiBold", 600)):
            f = instancer.instantiateVariableFont(TTFont(src[lang]), {"wght": weight})
            o = subset.Options()
            o.layout_features, o.hinting, o.notdef_outline, o.name_IDs = [], False, True, [0, 1, 2, 3, 4, 5, 6, 13, 14]
            s = subset.Subsetter(o)
            s.populate(unicodes=[ord(c) for c in use])
            s.subset(f)
            family = f"BS Menu {lang}"  # nome proprio: e uma versao alterada
            for rec in f["name"].names:
                new = {1: family, 2: name, 3: f"{family} {name}", 4: f"{family} {name}", 6: f"BSMenu{lang}-{name}"}.get(rec.nameID)
                if new:
                    rec.string = new
            f["head"].modified = f["head"].created  # mesma entrada, mesmo arquivo
            f.recalcTimestamp = False
            path = OUT / f"BSMenu{lang}-{name}.ttf"
            f.save(path)
            cmap = f.getBestCmap()
            print(path.name, path.stat().st_size, hashlib.sha256(path.read_bytes()).hexdigest(), f"{len(cmap)} caracteres")
            missing[lang] = {c for c in use if ord(c) not in cmap}
    # uma fonte cobre o que falta na outra; aqui fica o que nenhuma tem
    print("sem glifo nas duas:", [hex(ord(c)) for c in sorted(missing["JP"] & missing["SC"])])


main()
