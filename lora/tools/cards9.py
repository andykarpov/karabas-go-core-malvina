"""The five portraits of part 9, drawn anew after the authors' cards. card(n): 800 x 600 at twice the size, RGBA floats."""
import inspect
from kit import *
import o58_lora
WHO = [('KAZ', ('Kazimierz Bielacki', 'ul. Chrobrego 43/6')), ('MAT', ('Maciej Wołoszyk', 'ul. Świętopełka 20')), ("MUAD'DIB", ('Rafał Krawczyk', 'ul. B. Głowackiego 34')), ('RACKNE', ('Bartłomiej Mełnicki', 'ul. Bydgoska 116/2')), ('ZIUTEK', ('Andrzej Siuda', 'ul. Mocarskiego 2a/84'))]
ink = '2a1408'; POSE = 0                 # 0: as he is; more of them make him live
POSES = (3, 3, 5, 3, 8)                    # the lids: open, half, shut; the eyes in the helmet look aside; the hand goes over the strings
def lid(c, x, y, rx, ry, an, fill):
    if not POSE: return
    c.save(); c.translate(x, y); c.rotate(an); c.save(); c.scale(rx, ry); c.arc(0, 0, 1, 0, 7); c.restore(); p = c.copy_path(); c.clip(); e = ry * (.1 if POSE == 1 else .8); c.move_to(-rx - 2, -ry - 2); c.line_to(rx + 2, -ry - 2); c.line_to(rx + 2, e - 3); c.curve_to(rx * .5, e + ry * .16, -rx * .5, e + ry * .16, -rx - 2, e - 3); c.close_path(); c.set_source_rgb(*hexc(fill)); c.fill_preserve(); c.set_source_rgb(*hexc(ink)); c.set_line_width(3.4); c.stroke(); c.restore()
    c.save(); c.translate(x, y); c.rotate(an); c.append_path(p); c.set_source_rgb(*hexc(ink)); c.set_line_width(3.2); c.stroke(); c.restore()
def tools(c):
    def shp(pts, fill, lw=3.4, close=True, line=ink):
        c.move_to(*pts[0])
        for q in pts[1:]: c.curve_to(*q) if len(q) == 6 else c.line_to(*q)
        if close: c.close_path()
        p = c.copy_path()
        if fill is not None: c.set_source(fill) if not isinstance(fill, str) else c.set_source_rgb(*hexc(fill)); c.fill(); c.append_path(p)
        if lw: c.set_source_rgb(*hexc(line)); c.set_line_width(lw); c.stroke()
        else: c.new_path()
    def ell(x, y, rx, ry, fill, lw=3.4, an=0, line=ink):
        c.save(); c.translate(x, y); c.rotate(an); c.scale(rx, ry); c.arc(0, 0, 1, 0, 7); c.restore(); p = c.copy_path()
        if fill is not None: c.set_source(fill) if not isinstance(fill, str) else c.set_source_rgb(*hexc(fill)); c.fill(); c.append_path(p)
        if lw: c.set_source_rgb(*hexc(line)); c.set_line_width(lw); c.stroke()
        else: c.new_path()
    return shp, ell
def rad(x, y, r, *cols, r0=2, fx=None, fy=None):
    g = cairo.RadialGradient(fx if fx is not None else x, fy if fy is not None else y, r0, x, y, r); [g.add_color_stop_rgb(i / (len(cols) - 1), *hexc(k)) for i, k in enumerate(cols)]; return g
def grad(x0, y0, x1, y1, *cols):
    g = cairo.LinearGradient(x0, y0, x1, y1); [g.add_color_stop_rgb(i / (len(cols) - 1), *hexc(k)) for i, k in enumerate(cols)]; return g
def kaz(c):                               # the sketch's
    s = inspect.getsource(o58_lora.p9); a, b = s.index("ink = '2a1408'"), s.index("path(c, 'KAZ'"); body = 'def f(c):\n    ' + s[a:b].rstrip() + '\n'; ns = dict(vars(o58_lora)); exec(body, ns); ns['f'](c)
    if POSE: lid(c, 172, 178, 15, 15, 0, 'f2b888'); lid(c, 232, 176, 21, 21, 0, 'eeb080'); shp, ell = tools(c); shp([(206, 156), (222, 142, 252, 144, 262, 160)], None, 7, False); shp([(154, 164), (164, 152, 180, 152, 190, 162)], None, 7, False)
