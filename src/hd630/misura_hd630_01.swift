// Misura della HD 630 con Metal (Test 50): memoria usabile, banda, calcolo, disegno di modelli 3D grandi a 3840x2160 fuori schermo.
// Uso: ./out_01/misura_hd630 [GB_pesante]   (nessun privilegio, nessuna modifica al sistema)
import Metal
import simd
import Foundation

let dev = MTLCreateSystemDefaultDevice()!
guard dev.name.contains("Intel") else { print("ERRORE: GPU predefinita non Intel: \(dev.name)"); exit(1) }
let q = dev.makeCommandQueue()!
func mb(_ x: Int) -> String { String(format: "%.0f MB", Double(x) / 1048576) }
func ora() -> Double { Double(DispatchTime.now().uptimeNanoseconds) / 1e9 }
func mediana(_ v: [Double]) -> Double { let s = v.sorted(); return s[s.count / 2] }
print("GPU: \(dev.name); memoria unificata: \(dev.hasUnifiedMemory)")
print("recommendedMaxWorkingSetSize: \(mb(Int(dev.recommendedMaxWorkingSetSize))); maxBufferLength: \(mb(dev.maxBufferLength))")

let src = """
#include <metal_stdlib>
using namespace metal;
kernel void fma_k(device float *o [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    float a = float(i) * 1e-6, b = 0.9999, c = 0.0001;
    for (int k = 0; k < 256; k++) { a = fma(a, b, c); c = fma(c, b, a); b = fma(b, a, c); a = fma(a, c, b); }
    o[i] = a + b + c;
}
struct VO { float4 p [[position]]; float3 n; };
vertex VO vs(const device float4 *v [[buffer(0)]], constant float4x4 &m [[buffer(1)]], uint id [[vertex_id]]) {
    VO o; float4 p = v[id]; o.p = m * float4(p.xyz, 1); o.n = normalize(float3(p.x, p.w, 1)); return o;
}
fragment float4 fs(VO i [[stage_in]]) { float l = max(dot(i.n, normalize(float3(0.3, 0.5, 0.8))), 0.1); return float4(l, l, l, 1); }
"""
let lib = try! dev.makeLibrary(source: src, options: nil)
var risultati: [String] = []
func riga(_ s: String) { print(s); risultati.append(s); fflush(stdout) }

// 1. memoria: blocchi da 128 MB privati, riempiti dalla GPU, fino a 4 GB o al primo fallimento
do {
    var bufs: [MTLBuffer] = []; let blocco = 128 << 20; var errore = ""
    while bufs.count * blocco < (4 << 30) {
        guard let b = dev.makeBuffer(length: blocco, options: .storageModePrivate) else { errore = "makeBuffer nil"; break }
        let cb = q.makeCommandBuffer()!; let bl = cb.makeBlitCommandEncoder()!; bl.fill(buffer: b, range: 0..<blocco, value: 1); bl.endEncoding()
        cb.commit(); cb.waitUntilCompleted()
        if cb.status != .completed { errore = "GPU: \(cb.error?.localizedDescription ?? "?")"; break }
        bufs.append(b)
    }
    riga("memoria: \(mb(bufs.count * blocco)) allocati e riempiti dalla GPU\(errore.isEmpty ? " (limite della prova 4 GB)" : "; poi \(errore)"); in uso per Metal: \(mb(dev.currentAllocatedSize))")
}
// 2. banda: copia 256 MB
do {
    let n = 256 << 20; let a = dev.makeBuffer(length: n, options: .storageModePrivate)!, b = dev.makeBuffer(length: n, options: .storageModePrivate)!
    var t: [Double] = []
    for _ in 0..<5 { let cb = q.makeCommandBuffer()!; let bl = cb.makeBlitCommandEncoder()!; bl.copy(from: a, sourceOffset: 0, to: b, destinationOffset: 0, size: n); bl.endEncoding()
        cb.commit(); cb.waitUntilCompleted(); t.append(cb.gpuEndTime - cb.gpuStartTime) }
    riga(String(format: "banda (copia 256 MB): %.1f GB/s (letti + scritti)", 2.0 * Double(n) / mediana(t) / 1e9))
}
// 3. calcolo: 4 M thread x 1024 FMA
do {
    let ps = try! dev.makeComputePipelineState(function: lib.makeFunction(name: "fma_k")!); let n = 4 << 20
    let o = dev.makeBuffer(length: n * 4, options: .storageModePrivate)!; var t: [Double] = []
    for _ in 0..<5 { let cb = q.makeCommandBuffer()!; let e = cb.makeComputeCommandEncoder()!; e.setComputePipelineState(ps); e.setBuffer(o, offset: 0, index: 0)
        e.dispatchThreads(MTLSize(width: n, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: 256, height: 1, depth: 1)); e.endEncoding()
        cb.commit(); cb.waitUntilCompleted(); t.append(cb.gpuEndTime - cb.gpuStartTime) }
    riga(String(format: "calcolo: %.0f GFLOP/s (FMA float32)", Double(n) * 1024 * 2 / mediana(t) / 1e9))
}
// 4. disegno: modelli a griglia (triangoli non indicizzati) a 3840x2160 con profondita', 3 dimensioni + modello "pesante"
let rpd = MTLRenderPipelineDescriptor(); rpd.vertexFunction = lib.makeFunction(name: "vs"); rpd.fragmentFunction = lib.makeFunction(name: "fs")
rpd.colorAttachments[0].pixelFormat = .bgra8Unorm; rpd.depthAttachmentPixelFormat = .depth32Float
let rps = try! dev.makeRenderPipelineState(descriptor: rpd)
let dsd = MTLDepthStencilDescriptor(); dsd.depthCompareFunction = .less; dsd.isDepthWriteEnabled = true; let dss = dev.makeDepthStencilState(descriptor: dsd)!
func tex(_ f: MTLPixelFormat) -> MTLTexture { let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: f, width: 3840, height: 2160, mipmapped: false)
    d.usage = .renderTarget; d.storageMode = .private; return dev.makeTexture(descriptor: d)! }
