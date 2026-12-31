"""Icon Composer's own icon as Windows wants it: MakeIcon.py <AppIcon.icns> <AppIcon.ico>. Neither file is committed: they are Apple's."""
import sys
from PIL import Image

picture = Image.open(sys.argv[1])
picture.convert("RGBA").save(sys.argv[2], sizes=[(side, side) for side in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
