"""Backend Metal (pyobjc, f32 + DS double-single per f64)."""
import struct
import threading
import time
import numpy as np
from PIL import Image
from . import state as S
from .palette import PALETTES, make_lut
from .cuda import _fmt_lut
from .config import METAL_TIMEOUT_S

def _build_metal_msl():
    names = list(PALETTES)
    consts = "\n".join(
        "constant unsigned char LUT_%s[768] = { %s };"
        % (n.upper(), _fmt_lut(make_lut(pal))) for n, pal in PALETTES.items())
    select = "    constant unsigned char* lut = LUT_%s;" % names[0].upper()
    for i, n in enumerate(names[1:], start=1):
        select += "\n    if (p.pal == %d) lut = LUT_%s;" % (i, n.upper())
    return r'''
#include <metal_stdlib>
using namespace metal;

@@CONSTS@@

struct Params {
    float cx;
    float cy;
    float hs;
    int w;
    int h;
    int mi;
    int pal;
    int julia;
    float jcx;
    float jcy;
};

kernel void mandel(
    device unsigned char* out [[buffer(0)]],
    constant Params& p [[buffer(1)]],
    uint2 pos [[thread_position_in_grid]])
{
    int col = (int)pos.x;
    int row = (int)pos.y;
    if (col >= p.w || row >= p.h) return;

@@SELECT@@

    float cx = p.cx, cy = p.cy, hs = p.hs;
    int w = p.w, h = p.h, mi = p.mi;

    float x0 = cx + hs * ((float)(2 * col - w) / (float)w);
    float y0 = cy + hs * ((float)h / (float)w) * ((float)(2 * row - h) / (float)h);

    device unsigned char* pp = out + (size_t)(row * w + col) * 3;

    // v7.7.0: Julia mode (z0 = pixel, c fissa, mai early-out — SPEC §2.5).
    // Percorso Mandelbrot sotto invariato (bit-identita' garantita).
    if (p.julia != 0) {
        float zr = x0, zi = y0;
        int it = 0;
        bool esc = false;
        float mag2 = 0.0f;
        for (int i = 0; i < mi; ++i) {
            if (esc) break;
            float nr = zr * zr - zi * zi + p.jcx;
            float ni = 2.0f * zr * zi + p.jcy;
            zr = nr; zi = ni;
            mag2 = zr * zr + zi * zi;
            if (mag2 > 4.0f) { esc = true; it = i + 1; }
        }
        if (!esc) { pp[0] = 0; pp[1] = 0; pp[2] = 0; return; }
        float nu = (float)it + 1.0f - log2(0.5f * log(mag2));
        float t = pow(fmin(1.0f, fmax(0.0f, nu / (float)mi)), 0.35f);
        int idx = (int)(fmin(1.0f, fmax(0.0f, t)) * 255.0f);
        pp[0] = lut[idx * 3 + 0];
        pp[1] = lut[idx * 3 + 1];
        pp[2] = lut[idx * 3 + 2];
        return;
    }
    // Interior analitico: bulbo periodica-2 + cardioide principale (stesso criterio CUDA/CPU)
    if (x0 >= -2.0f && x0 <= 0.4f && y0 >= -1.3f && y0 <= 1.3f) {
        float d2 = (x0 + 1.0f) * (x0 + 1.0f) + y0 * y0;
        if (d2 <= 0.0625f) { pp[0] = 0; pp[1] = 0; pp[2] = 0; return; }
        float A = 1.0f - 4.0f * x0;
        float B = -4.0f * y0;
        float R = sqrt(A * A + B * B);
        if (R < 2.0f * sqrt(0.5f * (R + A))) { pp[0] = 0; pp[1] = 0; pp[2] = 0; return; }
    }

    float a = cx * cx + (x0 - cx);
    float two_cx = 2.0f * cx;
    float wr = -cx, wi = 0.0f;
    int it = 0;
    bool esc = false;
    float mag2 = 0.0f;
    for (int i = 0; i < mi; ++i) {
        if (esc) break;
        float nr = wr * wr - wi * wi + two_cx * wr + a;
        float ni = two_cx * wi + 2.0f * wr * wi + y0;
        wr = nr; wi = ni;
        float zr = wr + cx;
        mag2 = zr * zr + wi * wi;
        if (mag2 > 4.0f) { esc = true; it = i + 1; }
    }
    if (!esc) { pp[0] = 0; pp[1] = 0; pp[2] = 0; return; }

    float nu = (float)it + 1.0f - log2(0.5f * log(mag2));
    float t = pow(fmin(1.0f, fmax(0.0f, nu / (float)mi)), 0.35f);
    int idx = (int)(fmin(1.0f, fmax(0.0f, t)) * 255.0f);
    pp[0] = lut[idx * 3 + 0];
    pp[1] = lut[idx * 3 + 1];
    pp[2] = lut[idx * 3 + 2];
}
'''.replace("@@CONSTS@@", consts).replace("@@SELECT@@", select)

