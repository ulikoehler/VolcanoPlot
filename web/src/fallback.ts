// web/src/fallback.ts — Canvas2D interpreter for browsers without
// WebGPU. Decodes the same VPOP stream and rasterizes the pixel-space
// ops directly; data-space ops run the transform math in JS (port of
// transform.wgsl).
//
// Coverage gaps vs the GPU interpreter: no GPU function eval
// (EvalFunc), marker SDFs approximated by canvas paths, line joins
// approximated with butt caps. The 3D ops (DrawSurface/DrawGrid3D/
// DrawSegs3D/DrawTris3D/DrawPoints3D/DrawBoxes3D) are software
// rasterized: world→clip through the column-major view-projection,
// clip→px into the op's view rect, per-pixel rasterization for the
// depth-tested surface/box/tris paths and canvas strokes/fills for
// segments, markers and the ray-cast grid planes.

import { Op, OpReader } from './interpreter.js';

// ── transform port (transform.wgsl) ──────────────────────────────────

const asinh = (x: number) => Math.log(x + Math.sqrt(x * x + 1));

function scaleFwd(v: number, s: number[]): number {
    const c = Math.round(s[0]);
    if (c === 1) return Math.log(Math.max(v, 1e-30)) / Math.LN10;
    if (c === 2) {
        const [lt, ls, b0] = [s[1], s[2], Math.max(s[3], 1.000001)];
        const adj = ls / (1 - Math.pow(b0, -1)), a = Math.abs(v);
        if (a <= lt) return adj * v;
        return Math.sign(v) * lt * (adj + Math.log(a / lt) / Math.log(b0));
    }
    if (c === 3) {
        const q = Math.min(Math.max(v, 1e-7), 1 - 1e-7);
        return Math.log(q / (1 - q));
    }
    if (c === 4) { const a = Math.max(s[1], 1e-30); return a * asinh(v / a); }
    if (c === 5) {
        const phi = Math.min(Math.max(v, -1.48442223), 1.48442223);
        return Math.log(Math.tan(0.7853981633974483 + phi * 0.5));
    }
    return v;
}

function projFwd(x: number, y: number, pr: number[]): [number, number] {
    const c = Math.round(pr[0]);
    if (c === 0) return [x, y];
    if (c === 1) {
        const th = pr[2] * x + pr[1];
        return [y * Math.cos(th), y * Math.sin(th)];
    }
    const lon = Math.min(Math.max(x, -Math.PI), Math.PI);
    const lat = Math.min(Math.max(y, -Math.PI / 2), Math.PI / 2);
    if (c === 2) {
        const al = Math.acos(Math.min(Math.max(
            Math.cos(lat) * Math.cos(lon * 0.5), -1), 1));
        const sa = Math.abs(al) < 1e-7 ? 1 : Math.sin(al) / al;
        return [2 * Math.cos(lat) * Math.sin(lon * 0.5) / sa,
                Math.sin(lat) / sa];
    }
    if (c === 3) {
        const z = Math.sqrt(Math.max(
            1 + Math.cos(lat) * Math.cos(lon * 0.5), 1e-12));
        return [2.8284271 * Math.cos(lat) * Math.sin(lon * 0.5) / z,
                1.41421356 * Math.sin(lat) / z];
    }
    if (c === 4) {
        const k = Math.sqrt(Math.max(
            2 / (1 + Math.cos(lat) * Math.cos(lon)), 0));
        return [k * Math.cos(lat) * Math.sin(lon), k * Math.sin(lat)];
    }
    if (c === 5) {
        const s = Math.min(Math.max(Math.sin(lat), -1), 1);
        let th = lat;
        for (let i = 0; i < 8; i++) {
            const fp = 2 + 2 * Math.cos(2 * th);
            if (Math.abs(fp) < 1e-12) break;
            th -= (2 * th + Math.sin(2 * th) - Math.PI * s) / fp;
        }
        return [0.9003163 * lon * Math.cos(th), 1.41421356 * Math.sin(th)];
    }
    return [x, y];
}

export class XformView {
    readonly f: number[];
    constructor(p: DataView<ArrayBuffer>, at: number) {
        this.f = [];
        for (let i = 0; i < 32; i++) this.f.push(p.getFloat32(at + i * 4, true));
    }
    /** data coords → pixel coords (Y-down) */
    toPx(x: number, y: number): [number, number] {
        const f = this.f;
        const [px, py] = projFwd(
            scaleFwd(x, f.slice(12, 16)),
            scaleFwd(y, f.slice(16, 20)), f.slice(20, 23));
        const tx = (px - f[0]) / f[2], ty = (py - f[1]) / f[3];
        return [f[4] + tx * f[6], f[5] + f[7] - ty * f[7]];
    }
    get color(): [number, number, number, number] {
        return [this.f[8], this.f[9], this.f[10], this.f[11]];
    }
}

export const css = (c: ArrayLike<number>) =>
    `rgba(${c[0] * 255 | 0},${c[1] * 255 | 0},${c[2] * 255 | 0},${c[3]})`;

// ── 3D rasterization ────────────────────────────────────────────────
//
// Ports of DrawSurface.wgsl / DrawGrid3D.wgsl / Draw3D.wgsl. The
// payload vp is column-major (Camera3D::viewProjection transposed) in
// Vulkan clip convention: ndc y-down, z ∈ [0,1]. Clip→px uses the
// same viewport transform the GPU applies: px = rx + (ndc.x+1)/2·rw,
// py = ry + (ndc.y+1)/2·rh — identical pixels to the WGSL paths
// (Draw3D's `-cy` + flipped ndcToPy is the same math).

const WNEAR = 1e-6;

/** world → clip coords through a column-major mat4. */
function clip3(vp: ArrayLike<number>, x: number, y: number, z: number) {
    return [
        vp[0] * x + vp[4] * y + vp[8] * z + vp[12],
        vp[1] * x + vp[5] * y + vp[9] * z + vp[13],
        vp[2] * x + vp[6] * y + vp[10] * z + vp[14],
        vp[3] * x + vp[7] * y + vp[11] * z + vp[15],
    ];
}

/** clip → device px inside `view` {x,y,w,h}; null when w ≤ 0. */
function clipToPx(c: ArrayLike<number>,
                  view: { x: number; y: number; w: number; h: number }) {
    const w = c[3];
    if (!(w > WNEAR)) return null;
    const iw = 1 / w;
    return [view.x + (c[0] * iw + 1) * 0.5 * view.w,
            view.y + (c[1] * iw + 1) * 0.5 * view.h] as const;
}

/** world → clip through a ROW-major mat4 (grid3d's inverted invVP). */
function clip3RowMajor(m: ArrayLike<number>,
                       x: number, y: number, z: number) {
    return [
        m[0] * x + m[1] * y + m[2] * z + m[3],
        m[4] * x + m[5] * y + m[6] * z + m[7],
        m[8] * x + m[9] * y + m[10] * z + m[11],
        m[12] * x + m[13] * y + m[14] * z + m[15],
    ];
}

/** 4×4 inverse of a row-major matrix — Gauss-Jordan, mirrors the
 * C++ mat4Inverse in OpRenderers4.cpp / Grid3DRenderer.cpp. */
function mat4Inverse16(m: ArrayLike<number>): Float64Array | null {
    const a = new Float64Array(32);
    for (let i = 0; i < 4; i++)
        for (let j = 0; j < 4; j++) {
            a[i * 8 + j] = m[i * 4 + j];
            a[i * 8 + 4 + j] = i === j ? 1 : 0;
        }
    for (let col = 0; col < 4; col++) {
        let piv = col, mx = Math.abs(a[col * 8 + col]);
        for (let row = col + 1; row < 4; row++) {
            const v = Math.abs(a[row * 8 + col]);
            if (v > mx) { mx = v; piv = row; }
        }
        if (mx < 1e-30) return null;
        if (piv !== col)
            for (let j = 0; j < 8; j++) {
                const t = a[col * 8 + j];
                a[col * 8 + j] = a[piv * 8 + j];
                a[piv * 8 + j] = t;
            }
        const d = a[col * 8 + col];
        for (let j = 0; j < 8; j++) a[col * 8 + j] /= d;
        for (let row = 0; row < 4; row++) {
            if (row === col) continue;
            const f = a[row * 8 + col];
            for (let j = 0; j < 8; j++) a[row * 8 + j] -= f * a[col * 8 + j];
        }
    }
    const inv = new Float64Array(16);
    for (let i = 0; i < 4; i++)
        for (let j = 0; j < 4; j++) inv[i * 4 + j] = a[i * 8 + 4 + j];
    return inv;
}

/** Clip-space vertex: homogeneous position + perspective-agnostic
 * attributes (lerped linearly during w-clipping). */
