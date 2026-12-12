"""Arma cuatro pares de 15 s con los renders anterior y ajustado de la misma toma."""
import argparse
from array import array
import sys
import wave


def compare(old_path, new_path, output_path):
    with wave.open(old_path, "rb") as old, wave.open(new_path, "rb") as new:
        if old.getparams() != new.getparams() or old.getparams()[:4] != (2, 2, 44100, 5292000):
            raise ValueError("Se requieren dos tomas de 120 s en PCM16 estéreo a 44,1 kHz")
        with wave.open(output_path, "wb") as out:
            out.setparams(old.getparams())
            for second in (0, 30, 60, 90):
                for source in (old, new):
                    source.setpos(second * 44100)
                    pcm = array("h", source.readframes(15 * 44100))
                    if sys.byteorder != "little":
                        pcm.byteswap()
                    # Bordes idénticos de 5 ms para evitar clics al cambiar de toma.
                    for frame in range(221):
                        for channel in (0, 1):
                            head = 2 * frame + channel
                            tail = len(pcm) - 2 * (frame + 1) + channel
                            pcm[head] = round(pcm[head] * frame / 220)
                            pcm[tail] = round(pcm[tail] * frame / 220)
                    if sys.byteorder != "little":
                        pcm.byteswap()
                    out.writeframes(pcm.tobytes())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("anterior", "ajustado", "comparacion"):
        parser.add_argument(name)
    args = parser.parse_args()
    compare(args.anterior, args.ajustado, args.comparacion)