def glove(c, x, y, an, k=1.0, flip=1):
    shp, ell = tools(c); c.save(); c.translate(x, y); c.rotate(an); c.scale(k * flip, k); w = rad(0, 0, 40, 'ffffff', 'f4f4ff', 'b8bcd8', fx=-8, fy=-10)
    for q, l in ((-.75, 38), (-.25, 44), (.25, 42)): c.save(); c.rotate(q); shp([(-9, -8), (-10, -l + 8), (-10, -l - 4, 10, -l - 4, 10, -l + 8), (9, -8)], w, 3); c.restore()
    c.save(); c.rotate(1.35); shp([(-8, -8), (-10, -28), (-9, -38, 9, -38, 9, -28), (9, -6)], w, 3); c.restore(); ell(0, 0, 21, 20, w, 3); ell(0, 0, 17, 16, w, 0); ell(0, 23, 15, 7, 'ffffff', 3); c.restore()
def mat(c):
    shp, ell = tools(c); body = rad(200, 214, 124, 'fff8b0', 'ffd42a', 'f29a10', 'b85a08', fx=160, fy=160); limb = '3a2010'
    for p in (((96, 256), (70, 262, 58, 244, 62, 216)), ((304, 176), (326, 166, 338, 148, 336, 128)), ((158, 322), (154, 344, 150, 350, 142, 358)), ((254, 316), (274, 334, 290, 336, 306, 330))): c.move_to(*p[0]); c.curve_to(*p[1]); c.set_source_rgb(*hexc(limb)); c.set_line_width(11); c.stroke()
    glove(c, 60, 196, -.35, 1.0); glove(c, 338, 104, .3, 1.0, -1); shoe = grad(0, 330, 0, 392, 'ff6a5a', 'd01020', '7a0410')
    shp([(118, 356), (142, 340, 170, 346, 172, 366), (172, 384, 150, 390, 118, 390), (84, 390, 72, 380, 80, 368), (88, 358, 104, 362, 118, 356)], shoe, 3.4); shp([(78, 382), (110, 392, 150, 392, 171, 378)], None, 4, False, 'ffffff')
    shp([(300, 312), (316, 300, 334, 312, 334, 330), (344, 344, 352, 350, 344, 366), (334, 380, 314, 366, 304, 352), (294, 338, 290, 324, 300, 312)], shoe, 3.4); shp([(306, 354), (318, 370, 332, 376, 344, 366)], None, 4, False, 'ffffff')
    ell(200, 214, 116, 116, body, 4); c.save(); c.arc(200, 214, 114, 0, 7); c.clip()
    for x, y in ((112, 262), (288, 246)): g = cairo.RadialGradient(x, y, 2, x, y, 34); g.add_color_stop_rgba(0, 1, .3, .15, .65); g.add_color_stop_rgba(1, 1, .3, .15, 0); c.set_source(g); c.arc(x, y, 34, 0, 7); c.fill()
    c.restore(); ell(158, 172, 25, 38, 'ffffff', 3.6, -.08); ell(230, 164, 27, 40, 'ffffff', 3.6, .08)
    for x, y in ((166, 184), (238, 176)): ell(x, y, 13, 20, '101828', 0); ell(x - 4, y - 8, 5, 7, 'ffffff', 0); ell(x + 4, y + 9, 2.6, 3.4, '9ab8e8', 0)
    lid(c, 158, 172, 25, 38, -.08, 'ffcc30'); lid(c, 230, 164, 27, 40, .08, 'fcbc22')
    shp([(128, 126), (138, 108, 160, 106, 172, 116)], None, 8, False); shp([(214, 108), (232, 96, 256, 102, 264, 120)], None, 8, False); ell(198, 214, 13, 10, grad(188, 204, 208, 226, 'fff0a0', 'f09018'), 3)
    shp([(118, 238), (160, 262, 244, 258, 288, 218), (290, 270, 250, 310, 204, 310), (160, 310, 126, 280, 118, 238)], '6a0c18', 4); c.save(); c.move_to(118, 238); c.curve_to(160, 262, 244, 258, 288, 218); c.curve_to(290, 270, 250, 310, 204, 310); c.curve_to(160, 310, 126, 280, 118, 238); c.clip(); ell(212, 312, 50, 32, 'ff6a7a', 2.6); shp([(118, 236), (160, 260, 244, 256, 288, 216), (288, 236), (246, 274, 162, 278, 122, 254)], 'ffffff', 2.4); c.restore(); shp([(108, 236), (112, 242, 118, 244, 124, 240)], None, 4, False); shp([(282, 214), (290, 212, 294, 216, 296, 222)], None, 4, False)
    g = cairo.RadialGradient(146, 128, 2, 146, 128, 40); g.add_color_stop_rgba(0, 1, 1, 1, .75); g.add_color_stop_rgba(1, 1, 1, 1, 0); c.set_source(g); c.arc(146, 128, 40, 0, 7); c.fill()
