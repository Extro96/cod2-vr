# The progress bars of the manual reload in README.md, between the two marks. Edit WEAPONS, then: python tools/dev/progress.py
# One letter per criterion done: R = reload by hand, D = display (rounds left, blinking), S = sound
import pathlib, re

CRITERIA = (("R", "Reload"), ("D", "Display"), ("S", "Sound"))
WEAPONS = {
    "Pistols": {"TT-30": "RDS", "Colt M1911": "RDS", "Luger P08": "RDS", "Webley": "RDS"},
    "Submachine guns": {"MP40": "RDS", "MP44": "RDS", "Sten": "RDS", "Thompson": "RDS", "PPSh-41": "RDS", "PPS-42": "RDS"},
    "Magazine rifles": {"Gewehr 43": "RDS", "Gewehr 43 (scoped)": "RDS", "SVT-40": "RDS", "M1 Carbine": "RDS"},
    "Light machine guns": {"BAR": "RDS", "Bren": "RDS"},
    "Bolt action rifles": {"Kar98k": "RDS", "Kar98k (scoped)": "RDS", "Lee-Enfield": "RDS", "Lee-Enfield (scoped)": "RDS", "Mosin-Nagant": "RDS",
                        "Mosin-Nagant (scoped)": "RDS", "Springfield": "RDS"},
    "M1 Garand": {"M1 Garand": "RDS"},
    "Rocket launchers": {"Panzerschreck": "RDS"},
}


def bar(done, total, width):
    full = round(width * done / total)
    return f"`{'█' * full}{'░' * (width - full)}` {round(100 * done / total)}%"


n = len(CRITERIA)
every = [w for c in WEAPONS.values() for w in c.values()]
out = [f"**Total: {bar(sum(map(len, every)), n * len(every), 20)}**", "", "| Category | Progress |", "|---|---|"]
for name, c in WEAPONS.items():
    out.append(f"| {name} | {bar(sum(map(len, c.values())), n * len(c), 20)} |")
for name, c in WEAPONS.items():
    out += ["", f"### {name}", "", "| Weapon | Progress | " + " | ".join(t for _, t in CRITERIA) + " |", "|---|---|" + ":-:|" * n]
    out += [f"| {w} | {bar(len(d), n, 8)} | " + " | ".join("✅" if k in d else "⬜" for k, _ in CRITERIA) + " |" for w, d in c.items()]

path = pathlib.Path(__file__).resolve().parents[2] / "README.md"
raw = path.read_bytes().decode("utf-8")
nl = "\r\n" if "\r\n" in raw else "\n"
text, found = re.subn(r"(<!-- progress -->\n).*?(<!-- /progress -->)", lambda m: m[1] + "\n".join(out) + "\n" + m[2], raw.replace("\r\n", "\n"), flags=re.S)
assert found == 1, "marks not found in README.md"
path.write_bytes(text.replace("\n", nl).encode("utf-8"))
