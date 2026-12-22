"""Room 8, inside the Giant's Boot (the unique place, plains), NES style: a small
symmetrical room alone in the black, after the user's reference, Mother 2's Saturn Valley
house (2026-12-20). Its walls are the boot's own leather -- the bark tones it is drawn in
outside -- in stitched panels; its floor the insole, plain, a stitched seam round it; the
way out the worn hole in the heel, from inside, the town rooms' door size; a window either
side of it, theirs too. Nobody lives here.

    python tools/interior_nes.py 8 art/interiors_nes/boot_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
from interior_nes import *
import interior_room as IR

# the boot's leather lit to dark, as outside (overworld_style 'bark'); the insole (bone)
PAL = {'W': '605028', 'Z': '463422', 'm': '2d230c', 'T': 'b2966a'}
PANEL, PANEL_LEN = 12, 24         # a leather panel's height and length on the back wall


def leather(x, up):
    """Stitched panels: base, a shade along each panel's foot, the stitches (dashed) under
    it in the leather's darkest tone, the panels offset by half."""
    course, rc = (up - 3) // PANEL, (up - 3) % PANEL
    lx = (x + (course % 2) * (PANEL_LEN // 2)) % PANEL_LEN
    if rc == PANEL - 1:
        return 'm' if x % 3 != 2 else 'W'        # the seam's stitches, on the leather
    if lx == 0:
        return 'm' if up % 3 != 2 else 'W'
    if rc == PANEL - 2 or lx == PANEL_LEN - 1:
        return 'Z'
    return 'W'


def pair(r, im, x0, y0, fy, foot_rows=0):
    """im at x0 and its mirror image across the room's middle: the room stays symmetrical.
    foot_rows: the bottom rows of it the feet cannot cross (0: walked behind, not into)."""
    from PIL import Image
    w, h = im.getbbox()[2] - im.getbbox()[0], im.getbbox()[3] - im.getbbox()[1]
    cols = colours_of(im, 3)
    for img, x in ((im, x0), (im.transpose(Image.FLIP_LEFT_RIGHT), 2 * ROUND_MID - 1 - (x0 + w - 1))):
        foot = [(x + i, y0 + h - 1 - k) for i in range(w) for k in range(foot_rows)] if foot_rows else None
        sprite_rich(r, img, x, y0, fy, foot=foot, choices=cols)


def design():
    r = round_room(wall=leather, door='hole')
    # the insole: plain, a dashed seam round it a little in from its edge
    for (x, y) in list(r.c):
        if IR.part(x, y) == 'floor':
            k = round_floor_radius(x, y)
            r.c[(x, y)] = 'K' if 0.80 <= k < 0.85 and (x // 2) % 2 == 0 else 'T'
    # a pair of socks hung over the windows; a candle either side; the lace coiled in the middle
    sock, candle, lace = art('rr_sock'), art('rr_candle'), art('rr_lace')
    sw, sh = sock.getbbox()[2] - sock.getbbox()[0], sock.getbbox()[3] - sock.getbbox()[1]
    pair(r, sock, 104 - sw // 2, 45 - sh, round_foot(104))
    cw, ch = candle.getbbox()[2] - candle.getbbox()[0], candle.getbbox()[3] - candle.getbbox()[1]
    pair(r, candle, 90, 114 - ch, 113, foot_rows=3)
    lw, lh = lace.getbbox()[2] - lace.getbbox()[0], lace.getbbox()[3] - lace.getbbox()[1]
    sprite_rich(r, lace, ROUND_MID - lw // 2, 104, 104, choices=colours_of(lace, 3), room=True,
                rows={(ROUND_MID - lw // 2 + i, 104 + j): 104 + j for i in range(lw) for j in range(lh)})
    d = finish(r, 'boot nes', PAL)
    d['exit'] = ROUND_EXIT
    return d
