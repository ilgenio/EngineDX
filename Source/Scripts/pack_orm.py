import argparse
from pathlib import Path
import numpy as np
from PIL import Image


def load_channel(path, size, channel="L"):
    img = Image.open(path)
    if channel == "A":
        img = img.convert("RGBA").split()[3]
    elif channel == "R":
        img = img.convert("RGB").split()[0]
    elif channel == "G":
        img = img.convert("RGB").split()[1]
    else:
        img = img.convert("L")
    if img.size != size:
        img = img.resize(size, Image.LANCZOS)
    return np.asarray(img, dtype=np.uint8)


def main():
    p = argparse.ArgumentParser(description="Packs AO/Roughness/Metallic into an ORM map for glTF")
    p.add_argument("--ao", help="AO map (grayscale)")
    p.add_argument("--ao-channel", default="L", choices=["L", "R", "G"],
                   help="AO channel to read (G for Unity Standard Occlusion)")
    p.add_argument("--rough", help="Roughness map")
    p.add_argument("--smooth", help="Smoothness map (inverted)")
    p.add_argument("--smooth-from-alpha", action="store_true",
                   help="Read smoothness from the alpha of the Unity Metallic map")
    p.add_argument("--metal", help="Metallic map (R channel)")
    p.add_argument("--out", default="orm.png")
    p.add_argument("--size", type=int, nargs=2, metavar=("W", "H"),
                   help="Output resolution (defaults to the largest input)")
    a = p.parse_args()

    paths = [x for x in (a.ao, a.rough, a.smooth, a.metal) if x]
    if not paths:
        p.error("Specify at least one input map")

    if a.size:
        size = tuple(a.size)
    else:
        sizes = [Image.open(x).size for x in paths]
        size = (max(s[0] for s in sizes), max(s[1] for s in sizes))

    ao = load_channel(a.ao, size, a.ao_channel) if a.ao else np.full(size[::-1], 255, np.uint8)

    if a.rough:
        rough = load_channel(a.rough, size)
    elif a.smooth:
        rough = 255 - load_channel(a.smooth, size)
    elif a.smooth_from_alpha and a.metal:
        rough = 255 - load_channel(a.metal, size, "A")
    else:
        rough = np.full(size[::-1], 255, np.uint8)  # fully rough

    metal = load_channel(a.metal, size, "R") if a.metal else np.zeros(size[::-1], np.uint8)

    orm = np.stack([ao, rough, metal], axis=-1)  # R=AO, G=Rough, B=Metal
    Path(a.out).parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(orm, "RGB").save(a.out)
    print(f"Saved {a.out} ({size[0]}x{size[1]})")


if __name__ == "__main__":
    main()