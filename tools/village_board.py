"""A pool's rooms side by side, as the game draws them (the room, the furniture
over it), each labelled with its room and roster number: to review a set and to
catch two rooms that look alike.

    python tools/village_board.py plains out.png [scale]
"""
import glob, os, re, sys
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def room_image(n):
    im = Image.open(os.path.join(ROOT, 'assets', 'interiors', 'room_%d.png' % n)).convert('RGBA')
    w = im.width // 2
    out = Image.new('RGBA', (w, im.height), (0, 0, 0, 255))
    out.alpha_composite(im.crop((0, 0, w, im.height)))
    out.alpha_composite(im.crop((w, 0, 2 * w, im.height)))
    return out


def main():
    pool, out = sys.argv[1], sys.argv[2]
    scale = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    rooms = []
    for path in sorted(glob.glob(os.path.join(ROOT, 'art', 'interiors_nes', 'villages', pool + '_*_design.py'))):
        src = open(path, encoding='utf-8').read()
        rid = int(re.search(r'^ROOM_ID\s*=\s*(\d+)', src, re.M).group(1))
        size = re.search(r'^HOUSE_W\s*=\s*(\d+)', src, re.M).group(1)
        title = (re.search(r'^"""(.+)', src, re.M) or [None, ''])[1]
        if os.path.exists(os.path.join(ROOT, 'assets', 'interiors', 'room_%d.png' % rid)):
            rooms.append((rid, size, title, room_image(rid)))
    cols = 4 if len(rooms) > 6 else 3 if len(rooms) > 2 else max(1, len(rooms))
    # the rooms sit in the frame's middle: crop the black round them
    crop = (8, 40, 312, 186)
    cw, ch = (crop[2] - crop[0]) * scale, (crop[3] - crop[1]) * scale
    lab = 18
    rows = (len(rooms) + cols - 1) // cols
    board = Image.new('RGBA', (cols * (cw + 8) + 8, rows * (ch + lab + 8) + 8), (40, 40, 48, 255))
    d = ImageDraw.Draw(board)
    for i, (rid, size, title, im) in enumerate(rooms):
        x, y = 8 + (i % cols) * (cw + 8), 8 + (i // cols) * (ch + lab + 8)
        board.alpha_composite(im.crop(crop).resize((cw, ch), Image.NEAREST), (x, y + lab))
        d.text((x + 2, y + 3), '%d  %s-wide  %s' % (rid, size, title[:60]), fill=(235, 235, 235, 255))
    board.save(out)
    print('%d rooms -> %s' % (len(rooms), out))


if __name__ == '__main__':
    main()
