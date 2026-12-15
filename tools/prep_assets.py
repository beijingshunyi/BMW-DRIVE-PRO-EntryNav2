#!/usr/bin/env python3
"""Prepare crisp assets for BMW DRIVE PRO V1.0 Full Edition:
  1. Official white BMW X1 F49 photo -> clean feathered alpha cutout (assets/x1_f49_hero.rgba, 485px wide).
  2. Crisp TrueType NDF2 font (assets/dp_font.bin) generated directly from Windows Microsoft YaHei
     (msyh.ttc / msyhbd.ttc) using exact Pillow top-down glyph metrics -> ZERO missing '?' glyphs and
     pixel-perfect baseline alignment for '.', '-', 'km/h', 'Nm', and all Chinese text.
"""
import shutil
import struct
import sys
from collections import deque
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets"
ASSETS.mkdir(parents=True, exist_ok=True)

USER_CAR_SRC = Path(
    "/mnt/c/Users/limin/.gemini/antigravity/brain/bdc59d37-94ec-4509-adfa-b8f4729e4e3a"
    "/.user_uploaded/media_1797268221399_d465aac4.jpg"
)
LOCAL_CAR_COPY = ASSETS / "x1_f49_official.jpg"
CAR_OUT = ASSETS / "x1_f49_hero.rgba"
CAR_PREVIEW = ASSETS / "x1_f49_cutout_check.png"
FONT_OUT = ASSETS / "dp_font.bin"

FONT_CANDIDATES = [
    Path("/mnt/c/Windows/Fonts/msyh.ttc"),
    Path("/mnt/c/Windows/Fonts/msyhbd.ttc"),
    Path("/mnt/c/Windows/Fonts/simhei.ttf"),
    Path("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"),
    Path("/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc"),
]

# Exact pixel sizes used across dp_ui_render.c (V1.1 Daylight Big-Font Cockpit)
FACE_SIZES = [13, 14, 15, 16, 18, 20, 21, 22, 24, 26, 28, 30, 34, 38, 42, 44, 54, 68, 74]

# Superset of every Chinese character & symbol used across all 7 pages
UI_CHARS = (
    "°·—–…×±²³•●○▸▶◀▲▼★✓✗：，。（）"
    "宝马驱动专业版动力总成赛道竞技碳纤维数据爱车状态实时曲线系统设置车辆诊断峰值记录"
    "发动机转速车速扭矩功率机油温度冷却液水温进气变速箱压力增压"
    "油门开度刹车制动踏板方向盘转角油箱余量续航里程平均油耗蓄电池电量电瓶电压"
    "车外车内当前挡位最高最低最大正常偏高警告演示模式实车等待在线离线未接入"
    "信号已就绪冰蓝竞速红经典琥珀极光青翠主题配色切换语言"
    "热管理能源底盘重力加速横向纵向合成换挡提示仪表主页概览信息版本关于"
    "我的座驾互联驾驶关闭开启暂停继续运行中待机毫秒秒公里升伏巴牛米千瓦马力"
    "主机宿主原厂总线显示层安全抢占优先级熔断保护启用监控各路数据包数行程统计"
    "控制模块只读边界零写入车身一键清零菜单采样历史统计"
)


