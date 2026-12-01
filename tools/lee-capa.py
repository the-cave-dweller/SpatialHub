#!/usr/bin/env python3
"""Acts as OdysseyVK's viewer before the layer (v1.18): it says it reads (its heartbeat), waits for it to copy and saves one
depth of the game, the one the viewer would get. It is the partner of simula-capa.py, which acts as the layer.

  python3 tools/lee-capa.py OUTPUT [--segundos 20] [--espera 60]
  python3 tools/lee-capa.py - --fases no:15,si:15,no:15,si:15 [--tarjeta 0]

With --fases it saves nothing: it measures. In each «si» phase it tells the layer it reads (and the layer copies the depth on
each frame); in each «no», it keeps quiet (and after 2 s the layer stops copying). For each one it says the frames the game
presents per second (the layer counts them, with a viewer or without), the copies per second and, with --tarjeta N, what
nvidia-smi shows for that card. The first 3 seconds of each phase do not count. It is what giving its depth costs the game.

It leaves OUTPUT.r32f (float32, the top row first), OUTPUT.png (from black = 0 to white = the maximum) and says its measures.
ODYSSEYVK_PROFUNDIDAD_SHM changes the shared memory, as in the layer and the viewer. D32 and D16 (with or without stencil).
The protocol: capa/protocolo.h."""
import argparse
import mmap
import os
import struct
import sys
import time

MAGIA, CABECERA, DATOS = 0x4F564450, 4096, 64


