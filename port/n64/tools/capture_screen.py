import sys
import time
import ctypes
from ctypes import wintypes
from PIL import Image

def capture_screen(out_path):
    # Try capturing Ares / Hercules emulator window first
    wins = []
    def enum_cb(h, p):
        if ctypes.windll.user32.IsWindowVisible(h):
            length = ctypes.windll.user32.GetWindowTextLengthW(h)
            buf = ctypes.create_unicode_buffer(length + 1)
            ctypes.windll.user32.GetWindowTextW(h, buf, length + 1)
            title = buf.value.lower()
            if 'hercules_n64' in title or 'ares' in title:
                wins.append((h, buf.value))
        return True
    
    ctypes.windll.user32.EnumWindows(ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)(enum_cb), 0)
    
    hwnd = wins[0][0] if wins else 0
    if hwnd:
        try:
            ctypes.windll.user32.SetForegroundWindow(hwnd)
            time.sleep(0.2)
        except Exception:
            pass
        
        # PrintWindow devolve preto para janelas Vulkan (Ares): capturar a area da tela com a janela na frente
        rect = wintypes.RECT()
        ctypes.windll.user32.GetWindowRect(hwnd, ctypes.byref(rect))
        if rect.right - rect.left > 10 and rect.bottom - rect.top > 10:
            from PIL import ImageGrab
            img = ImageGrab.grab(bbox=(rect.left, rect.top, rect.right, rect.bottom), all_screens=True)
            img.save(out_path)
            print(f"Screenshot saved from window '{wins[0][1]}' to {out_path} ({img.width}x{img.height})")
            return

        rect = wintypes.RECT()
        ctypes.windll.user32.GetClientRect(hwnd, ctypes.byref(rect))
        w = rect.right - rect.left
        h = rect.bottom - rect.top
        if w > 10 and h > 10:
            hdc = ctypes.windll.user32.GetDC(hwnd)
            hmem = ctypes.windll.gdi32.CreateCompatibleDC(hdc)
            hbmp = ctypes.windll.gdi32.CreateCompatibleBitmap(hdc, w, h)
            ctypes.windll.gdi32.SelectObject(hmem, hbmp)
            ctypes.windll.user32.PrintWindow(hwnd, hmem, 2)
            ctypes.windll.user32.ReleaseDC(hwnd, hdc)
            
            class BITMAPINFOHEADER(ctypes.Structure):
                _fields_ = [
                    ('biSize', wintypes.DWORD),
                    ('biWidth', wintypes.LONG),
                    ('biHeight', wintypes.LONG),
                    ('biPlanes', wintypes.WORD),
                    ('biBitCount', wintypes.WORD),
                    ('biCompression', wintypes.DWORD),
                    ('biSizeImage', wintypes.DWORD),
                    ('biXPelsPerMeter', wintypes.LONG),
                    ('biYPelsPerMeter', wintypes.LONG),
                    ('biClrUsed', wintypes.DWORD),
                    ('biClrImportant', wintypes.DWORD)
                ]
            
            bmi = BITMAPINFOHEADER()
            bmi.biSize = ctypes.sizeof(BITMAPINFOHEADER)
            bmi.biWidth = w
            bmi.biHeight = -h
            bmi.biPlanes = 1
            bmi.biBitCount = 32
            bmi.biCompression = 0
            
            buf = bytearray(w * h * 4)
            c_buf = (ctypes.c_char * len(buf)).from_buffer(buf)
            ctypes.windll.gdi32.GetDIBits(hmem, hbmp, 0, h, c_buf, ctypes.byref(bmi), 0)
            
            ctypes.windll.gdi32.DeleteObject(hbmp)
            ctypes.windll.gdi32.DeleteDC(hmem)
            # Released hdc
            
            img = Image.frombuffer('RGBA', (w, h), buf, 'raw', 'BGRA', 0, 1).convert('RGB')
            img.save(out_path)
            print(f"Screenshot saved from window '{wins[0][1]}' to {out_path} ({w}x{h})")
            return

    # Fallback to desktop capture
    w = ctypes.windll.user32.GetSystemMetrics(0)
    h = ctypes.windll.user32.GetSystemMetrics(1)
    hdc_screen = ctypes.windll.user32.GetDC(0)
    hdc_mem = ctypes.windll.gdi32.CreateCompatibleDC(hdc_screen)
    hbmp = ctypes.windll.gdi32.CreateCompatibleBitmap(hdc_screen, w, h)
    ctypes.windll.gdi32.SelectObject(hdc_mem, hbmp)
    ctypes.windll.gdi32.BitBlt(hdc_mem, 0, 0, w, h, hdc_screen, 0, 0, 0x00CC0020)

    class BITMAPINFOHEADER(ctypes.Structure):
        _fields_ = [
            ('biSize', wintypes.DWORD),
            ('biWidth', wintypes.LONG),
            ('biHeight', wintypes.LONG),
            ('biPlanes', wintypes.WORD),
            ('biBitCount', wintypes.WORD),
            ('biCompression', wintypes.DWORD),
            ('biSizeImage', wintypes.DWORD),
            ('biXPelsPerMeter', wintypes.LONG),
            ('biYPelsPerMeter', wintypes.LONG),
            ('biClrUsed', wintypes.DWORD),
            ('biClrImportant', wintypes.DWORD)
        ]

    bmi = BITMAPINFOHEADER()
    bmi.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bmi.biWidth = w
    bmi.biHeight = -h
    bmi.biPlanes = 1
    bmi.biBitCount = 32
    bmi.biCompression = 0

    buf = bytearray(w * h * 4)
    c_buf = (ctypes.c_char * len(buf)).from_buffer(buf)
    ctypes.windll.gdi32.GetDIBits(hdc_mem, hbmp, 0, h, c_buf, ctypes.byref(bmi), 0)

    ctypes.windll.gdi32.DeleteObject(hbmp)
    ctypes.windll.gdi32.DeleteDC(hdc_mem)
    ctypes.windll.user32.ReleaseDC(0, hdc_screen)

    img = Image.frombuffer('RGBA', (w, h), buf, 'raw', 'BGRA', 0, 1).convert('RGB')
    img.save(out_path)
    print(f"Screenshot saved from desktop to {out_path} ({w}x{h})")

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'screenshot.png'
    capture_screen(out)