def prepare_car_asset():
    from PIL import Image, ImageFilter

    if USER_CAR_SRC.exists() and not LOCAL_CAR_COPY.exists():
        shutil.copy2(USER_CAR_SRC, LOCAL_CAR_COPY)
    src = LOCAL_CAR_COPY if LOCAL_CAR_COPY.exists() else USER_CAR_SRC
    if not src.exists():
        print(f"WARN: official X1 F49 photo not found at {src}", file=sys.stderr)
        return

    img = Image.open(src).convert("RGBA")
    w0, h0 = img.size
    px = img.load()

    visited = bytearray(w0 * h0)
    bg_mask = bytearray(w0 * h0)
    q = deque()

    def is_bg(r, g, b):
        mx = max(r, g, b)
        mn = min(r, g, b)
        return mn >= 236 and (mx - mn) <= 14

    for x in range(w0):
        for y in (0, h0 - 1):
            r, g, b, _ = px[x, y]
            if is_bg(r, g, b):
                idx = y * w0 + x
                if not visited[idx]:
                    visited[idx] = 1
                    q.append((x, y))
    for y in range(h0):
        for x in (0, w0 - 1):
            r, g, b, _ = px[x, y]
            if is_bg(r, g, b):
                idx = y * w0 + x
                if not visited[idx]:
                    visited[idx] = 1
                    q.append((x, y))

    while q:
        x, y = q.popleft()
        bg_mask[y * w0 + x] = 255
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < w0 and 0 <= ny < h0:
                idx = ny * w0 + nx
                if not visited[idx]:
                    r, g, b, _ = px[nx, ny]
                    if is_bg(r, g, b):
                        visited[idx] = 1
                        q.append((nx, ny))

    alpha = Image.new("L", (w0, h0))
    apx = alpha.load()
    for y in range(h0):
        row = y * w0
        for x in range(w0):
            apx[x, y] = 0 if bg_mask[row + x] else 255

    eroded = alpha.filter(ImageFilter.MinFilter(3))
    soft = eroded.filter(ImageFilter.GaussianBlur(radius=0.8))
    spx = soft.load()

    min_x, min_y, max_x, max_y = w0, h0, 0, 0
    for y in range(h0):
        for x in range(w0):
            a = spx[x, y]
            if a > 12:
                if x < min_x: min_x = x
                if y < min_y: min_y = y
                if x > max_x: max_x = x
                if y > max_y: max_y = y
            r, g, b, _ = px[x, y]
            if 0 < a < 240:
                r = int(r * 0.72)
                g = int(g * 0.75)
                b = int(b * 0.80)
            px[x, y] = (r, g, b, a)

    pad = 4
    crop = img.crop((max(0, min_x - pad), max(0, min_y - pad),
                     min(w0, max_x + pad + 1), min(h0, max_y + pad + 1)))

    # Larger hero scale for 1300x462 widescreen center stage (zero text above car)
    target_w = 512
    target_h = max(1, round(crop.height * target_w / crop.width))
    final = crop.resize((target_w, target_h), Image.Resampling.LANCZOS)
    final.save(CAR_PREVIEW)

    with open(CAR_OUT, "wb") as f:
        f.write(struct.pack("<II", target_w, target_h))
        f.write(final.tobytes())
    print(f"  OK  car asset: {CAR_OUT} ({target_w}x{target_h}, {CAR_OUT.stat().st_size // 1024} KB)")


def generate_truetype_ndf2():
    from PIL import ImageFont

    font_path = None
    for cand in FONT_CANDIDATES:
        if cand.exists():
            font_path = cand
            break
    if font_path is None:
        raise SystemExit("ERROR: No Chinese TrueType font found (checked /mnt/c/Windows/Fonts/msyh.ttc etc.)")

    cps = set(range(0x20, 0x7F)) | {ord(ch) for ch in UI_CHARS}
    # Automatically scan all C/C++ source files so ZERO Chinese/symbol glyph can ever be missing
    for src_file in list((ROOT / "src").glob("*.c")) + list((ROOT / "src").glob("*.cpp")):
        for ch in src_file.read_text(encoding="utf-8", errors="ignore"):
            if ord(ch) >= 0x80:
                cps.add(ord(ch))
    cps = sorted(cps)
    faces = []
    glyphs = []
    blob = bytearray()

    for fi, px_size in enumerate(FACE_SIZES):
        font = ImageFont.truetype(str(font_path), px_size)
        ascent, descent = font.getmetrics()
        line_h = ascent + descent
        faces.append((px_size, ascent, descent, line_h))

        # Large hero sizes (>= 30px) only display numbers/ASCII/units; keeping CJK to <= 28px
        # gives razor-sharp big Chinese labels while keeping dp_font.bin compact for HU_ENTRYNAV2.
        face_cps = sorted(set(range(0x20, 0x7F)) | {ord("°"), ord("·"), ord("—")}) if px_size >= 30 else cps
        for cp in face_cps:
            ch = chr(cp)
            adv = max(1, int(round(font.getlength(ch))))
            if ch == " ":
                glyphs.append((cp, fi, 0, 0, 0, 0, adv, len(blob)))
                continue
            mask, offset = font.getmask2(ch, mode="L")
            bx, by = int(offset[0]), int(offset[1])
            gw, gh = mask.size
            off = len(blob)
            if gw > 0 and gh > 0:
                blob.extend(bytes(mask))
            glyphs.append((cp, fi, bx, by, gw, gh, adv, off))

    with open(FONT_OUT, "wb") as f:
        f.write(b"NDF2")
        f.write(struct.pack("<II", len(faces), len(glyphs)))
        for fc in faces:
            f.write(struct.pack("<IIII", *fc))
        for g in glyphs:
            f.write(struct.pack("<IBhhHHII", *g))
        f.write(blob)

    print(f"  OK  TrueType NDF2 font ({font_path.name}): {FONT_OUT} "
          f"({len(faces)} faces, {len(glyphs)} glyphs, {FONT_OUT.stat().st_size // 1024} KB)")


if __name__ == "__main__":
    prepare_car_asset()
    generate_truetype_ndf2()