def muad(c):
    shp, ell = tools(c); steel = grad(110, 0, 300, 0, 'e8f0ff', 'a8b8d0', '5a6a88', '2a3448', '6a7a98'); bone = lambda x0, x1: grad(x0, 40, x1, 200, 'fffbe8', 'f0dca8', 'b08a50', '6a4820')
    shp([(128, 196), (84, 196, 38, 158, 34, 84), (32, 62, 40, 44, 50, 32), (52, 70, 62, 108, 90, 130), (104, 142, 122, 148, 138, 152)], bone(30, 130), 4); shp([(282, 196), (326, 196, 372, 158, 376, 84), (378, 62, 370, 44, 360, 32), (358, 70, 348, 108, 320, 130), (306, 142, 288, 148, 272, 152)], bone(380, 280), 4)
    for sg, x0 in ((1, 0), (-1, 410)):
        for a, b in (((52, 128), (72, 116)), ((70, 158), (90, 134)), ((94, 180), (110, 146))): c.move_to(x0 + sg * a[0], a[1]); c.curve_to(x0 + sg * (a[0] + 4), a[1] - 10, x0 + sg * (b[0] - 6), b[1] + 4, x0 + sg * b[0], b[1]); c.set_source_rgba(.3, .18, .06, .7); c.set_line_width(2.4); c.stroke()
    # mail under the helmet
    c.save(); c.move_to(116, 300); c.curve_to(110, 350, 96, 380, 78, 400); c.line_to(332, 400); c.curve_to(314, 380, 300, 350, 294, 300); c.close_path(); p = c.copy_path(); c.set_source(grad(90, 0, 320, 0, '7a88a0', '4a566e', '1e2636')); c.fill(); c.append_path(p); c.clip()
    for j in range(12):
        for i in range(24): c.arc(76 + i * 11 + (j % 2) * 5.5, 300 + j * 9, 5.4, .2, 2.94); c.set_source_rgba(.85, .92, 1, .55); c.set_line_width(1.6); c.stroke()
    c.restore(); c.append_path(p); c.set_source_rgb(*hexc(ink)); c.set_line_width(4); c.stroke()
    shp([(205, 44), (228, 72, 284, 120, 296, 222), (300, 262, 298, 296, 296, 322), (262, 338, 236, 330, 226, 306), (222, 292, 222, 272, 222, 258), (188, 258), (188, 272, 188, 292, 184, 306), (174, 330, 148, 338, 114, 322), (112, 296, 110, 262, 114, 222), (126, 120, 182, 72, 205, 44)], steel, 4)
    for x, an in ((158, .12), (252, -.12)): ell(x, 252, 31, 17, '05060c', 4, an); x += (0, -9, -5, 5, 9)[POSE]; g = cairo.RadialGradient(x, 252, 1, x, 252, 15); g.add_color_stop_rgb(0, .9, 1, 1); g.add_color_stop_rgb(.35, .15, .6, 1); g.add_color_stop_rgb(1, .02, .03, .06); c.set_source(g); c.arc(x, 252, 12, 0, 7); c.fill()
    shp([(196, 60), (190, 120, 192, 190, 192, 262), (196, 296, 200, 306, 205, 318), (210, 306, 214, 296, 218, 262), (218, 190, 220, 120, 214, 60), (205, 42)], grad(188, 0, 222, 0, 'ffffff', 'c8d4e8', '6a7a98'), 3.4)
    shp([(118, 196), (160, 178, 250, 178, 292, 196), (296, 222), (250, 204, 160, 204, 114, 222)], grad(0, 178, 0, 222, 'fff0b0', 'e0a030', '8a5010'), 3.4)
    for x, y in ((136, 204), (166, 196), (205, 193), (244, 196), (274, 204), (128, 300), (150, 312), (282, 300), (260, 312)): ell(x, y, 5, 5, rad(x, y, 5, 'ffffff', 'd8a040', '6a3a08', r0=.5, fx=x - 1.5, fy=y - 1.5), 1.6)
    c.move_to(146, 176); c.curve_to(150, 130, 170, 100, 186, 82); c.set_source_rgba(1, 1, 1, .7); c.set_line_width(6); c.stroke()
