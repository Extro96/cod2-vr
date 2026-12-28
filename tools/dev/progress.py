# The progress bars of the manual reload in README.md, between the two marks. Edit WEAPONS, then: python tools/dev/progress.py
# One letter per criterion done: R = reload by hand, A = display (rounds left, blinking), S = sound, V = validated in the headset
import pathlib, re

CRITERIA = (("R", "Rechargement"), ("A", "Affichage"), ("S", "Son"), ("V", "Validé"))
WEAPONS = {
    "Pistolets": {"TT-30": "RAV", "Colt M1911": "RAV", "Luger P08": "RAV", "Webley": "RAV"},
    "Mitraillettes": {"MP40": "RAV", "MP44": "RAV", "Sten": "RAV", "Thompson": "RAV", "PPSh-41": "RAV", "PPS-42": "RAV"},
    "Fusils à chargeur": {"Gewehr 43": "", "Gewehr 43 à lunette": "", "SVT-40": "", "M1 Carbine": ""},
    "Fusils-mitrailleurs": {"BAR": "", "Bren": ""},
    "Fusils à verrou": {"Kar98k": "", "Kar98k à lunette": "", "Lee-Enfield": "", "Lee-Enfield à lunette": "", "Mosin-Nagant": "",
                        "Mosin-Nagant à lunette": "", "Springfield": ""},
    "M1 Garand": {"M1 Garand": ""},
    "Lance-roquettes": {"Panzerschreck": ""},
}


def bar(done, total, width):
    full = round(width * done / total)
    return f"`{'█' * full}{'░' * (width - full)}` {round(100 * done / total)} %"


n = len(CRITERIA)
every = [w for c in WEAPONS.values() for w in c.values()]
out = [f"**Total : {bar(sum(map(len, every)), n * len(every), 20)}**", "", "| Catégorie | Avancement | Armes validées |", "|---|---|---|"]
for name, c in WEAPONS.items():
    out.append(f"| {name} | {bar(sum(map(len, c.values())), n * len(c), 20)} | {sum('V' in w for w in c.values())} / {len(c)} |")
for name, c in WEAPONS.items():
    out += ["", f"### {name}", "", "| Arme | Avancement | " + " | ".join(t for _, t in CRITERIA) + " |", "|---|---|" + ":-:|" * n]
    out += [f"| {w} | {bar(len(d), n, 8)} | " + " | ".join("✅" if k in d else "⬜" for k, _ in CRITERIA) + " |" for w, d in c.items()]

path = pathlib.Path(__file__).resolve().parents[2] / "README.md"
raw = path.read_bytes().decode("utf-8")
nl = "\r\n" if "\r\n" in raw else "\n"
text, found = re.subn(r"(<!-- progress -->\n).*?(<!-- /progress -->)", lambda m: m[1] + "\n".join(out) + "\n" + m[2], raw.replace("\r\n", "\n"), flags=re.S)
assert found == 1, "marks not found in README.md"
path.write_bytes(text.replace("\n", nl).encode("utf-8"))
