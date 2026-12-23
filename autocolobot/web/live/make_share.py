#!/usr/bin/env python3
"""The live page's share image (og:image, 1200x630): a reference frame of the duel with the page's name on it.

  make_share.py --frame <frame.png> --font <bold .ttf> --out share.jpg

build.sh share makes the frame at build time (capture/capture.mjs --shots capture/shots-live-share.json: the duel
page's default game frozen in its first firefight, headless Chrome on the GPU) and calls this; build.sh live puts
the result into the site. Needs Pillow. The picture is the build's own render: no other asset.
"""
import argparse

from PIL import Image, ImageDraw, ImageFont

W, H = 1200, 630


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--frame', required=True)
    ap.add_argument('--font', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--title', default='autocolobot live')
    ap.add_argument('--line', default='Robot duels, always on. Everybody sees the same match. Pick a side.')
    a = ap.parse_args()

    im = Image.open(a.frame).convert('RGB')
    # fill 1200x630: scale to cover, crop the middle
    s = max(W / im.width, H / im.height)
    im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
    x, y = (im.width - W) // 2, (im.height - H) // 2
    im = im.crop((x, y, x + W, y + H))
    # a dark band rising from the bottom, for the words
    shade = Image.new('L', (1, H), 0)
    for i in range(H):
        t = max(0.0, (i - H * 0.52) / (H * 0.48))
        shade.putpixel((0, i), round(215 * t ** 1.3))
    im = Image.composite(Image.new('RGB', (W, H), (8, 10, 14)), im, shade.resize((W, H)))
    d = ImageDraw.Draw(im)
    big, tag = ImageFont.truetype(a.font, 74), ImageFont.truetype(a.font, 24)
    size = 30
    small = ImageFont.truetype(a.font, size)
    while size > 16 and d.textlength(a.line, font=small) > W - 130:      # the line fits between the two colour bars
        size -= 1
        small = ImageFont.truetype(a.font, size)
    d.text((60, H - 178), a.title, font=big, fill=(255, 255, 255))
    d.text((62, H - 84), a.line, font=small, fill=(205, 213, 224))
    # the two sides' colours and a LIVE tag, as on the page
    d.rectangle((0, 0, 14, H), fill=(74, 163, 255))
    d.rectangle((W - 14, 0, W, H), fill=(255, 95, 82))
    tw = d.textlength('LIVE', font=tag)
    d.rounded_rectangle((60, 44, 60 + tw + 56, 44 + 44), radius=8, fill=(198, 47, 47))
    d.ellipse((76, 58, 92, 74), fill=(255, 255, 255))
    d.text((102, 51), 'LIVE', font=tag, fill=(255, 255, 255))
    im.save(a.out, quality=86, optimize=True, progressive=True)
    print('   share image %s (%dx%d)' % (a.out, W, H))


if __name__ == '__main__':
    main()