interface CVert { c: number[]; at: number[] }

function lerpCV(a: CVert, b: CVert, t: number): CVert {
    const c = new Array<number>(4), at = new Array<number>(a.at.length);
    for (let i = 0; i < 4; i++) c[i] = a.c[i] + (b.c[i] - a.c[i]) * t;
    for (let i = 0; i < at.length; i++) at[i] = a.at[i] + (b.at[i] - a.at[i]) * t;
    return { c, at };
}

/** Sutherland–Hodgman clip of a convex polygon against cw > WNEAR. */
function clipW(poly: CVert[]): CVert[] {
    const out: CVert[] = [];
    const n = poly.length;
    for (let i = 0; i < n; i++) {
        const a = poly[i], b = poly[(i + 1) % n];
        const ain = a.c[3] > WNEAR, bin = b.c[3] > WNEAR;
        if (bin) {
            if (!ain) {
                const t = (WNEAR - a.c[3]) / (b.c[3] - a.c[3]);
                out.push(lerpCV(a, b, t));
            }
            out.push(b);
        } else if (ain) {
            const t = (WNEAR - a.c[3]) / (b.c[3] - a.c[3]);
            out.push(lerpCV(a, b, t));
        }
    }
    return out;
}

/** Screen-space raster vertex: px pos + perspective-correct
 * interpolation coefficients (attr/w and 1/w per vertex). */
interface RV {
    sx: number; sy: number;
    iw: number;                 // 1 / cw
    zw: number;                 // (cz/cw) · iw  → ndc depth numerator
    aw: number[];               // attr_k · iw
}

function toRV(v: CVert,
             view: { x: number; y: number; w: number; h: number }): RV {
    const iw = 1 / v.c[3];
    const ndx = v.c[0] * iw, ndy = v.c[1] * iw, ndz = v.c[2] * iw;
    return {
        sx: view.x + (ndx + 1) * 0.5 * view.w,
        sy: view.y + (ndy + 1) * 0.5 * view.h,
        iw, zw: ndz * iw,
        aw: v.at.map(a => a * iw),
    };
}

const VIRIDIS: readonly (readonly [number, number, number])[] = [
    [0.267, 0.005, 0.329], [0.282, 0.140, 0.457], [0.254, 0.265, 0.530],
    [0.207, 0.372, 0.553], [0.164, 0.471, 0.558], [0.128, 0.567, 0.551],
    [0.135, 0.659, 0.518], [0.267, 0.749, 0.441], [0.478, 0.821, 0.318],
    [0.741, 0.873, 0.150], [0.993, 0.906, 0.144],
];

function viridis(t: number): [number, number, number] {
    const s = Math.min(Math.max(t, 0), 1) * 10;
    const i = Math.min(Math.floor(s), 9), f = s - i;
    const a = VIRIDIS[i], b = VIRIDIS[i + 1];
    return [a[0] + (b[0] - a[0]) * f,
            a[1] + (b[1] - a[1]) * f,
            a[2] + (b[2] - a[2]) * f];
}

// ── interpreter ──────────────────────────────────────────────────────

interface Tex { w: number; h: number; fmt: number;
                data: Uint8Array<ArrayBuffer>; canvas?: HTMLCanvasElement }

export class Canvas2DInterpreter {
    private buffers = new Map<number, Uint8Array<ArrayBuffer>>();
    private textures = new Map<number, Tex>();
    private atlasCanvas: HTMLCanvasElement | undefined;
    private cw = 0; private ch = 0;
    // Per-frame depth buffer shared by the depth-tested 3D ops
    // (DrawSurface/DrawBoxes3D) — mirrors the render pass's depth
    // attachment cleared once per frame.
    private depthBuf: Float32Array | undefined;
    private depthInit = false;
    // Scratch layer for per-pixel 3D rasterization.
    private layerCv: HTMLCanvasElement | undefined;
    private layerCx: CanvasRenderingContext2D | undefined;
    private layerImg: ImageData | undefined;
    private layerW = 0; private layerH = 0;

    constructor(
        private onMailbox?: (slot: number,
                             v: [number, number, number, number]) => void,
    ) {}

    draw(frame: Uint8Array<ArrayBuffer>, ctx: CanvasRenderingContext2D) {
        const r = new OpReader(frame);
        this.cw = r.header.canvasW; this.ch = r.header.canvasH;
        this.depthInit = false;
        const [cr, cg, cb, ca] = r.clearRGBA().map(v => v * 255);
        if (!r.header.loadOp) {
            ctx.fillStyle = `rgba(${cr},${cg},${cb},${ca / 255})`;
            ctx.fillRect(0, 0, r.header.canvasW, r.header.canvasH);
        }
        for (const { op, p } of r.ops()) {
            if (op <= Op.ReleaseTexture) this.execResource(r, op, p);
            else if (op >= Op.TessLines) this.execCompute(r, p, op);
            else this.dispatchDraw(r, ctx, op, p);
        }
    }

    private execResource(r: OpReader, op: number,
                         p: DataView<ArrayBuffer>) {
        switch (op) {
        case Op.CreateBuffer:
            this.buffers.set(p.getUint32(0, true),
                new Uint8Array(Number(p.getBigUint64(4, true))));
            break;
        case Op.WriteBuffer: {
            const h = p.getUint32(0, true);
            const off = Number(p.getBigUint64(4, true));
            const buf = this.buffers.get(h);
            if (buf) buf.set(r.bulk(p, 12), off);
            break;
        }
        case Op.ReleaseBuffer:
            this.buffers.delete(p.getUint32(0, true)); break;
        case Op.CreateTexture:
            this.textures.set(p.getUint32(0, true), {
                w: p.getUint32(4, true), h: p.getUint32(8, true),
                fmt: p.getUint8(12), data: new Uint8Array(0) });
            break;
        case Op.WriteTexture: {
            const h = p.getUint32(0, true);
            const t = this.textures.get(h);
            if (!t) break;
            const x = p.getUint32(4, true), y = p.getUint32(8, true),
                  w = p.getUint32(12, true), hh = p.getUint32(16, true);
            const src = r.bulk(p, 20);
            const bpt = t.fmt === 0 ? 1 : t.fmt === 1 ? 4 : 4;
            if (t.data.length !== t.w * t.h * bpt)
                t.data = new Uint8Array(t.w * t.h * bpt);
            for (let row = 0; row < hh; row++)
                t.data.set(
                    src.subarray(row * w * bpt, (row + 1) * w * bpt),
                    ((y + row) * t.w + x) * bpt);
            t.canvas = undefined;   // atlas canvas rebuilt lazily
            break;
        }
        case Op.ReleaseTexture:
            this.textures.delete(p.getUint32(0, true)); break;
        }
    }

    // ── compute (CPU equivalents) ────────────────────────────────────

