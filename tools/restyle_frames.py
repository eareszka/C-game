"""Cuts a sprite sheet into frames for a PixelLab edit and puts the results back.

    python tools/restyle_frames.py cut  <sheet.png> <fw> <fh> <name> <upload-url>
    python tools/restyle_frames.py join <name> <job-id> [<job-id> ...]

cut writes art/concept/restyle/v2/jobs/<name>.json (which frames are drawn, 16 to a batch)
and uploads one animated GIF a batch, printing each batch's upload ref. join downloads each
batch's frames (jobs in batch order), fits them back into a sheet the size of the original
-- palette snapped, frame cropped from PixelLab's padded canvas -- and writes
art/concept/restyle/v2/sheets/<name>.png. It never writes into assets/.
"""
import io, json, os, subprocess, sys, urllib.request
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
V2 = os.path.join(ROOT, 'art', 'concept', 'restyle', 'v2')
sys.path.insert(0, os.path.join(ROOT, 'art', 'direction'))
import fcremap

BATCH = 16


def pad(n):
    """PixelLab's frame: at least 16 a side."""
    return max(16, n)


def cut(sheet, fw, fh, name, url):
    im = Image.open(sheet).convert('RGBA')
    cols, rows = im.width // fw, im.height // fh
    drawn = []
    for r in range(rows):
        for c in range(cols):
            f = im.crop((c * fw, r * fh, c * fw + fw, r * fh + fh))
            if f.getbbox():
                drawn.append((c, r))
    os.makedirs(os.path.join(V2, 'jobs'), exist_ok=True)
    refs = []
    for b in range(0, len(drawn), BATCH):
        frames = []
        for c, r in drawn[b:b + BATCH]:
            f = Image.new('RGBA', (pad(fw), pad(fh)), (0, 0, 0, 0))
            f.paste(im.crop((c * fw, r * fh, c * fw + fw, r * fh + fh)), ((pad(fw) - fw) // 2, (pad(fh) - fh) // 2))
            frames.append(f)
        if len(frames) == 1:                       # an edit needs two frames
            frames.append(frames[0].copy())
        path = os.path.join(V2, 'jobs', '%s_%d.gif' % (name, b // BATCH))
        frames[0].save(path, save_all=True, append_images=frames[1:], duration=100, loop=0, disposal=2, optimize=False)
        out = subprocess.run(['curl', '-sS', '-F', 'file=@' + path, url], capture_output=True, text=True).stdout
        j = json.loads(out)
        assert j['n_frames'] == len(frames), (j, len(frames))
        refs.append(j['ref'])
        print(name, b // BATCH, j['ref'], len(frames), 'frames', '%dx%d' % (pad(fw), pad(fh)))
    json.dump(dict(sheet=os.path.relpath(sheet, ROOT), fw=fw, fh=fh, drawn=drawn, refs=refs),
              open(os.path.join(V2, 'jobs', name + '.json'), 'w'))


_near = {}


def snap(im):
    im = im.convert('RGBA')
    out = []
    for r, g, b, a in im.get_flattened_data():
        if a < 128:
            out.append((0, 0, 0, 0)); continue
        c = (r, g, b)
        if c not in _near:
            _near[c] = c if c in fcremap.PALETTE else fcremap.nearest(c)
        out.append(tuple(_near[c]) + (255,))
    im.putdata(out)
    return im


def join(name, jobs):
    m = json.load(open(os.path.join(V2, 'jobs', name + '.json')))
    fw, fh = m['fw'], m['fh']
    old = Image.open(os.path.join(ROOT, m['sheet'])).convert('RGBA')
    new = Image.new('RGBA', old.size, (0, 0, 0, 0))
    k = 0
    for bi, job in enumerate(jobs):
        n = len(m['drawn'][bi * BATCH:(bi + 1) * BATCH])
        for i in range(n):
            data = urllib.request.urlopen('https://api.pixellab.ai/mcp/images/%s/download?index=%d' % (job, i)).read()
            f = snap(Image.open(io.BytesIO(data)))
            ox, oy = (f.width - fw) // 2, (f.height - fh) // 2
            c, r = m['drawn'][k]
            new.paste(f.crop((ox, oy, ox + fw, oy + fh)), (c * fw, r * fh))
            k += 1
    os.makedirs(os.path.join(V2, 'sheets'), exist_ok=True)
    new.save(os.path.join(V2, 'sheets', name + '.png'))
    print('wrote sheets/%s.png' % name, k, 'frames')


if __name__ == '__main__':
    if sys.argv[1] == 'cut':
        cut(sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5], sys.argv[6])
    else:
        join(sys.argv[2], sys.argv[3:])
