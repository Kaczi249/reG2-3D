"""The Android app's icons and splash from the application's icon (docs/images/icon_3d*.svg), and the store's feature graphic.

Run by hand after port/resources/make_icon.py (needs rsvg-convert and Pillow); its outputs are committed:
    python3 port/android/icons.py
The logo is cropped to its drawn pixels, then scaled as large as each format's safe circle allows: 66 of 108 dp for the
adaptive icon's layers, 192 of 288 dp for the splash screen's icon.
"""
import math
import os
import subprocess
import tempfile

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
RES = os.path.join(HERE, "app", "src", "main", "res")
FASTLANE = os.path.join(ROOT, "fastlane", "metadata", "android", "en-US", "images")
BACKGROUND = (0x14, 0x14, 0x14)


def logo(variant, size=4096):
    """The logo rendered large, cropped to its drawn pixels (alpha above zero)."""
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "logo.png")
        subprocess.run(["rsvg-convert", "-w", str(size), os.path.join(ROOT, "docs", "images", variant + ".svg"),
                        "-o", out], check=True)
        img = Image.open(out).convert("RGBA")
        img.load()
    return img.crop(img.getchannel("A").getbbox())


def fit(img, canvas, diameter):
    """img centred on a transparent square canvas, as large as fits in a centred circle of that diameter (pixels)."""
    alpha = img.getchannel("A")
    w, h = img.size
    px = alpha.load()
    reach = 0.0
    for y in range(0, h, 4):
        for x in range(0, w, 4):
            if px[x, y]:
                reach = max(reach, math.hypot(x + 2 - w / 2, y + 2 - h / 2))
    scale = diameter / 2 / reach
    small = img.resize((max(1, round(w * scale)), max(1, round(h * scale))), Image.LANCZOS)
    out = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
    out.alpha_composite(small, ((canvas - small.size[0]) // 2, (canvas - small.size[1]) // 2))
    return out


def save(img, *path):
    full = os.path.join(*path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    img.save(full, optimize=True)
    print(os.path.relpath(full, ROOT), img.size)


def main():
    dark = logo("icon_3d")
    save(dark, HERE, "build", "icons", "logo_cropped.png")
    # Adaptive icon layers at xxxhdpi (108 dp at 4 px), a single size the launcher scales.
    save(fit(dark, 432, 66 * 4), RES, "drawable-nodpi", "ic_launcher_foreground.png")
    save(fit(logo("icon_3d_mono"), 432, 66 * 4), RES, "drawable-nodpi", "ic_launcher_monochrome.png")
    # Splash screen icon without a background: 288 dp, within a 192 dp circle, at 3 px a dp.
    save(fit(dark, 864, 192 * 3), RES, "drawable-nodpi", "splash_icon.png")
    # Android TV home banner: 160x90 dp at xhdpi, the logo centred on the icon's background.
    banner = Image.new("RGBA", (320, 180), BACKGROUND + (255,))
    scale = min(256 / dark.size[0], 132 / dark.size[1])
    mark = dark.resize((round(dark.size[0] * scale), round(dark.size[1] * scale)), Image.LANCZOS)
    banner.alpha_composite(mark, ((320 - mark.size[0]) // 2, (180 - mark.size[1]) // 2))
    save(banner.convert("RGB"), RES, "drawable-xhdpi", "banner.png")
    # The store's icon: the adaptive icon as the launcher shows it, full square.
    icon = Image.new("RGBA", (512, 512), BACKGROUND + (255,))
    icon.alpha_composite(fit(dark, 512, round(512 * 66 / 108)))
    save(icon.convert("RGB"), FASTLANE, "icon.png")
    # The feature graphic (1024x500): the store's backdrop with the store logo, as header_920x430.jpg frames them.
    store = os.path.join(ROOT, "docs", "images", "store")
    back = Image.open(os.path.join(store, "backdrop_3840x2160.jpg")).convert("RGB")
    back = back.resize((1024, round(back.size[1] * 1024 / back.size[0])), Image.LANCZOS).crop((0, 0, 1024, 500))
    mark = Image.open(os.path.join(store, "logo.png")).convert("RGBA")
    mark = mark.crop(mark.getchannel("A").getbbox())
    mark = mark.resize((round(mark.size[0] * 290 / mark.size[1]), 290), Image.LANCZOS)
    feature = back.convert("RGBA")
    feature.alpha_composite(mark, (64, (500 - 290) // 2))
    save(feature.convert("RGB"), FASTLANE, "featureGraphic.png")


main()