    private execCompute(r: OpReader, p: DataView<ArrayBuffer>,
                        op: number) {
        if (op === Op.TessLines) {
            // butt-cap segment quads → 24B records in outBuf
            const inB = this.buffers.get(p.getUint32(0, true));
            const outH = p.getUint32(8, true);
            const n = p.getUint32(16, true);
            const nSeg = p.getUint32(20, true);
            const hw = p.getFloat32(24, true);
            const color = [p.getFloat32(34, true), p.getFloat32(38, true),
                           p.getFloat32(42, true), p.getFloat32(46, true)];
            const out = this.buffers.get(outH);
            if (!inB || !out) return;
            const iv = new Float32Array(inB.buffer, inB.byteOffset +
                                        p.getUint32(4, true));
            const ov = new DataView(out.buffer, out.byteOffset +
                                    p.getUint32(12, true));
            for (let s = 0; s < nSeg; s++) {
                const x0 = iv[s * 2], y0 = iv[s * 2 + 1];
                const x1 = iv[s * 2 + 2], y1 = iv[s * 2 + 3];
                const dx = x1 - x0, dy = y1 - y0;
                const len = Math.hypot(dx, dy) || 1;
                const nx = -dy / len * hw, ny = dx / len * hw;
                const quad = [
                    x0 - nx, y0 - ny, x1 - nx, y1 - ny, x1 + nx, y1 + ny,
                    x0 - nx, y0 - ny, x1 + nx, y1 + ny, x0 + nx, y0 + ny,
                ];
                for (let v = 0; v < 6; v++) {
                    const o = (s * 6 + v) * 24;
                    ov.setFloat32(o, quad[v * 2], true);
                    ov.setFloat32(o + 4, quad[v * 2 + 1], true);
                    for (let k = 0; k < 4; k++)
                        ov.setFloat32(o + 8 + k * 4, color[k], true);
                }
            }
            return;
        }
        if (op === Op.ReduceMinMax) {
            const inB = this.buffers.get(p.getUint32(0, true));
            const count = p.getUint32(4, true);
            if (!inB || !count) return;
            const iv = new Float32Array(inB.buffer, inB.byteOffset,
                                        Math.floor(inB.byteLength / 4));
            let x0 = Infinity, x1 = -Infinity, y0 = Infinity, y1 = -Infinity;
            for (let i = 0; i < count; i++) {
                const x = iv[i * 2], y = iv[i * 2 + 1];
                if (x < x0) x0 = x; if (x > x1) x1 = x;
                if (y < y0) y0 = y; if (y > y1) y1 = y;
            }
            this.onMailbox?.(p.getUint32(8, true), [x0, x1, y0, y1]);
            return;
        }
        if (op === Op.DepthSort) {
            // PDepthSort {posBuf@0, idxBuf@4, keyBuf@8, nTris@12,
            //             nPad@16, vp[16]@20 (row-major)} — CPU
            // equivalent of keygen+bitonic: mean clip depth per
            // triangle, descending (farthest first), vertex indices
            // written back into idxBuf for the DrawTris3D IDX path.
            const posB = this.buffers.get(p.getUint32(0, true));
            const idxB = this.buffers.get(p.getUint32(4, true));
            const nTris = p.getUint32(12, true);
            if (!posB || !idxB || !nTris) return;
            const pv = new Float32Array(posB.buffer, posB.byteOffset,
                                        Math.floor(posB.byteLength / 4));
            const m = new Float64Array(16);
            for (let i = 0; i < 16; i++)
                m[i] = p.getFloat32(20 + i * 4, true);
            const vdepth = (vi: number) => {
                const x = pv[vi * 3], y = pv[vi * 3 + 1],
                      z = pv[vi * 3 + 2];
                const cz = m[8] * x + m[9] * y + m[10] * z + m[11];
                const cw = m[12] * x + m[13] * y + m[14] * z + m[15];
                return Math.abs(cw) < 1e-30 ? 0 : cz / cw;
            };
            const tris = Math.min(nTris, pv.length / 9 | 0);
            const keys = new Float64Array(tris);
            const order = new Uint32Array(tris);
            for (let t = 0; t < tris; t++) {
                keys[t] = (vdepth(t * 3) + vdepth(t * 3 + 1) +
                           vdepth(t * 3 + 2)) / 3;
                order[t] = t;
            }
            order.sort((a, b) => keys[b] - keys[a]);
            const iv = new Uint32Array(idxB.buffer, idxB.byteOffset,
                                       Math.floor(idxB.byteLength / 4));
            for (let r = 0; r < tris; r++) {
                const b = order[r] * 3;
                iv[r * 3] = b; iv[r * 3 + 1] = b + 1; iv[r * 3 + 2] = b + 2;
            }
            return;
        }
        // FuncDef/EvalFunc/KdeEval2D/HistBins/PcmTess/ViolinKde:
        // no Canvas2D path — the C++ side CPU-fallbacks cover results.
    }

    // ── draws ────────────────────────────────────────────────────────

    private clip(r: CanvasRenderingContext2D,
                 p: DataView<ArrayBuffer>): number {
        const x = p.getFloat32(0, true), y = p.getFloat32(4, true),
              w = p.getFloat32(8, true), h = p.getFloat32(12, true);
        r.save();
        r.beginPath(); r.rect(x, y, w, h); r.clip();
        return 0;
    }

    private tris(ctx: CanvasRenderingContext2D,
                 verts: Float32Array, stride: number,
                 colAt: (i: number) => ArrayLike<number>) {
        for (let i = 0; i + 2 * stride < verts.length; i += 3 * stride) {
            ctx.fillStyle = css(colAt(i));
            ctx.beginPath();
            ctx.moveTo(verts[i], verts[i + 1]);
            ctx.lineTo(verts[i + stride], verts[i + stride + 1]);
            ctx.lineTo(verts[i + stride * 2], verts[i + stride * 2 + 1]);
            ctx.closePath(); ctx.fill();
        }
    }

    private atlas(): HTMLCanvasElement | undefined {
        if (this.atlasCanvas) return this.atlasCanvas;
        // find the largest r8/rgba texture — the glyph atlas
        let at: Tex | undefined;
        for (const t of this.textures.values())
            if ((t.fmt === 0 || t.fmt === 1) && (!at || t.w * t.h > at.w * at.h))
                at = t;
        if (!at) return undefined;
        const cv = document.createElement('canvas');
        cv.width = at.w; cv.height = at.h;
        const c = cv.getContext('2d')!;
        const img = c.createImageData(at.w, at.h);
        if (at.fmt === 0)
            for (let i = 0; i < at.w * at.h; i++) {
                img.data[i * 4 + 3] = at.data[i];
                img.data[i * 4] = img.data[i * 4 + 1] =
                    img.data[i * 4 + 2] = 255;
            }
        else img.data.set(at.data);
        c.putImageData(img, 0, 0);
        this.atlasCanvas = cv;
        return cv;
    }

    /// Rasterize one MSDF glyph quad into `tc`'s tw×th canvas: median-of-3
    /// SDF with ~1 px smoothstep AA — same math as DrawTextQuads.wgsl and
    /// the native GLSL text shader (msdfgen range = 8 atlas px).
    private msdfGlyph(tc: CanvasRenderingContext2D, tw: number, th: number,
                      data: Uint8Array, aw: number, ah: number,
                      ax0: number, ay0: number, ax1: number, ay1: number,
                      rgb: readonly number[], alpha: number) {
        const img = tc.createImageData(tw, th);
        const d = img.data;
        const sx = (ax1 - ax0) / tw, sy = (ay1 - ay0) / th;
        const atlasPerPx = (sx + sy) * 0.5;
        const cr = rgb[0] * 255, cg = rgb[1] * 255, cb = rgb[2] * 255;
        const va = alpha * 255;
        for (let y = 0; y < th; y++) {
            const gy = Math.min(Math.max(ay0 + (y + 0.5) * sy, 0),
                                ah - 1.001);
            const y0 = Math.floor(gy), fy = gy - y0;
            const r0 = y0 * aw * 4, r1 = r0 + aw * 4;
            for (let x = 0; x < tw; x++) {
                const gx = Math.min(Math.max(ax0 + (x + 0.5) * sx, 0),
                                    aw - 1.001);
                const x0 = Math.floor(gx), fx = gx - x0;
                const i00 = r0 + x0 * 4, i10 = i00 + 4,
                      i01 = r1 + x0 * 4, i11 = i01 + 4;
                let r = 0, g = 0, b = 0;
                for (let c = 0; c < 3; c++) {
                    const top = data[i00 + c] +
                        (data[i10 + c] - data[i00 + c]) * fx;
                    const bot = data[i01 + c] +
                        (data[i11 + c] - data[i01 + c]) * fx;
                    const v = top + (bot - top) * fy;
                    if (c === 0) r = v; else if (c === 1) g = v;
                    else b = v;
                }
                const med = Math.max(Math.min(r, g),
                                     Math.min(Math.max(r, g), b)) / 255;
                const dScreen = (med - 0.5) * 16 / atlasPerPx;
                const t = Math.min(Math.max(dScreen + 1, 0), 2) * 0.5;
                const o = (y * tw + x) * 4;
                d[o] = cr; d[o + 1] = cg; d[o + 2] = cb;
                d[o + 3] = t * t * (3 - 2 * t) * va;
            }
        }
        tc.putImageData(img, 0, 0);
    }

    // ── 3D raster helpers ─────────────────────────────────────────

    private ensureDepth(): Float32Array {
        if (!this.depthInit) {
            const n = this.cw * this.ch;
            if (!this.depthBuf || this.depthBuf.length < n)
                this.depthBuf = new Float32Array(n);
            this.depthBuf.fill(1, 0, n);
            this.depthInit = true;
        }
        return this.depthBuf!;
    }

    /** Device-pixel bounds of `clip` ∩ canvas (pixel centers). */
    private pxBounds(clip: { x: number; y: number; w: number; h: number }) {
        const x0 = Math.max(0, Math.ceil(clip.x - 0.5));
        const y0 = Math.max(0, Math.ceil(clip.y - 0.5));
        const x1 = Math.min(this.cw, Math.ceil(clip.x + clip.w - 0.5));
        const y1 = Math.min(this.ch, Math.ceil(clip.y + clip.h - 0.5));
        return x1 > x0 && y1 > y0 ? [x0, y0, x1, y1] as const : null;
    }