def rackne(c):
    shp, ell = tools(c); skin = rad(206, 226, 110, 'ffe8c8', 'fcc898', 'd08858', fx=176, fy=196); hair = grad(120, 130, 300, 330, 'c87838', '8a4418', '4a2008')
    shp([(140, 140), (104, 180, 118, 230, 104, 268), (96, 296, 108, 318, 128, 330), (150, 344, 262, 344, 284, 330), (306, 316, 316, 292, 304, 264), (292, 226, 306, 180, 272, 140)], hair, 4)
    shp([(92, 400), (98, 360, 140, 334, 206, 334), (272, 334, 316, 360, 322, 400)], grad(0, 330, 0, 400, '4a4ab8', '1c1c60'), 4)
    shp([(176, 300), (176, 346), (190, 356, 224, 356, 238, 346), (238, 300)], grad(0, 300, 0, 350, 'b06a40', 'f0b484'), 3.2)
    for i in range(9): a = -1.05 + i * .2625; x, y = 206 + 104 * math.sin(a), 296 + 62 * math.cos(a); shp([(206 + 50 * math.sin(a - .13), 312 + 26 * math.cos(a - .13)), (x - 26, y - 8, x - 20, y + 16, x - 2, y + 14), (x + 18, y + 14, x + 24, y - 6, 206 + 50 * math.sin(a + .13), 312 + 26 * math.cos(a + .13))], rad(x, y, 34, 'ffffff', 'e8ecff', 'a8b0d8'), 3)
    shp([(146, 176), (142, 220, 146, 262, 166, 290), (180, 310, 194, 318, 206, 318), (220, 318, 234, 310, 248, 290), (266, 262, 272, 220, 268, 176), (240, 150, 170, 150, 146, 176)], skin, 4)
    shp([(146, 172), (134, 206, 140, 236, 130, 262), (120, 240, 122, 200, 134, 170)], hair, 3); shp([(268, 172), (280, 206, 274, 236, 284, 262), (294, 240, 292, 200, 280, 170)], hair, 3)
    for x in (180, 236): ell(x, 212, 17, 12, 'ffffff', 3); ell(x + 2, 212, 8, 9, '3a7a4a', 0); ell(x + 2, 212, 4, 5, '000000', 0); ell(x - 1, 208, 2.6, 2.6, 'ffffff', 0); c.move_to(x - 18, 206); c.curve_to(x - 10, 196, x + 10, 196, x + 18, 208); c.set_source_rgb(*hexc(ink)); c.set_line_width(4); c.stroke(); lid(c, x, 212, 17, 12, 0, 'f8c494')
    shp([(158, 192), (168, 182, 188, 182, 198, 190)], None, 6, False, '6a3410'); shp([(218, 190), (228, 180, 248, 182, 258, 192)], None, 6, False, '6a3410'); shp([(206, 212), (200, 236, 194, 246, 200, 250), (206, 254, 214, 252, 218, 248)], None, 3, False)
    shp([(168, 258), (190, 268, 224, 268, 248, 254), (244, 284, 226, 298, 208, 298), (190, 298, 174, 282, 168, 258)], '7a1420', 3.4); shp([(170, 259), (190, 269, 224, 269, 246, 255), (243, 268), (222, 280, 192, 280, 173, 270)], 'ffffff', 2)
    # the cap
    shp([(132, 128), (134, 168), (170, 186, 244, 186, 280, 168), (282, 128)], grad(130, 0, 284, 0, '4a4a5a', '20202c', '0a0a12'), 4); shp([(40, 112), (196, 44), (374, 98), (222, 172)], grad(60, 50, 340, 170, '6a6a80', '34344a', '12121c'), 4); shp([(40, 112), (222, 172), (374, 98), (374, 106), (222, 182), (40, 120)], '08080e', 2.4)
    ell(206, 108, 9, 6, 'ffd83a', 2.6); c.move_to(206, 108); c.curve_to(150, 110, 92, 116, 66, 128); c.curve_to(58, 134, 56, 150, 56, 172); c.set_source_rgb(*hexc('8a5a08')); c.set_line_width(8); c.stroke_preserve(); c.set_source_rgb(*hexc('ffd83a')); c.set_line_width(4.6); c.stroke(); shp([(48, 170), (44, 200, 42, 210, 40, 222), (52, 228, 64, 228, 74, 222), (70, 206, 66, 190, 64, 170)], grad(0, 170, 0, 226, 'fff0a0', 'ffc820', 'b07008'), 3)
    for i in range(5): c.move_to(50 + i * 3, 178); c.line_to(45 + i * 6, 222); c.set_source_rgba(.4, .22, 0, .7); c.set_line_width(1.5); c.stroke()
    ell(56, 172, 9, 7, 'ffd83a', 2.6)
