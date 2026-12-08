import struct, os, math

def canvas(w, h, c=(0,0,0,0)):
    return [[c for _ in range(w)] for _ in range(h)]

def put(img, x, y, c):
    if 0 <= y < len(img) and 0 <= x < len(img[0]):
        img[y][x] = c

def fill_rect(img, x0, y0, x1, y1, c):
    for y in range(max(0,y0), min(len(img), y1)):
        for x in range(max(0,x0), min(len(img[0]), x1)):
            put(img, x, y, c)

def disc(img, cx, cy, r, c):
    for y in range(int(cy-r-2), int(cy+r+3)):
        for x in range(int(cx-r-2), int(cx+r+3)):
            if (x-cx)**2 + (y-cy)**2 <= r*r:
                put(img, x, y, c)

def thick_line(img, x0, y0, x1, y1, c, th=2):
    steps = int(max(abs(x1-x0), abs(y1-y0)) * 2) + 1
    for i in range(steps+1):
        t = i / steps
        x = x0 + (x1-x0)*t
        y = y0 + (y1-y0)*t
        disc(img, x, y, th/2.0, c)

def rounded(img, x0, y0, x1, y1, rad, c, outline=None):
    fill_rect(img, x0, y0, x1, y1, c)
    corners = [(x0+rad, y0+rad), (x1-1-rad, y0+rad), (x0+rad, y1-1-rad), (x1-1-rad, y1-1-rad)]
    for (cx, cy) in corners:
        pass
    # clear corner triangles outside radius
    for y in range(y0, y0+rad):
        for x in range(x0, x0+rad):
            if (x-(x0+rad))**2 + (y-(y0+rad))**2 > rad*rad:
                put(img, x, y, (0,0,0,0))
    for y in range(y0, y0+rad):
        for x in range(x1-rad, x1):
            if (x-(x1-1-rad))**2 + (y-(y0+rad))**2 > rad*rad:
                put(img, x, y, (0,0,0,0))
    for y in range(y1-rad, y1):
        for x in range(x0, x0+rad):
            if (x-(x0+rad))**2 + (y-(y1-1-rad))**2 > rad*rad:
                put(img, x, y, (0,0,0,0))
    for y in range(y1-rad, y1):
        for x in range(x1-rad, x1):
            if (x-(x1-1-rad))**2 + (y-(y1-1-rad))**2 > rad*rad:
                put(img, x, y, (0,0,0,0))

def make(size):
    img = canvas(size, size)
    s = size / 32.0
    blue = (0, 51, 153, 255)
    dark = (0, 18, 70, 255)
    yellow = (255, 204, 0, 255)

    rounded(img, 1, 1, size-1, size-1, max(2, int(4*s)), blue)
    # outline
    for y in range(size):
        for x in range(size):
            if img[y][x][3] and (x <= 1 or y <= 1 or x >= size-2 or y >= size-2):
                img[y][x] = dark

    th = max(1.7, 3.0*s)
    thick_line(img, 19*s, 12.5*s, 16.5*s, 19*s, yellow, th)
    thick_line(img, 18.5*s, 14*s, 27*s, 10.5*s, yellow, th)
    thick_line(img, 18.5*s, 15*s, 9.5*s, 20*s, yellow, th)
    thick_line(img, 16.5*s, 19*s, 10.5*s, 27*s, yellow, th)
    thick_line(img, 16.5*s, 19*s, 22.5*s, 28*s, yellow, th)
    disc(img, 23*s, 7.5*s, max(1.8, 4.0*s), yellow)
    return img

def ico_bytes(frames):
    hdr = struct.pack('<HHH', 0, 1, len(frames))
    entries = b''
    blobs = b''
    offset = 6 + 16*len(frames)
    for w, h, img in frames:
        rows = b''
        for y in range(h-1, -1, -1):
            row = b''
            for x in range(w):
                r, g, b, a = img[y][x]
                row += bytes((b, g, r, a))
            rows += row
        mask_row = ((w + 31)//32)*4
        andmask = b'\x00' * (mask_row*h)
        dib = struct.pack('<IiiHHIIiiII', 40, w, h*2, 1, 32, 0, len(rows)+len(andmask), 0, 0, 0, 0)
        blob = dib + rows + andmask
        entries += struct.pack('<BBBBHHII', w if w < 256 else 0, h if h < 256 else 0, 0, 0, 1, 32, len(blob), offset)
        offset += len(blob)
        blobs += blob
    return hdr + entries + blobs

out = os.path.join(os.path.dirname(__file__), '..', 'res', 'aim.ico')
with open(out, 'wb') as f:
    f.write(ico_bytes([(32, 32, make(32)), (16, 16, make(16))]))
print('wrote', os.path.abspath(out), os.path.getsize(out), 'bytes')
