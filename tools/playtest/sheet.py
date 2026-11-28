"""Contact sheet of captured frames for authoring descriptions.
  python tools/playtest/sheet.py <chapter> <out.jpg> <frame-id> [frame-id ...]
Frame ids are the capture file names without .jpg (shots/capture/<chapter>/); 3 per row, 480x270 each."""
import os, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
chapter, out, ids = sys.argv[1], sys.argv[2], sys.argv[3:]
ims = [Image.open(os.path.join(ROOT, 'shots', 'capture', chapter, i + '.jpg')).resize((480, 270)) for i in ids]
rows = (len(ims) + 2) // 3
sheet = Image.new('RGB', (480 * 3, 270 * rows))
for k, im in enumerate(ims):
    sheet.paste(im, ((k % 3) * 480, (k // 3) * 270))
sheet.save(out)
print(out, len(ims))