def ziutek(c):
    shp, ell = tools(c); skin = grad(200, 100, 330, 230, 'ffe4c4', 'f6bc8c', 'b86e44')
    c.save(); rr(c, 24, 20, 752, 388, 20); c.clip(); c.translate(124, 300); c.scale(.84, .84); c.rotate(-.88)       # the guitar lies along x: the body to the left, the neck to the right
    shp([(70, -58), (30, -98, -40, -92, -62, -60), (-84, -40, -110, -66, -140, -56), (-190, -30, -190, 60, -140, 78), (-104, 88, -84, 58, -60, 74), (-34, 98, 34, 100, 66, 66), (80, 46, 60, 26, 58, 0), (60, -22, 84, -34, 70, -58)], rad(-50, 6, 150, 'ffe88a', 'ffb020', 'e04a10', '5a0c08', fx=-40, fy=-6), 4)
    shp([(28, -50), (0, -66, -50, -50, -56, -28), (-60, 0, -52, 40, -20, 54), (0, 58, 20, 56, 30, 48)], 'f8f4e8', 3); c.rectangle(-84, -26, 14, 54); c.set_source(grad(0, -26, 0, 28, 'ffffff', '7a8498')); c.fill_preserve(); c.set_source_rgb(*hexc(ink)); c.set_line_width(2.6); c.stroke()
    for x in (-46, -14): shp([(x, -25), (x + 16, -25), (x + 16, 27), (x, 27)], '14141c', 2.4); [ell(x + 8, -19 + j * 8, 2.3, 2.3, 'e8ecf8', 0) for j in range(6)]
    shp([(20, -17), (300, -13), (300, 15), (20, 19)], grad(0, -17, 0, 19, 'a86a34', '6a3a16', '3a1c08'), 3.4); x = 300; k = 0
    for j in range(17):
        x -= 22 * .965 ** j; c.move_to(x, -14); c.line_to(x, 16); c.set_source_rgb(.88, .9, .95); c.set_line_width(2.4); c.stroke()
        if j in (2, 4, 6, 8, 11): ell(x + 9, 1, 3.4, 3.4, 'fffbe8', 0)
    shp([(300, -17), (322, -30, 356, -30, 384, -20), (392, -10, 386, 4, 372, 10), (350, 18, 330, 24, 300, 19)], grad(300, -24, 380, 20, 'ffcc60', 'c86a18', '6a2c08'), 3.6)
    for i in range(6): xx = 316 + i * 11; ell(xx, -13 + i * .6, 3, 3, 'ffffff', 1.4); ell(xx, -36 + i * 1.4, 5, 6.5, rad(xx, -36, 7, 'ffffff', 'a8b4c8'), 2)
    for i in range(6): c.move_to(-78, -20 + i * 8); c.line_to(300, -9 + i * 4); c.line_to(316 + i * 11, -13 + i * .6); c.set_source_rgb(.92, .94, 1); c.set_line_width(1.9 - i * .2); c.stroke()
    # the left hand on the neck: the palm behind, four fingers over
    shp([(138, 16), (130, 60, 156, 96, 196, 104), (236, 110, 262, 86, 252, 30), (248, 16)], skin, 3.6); shp([(150, 90), (140, 124, 142, 160, 156, 196), (256, 176), (240, 146, 236, 120, 240, 86)], grad(140, 0, 250, 0, '5a6ae8', '2a34a0', '14184a'), 3.8)
    for i, (x, l, lean) in enumerate(((144, 30, -.16), (172, 38, -.06), (200, 38, .04), (228, 30, .16))): c.save(); c.translate(x + 10, 24); c.rotate(lean); shp([(-12, 8), (-14, -l), (-13, -l - 17, 13, -l - 17, 14, -l), (12, 8)], skin, 3.4); shp([(-7, -l - 1), (-7, -l - 11, 7, -l - 11, 7, -l - 1)], 'ffe8dc', 2); c.move_to(-9, -10); c.curve_to(-3, -7, 3, -7, 9, -10); c.set_source_rgba(.3, .12, .02, .8); c.set_line_width(2); c.stroke(); c.restore()
    # the right hand at the strings
    m = 7 - 13 * math.cos(POSE / 8 * 2 * math.pi) - 6 + 0; c.translate(m * .15, m)
    shp([(-150, 140), (-120, 90, -96, 70, -70, 60), (-46, 90), (-70, 110, -90, 140, -104, 176)], grad(-150, 0, -50, 0, '5a6ae8', '2a34a0', '14184a'), 3.8); shp([(-88, 70), (-90, 40, -60, 16, -26, 14), (0, 12, 14, 22, 8, 32), (0, 42, -14, 40, -22, 44), (-24, 66, -40, 86, -58, 88)], skin, 3.6)
    for i in range(3): c.move_to(-34 + i * 14, 22 + i * 1); c.curve_to(-30 + i * 14, 28, -26 + i * 13, 34, -28 + i * 13, 40); c.set_source_rgb(*hexc(ink)); c.set_line_width(2.4); c.stroke()
    shp([(-8, 12), (10, -4), (14, 14), (4, 24)], 'ff3a6a', 2.6); c.restore()
