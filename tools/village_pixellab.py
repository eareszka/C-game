"""Draw the villages' rooms' PixelLab queue (art/interiors_nes/villages/queue.json,
written by tools/village_room.py as the designs run): each piece not drawn yet, a
generation each -- a furniture box repainted at its size (edit), or a sprite.

    python tools/village_pixellab.py --dry-run     # what would be drawn and its cost
    python tools/village_pixellab.py --yes         # draw it (the cost agreed)
    python tools/village_pixellab.py --yes vp01    # only the names starting so
"""
import json, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
WS = os.path.join(ROOT, 'art', 'interiors_nes', 'pixellab')
QUEUE = os.path.join(ROOT, 'art', 'interiors_nes', 'villages', 'queue.json')


def have(name):
    import glob
    return bool(glob.glob(os.path.join(WS, '*', name.replace('_', '-') + '.png')))


def main():
    args = sys.argv[1:]
    dry, yes = '--dry-run' in args, '--yes' in args
    only = [a for a in args if not a.startswith('--')]
    q = json.load(open(QUEUE)) if os.path.exists(QUEUE) else {}
    todo = [(n, s) for n, s in sorted(q.items()) if not have(n) and (not only or any(n.startswith(o) for o in only))]
    print('%d to draw' % len(todo))
    bad = 0
    for name, s in todo:
        base = ['pixellab-cli', '-w', WS]
        if s['kind'] == 'edit':
            cmd = base + ['edit', os.path.join(ROOT, s['input']), '-p', s['prompt'], '--transparent', '--name', name]
        else:
            cmd = base + ['sprite', s['prompt'], '--size', str(s['size']), '--transparent',
                          '--outline', 'single color black outline', '--name', name]
        cmd.insert(3, '--dry-run' if dry or not yes else '--yes')
        print('--', name, s['kind'])
        p = subprocess.run(cmd, capture_output=True, text=True)
        out = (p.stdout + p.stderr).strip().splitlines()
        print('  ' + '\n  '.join(out[-3:]))
        bad += p.returncode != 0
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