    /** clip ∩ view — the effective raster bounds for PDraw3D ops
     * (scissor @clip, NDC clip volume = viewport @view). */
    private clipView(
        clip: { x: number; y: number; w: number; h: number },
        view: { x: number; y: number; w: number; h: number }) {
        const x = Math.max(clip.x, view.x), y = Math.max(clip.y, view.y);
        const x1 = Math.min(clip.x + clip.w, view.x + view.w);
        const y1 = Math.min(clip.y + clip.h, view.y + view.h);
        return x1 > x && y1 > y
            ? { x, y, w: x1 - x, h: y1 - y } : null;
    }

    private clipCtx(ctx: CanvasRenderingContext2D,
                    r: { x: number; y: number; w: number; h: number } | null) {
        ctx.save();
        ctx.beginPath();
        if (r) ctx.rect(r.x, r.y, r.w, r.h);
        ctx.clip();
    }

    private beginLayer(w: number, h: number): ImageData {
        if (!this.layerCv) {
            this.layerCv = document.createElement('canvas');
            this.layerCx = this.layerCv.getContext('2d')!;
        }
        if (this.layerCv.width !== w || this.layerCv.height !== h) {
            this.layerCv.width = w; this.layerCv.height = h;
            this.layerImg = undefined;
        }
        if (!this.layerImg)
            this.layerImg = this.layerCx!.createImageData(w, h);
        this.layerImg.data.fill(0);
        return this.layerImg;
    }

    private endLayer(ctx: CanvasRenderingContext2D,
                     x0: number, y0: number) {
        this.layerCx!.putImageData(this.layerImg!, 0, 0);
        ctx.drawImage(this.layerCv!, x0, y0);
    }

    /** Rasterize one screen-space triangle into the layer ImageData.
     * `v` = 3 RV verts; `colorAt(l0,l1,l2,attrs)` → rgba 0..1;
     * `depth` = per-frame z-buffer or null (painter's order);
     * `blend` = src-over compositing inside the layer. */
    private shadeTri3D(
        img: ImageData, ox: number, oy: number,
        canvasW: number,
        v: RV[],
        colorAt: (l: readonly number[], ws: number,
                  at: readonly number[]) =>
            readonly [number, number, number, number],
        depth: Float32Array | null, blend: boolean,
    ) {
        const [a, b, c] = v;
        const d = (b.sy - c.sy) * (a.sx - c.sx) +
                  (c.sx - b.sx) * (a.sy - c.sy);
        if (Math.abs(d) < 1e-9) return;
        const minX = Math.max(ox, Math.floor(Math.min(a.sx, b.sx, c.sx)));
        const minY = Math.max(oy, Math.floor(Math.min(a.sy, b.sy, c.sy)));
        const maxX = Math.min(ox + img.width,
                              Math.ceil(Math.max(a.sx, b.sx, c.sx)));
        const maxY = Math.min(oy + img.height,
                              Math.ceil(Math.max(a.sy, b.sy, c.sy)));
        const w = img.width, data = img.data;
        const e = 1e-4;
        for (let py = minY; py < maxY; py++) {
            const sy = py + 0.5;
            for (let px = minX; px < maxX; px++) {
                const sx = px + 0.5;
                const l0 = ((b.sy - c.sy) * (sx - c.sx) +
                            (c.sx - b.sx) * (sy - c.sy)) / d;
                const l1 = ((c.sy - a.sy) * (sx - c.sx) +
                            (a.sx - c.sx) * (sy - c.sy)) / d;
                const l2 = 1 - l0 - l1;
                if (l0 < -e || l1 < -e || l2 < -e) continue;
                const l = [Math.max(l0, 0), Math.max(l1, 0),
                           Math.max(l2, 0)];
                const ws = l[0] * a.iw + l[1] * b.iw + l[2] * c.iw;
                if (!(ws > 1e-30)) continue;
                const z = (l[0] * a.zw + l[1] * b.zw + l[2] * c.zw) / ws;
                if (z < 0 || z > 1) continue;
                const di = py * canvasW + px;
                if (depth) {
                    // depth32float + 'less-equal': a scene may be drawn
                    // twice at identical depth (atlas repaint), so
                    // quantize to f32 and allow equality.
                    const z32 = Math.fround(z);
                    if (z32 > depth[di]) continue;
                    depth[di] = z32;
                }
                const na = a.aw.length
                    ? new Array<number>(a.aw.length).fill(0) : null;
                if (na)
                    for (let k = 0; k < na.length; k++)
                        na[k] = (l[0] * a.aw[k] + l[1] * b.aw[k] +
                                 l[2] * c.aw[k]) / ws;
                const col = colorAt(l, ws, na ?? []);
                const i4 = ((py - oy) * w + (px - ox)) * 4;
                if (!blend) {
                    data[i4] = col[0] * 255; data[i4 + 1] = col[1] * 255;
                    data[i4 + 2] = col[2] * 255; data[i4 + 3] = 255;
                } else {
                    const sa = col[3], da = data[i4 + 3] / 255;
                    const oa = sa + da * (1 - sa);
                    if (oa <= 0) {
                        data[i4] = data[i4 + 1] = data[i4 + 2] =
                            data[i4 + 3] = 0;
                    } else {
                        const k = da * (1 - sa) / oa;
                        data[i4]     = (col[0] * sa + data[i4] / 255 * k) / oa * 255;
                        data[i4 + 1] = (col[1] * sa + data[i4 + 1] / 255 * k) / oa * 255;
                        data[i4 + 2] = (col[2] * sa + data[i4 + 2] / 255 * k) / oa * 255;
                        data[i4 + 3] = oa * 255;
                    }
                }
            }
        }
    }

    /** Clip a convex clip-space polygon to screen-space RV fan tris,
     * keeping each sub-tri's world attrs for normal computation. */
    private clipFan(poly: CVert[],
                    view: { x: number; y: number; w: number; h: number }) {
        const clipped = clipW(poly);
        const out: { rv: RV[]; w: number[][] }[] = [];
        for (let i = 1; i + 1 < clipped.length; i++) {
            const cv = [clipped[0], clipped[i], clipped[i + 1]];
            out.push({ rv: cv.map(v => toRV(v, view)),
                       w: cv.map(v => v.at) });
        }
        return out;
    }

    /** world point → CVert through column-major vp; attrs carried. */
    private worldVert(vp: ArrayLike<number>, x: number, y: number,
                      z: number, at: number[]): CVert {
        return { c: clip3(vp, x, y, z), at };
    }