def _ds_split(x):
    hi = struct.unpack('<f', struct.pack('<f', float(x)))[0]
    lo = struct.unpack('<f', struct.pack('<f', float(x) - hi))[0]
    return hi, lo

def _build_metal_ds_msl():
    # Come _build_metal_msl ma kernel DS (hi/lo): va compilata con
    # fast-math disattivata, altrimenti i termini d'errore di Dekker
    # collassano a 0 (sondato su M1: lo esatto solo senza fast-math).
    names = list(PALETTES)
    consts = "\n".join(
        "constant unsigned char LUT_%s[768] = { %s };"
        % (n.upper(), _fmt_lut(make_lut(pal))) for n, pal in PALETTES.items())
    select = "    constant unsigned char* lut = LUT_%s;" % names[0].upper()
    for i, n in enumerate(names[1:], start=1):
        select += "\n    if (p.pal == %d) lut = LUT_%s;" % (i, n.upper())
    return r'''
#include <metal_stdlib>
using namespace metal;

@@CONSTS@@

struct DS { float hi; float lo; };
struct ParamsDS {
    float oxHi; float oxLo; float tyHi; float tyLo;
    float pixHi; float pixLo; float jcxHi; float jcxLo;
    float jcyHi; float jcyLo;
    int w; int h; int mi; int pal; int julia;
};
inline bool interiorBulbDS(float px, float py) {
    float q = (px - 0.25f) * (px - 0.25f) + py * py;
    if (q * (q + (px - 0.25f)) <= 0.25f * py * py) return true;
    float dx = px + 1.0f;
    return dx * dx + py * py <= 0.0625f;
}
DS quickNorm(float a, float b) { float s = a + b; float e = b - (s - a); return {s, e}; }
DS twoSum(float a, float b) {
    float s = a + b; float bb = s - a; float e = (a - (s - bb)) + (b - bb); return {s, e};
}
float twoProdErr(float a, float b, float p) {
    const float C = 4097.0f;
    float ca = C * a; float ahi = ca - (ca - a); float alo = a - ahi;
    float cb = C * b; float bhi = cb - (cb - b); float blo = b - bhi;
    return ((ahi * bhi - p) + ahi * blo + alo * bhi) + alo * blo;
}
DS dsAdd(DS a, DS b) { DS s = twoSum(a.hi, b.hi); float e = s.lo + (a.lo + b.lo); return quickNorm(s.hi, e); }
DS dsMul(DS a, DS b) {
    float p = a.hi * b.hi; float e = twoProdErr(a.hi, b.hi, p);
    e += a.hi * b.lo; e += a.lo * b.hi; return quickNorm(p, e);
}

kernel void mandelDS(
    device unsigned char* out [[buffer(0)]],
    constant ParamsDS& p [[buffer(1)]],
    uint2 pos [[thread_position_in_grid]])
{
    int col = (int)pos.x;
    int row = (int)pos.y;
    if (col >= p.w || row >= p.h) return;

@@SELECT@@

    DS origin = {p.oxHi, p.oxLo};
    DS topY = {p.tyHi, p.tyLo};
    DS pix = {p.pixHi, p.pixLo};
    DS px = dsAdd(origin, dsMul({(float)col, 0.0f}, pix));
    DS py = dsAdd(topY, dsMul({(float)row, 0.0f}, pix));

    device unsigned char* pp = out + (size_t)(row * p.w + col) * 3;

    DS zx, zy, ccx, ccy;
    if (p.julia != 0) {
        zx = px; zy = py;
        ccx = {p.jcxHi, p.jcxLo}; ccy = {p.jcyHi, p.jcyLo};
    } else {
        zx = {0.0f, 0.0f}; zy = {0.0f, 0.0f};
        ccx = px; ccy = py;
        if (interiorBulbDS(px.hi, py.hi)) { pp[0] = 0; pp[1] = 0; pp[2] = 0; return; }
    }

    int iter = 0;
    float mag = 0.0f;
    while (iter < p.mi) {
        DS zx2 = dsMul(zx, zx);
        DS zy2 = dsMul(zy, zy);
        mag = (zx2.hi + zx2.lo) + (zy2.hi + zy2.lo);
        if (mag > 4.0f) break;
        DS pr = dsMul(zx, zy);
        DS nzy = dsAdd({pr.hi * 2.0f, pr.lo * 2.0f}, ccy);
        DS nzx = dsAdd(dsAdd(zx2, {-zy2.hi, -zy2.lo}), ccx);
        zx = nzx; zy = nzy; iter++;
    }
    if (iter >= p.mi) { pp[0] = 0; pp[1] = 0; pp[2] = 0; return; }

    float nu = (float)iter + 1.0f - log2(0.5f * log(fmax(mag, 1.0f)));
    float t = pow(fmin(1.0f, fmax(0.0f, nu / (float)p.mi)), 0.35f);
    int idx = (int)(fmin(1.0f, fmax(0.0f, t)) * 255.0f);
    pp[0] = lut[idx * 3 + 0];
    pp[1] = lut[idx * 3 + 1];
    pp[2] = lut[idx * 3 + 2];
}
'''.replace("@@CONSTS@@", consts).replace("@@SELECT@@", select)

