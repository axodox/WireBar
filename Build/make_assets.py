#Draws WireBar's icons: a square yellow shield, cut on its bottom-right corner like a 12V-2x6 pin opening, with a dark
#bolt on it (the design: the UI mocks canvas, App icon, variant B''). Each size is drawn on its own, the shield's edges on
#whole pixels so that small sizes stay crisp, and 8 times larger, then scaled down, for smooth diagonals.
#Run from the repository root: python Build/make_assets.py
from pathlib import Path
from PIL import Image, ImageDraw

ASSETS = Path("WireBar.App/Assets")
SHIELD_COLOR = (255, 212, 0, 255)
BOLT_COLOR = (20, 20, 20, 255)
SPLASH_BACKGROUND = (0, 0, 0, 0)
SUPERSAMPLING = 8

#The shield fills the whole image, as square icons do, its cut a quarter of a side (as on the pins); the bolt is
#centered on it, given on a 64 unit grid where the shield spans 8..56
SHIELD_MARGIN = 0
SHIELD_CUT = 12 / 48
BOLT = [(36, 11), (20, 36), (31, 36), (28, 53), (45, 27), (34, 27)]

def draw_icon(size):
  #The shield's edges and cut, on whole pixels of the final size
  margin = round(size * SHIELD_MARGIN)
  left, top, right, bottom = margin, margin, size - margin, size - margin
  cut = max(1, round((right - left) * SHIELD_CUT))

  scale = SUPERSAMPLING
  image = Image.new("RGBA", (size * scale, size * scale), (0, 0, 0, 0))
  draw = ImageDraw.Draw(image)
  shield = [(left, top), (right, top), (right, bottom - cut), (right - cut, bottom), (left, bottom)]
  draw.polygon([(x * scale, y * scale) for x, y in shield], fill=SHIELD_COLOR)

  #The bolt, mapped from the 64 unit grid onto the shield as drawn at this size
  def place(x, y):
    return (left + (x - 8) / 48 * (right - left)) * scale, (top + (y - 8) / 48 * (bottom - top)) * scale
  draw.polygon([place(x, y) for x, y in BOLT], fill=BOLT_COLOR)
  #Scaling down leaves faint traces (alpha 1 or 2) in the transparent corner: cleared
  image = image.resize((size, size), Image.LANCZOS)
  image.putdata([pixel if pixel[3] > 2 else (0, 0, 0, 0) for pixel in image.getdata()])
  return image

def draw_tile(width, height, icon_size, background=(0, 0, 0, 0)):
  image = Image.new("RGBA", (width, height), background)
  icon = draw_icon(icon_size)
  image.alpha_composite(icon, ((width - icon_size) // 2, (height - icon_size) // 2))
  return image

ASSETS.mkdir(parents=True, exist_ok=True)

#Start, the taskbar and the Store; with a transparent tile background, plated and unplated are the same
draw_tile(150, 150, 100).save(ASSETS / "Square150x150Logo.png")
draw_icon(44).save(ASSETS / "Square44x44Logo.png")
draw_icon(50).save(ASSETS / "StoreLogo.png")
for size in [16, 24, 32, 48, 256]:
  draw_icon(size).save(ASSETS / f"Square44x44Logo.targetsize-{size}.png")
  draw_icon(size).save(ASSETS / f"Square44x44Logo.targetsize-{size}_altform-unplated.png")
draw_tile(620, 300, 150, SPLASH_BACKGROUND).save(ASSETS / "SplashScreen.png")

#Game Bar's widget icon
draw_icon(48).save("WireBar.App/GameBar/Icon.png")

#The tray app: the notification area asks for 16 px at 100 %, 20 at 125 %, 24 at 150 % and 32 at 200 % scaling
icon_sizes = [16, 20, 24, 32, 40, 48, 64, 256]
icons = [draw_icon(size) for size in icon_sizes]
icons[-1].save("WireBar/WireBar.ico", sizes=[(size, size) for size in icon_sizes], append_images=icons[:-1])
print("ok")