FACE = [kaz, mat, muad, rackne, ziutek]
def card(n, pose=0):
    global POSE; POSE = pose
    s, c = surf(); rr(c, 22, 14, 756, 392, 22); c.set_source_rgba(.03, .01, .08, .5); c.fill_preserve(); c.set_source_rgba(1, .85, .5, .75); c.set_line_width(2.4); c.stroke(); c.save(); c.translate(6 if n else 0, -4); FACE[n](c); c.restore(); pic = img(s)
    s, c = surf(); name, ln = WHO[n]; path(c, name, 566, 110, 70 if len(name) < 7 else 58, 'DejaVu Serif', sx=.8); both(c, lin(56, 110, 'fffbe0', 'ffd040', 'c87010'), '2a1000', 8)
    for i, t in enumerate(ln + ('87-100 Toruń', 'Poland')): path(c, t, 566, 172 + i * 52, 33, 'Lato'); c.set_source_rgb(0, 0, 0); c.set_line_width(5); c.stroke_preserve(); c.set_source_rgb(1, .97, .92); c.fill()
    return over(pic, img(s))
if __name__ == '__main__':
    X, Y = grid(W * 2, H * 2); b = ramp(Y / H / 2, ['1a1030', '3a2a5c', '120a22']); one = lambda n, p: down(np.dstack([over(b, card(n, p)), np.full((H * 2, W * 2), 255.)]))[:410]
    view(np.concatenate([np.concatenate([one(n, p)[:, :400] for p in (0, 1, 2, 4 if n in (2, 4) else 2)], 1) for n in range(5)]), sys.argv[1])