    /** DrawSurface (op 27): indexed mesh or vertex-pull z-grid,
     * viridis height colors + optional lambert shading, depth-tested. */
    private drawSurface3D(ctx: CanvasRenderingContext2D,
                          p: DataView<ArrayBuffer>) {
        const clip = { x: p.getFloat32(0, true), y: p.getFloat32(4, true),
                       w: p.getFloat32(8, true), h: p.getFloat32(12, true) };
        const bounds = this.pxBounds(clip);
        const vertB = this.buffers.get(p.getUint32(128, true));
        const idxH = p.getUint32(132, true);
        const indexCount = p.getUint32(136, true);
        const gridW = p.getUint32(140, true);
        const gridH = p.getUint32(144, true);
        if (!bounds || !vertB || !indexCount) return;
        const [x0, y0, x1, y1] = bounds;
        const img = this.beginLayer(x1 - x0, y1 - y0);
        const depth = this.ensureDepth();
        const view = clip;   // surface viewport = clip rect

        const vp: number[] = [];
        for (let i = 0; i < 16; i++) vp.push(p.getFloat32(16 + i * 4, true));
        const xr0 = p.getFloat32(80, true), xr1 = p.getFloat32(84, true);
        const yr0 = p.getFloat32(88, true), yr1 = p.getFloat32(92, true);
        const lx = p.getFloat32(96, true), ly = p.getFloat32(100, true),
              lz = p.getFloat32(104, true), lw = p.getFloat32(108, true);
        const vMin = p.getFloat32(112, true),
              vMax = p.getFloat32(116, true);
        const xr = Math.max(xr1 - xr0, 1e-30),
              yr = Math.max(yr1 - yr0, 1e-30),
              vr = Math.max(vMax - vMin, 1e-30);
        const shade = lw > 0.5;
        let lxN = 0, lyN = 0, lzN = 1;
        if (shade) {
            const ll = Math.hypot(lx, ly, lz) || 1;
            lxN = lx / ll; lyN = ly / ll; lzN = lz / ll;
        }

        const surfColor = (h: number, i: number) => {
            const c = viridis(h);
            if (!shade) return [c[0], c[1], c[2], 1] as const;
            const f = 0.30 + 0.70 * i, g = 0.10 * i * i;
            return [c[0] * f + g, c[1] * f + g, c[2] * f + g, 1] as const;
        };

        // Per world vertex → clip vert with normalized attrs.
        const attrOf = (x: number, y: number, z: number): number[] => [
            (x - xr0) / xr, (y - yr0) / yr, (z - vMin) / vr];
        // Lambert intensity of one sub-triangle: screen-space
        // derivatives of the interpolated world varying, solved via
        // the edge Jacobian (constant per triangle, like dFdx/dFdy).
        const triShade = (rv: RV[], w: number[][]): number => {
            const s0 = rv[0], s1 = rv[1], s2 = rv[2];
            const e1x = s1.sx - s0.sx, e1y = s1.sy - s0.sy;
            const e2x = s2.sx - s0.sx, e2y = s2.sy - s0.sy;
            const det = e1x * e2y - e2x * e1y;
            if (Math.abs(det) < 1e-12)
                return Math.min(Math.max(lzN, 0), 1);  // n=(0,0,1)
            const d1 = [w[1][0] - w[0][0], w[1][1] - w[0][1],
                        w[1][2] - w[0][2]];
            const d2 = [w[2][0] - w[0][0], w[2][1] - w[0][1],
                        w[2][2] - w[0][2]];
            const gx = [(e2y * d1[0] - e1y * d2[0]) / det,
                        (e2y * d1[1] - e1y * d2[1]) / det,
                        (e2y * d1[2] - e1y * d2[2]) / det];
            const gy = [(-e2x * d1[0] + e1x * d2[0]) / det,
                        (-e2x * d1[1] + e1x * d2[1]) / det,
                        (-e2x * d1[2] + e1x * d2[2]) / det];
            let nx = gy[1] * gx[2] - gy[2] * gx[1];
            let ny = gy[2] * gx[0] - gy[0] * gx[2];
            let nz = gy[0] * gx[1] - gy[1] * gx[0];
            const nl = Math.hypot(nx, ny, nz);
            if (nl > 1e-12) { nx /= nl; ny /= nl; nz /= nl; }
            else { nx = 0; ny = 0; nz = 1; }
            if (nz < 0) { nx = -nx; ny = -ny; nz = -nz; }
            return Math.min(Math.max(nx * lxN + ny * lyN + nz * lzN,
                                     0), 1);
        };
        const emitTri = (verts: CVert[]) => {
            for (const { rv, w } of this.clipFan(verts, view)) {
                const shadeI = shade && rv.length === 3
                    ? triShade(rv, w) : 0;
                this.shadeTri3D(img, x0, y0, this.cw, rv,
                    (_l, _ws, at) => surfColor(
                        Math.min(Math.max(at[2], 0), 1), shadeI),
                    depth, false);
            }
        };

        if (gridW) {   // vertex-pull grid mode (matches interpreter)
            // Vertex-pull grid: vertB = flat f32 z array.
            const zv = new Float32Array(vertB.buffer, vertB.byteOffset,
                                        Math.floor(vertB.byteLength / 4));
            const gw = gridW, gh = gridH, cells = (gw - 1) * (gh - 1);
            const nTri = Math.min(indexCount / 3 | 0, cells * 2);
            const CORNER = [[0, 0], [0, 1], [1, 0],
                            [1, 0], [0, 1], [1, 1]];
            for (let t = 0; t < nTri; t++) {
                const verts: CVert[] = [];
                for (let k = 0; k < 3; k++) {
                    const vi = t * 3 + k, cell = vi / 6 | 0,
                          cn = vi % 6;
                    const ci = cell % (gw - 1), cj = cell / (gw - 1) | 0;
                    const [dx, dy] = CORNER[cn];
                    const gi = ci + dx, gj = cj + dy;
                    const x = xr0 + gi / (gw - 1) * (xr1 - xr0);
                    const y = yr0 + gj / (gh - 1) * (yr1 - yr0);
                    const z = zv[gj * gw + gi];
                    verts.push(this.worldVert(vp, x, y, z, attrOf(x, y, z)));
                }
                emitTri(verts);
            }
        } else {
            const pv = new Float32Array(vertB.buffer, vertB.byteOffset,
                                        Math.floor(vertB.byteLength / 4));
            const ib = this.buffers.get(idxH);
            if (!ib) return;
            const iv = new Uint32Array(ib.buffer, ib.byteOffset,
                                       Math.floor(ib.byteLength / 4));
            const nTri = Math.min(indexCount / 3 | 0,
                                  Math.floor(iv.length / 3));
            for (let t = 0; t < nTri; t++) {
                const verts: CVert[] = [];
                for (let k = 0; k < 3; k++) {
                    const vi = iv[t * 3 + k] * 3;
                    const x = pv[vi], y = pv[vi + 1], z = pv[vi + 2];
                    verts.push(this.worldVert(vp, x, y, z, attrOf(x, y, z)));
                }
                emitTri(verts);
            }
        }
        this.endLayer(ctx, x0, y0);
    }

    /** Shared PDraw3D header parse: clip@0, view@16, vp@32 (16 f32),
     * posBuf@96, colBuf@100, auxBuf@104, count@108, rgba@112,
     * width@128, flags@132, marker@136. */
    private p3dView(p: DataView<ArrayBuffer>) {
        const vp: number[] = [];
        for (let i = 0; i < 16; i++) vp.push(p.getFloat32(32 + i * 4, true));
        return {
            clip: { x: p.getFloat32(0, true), y: p.getFloat32(4, true),
                    w: p.getFloat32(8, true), h: p.getFloat32(12, true) },
            view: { x: p.getFloat32(16, true), y: p.getFloat32(20, true),
                    w: p.getFloat32(24, true), h: p.getFloat32(28, true) },
            vp,
            posBuf: p.getUint32(96, true), colBuf: p.getUint32(100, true),
            auxBuf: p.getUint32(104, true), count: p.getUint32(108, true),
            rgba: [p.getFloat32(112, true), p.getFloat32(116, true),
                   p.getFloat32(120, true), p.getFloat32(124, true)],
            flags: p.getUint32(132, true),
            marker: [p.getFloat32(136, true), p.getFloat32(140, true),
                     p.getFloat32(144, true), p.getFloat32(148, true)],
        };
    }

    /** vec3f vertex source shared by the Draw3D ops. */
    private vec3Buf(handle: number): Float32Array | undefined {
        const b = this.buffers.get(handle);
        return b ? new Float32Array(b.buffer, b.byteOffset,
                                    Math.floor(b.byteLength / 4))
                 : undefined;
    }

    /** DrawTris3D (op 30): painter's-order triangles, src-over blend,
     * optional per-vertex colors and DepthSort index order. */
    private drawTris3D(ctx: CanvasRenderingContext2D,
                       p: DataView<ArrayBuffer>) {
        const q = this.p3dView(p);
        if (!q.count) return;
        const eff = this.clipView(q.clip, q.view);
        const bounds = eff ? this.pxBounds(eff) : null;
        const pv = this.vec3Buf(q.posBuf);
        if (!bounds || !pv) return;
        const [x0, y0, x1, y1] = bounds;
        const img = this.beginLayer(x1 - x0, y1 - y0);
        const colF = q.colBuf ? this.vec3Buf(q.colBuf) : undefined;
        const idxU = q.auxBuf
            ? (() => { const b = this.buffers.get(q.auxBuf);
                       return b ? new Uint32Array(b.buffer, b.byteOffset,
                           Math.floor(b.byteLength / 4)) : undefined; })()
            : undefined;
        const nTri = Math.min(q.count / 3 | 0,
            idxU ? Math.floor(idxU.length / 3)
                 : Math.floor(pv.length / 9));
        for (let t = 0; t < nTri; t++) {
            const verts: CVert[] = [];
            for (let k = 0; k < 3; k++) {
                const vi = idxU ? idxU[t * 3 + k] : t * 3 + k;
                const x = pv[vi * 3], y = pv[vi * 3 + 1], z = pv[vi * 3 + 2];
                const at = colF ? [colF[vi * 4], colF[vi * 4 + 1],
                                   colF[vi * 4 + 2], colF[vi * 4 + 3]] : [];
                verts.push(this.worldVert(q.vp, x, y, z, at));
            }
            for (const { rv } of this.clipFan(verts, q.view)) {
                this.shadeTri3D(img, x0, y0, this.cw, rv,
                    (_l, _ws, at) => colF
                        ? [at[0], at[1], at[2], at[3]] as const
                        : [q.rgba[0], q.rgba[1], q.rgba[2], q.rgba[3]] as const,
                    null, true);
            }
        }
        this.endLayer(ctx, x0, y0);
    }

