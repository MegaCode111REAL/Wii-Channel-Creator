#!/usr/bin/env python3
"""Generate an original 128x48 RGBA icon using only Python's standard library."""
from pathlib import Path
import struct, zlib
W,H=128,48
pixels=[[(0,0,0,0) for _ in range(W)] for _ in range(H)]
def rect(x0,y0,x1,y1,c):
    for y in range(max(0,y0),min(H,y1)):
        for x in range(max(0,x0),min(W,x1)): pixels[y][x]=c
def circle(cx,cy,r,c):
    for y in range(max(0,cy-r),min(H,cy+r+1)):
        for x in range(max(0,cx-r),min(W,cx+r+1)):
            if (x-cx)**2+(y-cy)**2<=r*r: pixels[y][x]=c
navy=(7,85,139,255); blue=(22,138,203,255); pale=(224,244,255,255); white=(255,255,255,255)
rect(2,5,45,43,(3,48,85,255)); rect(0,3,43,41,navy)
rect(4,7,39,37,blue); rect(7,10,36,34,pale); rect(10,13,33,31,white)
rect(13,15,30,26,navy); rect(15,17,28,24,pale)
for y in range(18,24):
    for x in range(18,25):
        if x <= 18+(y-18)//2+5: pixels[y][x]=blue
rect(20,26,23,29,navy); rect(16,29,27,31,navy)
for x in (17,22,27): circle(x,35,1,white)
font={"W":["10001","10001","10001","10101","10101","11011","10001"],
      "C":["01111","10000","10000","10000","10000","10000","01111"]}
def draw_char(ch,x,y,scale=3):
    for ry,row in enumerate(font[ch]):
        for rx,v in enumerate(row):
            if v=="1": rect(x+rx*scale,y+ry*scale,x+(rx+1)*scale,y+(ry+1)*scale,navy)
draw_char("W",55,7); draw_char("C",77,7); draw_char("C",99,7)
rect(56,32,116,35,blue); rect(56,38,91,40,navy)
def chunk(kind,data):
    return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)
raw=b"".join(b"\\x00"+bytes(ch for px in row for ch in px) for row in pixels)
png=b"\\x89PNG\\r\\n\\x1a\\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",W,H,8,6,0,0,0))+chunk(b"IDAT",zlib.compress(raw,9))+chunk(b"IEND",b"")
out=Path("release/staging/WiiChannelCreator/icon.png")
out.parent.mkdir(parents=True,exist_ok=True); out.write_bytes(png)
print("Generated",out,"128x48")
