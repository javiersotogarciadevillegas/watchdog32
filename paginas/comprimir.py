# Comprime las páginas de paginas.h y crea ../WatchdogPaginas.h (lo que usa el programa).
# Uso, después de cambiar paginas.h:   python paginas/comprimir.py
import gzip, hashlib, html, os, re

AQUI = os.path.dirname(os.path.abspath(__file__))
texto = open(os.path.join(AQUI, "paginas.h"), encoding="utf-8").read()

# El nombre de la hoja de estilos lleva una huella de lo que hay dentro: si cambia,
# el navegador la vuelve a pedir en vez de usar la que tenía guardada
texto = texto.replace("HUELLA_CSS", hashlib.sha1(re.search(r'R"css\((.*?)\)css"', texto, re.S).group(1).encode()).hexdigest()[:8])
texto = texto.replace("HUELLA_JS", hashlib.sha1(re.search(r'#define JS_TIPS R"js\((.*?)\)js"', texto, re.S).group(1).encode()).hexdigest()[:8])

# Las pantallas de ejemplo de la ayuda: son las del programa, congeladas (capturas/pantallas.html),
# y lo que se explica de cada una está en capturas/pasos.txt
pantallas = open(os.path.join(AQUI, "capturas", "pantallas.html"), encoding="utf-8").read()
texto = texto.replace("HUELLA_PANT", hashlib.sha1(pantallas.encode()).hexdigest()[:8])
figuras, actual = {}, None
for linea in open(os.path.join(AQUI, "capturas", "pasos.txt"), encoding="utf-8").read().split("\n"):
    if linea.startswith("# "):
        actual, titulo = linea[2:].split(" | ")
        figuras[actual] = [titulo]
    elif actual and " || " in linea: figuras[actual].append(linea.split(" || ")[1:])
def figura(m):
    titulo, *pasos = figuras.pop(m.group(1))
    ancho = re.search("=====%s (\\d+)\n" % m.group(1), pantallas).group(1)
    return ('<figure class="rec" data-n="%s" data-t="%s"><div class="lam" style="max-width:%spx">Cargando la pantalla de ejemplo...</div><ol>' % (m.group(1), html.escape(titulo), ancho)
            + "".join("<li><b>%s.</b> %s</li>" % tuple(html.escape(x, False) for x in p) for p in pasos) + "</ol></figure>")
texto = re.sub(r"<!--PANTALLA (\w+)-->", figura, texto)
if figuras: raise SystemExit("Pantallas sin usar en la ayuda: " + ", ".join(figuras))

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
        if m.group(1) in ("CSS_ENLACE", "JS_ENLACE", "CABECERA_HTML", "MENU_HTML"):
            salida.append('#define %s "%s"' % (m.group(1), macros[m.group(1)].replace('"', '\\"')))
    else:
        pagina = leer(m.end(), False).encode("utf-8")
        gz = gzip.compress(pagina, 9, mtime=0)
        salida.append("\nstatic const uint8_t %s[] PROGMEM = {  // %d letras, comprimido %d" % (m.group(2), len(pagina), len(gz)))
        salida += [",".join(map(str, gz[i:i + 32])) + "," for i in range(0, len(gz), 32)]
        salida.append("};")
        print(m.group(2), len(pagina), "->", len(gz))
gz = gzip.compress(pantallas.encode("utf-8"), 9, mtime=0)
salida.append("\nstatic const uint8_t PANTALLAS_AYUDA[] PROGMEM = {")
salida += [",".join(map(str, gz[i:i + 32])) + "," for i in range(0, len(gz), 32)]
salida.append("};")
print("PANTALLAS_AYUDA", len(pantallas), "->", len(gz))
salida.append("#endif\n")
open(os.path.join(AQUI, "..", "WatchdogPaginas.h"), "w", encoding="utf-8", newline="\n").write("\n".join(salida))

# El comparador suelto para el PC: las mismas funciones que la página /comparar
suelto = open(os.path.join(AQUI, "comparador.html"), encoding="utf-8").read()
suelto = suelto.replace("/*CSS*/", re.search(r'R"css\((.*?)\)css"', texto, re.S).group(1).strip())
suelto = suelto.replace("/*AYUDITAS*/", macros["JS_TIPS"].strip()).replace("/*COMPARA*/", macros["JS_COMPARA"].strip())
open(os.path.join(AQUI, "..", "guias", "Comparador_de_tableros.html"), "w", encoding="utf-8", newline="\n").write(suelto)