    /** DrawSegs3D (op 29): line-list segments, flat color, 1 px —
     * the WGSL line-list ignores the width field. */
    private drawSegs3D(ctx: CanvasRenderingContext2D,
                       p: DataView<ArrayBuffer>) {
        const q = this.p3dView(p);
        if (!q.count) return;
        const pv = this.vec3Buf(q.posBuf);
        if (!pv) return;
        this.clipCtx(ctx, this.clipView(q.clip, q.view));
        ctx.strokeStyle = css(q.rgba);
        ctx.lineWidth = 1;
        ctx.beginPath();
        const nSeg = Math.min(q.count / 2 | 0,
                              Math.floor(pv.length / 6));
        for (let s = 0; s < nSeg; s++) {
            // Clip the segment against w > WNEAR in clip space.
            const c0 = clip3(q.vp, pv[s * 6], pv[s * 6 + 1], pv[s * 6 + 2]);
            const c1 = clip3(q.vp, pv[s * 6 + 3], pv[s * 6 + 4],
                             pv[s * 6 + 5]);
            const in0 = c0[3] > WNEAR, in1 = c1[3] > WNEAR;
            if (!in0 && !in1) continue;
            let a = c0, b = c1;
            if (!in0 || !in1) {
                const t = (WNEAR - c0[3]) / (c1[3] - c0[3]);
                const m = c0.map((v, i) => v + (c1[i] - v) * t);
                if (in0) b = m; else a = m;
            }
            const pa = clipToPx(a, q.view), pb = clipToPx(b, q.view);
            if (!pa || !pb) continue;
            ctx.moveTo(pa[0], pa[1]); ctx.lineTo(pb[0], pb[1]);
        }
        ctx.stroke(); ctx.restore();
    }

    /** matplotlib marker → canvas path (markers.wgsl port).
     * k = sz/4 px per SDF unit: 'o' radius = k, '.' = 0.3k,
     * 's' half-extent = 0.75k, n-gon circumradius = 0.9k.
     * Codes the WGSL doesn't special-case (22/23/40/41/…) fall
     * through to the 'o' circle there too. */
    private marker3D(ctx: CanvasRenderingContext2D, x: number, y: number,
                     sz: number, code: number, nside: number,
                     rot: number, col: ArrayLike<number>) {
        const k = Math.max(sz, 0.5) / 4;
        const c = code | 0;
        ctx.fillStyle = css(col);
        if (c === 0) {                           // '.'
            ctx.beginPath(); ctx.arc(x, y, 0.3 * k, 0, 6.2832);
            ctx.fill(); return;
        }
        if (c === 2) {                           // 's'
            const h = 0.75 * k;
            ctx.fillRect(x - h, y - h, 2 * h, 2 * h); return;
        }
        if (c === 15 || c === 16) {              // 'P' / 'X'
            // Filled plus / cross approximating the WGSL SDF arms —
            // canvas paths can't evaluate the SDF per-pixel cheaply,
            // but the glyph shapes stay recognizable.
            const L = 0.9 * k, t = 0.3 * k;
            ctx.beginPath();
            if (c === 15) {
                const q: [number, number][] = [[L, t], [t, L],
                    [-t, L], [-L, t], [-L, -t], [-t, -L],
                    [t, -L], [L, -t]];
                ctx.moveTo(x + q[0][0], y + q[0][1]);
                for (let i = 1; i < q.length; i++)
                    ctx.lineTo(x + q[i][0], y + q[i][1]);
            } else {
                const a = Math.SQRT1_2;
                const q: [number, number][] = [
                    [L * a + t * a, L * a - t * a],
                    [t * a + L * a, -t * a + L * a],
                    [L * a - t * a, -L * a - t * a],
                    [-t * a + L * a, -t * a - L * a],
                    [-L * a - t * a, -L * a + t * a],
                    [-t * a - L * a, t * a - L * a],
                    [-L * a + t * a, L * a + t * a],
                    [t * a - L * a, t * a + L * a]];
                ctx.moveTo(x + q[0][0], y + q[0][1]);
                for (let i = 1; i < q.length; i++)
                    ctx.lineTo(x + q[i][0], y + q[i][1]);
            }
            ctx.closePath(); ctx.fill(); return;
        }
        if (c === 3 || (c >= 5 && c <= 8) || (c >= 18 && c <= 21)) {
            // Regular n-gon — vertex angles from markers.wgsl's
            // atan2(r.x, r.y) + rot + π mapping: vertices at
            // a ≡ 0 (mod 2π/n) → screen angle -π/2 + rot + i·2π/n.
            const n = Math.max(nside | 0, 3), R = 0.9 * k;
            ctx.beginPath();
            for (let i = 0; i < n; i++) {
                const a = -Math.PI / 2 + rot + i * 2 * Math.PI / n;
                const px = x + Math.cos(a) * R, py = y + Math.sin(a) * R;
                if (i === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
            }
            ctx.closePath(); ctx.fill(); return;
        }
        // 'o' circle + everything else (WGSL default arm).
        ctx.beginPath(); ctx.arc(x, y, k, 0, 6.2832); ctx.fill();
    }

    /** DrawPoints3D (op 31): billboard markers, optional per-point
     * colors/sizes. */
    private drawPoints3D(ctx: CanvasRenderingContext2D,
                         p: DataView<ArrayBuffer>) {
        const q = this.p3dView(p);
        if (!q.count) return;
        const pv = this.vec3Buf(q.posBuf);
        if (!pv) return;
        const colF = (q.flags & 1) && q.colBuf
            ? (() => { const b = this.buffers.get(q.colBuf);
                       return b ? new Float32Array(b.buffer, b.byteOffset,
                           Math.floor(b.byteLength / 4)) : undefined; })()
            : undefined;
        const sizF = (q.flags & 2) && q.auxBuf
            ? (() => { const b = this.buffers.get(q.auxBuf);
                       return b ? new Float32Array(b.buffer, b.byteOffset,
                           Math.floor(b.byteLength / 4)) : undefined; })()
            : undefined;
        const [code, , nside, rot] = q.marker;
        this.clipCtx(ctx, this.clipView(q.clip, q.view));
        const n = Math.min(q.count, Math.floor(pv.length / 3));
        for (let i = 0; i < n; i++) {
            const c = clip3(q.vp, pv[i * 3], pv[i * 3 + 1], pv[i * 3 + 2]);
            const px = clipToPx(c, q.view);
            if (!px) continue;
            const sz = sizF ? Math.max(sizF[i], 0.5) : 6;
            const col = colF ? [colF[i * 4], colF[i * 4 + 1],
                                colF[i * 4 + 2], colF[i * 4 + 3]] : q.rgba;
            this.marker3D(ctx, px[0], px[1], sz, code, nside, rot, col);
        }
        ctx.restore();
    }

    /** DrawBoxes3D (op 32): instanced axis-aligned boxes, real clip
     * depth + face shading — same tables as Draw3D.wgsl MODE_BOXES. */
    private drawBoxes3D(ctx: CanvasRenderingContext2D,
                        p: DataView<ArrayBuffer>) {
        const q = this.p3dView(p);
        if (!q.count) return;
        const eff = this.clipView(q.clip, q.view);
        const bounds = eff ? this.pxBounds(eff) : null;
        const inst = this.vec3Buf(q.posBuf);   // 12 f32 per 48 B record
        if (!bounds || !inst) return;
        const [x0, y0, x1, y1] = bounds;
        const img = this.beginLayer(x1 - x0, y1 - y0);
        const depth = this.ensureDepth();
        const FACE_CORNERS = [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4],
                              [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]];
        const TRI_CORNER = [0, 1, 2, 0, 2, 3];
        const FACE_SHADE = [0.7, 0.85, 0.6, 0.8, 0.5, 1.0];
        const n = Math.min(q.count, Math.floor(inst.length / 12));
        for (let b = 0; b < n; b++) {
            const f = b * 12;
            const o = [inst[f], inst[f + 1], inst[f + 2]];
            const s = [inst[f + 4], inst[f + 5], inst[f + 6]];
            const col = [inst[f + 8], inst[f + 9], inst[f + 10],
                         inst[f + 11]];
            for (let face = 0; face < 6; face++) {
                const shade = FACE_SHADE[face];
                const fc: [number, number, number, number] = [
                    col[0] * shade, col[1] * shade, col[2] * shade,
                    col[3]];
                for (let tri = 0; tri < 2; tri++) {
                    const verts: CVert[] = [];
                    for (let k = 0; k < 3; k++) {
                        const ci = FACE_CORNERS[face][
                            TRI_CORNER[tri * 3 + k]];
                        const wx = o[0] + (ci & 1) * s[0];
                        const wy = o[1] + ((ci >> 1) & 1) * s[1];
                        const wz = o[2] + ((ci >> 2) & 1) * s[2];
                        verts.push(this.worldVert(q.vp, wx, wy, wz, []));
                    }
                    for (const { rv } of this.clipFan(verts, q.view))
                        this.shadeTri3D(img, x0, y0, this.cw, rv,
                            () => fc, depth, false);
                }
            }
        }
        this.endLayer(ctx, x0, y0);
    }

