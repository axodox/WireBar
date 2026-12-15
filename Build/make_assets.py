#Draws the package logos (placeholders until the real icon): a dark tile with three rising bars.
#Run from the repository root: python Build/make_assets.py
from pathlib import Path
from PIL import Image, ImageDraw

ASSETS = Path("WireBar.App/Assets")
BACKGROUND = (27, 27, 29, 255)
BARS = [(76, 194, 255, 255), (76, 194, 255, 255), (245, 176, 65, 255)]

def draw_icon(size, plated=True):
  image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
  draw = ImageDraw.Draw(image)
  if plated:
    draw.rounded_rectangle([0, 0, size - 1, size - 1], radius=size * 0.18, fill=BACKGROUND)
  margin = size * 0.2
  width = (size - 2 * margin) / 3
  for index, (height, color) in enumerate(zip([0.45, 0.7, 0.95], BARS)):
    left = margin + index * width + width * 0.15
    right = margin + (index + 1) * width - width * 0.15
    bottom = size - margin
    top = bottom - (size - 2 * margin) * height
    draw.rounded_rectangle([left, top, right, bottom], radius=max(1, width * 0.2), fill=color)
  return image

def draw_tile(width, height):
  image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
  icon = draw_icon(min(width, height) // 2, plated=False)
  image.paste(icon, ((width - icon.width) // 2, (height - icon.height) // 2), icon)
  return image

ASSETS.mkdir(parents=True, exist_ok=True)
draw_icon(150).save(ASSETS / "Square150x150Logo.png")
draw_icon(44).save(ASSETS / "Square44x44Logo.png")
draw_icon(50).save(ASSETS / "StoreLogo.png")
draw_tile(620, 300).save(ASSETS / "SplashScreen.png")
for size in [16, 24, 32, 48, 256]:
  draw_icon(size, plated=False).save(ASSETS / f"Square44x44Logo.targetsize-{size}_altform-unplated.png")
  draw_icon(size).save(ASSETS / f"Square44x44Logo.targetsize-{size}.png")
draw_icon(256).save("WireBar/WireBar.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (256, 256)])
print("ok")