def main():
    p = argparse.ArgumentParser()
    p.add_argument("salida")
    p.add_argument("--segundos", type=float, default=20.0, help="cuanto se lee antes de guardar")
    p.add_argument("--espera", type=float, default=60.0, help="cuanto se espera a que la capa cree la memoria")
    p.add_argument("--fases", help="medir en vez de guardar: no:15,si:15,... (si = se lee y la capa copia)")
    p.add_argument("--tarjeta", type=int, default=-1, help="con --fases: la tarjeta de nvidia-smi que se apunta")
    a = p.parse_args()
    nombre = os.environ.get("ODYSSEYVK_PROFUNDIDAD_SHM", f"/odysseyvk-profundidad-{os.getuid()}")
    ruta = "/dev/shm" + nombre
    t0 = time.monotonic()
    # that of a game no longer running (it was killed and did not delete it) is not valid: a live one's is waited for
    def abre():
        try:
            fd = os.open(ruta, os.O_RDWR)
        except OSError:
            return None
        try:
            st = os.fstat(fd)
            if st.st_size < CABECERA:
                return None
            mm = mmap.mmap(fd, st.st_size)
        finally:
            os.close(fd)
        magia, _, pid = struct.unpack_from("<IIi", mm, 0)
        if magia == MAGIA and pid > 0 and os.path.exists(f"/proc/{pid}"):
            return mm, st.st_ino
        mm.close()
        return None

    r = None
    while r is None:
        if time.monotonic() - t0 > a.espera:
            sys.exit(f"[lee] ninguna capa de un juego vivo creo {ruta} en {a.espera:.0f} s: no hay profundidad que copiar")
        r = abre()
        if r is None:
            time.sleep(0.3)
    m, inodo = r
    print(f"[lee] {ruta} a los {time.monotonic() - t0:.1f} s")
    cab = lambda: struct.unpack_from("<IIiIIIIIQQQ", m, 0)
    magia, version, pid, ancho, alto, formato, bpp, huecos, tam, _, _ = cab()
    print(f"[lee] version {version} · juego {pid} · {ancho}x{alto} formato {formato} ({bpp} bytes por punto) · {huecos} huecos")
    if a.fases:
        import subprocess

        def tarjeta():
            if a.tarjeta < 0:
                return None
            try:
                o = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,power.draw", "--format=csv,noheader,nounits",
                                    "-i", str(a.tarjeta)], capture_output=True, text=True, timeout=3).stdout.strip().split(",")
                return float(o[0]), float(o[1])
            except Exception:
                return None

        for fase in a.fases.split(","):
            lee, dur = fase.split(":")
            lee, dur = lee == "si", float(dur)
            t_f, ini, usos, cambio = time.monotonic(), None, [], False
            sig = 0.0
            while time.monotonic() - t_f < dur:
                try:
                    if os.stat(ruta).st_ino != inodo:
                        r = abre()
                        if r is not None:
                            m, inodo = r
                            cambio = True
                            ini = None
                except OSError:
                    pass
                if lee:
                    struct.pack_into("<Q", m, 48, time.monotonic_ns())
                    struct.pack_into("<II", m, 120, 0, 0)
                t = time.monotonic() - t_f
                if t >= 3.0:
                    if ini is None:
                        ini = (time.monotonic(), struct.unpack_from("<Q", m, 112)[0], cab()[9])
                    if t >= sig:
                        sig = t + 1.0
                        u = tarjeta()
                        if u:
                            usos.append(u)
                time.sleep(0.05)
            if ini is None:
                print(f"[mide] {'lee' if lee else 'no lee'}: fase demasiado corta")
                continue
            dt = time.monotonic() - ini[0]
            pres = (struct.unpack_from("<Q", m, 112)[0] - ini[1]) / dt
            cop = (cab()[9] - ini[2]) / dt
            tj = f" · tarjeta {a.tarjeta}: {sum(x[0] for x in usos) / len(usos):.0f} % {sum(x[1] for x in usos) / len(usos):.0f} W" if usos else ""
            _, _, _, an, al = cab()[:5]
            print(f"[mide] {'lee   ' if lee else 'no lee'}: {pres:7.1f} cuadros presentados/s · {cop:6.1f} copias/s · profundidad {an}x{al}{tj}"
                  f"{' · la capa rehizo la memoria en esta fase' if cambio else ''}", flush=True)
        return
    seq0, tini = None, time.monotonic()
    while time.monotonic() - tini < a.segundos:
        # the layer remakes the memory when the depth's measure changes (another upscaler mode): the new one is followed
        try:
            if os.stat(ruta).st_ino != inodo:
                r = abre()
                if r is not None:
                    m, inodo = r
                    magia, version, pid, ancho, alto, formato, bpp, huecos, tam, _, _ = cab()
                    seq0 = None
                    print(f"[lee] la capa rehizo la memoria: ahora {ancho}x{alto} formato {formato}")
        except OSError:
            pass
        struct.pack_into("<Q", m, 48, time.monotonic_ns())   # lectorLatido
        struct.pack_into("<II", m, 120, 0, 0)                # without a HUD mask, without a limit
        if seq0 is None and cab()[9]:
            seq0 = (cab()[9], time.monotonic())
        time.sleep(0.1)
    seq = cab()[9]
    if not seq:
        sys.exit("[lee] la capa no copio ningun cuadro (ultimoSeq = 0)")
    print(f"[lee] origen: {'el bufer de profundidad mas usado (sin DLSS)' if struct.unpack_from('<I', m, 108)[0] == 1 else 'la profundidad que el juego le da a DLSS'}")
    if seq0 and seq > seq0[0]:
        print(f"[lee] {(seq - seq0[0]) / (time.monotonic() - seq0[1]):.0f} copias por segundo")
    datos = None
    for _ in range(20):
        seq = cab()[9]
        base = CABECERA + (seq % huecos) * tam
        despues = struct.unpack_from("<Q", m, base + tam - 8)[0]
        crudo = bytes(m[base + DATOS: base + DATOS + ancho * alto * bpp])
        antes = struct.unpack_from("<Q", m, base)[0]
        if antes == seq and despues == seq:
            datos = crudo
            break
        time.sleep(0.01)
    if datos is None:
        sys.exit("[lee] no salio ningun cuadro entero en 20 intentos")
    import array
    if bpp == 4 and formato in (126, 130):      # D32_SFLOAT, with or without stencil
        f = array.array("f")
        f.frombytes(datos)
    elif bpp == 2 and formato in (124, 128):    # D16_UNORM, with or without stencil: to 0..1
        u = array.array("H")
        u.frombytes(datos)
        f = array.array("f", (v / 65535.0 for v in u))
        datos = f.tobytes()
    else:
        sys.exit(f"[lee] formato {formato} de {bpp} bytes: aqui solo D32_SFLOAT (126, 130) y D16_UNORM (124, 128)")
    n = len(f)
    finitos = [v for v in f[::7] if v == v and abs(v) != float("inf")]
    mx, mn = max(finitos), min(finitos)
    ceros = sum(1 for v in finitos if v == 0.0) / len(finitos)
    fuera = sum(1 for v in finitos if v < 0.0 or v > 1.0) / len(finitos)
    media = sum(finitos) / len(finitos)
    print(f"[lee] cuadro {seq}: de {mn:.6f} a {mx:.6f}, media {media:.6f} · {100 * ceros:.1f} % a cero · "
          f"{100 * fuera:.2f} % fuera de 0..1 · {100 * (1 - len(finitos) / len(f[::7])):.2f} % no finitos")
    open(a.salida + ".r32f", "wb").write(datos)
    try:
        from PIL import Image
        esc = 255.0 / mx if mx > 0 else 0.0
        px = bytes(min(255, max(0, int(v * esc))) if v == v else 0 for v in f)
        Image.frombytes("L", (ancho, alto), px).save(a.salida + ".png")
        print(f"[lee] {a.salida}.png y .r32f ({ancho}x{alto})")
    except ImportError:
        print(f"[lee] {a.salida}.r32f ({ancho}x{alto}); sin PIL no se hace el .png")


if __name__ == "__main__":
    main()