    /** DrawGrid3D (op 28): grid lines on the floor/back/side planes.
     * The WGSL ray-marches per pixel; lines are planar so stroking
     * their projected segments is equivalent. invVP is inverted to
     * recover the forward vp for endpoint projection. */
    private drawGrid3D(ctx: CanvasRenderingContext2D,
                       p: DataView<ArrayBuffer>) {
        const clip = { x: p.getFloat32(0, true), y: p.getFloat32(4, true),
                       w: p.getFloat32(8, true), h: p.getFloat32(12, true) };
        const pc = (i: number) => p.getFloat32(16 + i * 4, true);
        const xMin = pc(4), xSpan = pc(6);
        const yMin = pc(8), ySpan = pc(10);
        const zMin = pc(12), zSpan = pc(14);
        const col = [pc(16), pc(17), pc(18), pc(19)];
        const floorXZ = pc(20) > 0.5, backXY = pc(21) > 0.5,
              sideYZ = pc(22) > 0.5;
        let step = pc(23);
        if (step <= 0) {
            const span = Math.max(xSpan, Math.max(ySpan, zSpan));
            step = Math.pow(10, Math.floor(
                Math.log10(Math.max(span, 1e-30))));
            if (!(step > 0)) step = 1;
        }
        // Invert the row-major invVP (pc[24..39]) → row-major vp.
        const inv = new Float64Array(16);
        for (let i = 0; i < 16; i++) inv[i] = pc(24 + i);
        const vp = mat4Inverse16(inv);
        if (!vp) return;
        const xMax = xMin + xSpan, yMax = yMin + ySpan,
              zMax = zMin + zSpan;

        // k·step line positions inside [lo, hi].
        const ks = (lo: number, hi: number) => {
            const out: number[] = [];
            for (let k = Math.ceil(lo / step); k * step <= hi + 1e-9;
                 k++) out.push(k * step);
            return out;
        };
        const kx = ks(xMin, xMax), ky = ks(yMin, yMax),
              kz = ks(zMin, zMax);
        // Same three planes as DrawGrid3D.wgsl: floor y=yMin,
        // back z=zMin, side x=xMin; gridLine(p.x/p.y/p.z) → line
        // families at coord = k·step spanning the in-plane range.
        const segs: number[][] = [];
        if (floorXZ) {
            for (const v of kx) segs.push([v, yMin, zMin, v, yMin, zMax]);
            for (const v of kz) segs.push([xMin, yMin, v, xMax, yMin, v]);
        }
        if (backXY) {
            for (const v of kx) segs.push([v, yMin, zMin, v, yMax, zMin]);
            for (const v of ky) segs.push([xMin, v, zMin, xMax, v, zMin]);
        }
        if (sideYZ) {
            for (const v of ky) segs.push([xMin, v, zMin, xMin, v, zMax]);
            for (const v of kz) segs.push([xMin, yMin, v, xMin, yMax, v]);
        }
        if (!segs.length) return;

        this.clip(ctx, p);
        ctx.strokeStyle = css(col);
        ctx.lineWidth = 1;
        ctx.beginPath();
        for (const s of segs) {
            const c0 = clip3RowMajor(vp, s[0], s[1], s[2]);
            const c1 = clip3RowMajor(vp, s[3], s[4], s[5]);
            const in0 = c0[3] > WNEAR, in1 = c1[3] > WNEAR;
            if (!in0 && !in1) continue;
            let a = c0, b = c1;
            if (!in0 || !in1) {
                const t = (WNEAR - c0[3]) / (c1[3] - c0[3]);
                const m = c0.map((v, i) => v + (c1[i] - v) * t);
                if (in0) b = m; else a = m;
            }
            const pa = clipToPx(a, clip), pb = clipToPx(b, clip);
            if (!pa || !pb) continue;
            ctx.moveTo(pa[0], pa[1]); ctx.lineTo(pb[0], pb[1]);
        }
        ctx.stroke();
        ctx.restore();
    }

