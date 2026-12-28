# Comprime las páginas de paginas.h y crea ../WatchdogPaginas.h (lo que usa el programa).
# Uso, después de cambiar paginas.h:   python paginas/comprimir.py
import gzip, os, re

AQUI = os.path.dirname(os.path.abspath(__file__))
texto = open(os.path.join(AQUI, "paginas.h"), encoding="utf-8").read()

TROZO = re.compile(r'\s*(?:R"(\w*)\((.*?)\)\1"|"((?:[^"\\]|\\.)*)"|(\w+)|(;)|(//[^\n]*\n))', re.S)
macros = {}

def leer(pos, fin_de_linea):
    """Junta los trozos de texto y las macros que van seguidos."""
    partes = []
    while True:
        if fin_de_linea and re.match(r"[ \t]*\n", texto[pos:]): break
        m = TROZO.match(texto, pos)
        if not m: raise SystemExit("No entiendo esto: " + texto[pos:pos + 80])
        pos = m.end()
        if m.group(5): break
        if m.group(6): continue
        if m.group(2) is not None: partes.append(m.group(2))
        elif m.group(3) is not None: partes.append(m.group(3).replace('\\"', '"'))
        else: partes.append(macros[m.group(4)])
    return "".join(partes)

salida = ["#ifndef WATCHDOG_PAGINAS_H\n#define WATCHDOG_PAGINAS_H\n"
          "// ⚠️ NO TOCAR: lo crea paginas/comprimir.py a partir de paginas/paginas.h\n#include <Arduino.h>\n"]
for m in re.finditer(r'^#define (\w+) (?=R?")|^static const char (\w+)\[\] PROGMEM = ', texto, re.M):
    if m.group(1):
        macros[m.group(1)] = leer(m.end(), True)
        if m.group(1) in ("CABECERA_HTML", "MENU_HTML"):
            salida.append('#define %s "%s"' % (m.group(1), macros[m.group(1)].replace('"', '\\"')))
    else:
        pagina = leer(m.end(), False).encode("utf-8")
        gz = gzip.compress(pagina, 9, mtime=0)
        salida.append("\nstatic const uint8_t %s[] PROGMEM = {  // %d letras, comprimido %d" % (m.group(2), len(pagina), len(gz)))
        salida += [",".join(map(str, gz[i:i + 32])) + "," for i in range(0, len(gz), 32)]
        salida.append("};")
        print(m.group(2), len(pagina), "->", len(gz))
salida.append("#endif\n")
open(os.path.join(AQUI, "..", "WatchdogPaginas.h"), "w", encoding="utf-8", newline="\n").write("\n".join(salida))
