#!/usr/bin/env python3
"""Generate Windows, macOS and Linux application icons."""
from __future__ import annotations
import platform
import subprocess
import tempfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"assets"
SIZE=1024


def render_icon():
    image=Image.new("RGBA",(SIZE,SIZE),(0,0,0,0))
    px=image.load()
    stops=[(0.0,(53,185,242)),(.52,(8,125,187)),(1.0,(6,70,111))]
    for y in range(SIZE):
        t=y/(SIZE-1)
        (ta,ca),(tb,cb)=(stops[0],stops[1]) if t<=.52 else (stops[1],stops[2])
        q=(t-ta)/(tb-ta)
        color=tuple(round(ca[i]*(1-q)+cb[i]*q) for i in range(3))+(255,)
        for x in range(SIZE): px[x,y]=color
    mask=Image.new("L",(SIZE,SIZE),0)
    ImageDraw.Draw(mask).rounded_rectangle((0,0,SIZE-1,SIZE-1),228,fill=255)
    image.putalpha(mask)
    d=ImageDraw.Draw(image,"RGBA")
    d.ellipse((635,10,995,370),fill=(255,255,255,18))
    d.ellipse((-55,630,385,1070),fill=(255,255,255,14))
    d.ellipse((130,130,894,894),fill=(255,255,255,9))
    shadow=Image.new("RGBA",image.size,(0,0,0,0))
    ImageDraw.Draw(shadow).rounded_rectangle((194,174,844,864),92,fill=(0,38,62,100))
    image.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(30)))
    d=ImageDraw.Draw(image,"RGBA")
    d.rounded_rectangle((174,148,850,848),92,fill="#F9FDFF",outline="#D8F4FF",width=14)
    d.rounded_rectangle((220,196,804,668),52,fill="#0B5E91")
    d.rounded_rectangle((248,224,776,640),34,fill="#8DDAF7")
    d.ellipse((584,264,716,396),fill="#FFF5D8")
    d.polygon([(248,510),(339,406),(430,456),(490,379),(575,398),(650,350),(776,387),(776,640),(248,640)],fill="#1988B9")
    d.polygon([(248,551),(348,486),(430,500),(497,484),(580,456),(660,475),(776,512),(776,640),(248,640)],fill="#0A659B")
    d.polygon([(248,588),(339,551),(430,563),(498,551),(590,525),(682,546),(776,576),(776,640),(248,640)],fill="#064F82")
    d.line((294,275,439,275),fill=(255,255,255,230),width=20)
    d.line((294,316,382,316),fill=(255,255,255,175),width=14)
    d.rounded_rectangle((344,716,680,740),12,fill="#0B689F")
    d.rounded_rectangle((398,762,626,780),9,fill="#9BDCF5")
    d.ellipse((672,672,904,904),fill=(0,45,73,70))
    d.ellipse((666,658,890,882),fill="#FFFFFF",outline="#C9F0FF",width=12)
    d.line((778,712,778,828),fill="#087DBB",width=30)
    d.line((720,770,836,770),fill="#087DBB",width=30)
    d.polygon([(862,128),(882,180),(934,200),(882,220),(862,272),(842,220),(790,200),(842,180)],fill=(255,255,255,240))
    return image


def main():
    ASSETS.mkdir(parents=True,exist_ok=True)
    icon=render_icon()
    icon.save(ASSETS/"app-icon.png",optimize=True)
    icon.save(ASSETS/"app-icon.ico",format="ICO",sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])
    if platform.system()=="Darwin":
        with tempfile.TemporaryDirectory(prefix="wcc-iconset-") as temp:
            iconset=Path(temp)/"WiiChannelCreator.iconset"
            iconset.mkdir()
            for size in (16,32,128,256,512):
                icon.resize((size,size),Image.Resampling.LANCZOS).save(iconset/f"icon_{size}x{size}.png")
                icon.resize((size*2,size*2),Image.Resampling.LANCZOS).save(iconset/f"icon_{size}x{size}@2x.png")
            subprocess.run(["iconutil","-c","icns","-o",str(ASSETS/"app-icon.icns"),str(iconset)],check=True)
    print("Generated assets/app-icon.png and assets/app-icon.ico")
    if (ASSETS/"app-icon.icns").is_file(): print("Generated assets/app-icon.icns")


if __name__=="__main__": main()
