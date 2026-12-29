"""Decode texture pages. page(g, i) -> PIL RGBA image."""
import bz2
import os
import struct
import subprocess
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(os.path.dirname(HERE), 'work')
DISTRO = os.environ.get('HOST_WSL', 'Ubuntu')


def helper(name):
    """The C helper: tools/bin/<name>.exe on Windows if present, else the Linux build in work/ through WSL."""
    exe = os.path.join(HERE, 'bin', name + '.exe')
    if os.name == 'nt' and os.path.exists(exe):
        return [exe]
    return ['wsl.exe', '-d', DISTRO, '--', '/mnt/' + WORK[0].lower() + WORK[2:].replace(os.sep, '/') + '/' + name]


def page(g, i):
    o, s = g.chunks['TXTR']
    ps = g.plist(o)
    f = struct.unpack_from('<7I', g.d, ps[i])
    ends = sorted(struct.unpack_from('<7I', g.d, p)[6] for p in ps) + [o + s]
    a = f[6]
    b = min(x for x in ends if x > a)
    raw = g.d[a:b]
    assert raw[:4] == b'2zoq'
    q = raw.find(b'BZh')
    data = bz2.BZ2Decompressor().decompress(raw[q:])
    r = subprocess.run(helper('qoidec'), input=data, stdout=subprocess.PIPE, check=True)
    w, h = struct.unpack_from('<HH', data, 4)
    return Image.frombytes('RGBA', (w, h), r.stdout)