class MetalBackend:
    """Backend Metal (Apple GPU) f32, deterministico (2 run bit-identici).
    I parametri (cx, cy, half, w, h, mi, pal) vanno in uno struct passato via
    buffer [[buffer(1)]]; l'output e' un buffer [[buffer(0)]]. H2D/D2H via
    buf.contents().as_buffer(N) (memoryview scrivibile, C-level). Un lock
    serializza le chiamate (il compute e' sincrono: commit+attesa con
    deadline METAL_TIMEOUT_S+read, v7.2.1).
    """
    TH = 16  # threads per threadgroup (16x16 = 256, sotto il max 1024 di M1)

    def __init__(self):
        import Metal
        self._Metal = Metal
        self.dev = Metal.MTLCreateSystemDefaultDevice()
        if self.dev is None:
            raise RuntimeError("nessun dispositivo Metal")
        self.q = self.dev.newCommandQueue()
        src = _build_metal_msl()
        self.lib, err = self.dev.newLibraryWithSource_options_error_(src, None, None)
        if self.lib is None:
            raise RuntimeError("compilazione MSL fallita: %s" % err)
        fn = self.lib.newFunctionWithName_('mandel')
        self.ps, err = self.dev.newComputePipelineStateWithFunction_error_(fn, None)
        if self.ps is None:
            raise RuntimeError("pipeline Metal fallita: %s" % err)
        # Kernel DS (64-bit emulato): richiede compilazione senza fast-math.
        self.ps_ds = None
        try:
            opts = Metal.MTLCompileOptions.alloc().init()
            opts.setFastMathEnabled_(False)
            lib_ds, err = self.dev.newLibraryWithSource_options_error_(
                _build_metal_ds_msl(), opts, None)
            if lib_ds is not None:
                fn_ds = lib_ds.newFunctionWithName_('mandelDS')
                ps_ds, err = self.dev.newComputePipelineStateWithFunction_error_(
                    fn_ds, None)
                if ps_ds is not None:
                    self.ps_ds = ps_ds
        except Exception:
            self.ps_ds = None
        self._pbuf_ds = self.dev.newBufferWithLength_options_(
            64, Metal.MTLResourceStorageModeShared)
        self._out = None
        self._pbuf = self.dev.newBufferWithLength_options_(
            40, Metal.MTLResourceStorageModeShared)
        self._lock = threading.Lock()

    def _out_buf(self, need):
        if self._out is None or self._out.length() < need:
            self._out = self.dev.newBufferWithLength_options_(
                need, self._Metal.MTLResourceStorageModeShared)
        return self._out

    def compute(self, cx, cy, half, w, h, mi, pal=0,
                julia=False, jcx=-0.7, jcy=0.27015):
        M = self._Metal
        need = w * h * 3
        with self._lock:
            out = self._out_buf(need)
            payload = struct.pack('<fffiiiiiff', cx, cy, half, w, h, mi, pal,
                                  1 if julia else 0, jcx, jcy)
            self._pbuf.contents().as_buffer(len(payload))[:] = payload
            gx = (w + self.TH - 1) // self.TH
            gy = (h + self.TH - 1) // self.TH
            cmd = self.q.commandBuffer()
            enc = cmd.computeCommandEncoder()
            enc.setComputePipelineState_(self.ps)
            enc.setBuffer_offset_atIndex_(out, 0, 0)         # buffer[0] = out
            enc.setBuffer_offset_atIndex_(self._pbuf, 0, 1)   # buffer[1] = params (offset=0, INDEX=1)
            enc.dispatchThreadgroups_threadsPerThreadgroup_(
                M.MTLSizeMake(gx, gy, 1), M.MTLSizeMake(self.TH, self.TH, 1))
            enc.endEncoding()
            # v7.2.1: deadline al posto di waitUntilCompleted() bloccante:
            # una GPU/driver impallassi (es. HW non collaudato) deve dare un
            # errore chiaro, non un hang infinito del benchmark.
            # Il completed handler scatta su OGNI stato terminale (ok e
            # errore); NON confrontiamo i valori di status() grezzi:
            # l'enum cambia tra versioni macOS (es. Completed = 4 su
            # macOS 26, 5 su versioni precedenti).
            ev = threading.Event()
            cmd.addCompletedHandler_(lambda cb: ev.set())
            cmd.commit()
            if not ev.wait(timeout=METAL_TIMEOUT_S):
                raise RuntimeError(
                    "Metal: rendering non completato entro %d s "
                    "(GPU bloccata?)" % METAL_TIMEOUT_S)
            r = cmd.error()
            if r is not None:
                raise RuntimeError("Metal: command buffer fallita: %s" % r)
            mv = out.contents().as_buffer(need)
            return np.frombuffer(mv, dtype=np.uint8, count=need).reshape(h, w, 3).copy()

    def compute_ds(self, cx, cy, half, w, h, mi, pal=0,
                   julia=False, jcx=-0.7, jcy=0.27015):
        """Render DS (double-single): il '64-bit' su Metal/Apple Silicon."""
        if self.ps_ds is None:
            raise RuntimeError("Metal DS non disponibile")
        M = self._Metal
        need = w * h * 3
        with self._lock:
            out = self._out_buf(need)
            ox_hi, ox_lo = _ds_split(cx - half)
            ty_hi, ty_lo = _ds_split(cy - half * (h / w))
            pix_hi, pix_lo = _ds_split(2.0 * half / w)
            jx_hi, jx_lo = _ds_split(jcx)
            jy_hi, jy_lo = _ds_split(jcy)
            payload = struct.pack('<10f5i', ox_hi, ox_lo, ty_hi, ty_lo,
                                  pix_hi, pix_lo, jx_hi, jx_lo, jy_hi, jy_lo,
                                  w, h, mi, pal, 1 if julia else 0)
            self._pbuf_ds.contents().as_buffer(len(payload))[:] = payload
            gx = (w + self.TH - 1) // self.TH
            gy = (h + self.TH - 1) // self.TH
            cmd = self.q.commandBuffer()
            enc = cmd.computeCommandEncoder()
            enc.setComputePipelineState_(self.ps_ds)
            enc.setBuffer_offset_atIndex_(out, 0, 0)
            enc.setBuffer_offset_atIndex_(self._pbuf_ds, 0, 1)
            enc.dispatchThreadgroups_threadsPerThreadgroup_(
                M.MTLSizeMake(gx, gy, 1), M.MTLSizeMake(self.TH, self.TH, 1))
            enc.endEncoding()
            ev = threading.Event()
            cmd.addCompletedHandler_(lambda cb: ev.set())
            cmd.commit()
            if not ev.wait(timeout=METAL_TIMEOUT_S):
                raise RuntimeError(
                    "Metal DS: rendering non completato entro %d s "
                    "(GPU bloccata?)" % METAL_TIMEOUT_S)
            r = cmd.error()
            if r is not None:
                raise RuntimeError("Metal DS: command buffer fallita: %s" % r)
            mv = out.contents().as_buffer(need)
            return np.frombuffer(mv, dtype=np.uint8, count=need).reshape(h, w, 3).copy()