    private dispatchDraw(r: OpReader, ctx: CanvasRenderingContext2D,
                         op: number, p: DataView<ArrayBuffer>) {
        switch (op) {
        case Op.DrawTrisPx: {
            this.clip(ctx, p);
            const b = r.bulk(p, 16);
            this.tris(ctx,
                new Float32Array(b.buffer, b.byteOffset, b.length / 4), 2,
                () => [p.getFloat32(40, true), p.getFloat32(44, true),
                       p.getFloat32(48, true), p.getFloat32(52, true)]);
            ctx.restore(); break;
        }
        case Op.DrawTrisPxVC: {
            this.clip(ctx, p);
            const v = r.bulk(p, 16), c = r.bulk(p, 40);
            const vf = new Float32Array(v.buffer, v.byteOffset,
                                        v.length / 4);
            const cf = new Float32Array(c.buffer, c.byteOffset,
                                        c.length / 4);
            this.tris(ctx, vf, 2, i => cf.slice(i * 2, i * 2 + 4));
            ctx.restore(); break;
        }
        case Op.DrawLineStripPx:
        case Op.DrawSegmentsPx: {
            this.clip(ctx, p);
            const b = r.bulk(p, 16);
            const vf = new Float32Array(b.buffer, b.byteOffset,
                                        b.length / 4);
            ctx.strokeStyle = css([p.getFloat32(40, true),
                p.getFloat32(44, true), p.getFloat32(48, true),
                p.getFloat32(52, true)]);
            ctx.lineWidth = Math.max(p.getFloat32(56, true), 0.5);
            ctx.beginPath();
            if (op === Op.DrawLineStripPx) {
                ctx.moveTo(vf[0], vf[1]);
                for (let i = 2; i < vf.length; i += 2)
                    ctx.lineTo(vf[i], vf[i + 1]);
            } else
                for (let i = 0; i + 3 < vf.length; i += 4) {
                    ctx.moveTo(vf[i], vf[i + 1]);
                    ctx.lineTo(vf[i + 2], vf[i + 3]);
                }
            ctx.stroke(); ctx.restore(); break;
        }
        case Op.DrawTextQuads: {
            this.clip(ctx, p);
            const b = r.bulk(p, 20);
            const texH = this.textures.get(p.getUint32(16, true));
            const msdf = texH?.fmt === 3 ? texH.data : undefined;
            const at = this.atlas();
            if (!at && !msdf) { ctx.restore(); break; }
            const aw = texH?.w ?? at!.width, ah = texH?.h ?? at!.height;
            const q = new Float32Array(b.buffer, b.byteOffset,
                                       b.length / 4);
            const tmp = document.createElement('canvas');
            const tc = tmp.getContext('2d')!;
            // Quads arrive as triangle soup: 6 vertex records (8 f32
            // each) per glyph. Every group of 6 reconstructs one quad.
            for (let i = 0; i + 47 < q.length; i += 48) {
                const vts = q.slice(i, i + 48);
                let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9,
                    u0 = 1e9, v0 = 1e9, u1 = -1e9, v1 = -1e9;
                for (let k = 0; k < 6; k++) {
                    const V = k * 8;
                    x0 = Math.min(x0, vts[V]); x1 = Math.max(x1, vts[V]);
                    y0 = Math.min(y0, vts[V + 1]);
                    y1 = Math.max(y1, vts[V + 1]);
                    u0 = Math.min(u0, vts[V + 2]);
                    u1 = Math.max(u1, vts[V + 2]);
                    v0 = Math.min(v0, vts[V + 3]);
                    v1 = Math.max(v1, vts[V + 3]);
                }
                const w = Math.max(x1 - x0, 0.5),
                      h = Math.max(y1 - y0, 0.5);
                tmp.width = Math.ceil(w); tmp.height = Math.ceil(h);
                if (msdf) {
                    this.msdfGlyph(tc, tmp.width, tmp.height, msdf,
                                   aw, ah, u0 * aw, v0 * ah,
                                   u1 * aw, v1 * ah,
                                   [q[i + 4], q[i + 5], q[i + 6]],
                                   q[i + 7]);
                } else {
                    tc.globalCompositeOperation = 'copy';
                    tc.drawImage(at!, u0 * aw, v0 * ah,
                        Math.max((u1 - u0) * aw, 1),
                        Math.max((v1 - v0) * ah, 1), 0, 0, w, h);
                    tc.globalCompositeOperation = 'source-in';
                    tc.fillStyle = css([q[i + 4], q[i + 5], q[i + 6], 1]);
                    tc.globalAlpha = q[i + 7];
                    tc.fillRect(0, 0, w, h);
                    tc.globalAlpha = 1;
                }
                ctx.drawImage(tmp, x0, y0);
            }
            ctx.restore(); break;
        }
        case Op.DrawInstanced: {
            this.clip(ctx, p);
            const tpl = new Float32Array(r.bulk(p, 16).buffer,
                r.bulk(p, 16).byteOffset, r.bulk(p, 16).length / 4);
            const inst = new Float32Array(r.bulk(p, 40).buffer,
                r.bulk(p, 40).byteOffset, r.bulk(p, 40).length / 4);
            for (let i = 0; i + 7 < inst.length; i += 8) {
                const [ox, oy, sx, sy] = [inst[i], inst[i + 1],
                                          inst[i + 2], inst[i + 3]];
                ctx.fillStyle = css(inst.slice(i + 4, i + 8));
                ctx.beginPath();
                for (let k = 0; k + 1 < tpl.length; k += 2) {
                    const X = ox + tpl[k] * sx, Y = oy + tpl[k + 1] * sy;
                    if (k === 0) ctx.moveTo(X, Y); else ctx.lineTo(X, Y);
                }
                ctx.closePath(); ctx.fill();
            }
            ctx.restore(); break;
        }
        case Op.DrawLines:
        case Op.DrawLineSegs: {
            this.clip(ctx, p);
            const xf = new XformView(p, 32);
            const buf = this.buffers.get(p.getUint32(160, true));
            const n = p.getUint32(164, true);
            if (!buf) { ctx.restore(); break; }
            const vf = new Float32Array(buf.buffer, buf.byteOffset, n * 2);
            ctx.strokeStyle = css([p.getFloat32(168, true),
                p.getFloat32(172, true), p.getFloat32(176, true),
                p.getFloat32(180, true)]);
            ctx.lineWidth = Math.max(p.getFloat32(184, true), 0.5);
            ctx.beginPath();
            if (op === Op.DrawLines) {
                const [x0, y0] = xf.toPx(vf[0], vf[1]);
                ctx.moveTo(x0, y0);
                for (let i = 1; i < n; i++) {
                    const [x, y] = xf.toPx(vf[i * 2], vf[i * 2 + 1]);
                    ctx.lineTo(x, y);
                }
            } else
                for (let i = 0; i + 3 < n * 2; i += 4) {
                    const [x0, y0] = xf.toPx(vf[i], vf[i + 1]);
                    const [x1, y1] = xf.toPx(vf[i + 2], vf[i + 3]);
                    ctx.moveTo(x0, y0); ctx.lineTo(x1, y1);
                }
            ctx.stroke(); ctx.restore(); break;
        }
        case Op.DrawPoints: {
            this.clip(ctx, p);
            const xf = new XformView(p, 32);
            const pos = this.buffers.get(p.getUint32(160, true));
            const col = this.buffers.get(p.getUint32(164, true));
            const siz = this.buffers.get(p.getUint32(168, true));
            const n = p.getUint32(172, true);
            const flags = p.getUint32(176, true);
            if (!pos) { ctx.restore(); break; }
            const pv = new Float32Array(pos.buffer, pos.byteOffset, n * 2);
            const cv = col && (flags & 1)
                ? new Float32Array(col.buffer, col.byteOffset, n * 4)
                : undefined;
            const sv = siz && (flags & 2)
                ? new Float32Array(siz.buffer, siz.byteOffset, n)
                : undefined;
            for (let i = 0; i < n; i++) {
                const [x, y] = xf.toPx(pv[i * 2], pv[i * 2 + 1]);
                const sz = sv ? Math.max(sv[i], 0.5) : 6;
                ctx.fillStyle = css(cv ? Array.from(cv.slice(i * 4, i * 4 + 4))
                                       : xf.color);
                ctx.beginPath(); ctx.arc(x, y, sz * 0.5, 0, 6.2832);
                ctx.fill();
            }
            ctx.restore(); break;
        }
        case Op.DrawTrisData:
        case Op.DrawPie: {
            this.clip(ctx, p);
            const xf = new XformView(p, 16);
            const pos = this.buffers.get(p.getUint32(144, true));
            const col = this.buffers.get(p.getUint32(148, true));
            const n = p.getUint32(152, true);
            if (!pos) { ctx.restore(); break; }
            const pv = new Float32Array(pos.buffer, pos.byteOffset, n * 2);
            const cv = col
                ? new Float32Array(col.buffer, col.byteOffset, n * 4)
                : undefined;
            for (let i = 0; i + 2 < n; i += 3) {
                const P = [[0, 0], [0, 0], [0, 0]].map((_, k) =>
                    xf.toPx(pv[(i + k) * 2], pv[(i + k) * 2 + 1]));
                ctx.fillStyle = css(cv ? Array.from(cv.slice(i * 4, i * 4 + 4))
                    : [p.getFloat32(156, true), p.getFloat32(160, true),
                       p.getFloat32(164, true), p.getFloat32(168, true)]);
                ctx.beginPath(); ctx.moveTo(P[0][0], P[0][1]);
                ctx.lineTo(P[1][0], P[1][1]); ctx.lineTo(P[2][0], P[2][1]);
                ctx.closePath(); ctx.fill();
            }
            ctx.restore(); break;
        }
        case Op.DrawTrisGpu: {
            this.clip(ctx, p);
            const buf = this.buffers.get(p.getUint32(24, true));
            if (!buf) { ctx.restore(); break; }
            const off = Number(p.getBigUint64(28, true));
            const cnt = p.getUint32(36, true);
            const vf = new Float32Array(buf.buffer,
                buf.byteOffset + off, cnt * 6);
            this.tris(ctx, vf, 6, i =>
                Array.from(vf.slice(i + 2, i + 6)));
            ctx.restore(); break;
        }
        case Op.DrawImage: {
            const xf = new XformView(p, 16);
            const gt = this.textures.get(p.getUint32(144, true));
            const lt = this.textures.get(p.getUint32(148, true));
            if (!gt) break;
            // PDrawImage.params = [rgbaMode, originLower, nanT, vMin,
            //                      vMax, xMin, yMin, gridW] @152
            const rgba = gt.fmt === 1 || p.getFloat32(152, true) > 0.5;
            const lower = p.getFloat32(156, true) > 0.5;
            const nanT = p.getFloat32(160, true) > 0.5;
            const vMin = p.getFloat32(164, true),
                  vMax = p.getFloat32(168, true);
            const cv = document.createElement('canvas');
            cv.width = gt.w; cv.height = gt.h;
            const cc = cv.getContext('2d')!;
            const img = cc.createImageData(gt.w, gt.h);
            const lut = lt ? lt.data : undefined;   // rgba8 256×4
            const gf = rgba ? undefined : new Float32Array(gt.data.buffer,
                gt.data.byteOffset, gt.data.length / 4);
            const span = Math.max(vMax - vMin, 1e-30);
            for (let i = 0; i < gt.w * gt.h; i++) {
                if (rgba) {
                    img.data.set(gt.data.subarray(i * 4, i * 4 + 4), i * 4);
                    continue;
                }
                const v = gf![i];
                if (Number.isNaN(v)) {
                    if (!nanT) img.data.set([255, 0, 255, 255], i * 4);
                    continue;
                }
                const t = Math.min(Math.max((v - vMin) / span, 0), 1);
                const li = lut ? Math.min(t * 255, 255) | 0 : 0;
                const px = lut
                    ? [lut[li * 4], lut[li * 4 + 1], lut[li * 4 + 2],
                       lut[li * 4 + 3]]
                    : [t * 255, t * 255, t * 255, 255];
                img.data.set(px, i * 4);
            }
            cc.putImageData(img, 0, 0);
            const f = xf.f;
            this.clip(ctx, p);
            ctx.save();
            ctx.imageSmoothingEnabled = false;
            if (lower) { ctx.translate(0, f[5] + f[7] * 2); ctx.scale(1, -1); }
            ctx.drawImage(cv, f[4], f[5], f[6], f[7]);
            ctx.restore(); ctx.restore();
            break;
        }
        case Op.DrawSurface:
            this.drawSurface3D(ctx, p); break;
        case Op.DrawGrid3D:
            this.drawGrid3D(ctx, p); break;
        case Op.DrawSegs3D:
            this.drawSegs3D(ctx, p); break;
        case Op.DrawTris3D:
            this.drawTris3D(ctx, p); break;
        case Op.DrawPoints3D:
            this.drawPoints3D(ctx, p); break;
        case Op.DrawBoxes3D:
            this.drawBoxes3D(ctx, p); break;
        default: break;
        }
    }
}