let col = tex(.bgra8Unorm), dep = tex(.depth32Float)
func modello(_ tri: Int, _ seme: Float) -> MTLBuffer? {
    guard let b = dev.makeBuffer(length: tri * 3 * 16, options: .storageModeShared) else { return nil }
    let p = b.contents().bindMemory(to: Float.self, capacity: tri * 12); let lato = Int(Double(tri / 2).squareRoot()); var k = 0
    for i in 0..<tri / 2 { let x = Float(i % lato) / Float(lato) * 2 - 1, y = Float(i / lato) / Float(lato) * 2 - 1, d = 2 / Float(lato)
        let z = { (u: Float, v: Float) -> Float in 0.2 * sin(u * 9 + seme) * cos(v * 7) }
        for (u, v) in [(x, y), (x + d, y), (x, y + d), (x + d, y), (x + d, y + d), (x, y + d)] { p[k] = u; p[k + 1] = v; p[k + 2] = z(u, v); p[k + 3] = z(u, v) * 4; k += 4 } }
    return b
}
func disegna(_ mods: [(MTLBuffer, Int)], fotogrammi: Int) -> (Double, String) {
    var t: [Double] = []; var err = ""
    for f in 0..<fotogrammi {
        let a = Float(f) * 0.05; var m = simd_float4x4(rows: [SIMD4(cos(a), 0, sin(a), 0), SIMD4(0.3 * sin(a), cos(a) * 0.9, -0.3, 0), SIMD4(-sin(a) * 0.3, 0.2, cos(a) * 0.4, 0.5), SIMD4(0, 0, 0, 1)])
        let rp = MTLRenderPassDescriptor(); rp.colorAttachments[0].texture = col; rp.colorAttachments[0].loadAction = .clear; rp.colorAttachments[0].storeAction = .store
        rp.depthAttachment.texture = dep; rp.depthAttachment.loadAction = .clear; rp.depthAttachment.clearDepth = 1; rp.depthAttachment.storeAction = .dontCare
        let cb = q.makeCommandBuffer()!; let e = cb.makeRenderCommandEncoder(descriptor: rp)!; e.setRenderPipelineState(rps); e.setDepthStencilState(dss)
        e.setVertexBytes(&m, length: 64, index: 1)
        for (b, tri) in mods { e.setVertexBuffer(b, offset: 0, index: 0); e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: tri * 3) }
        e.endEncoding(); cb.commit(); cb.waitUntilCompleted()
        if cb.status != .completed { err = cb.error?.localizedDescription ?? "?"; break }
        if f > 0 { t.append(cb.gpuEndTime - cb.gpuStartTime) }
    }
    return (t.isEmpty ? -1 : mediana(t), err)
}
for tri in [1 << 20, 4 << 20, 16 << 20] {
    guard let b = modello(tri, 1) else { riga("disegno \(tri) triangoli: memoria non disponibile"); continue }
    let (s, e) = disegna([(b, tri)], fotogrammi: 11)
    riga(String(format: "disegno 4K, %d M triangoli (%@): %.1f ms per fotogramma, %.0f M triangoli/s%@", tri >> 20, mb(b.length), s * 1e3, Double(tri) / s / 1e6, e.isEmpty ? "" : " ERRORE \(e)"))
}
// 5. pesante: modelli da 512 MB fino al totale richiesto (predefinito 2,5 GB), tutti disegnati in ogni fotogramma
do {
    let gb = Double(CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "2.5") ?? 2.5
    var mods: [(MTLBuffer, Int)] = []; let tri = (512 << 20) / 48
    while Double(mods.count) * 0.5 < gb { guard let b = modello(tri, Float(mods.count)) else { break }; mods.append((b, tri)) }
    let t0 = ora(); let (s, e) = disegna(mods, fotogrammi: 6)
    riga(String(format: "pesante: %d modelli, %@ di vertici, %d M triangoli per fotogramma: %.0f ms per fotogramma (%.1f s in tutto)%@", mods.count, mb(mods.count * 512 << 20),
         mods.count * tri >> 20, s * 1e3, ora() - t0, e.isEmpty ? "" : " ERRORE \(e)"))
}
riga("FINE")