S._METAL_DS_OK = False
try:
    import Metal  # pyobjc: disponibile su macOS con i framework di sistema
    if Metal.MTLCreateSystemDefaultDevice() is not None:
        S._METAL_BE = MetalBackend()
        S._METAL_OK = True
        S._METAL_DS_OK = getattr(S._METAL_BE, "ps_ds", None) is not None
except Exception as ex:
    S.log("metal: init fallita: %r" % (ex,))
    S._METAL_OK = False
    S._METAL_BE = None
    S._METAL_DS_OK = False
def _compute_gpu_metal(cx, cy, half, w, h, mi, prec=None,
                       julia=False, jcx=-0.7, jcy=0.27015):
    # f64 su Metal = DS (double-single): Apple Silicon non ha FP64 nativo.
    if prec == "f64":
        if not getattr(S, "_METAL_DS_OK", False):
            raise ValueError("Metal DS non disponibile su questa macchina")
        rgb = S._METAL_BE.compute_ds(cx, cy, half, w, h, mi,
                                     pal=S._PAL_INDEX_CACHE,
                                     julia=julia, jcx=jcx, jcy=jcy)
        return Image.fromarray(rgb)
    rgb = S._METAL_BE.compute(cx, cy, half, w, h, mi, pal=S._PAL_INDEX_CACHE,
                              julia=julia, jcx=jcx, jcy=jcy)
    return Image.fromarray(rgb)

