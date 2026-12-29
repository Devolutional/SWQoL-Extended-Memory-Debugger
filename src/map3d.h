// The 3D view of the Map tab: every voxel of the vehicle as a cube, drawn with Direct3D into a
// texture that ImGui shows. blockart.h puts the real shapes of the blocks in their place.
#pragma once
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cmath>
#include <cstddef>
#include <unordered_map>
#include "model.h"

inline float gViewBack[4] = {14 / 255.f, 17 / 255.f, 22 / 255.f, 1};   // behind the picture, follows the theme
struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Looks at `target` from `dist` away. Left-handed like the game: x right, y up, z forward.
struct Orbit {
    V3 target;
    float yaw = 0.6f, pitch = 0.45f, dist = 40, fov = 0.8f;
    V3 ahead() const { return {-sinf(yaw) * cosf(pitch), -sinf(pitch), -cosf(yaw) * cosf(pitch)}; }
    V3 right() const { return {-cosf(yaw), 0, sinf(yaw)}; }
    V3 up() const { return {-sinf(yaw) * sinf(pitch), cosf(pitch), -cosf(yaw) * sinf(pitch)}; }
    V3 eye() const { return target - ahead() * dist; }
    float focal() const { return 1 / tanf(fov / 2); }
    float nearZ() const { return std::max(0.05f, dist * 0.01f); }
    V3 view(V3 p) const { V3 d = p - eye(); return {Dot(d, right()), Dot(d, up()), Dot(d, ahead())}; }
    // A point of the picture, -1..1 on both axes, as a direction.
    V3 ray(float x, float y, float aspect) const { return right() * (x * aspect / focal()) + up() * (y / focal()) + ahead(); }
};

class Map3D {
public:
    struct Vertex { float p[3]; u32 color; float n[3]; float uv[2]; int comp; };
    V3i lo, hi;                         // bounds of what is shown
    bool empty = true, reset = true;    // reset: the cubes are in the picture, shapes() clears it
    std::string error;

    // Rebuilds the cubes when the vehicle, the body (-1: all) or the cut changed.
    // `cutAxis` -1 is off, otherwise everything above `cut` on that axis is left out.
    // `shaped`: shapes() follows, the last picture of the same vehicle stays until then.
    template <class Cells, class Color>
    bool update(ID3D11Device* dev, const Vehicle& v, int body, int cutAxis, int cut, int paint, bool shaped, Cells cells, Color color) {
        if (&v == veh && v.comps.data() == comps && body == bodyIs && cutAxis == cutAxisIs && cut == cutIs && paint == paintIs) return false;
        const bool other = v.addr != vehAddr; vehAddr = v.addr;
        veh = &v; comps = v.comps.data(); bodyIs = body; cutAxisIs = cutAxis; cutIs = cut; paintIs = paint;
        grid.clear();
        all.clear();
        lo = {INT_MAX, INT_MAX, INT_MAX}; hi = {INT_MIN, INT_MIN, INT_MIN};
        for (int i = 0; i < (int)v.comps.size(); ++i) {
            auto& c = v.comps[i];
            if (body >= 0 && c.body != body) continue;
            for (auto& q : cells(c)) {
                V3i p = c.world(q);
                if (abs(p.x) > LIMIT || abs(p.y) > LIMIT || abs(p.z) > LIMIT) continue;
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                if (cutAxis >= 0 && (&p.x)[cutAxis] > cut) continue;
                grid[key(p)] = i;
                all.push_back({p, i});
            }
        }
        empty = all.empty();
        std::vector<Vertex> vb;
        std::vector<u32> ib;
        for (auto& e : all) cube(e.p, e.comp, color(v.comps[e.comp]), false, vb, ib);
        if (!shaped || other || !world.count) { world.upload(dev, vb, ib); reset = true; }
        selected = -2;
        return true;
    }

    int blockAt(V3i p) const { auto f = grid.find(key(p)); return f == grid.end() ? -1 : f->second; }
    void forget() { veh = nullptr; vehAddr = 0; }

    // Shows these shapes instead of the cubes, except for the blocks that have none. Call it after update().
    template <class Color>
    void shapes(ID3D11Device* dev, const Vehicle& v, std::vector<Vertex>& vb, std::vector<u32>& ib, const std::vector<u32>& glass, Color color) {
        std::vector<u8> has(v.comps.size());
        for (auto& x : vb) if (x.comp >= 0 && x.comp < (int)has.size()) has[x.comp] = 1;
        for (auto& e : all) if (!has[e.comp]) cube(e.p, e.comp, color(v.comps[e.comp]), false, vb, ib, &has);
        const UINT solid = (UINT)ib.size(); ib.insert(ib.end(), glass.begin(), glass.end());
        world.upload(dev, vb, ib); reset = false;
        if (world.count) world.solid = solid;
    }

    // The block under a point of the picture, -1 if there is none.
    // `before`: the free cell the look went through right before it.
    int pick(const Orbit& cam, float x, float y, float aspect, V3i* at = nullptr, V3i* before = nullptr) const {
        if (empty) return -1;
        // Cells reach half a voxel around their position.
        V3 o = cam.eye() + V3{0.5f, 0.5f, 0.5f}, d = cam.ray(x, y, aspect);
        float t0 = 0, t1 = 1e9f;
        for (int i = 0; i < 3; ++i) {
            float a = (float)(&lo.x)[i], b = (float)(&hi.x)[i] + 1, oi = (&o.x)[i], di = (&d.x)[i];
            if (fabsf(di) < 1e-9f) { if (oi < a || oi > b) return -1; continue; }
            float u = (a - oi) / di, w = (b - oi) / di;
            t0 = std::max(t0, std::min(u, w)); t1 = std::min(t1, std::max(u, w));
        }
        if (t0 > t1) return -1;
        V3 p = o + d * (t0 + 1e-4f);
        int c[3], step[3]; float next[3], delta[3];
        for (int i = 0; i < 3; ++i) {
            float di = (&d.x)[i], pi = (&p.x)[i];
            c[i] = std::min((&hi.x)[i], std::max((&lo.x)[i], (int)floorf(pi)));
            step[i] = di > 0 ? 1 : -1;
            delta[i] = fabsf(di) < 1e-9f ? 1e30f : fabsf(1 / di);
            next[i] = fabsf(di) < 1e-9f ? 1e30f : ((di > 0 ? c[i] + 1 - pi : pi - c[i]) * delta[i]);
        }
        int last[3] = {c[0], c[1], c[2]};
        { int a = 0; float m = -1e30f; for (int i = 0; i < 3; ++i) { const float di = (&d.x)[i]; if (fabsf(di) < 1e-9f) continue; const float t = ((di > 0 ? (float)(&lo.x)[i] : (float)(&hi.x)[i] + 1) - (&o.x)[i]) / di; if (t > m) { m = t; a = i; } } last[a] -= step[a]; }
        for (;;) {
            auto f = grid.find(key({c[0], c[1], c[2]}));
            if (f != grid.end()) { if (at) *at = {c[0], c[1], c[2]}; if (before) *before = {last[0], last[1], last[2]}; return f->second; }
            for (int i = 0; i < 3; ++i) last[i] = c[i];
            int i = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
            c[i] += step[i]; next[i] += delta[i];
            if (c[i] < (&lo.x)[i] || c[i] > (&hi.x)[i]) return -1;
        }
    }

    // Draws into the texture and returns it, null on failure (see `error`).
    ID3D11ShaderResourceView* draw(ID3D11Device* dev, ID3D11DeviceContext* ctx, int w, int h, const Orbit& cam, int sel) {
        if (!ready(dev) || !target(dev, w, h)) return nullptr;
        if (sel != selected) {
            selected = sel;
            std::vector<Vertex> vb; std::vector<u32> ib;
            for (auto& e : all) if (e.comp == sel) cube(e.p, e.comp, 0xFFFFFFFF, true, vb, ib);
            picked.upload(dev, vb, ib);
        }
        Constants k;
        V3 r = cam.right(), u = cam.up(), a = cam.ahead(), eye = cam.eye();
        float f = cam.focal(), n = cam.nearZ(), z = cam.dist + Length(hi, lo) * 2 + 10, q = z / (z - n);
        auto row = [](float* o, V3 d, float w) { o[0] = d.x; o[1] = d.y; o[2] = d.z; o[3] = w; };
        row(k.m[0], r * (f * h / w), -Dot(r, eye) * f * h / w);
        row(k.m[1], u * f, -Dot(u, eye) * f);
        row(k.m[2], a * q, (-Dot(a, eye) - n) * q);
        row(k.m[3], a, -Dot(a, eye));
        // Light from above, a little to the side of the camera, so that every face differs.
        V3 l = u * 0.6f - a + r * 0.35f + V3{0, 0.8f, 0};
        row(k.light, l * (1 / sqrtf(Dot(l, l))), 0);
        k.id[0] = sel; k.id[1] = k.id[2] = k.id[3] = 0;

        D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1};
        const float* bg = gViewBack;
        ctx->ClearRenderTargetView(rtv, bg);
        ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1, 0);
        ctx->OMSetRenderTargets(1, &rtv, dsv);
        ctx->RSSetViewports(1, &vp);
        ctx->RSSetState(raster);
        ctx->IASetInputLayout(layout);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->GSSetShader(nullptr, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &cb);
        ctx->PSSetConstantBuffers(0, 1, &cb);
        ctx->UpdateSubresource(cb, 0, nullptr, &k, 0, 0);
        ctx->OMSetBlendState(nullptr, nullptr, ~0u);
        ctx->OMSetDepthStencilState(depthOn, 0);
        world.draw(ctx);
        ctx->OMSetBlendState(blend, nullptr, ~0u);
        ctx->OMSetDepthStencilState(depthLook, 0);
        world.draw(ctx, true);
        if (sel >= 0 && picked.count) {
            // Once more through everything in front of it.
            k.id[1] = 1;
            ctx->UpdateSubresource(cb, 0, nullptr, &k, 0, 0);
            ctx->OMSetBlendState(blend, nullptr, ~0u);
            ctx->OMSetDepthStencilState(depthOff, 0);
            picked.draw(ctx);
        }
        ID3D11RenderTargetView* none = nullptr;
        ctx->OMSetRenderTargets(1, &none, nullptr);
        if (samples > 1) ctx->ResolveSubresource(flat, 0, color, 0, DXGI_FORMAT_R8G8B8A8_UNORM); else ctx->CopyResource(flat, color);
        return srv;
    }

    void release() {
        world.release(); picked.release(); dropTarget();
        Drop(vs); Drop(ps); Drop(layout); Drop(cb); Drop(raster); Drop(blend); Drop(depthOn); Drop(depthOff); Drop(depthLook);
    }

private:
    static const int LIMIT = 100000;
    struct Constants { float m[4][4]; float light[4]; int id[4]; };
    struct Cell { V3i p; int comp; };
    struct Mesh {
        ID3D11Buffer *vb = nullptr, *ib = nullptr; UINT count = 0, solid = 0;   // glass comes after the solid part
        void release() { Drop(vb); Drop(ib); count = solid = 0; }
        void upload(ID3D11Device* dev, const std::vector<Vertex>& v, const std::vector<u32>& i) {
            release();
            if (i.empty()) return;
            D3D11_BUFFER_DESC d{}; D3D11_SUBRESOURCE_DATA s{};
            d.Usage = D3D11_USAGE_IMMUTABLE;
            d.ByteWidth = UINT(v.size() * sizeof v[0]); d.BindFlags = D3D11_BIND_VERTEX_BUFFER; s.pSysMem = v.data();
            if (FAILED(dev->CreateBuffer(&d, &s, &vb))) return;
            d.ByteWidth = UINT(i.size() * 4); d.BindFlags = D3D11_BIND_INDEX_BUFFER; s.pSysMem = i.data();
            if (FAILED(dev->CreateBuffer(&d, &s, &ib))) { release(); return; }
            count = solid = (UINT)i.size();
        }
        void draw(ID3D11DeviceContext* ctx, bool glass = false) const {
            const UINT from = glass ? solid : 0, n = glass ? count - solid : solid;
            if (!n) return;
            UINT stride = sizeof(Vertex), offset = 0;
            ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
            ctx->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
            ctx->DrawIndexed(n, from, 0);
        }
    };
    const Vehicle* veh = nullptr;
    const Comp* comps = nullptr;
    u64 vehAddr = 0;
    int bodyIs = -2, cutAxisIs = -2, cutIs = 0, paintIs = -1, selected = -2;
    std::unordered_map<u64, int> grid;
    std::vector<Cell> all;
    Mesh world, picked;
    ID3D11VertexShader* vs = nullptr; ID3D11PixelShader* ps = nullptr; ID3D11InputLayout* layout = nullptr; ID3D11Buffer* cb = nullptr;
    ID3D11RasterizerState* raster = nullptr; ID3D11BlendState* blend = nullptr; ID3D11DepthStencilState *depthOn = nullptr, *depthOff = nullptr, *depthLook = nullptr;
    ID3D11Texture2D *color = nullptr, *depth = nullptr, *flat = nullptr;
    ID3D11RenderTargetView* rtv = nullptr; ID3D11DepthStencilView* dsv = nullptr; ID3D11ShaderResourceView* srv = nullptr;
    int tw = 0, th = 0; UINT samples = 1;

    template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }
    static float Length(V3i a, V3i b) { V3 d{float(a.x - b.x), float(a.y - b.y), float(a.z - b.z)}; return sqrtf(Dot(d, d)); }
    static u64 key(V3i p) { return (u64)(p.x + (1 << 20)) << 42 | (u64)(p.y + (1 << 20)) << 21 | (u64)(p.z + (1 << 20)); }

    // Faces against another cube are left out; `own` only leaves out those inside the same block.
    void cube(V3i p, int comp, u32 col, bool own, std::vector<Vertex>& vb, std::vector<u32>& ib, const std::vector<u8>* shaped = nullptr) const {
        for (int f = 0; f < 6; ++f) {
            int axis = f / 2, side = f % 2 ? 1 : -1;
            V3i q = p; (&q.x)[axis] += side;
            auto o = grid.find(key(q));
            if (o != grid.end() && (!own || o->second == comp) && !(shaped && (*shaped)[o->second])) continue;
            u32 first = (u32)vb.size();
            for (int k = 0; k < 4; ++k) {
                int a = k == 1 || k == 2 ? 1 : 0, b = k >= 2 ? 1 : 0;
                Vertex x{};
                x.p[0] = (float)p.x; x.p[1] = (float)p.y; x.p[2] = (float)p.z;
                x.p[axis] += side * 0.5f; x.p[(axis + 1) % 3] += a - 0.5f; x.p[(axis + 2) % 3] += b - 0.5f;
                x.n[axis] = (float)side;
                x.uv[0] = (float)a; x.uv[1] = (float)b;
                x.color = col | 0xFF000000u; x.comp = comp;
                vb.push_back(x);
            }
            for (int k : {0, 1, 2, 0, 2, 3}) ib.push_back(first + k);
        }
    }

    bool fail(const char* what) { error = std::string("3D view: ") + what; return false; }
    bool ready(ID3D11Device* dev) {
        if (vs) return true;
        if (!error.empty()) return false;
        static const char src[] = R"(
cbuffer C : register(b0) { row_major float4x4 m; float4 light; int4 id; };
struct I { float3 p : POSITION; float4 c : COLOR; float3 n : NORMAL; float2 uv : TEXCOORD0; int comp : TEXCOORD1; };
struct O { float4 p : SV_POSITION; float4 c : COLOR; float3 n : NORMAL; float2 uv : TEXCOORD0; nointerpolation int comp : TEXCOORD1; };
O VS(I i) { O o; o.p = mul(m, float4(i.p, 1)); o.c = i.c; o.n = i.n; o.uv = i.uv; o.comp = i.comp; return o; }
float4 PS(O i) : SV_TARGET {
    if (id.y) return float4(1, 0.8, 0.25, 0.4);
    float lit = 0.42 + 0.62 * saturate(dot(i.n, light.xyz));
    float3 c = i.c.rgb;
    if (i.comp == id.x) c = lerp(c, float3(1, 0.8, 0.25), 0.75);
    // Dark lines between cubes, faded out where they would be smaller than a pixel.
    float2 w = max(fwidth(i.uv), 1e-5), d = min(i.uv, 1 - i.uv) / w;
    float thin = saturate(1 - max(w.x, w.y) * 4);
    float edge = (1 - saturate(min(d.x, d.y))) * thin;
    return float4(c * lit * (1 - 0.45 * edge), i.c.a);
})";
        ID3DBlob *a = nullptr, *b = nullptr, *e = nullptr;
        if (FAILED(D3DCompile(src, sizeof src - 1, nullptr, nullptr, nullptr, "VS", "vs_4_0", 0, 0, &a, &e)) || FAILED(D3DCompile(src, sizeof src - 1, nullptr, nullptr, nullptr, "PS", "ps_4_0", 0, 0, &b, &e))) {
            std::string t = e ? std::string((char*)e->GetBufferPointer(), e->GetBufferSize()) : "unknown";
            Drop(a); Drop(e);
            return fail(("shader error " + t).c_str());
        }
        D3D11_INPUT_ELEMENT_DESC il[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, p), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(Vertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, n), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 1, DXGI_FORMAT_R32_SINT, 0, offsetof(Vertex, comp), D3D11_INPUT_PER_VERTEX_DATA, 0}};
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth = sizeof(Constants); bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE; rd.MultisampleEnable = TRUE;
        D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_LESS;
        D3D11_DEPTH_STENCIL_DESC off{}; off.DepthFunc = D3D11_COMPARISON_ALWAYS;
        D3D11_DEPTH_STENCIL_DESC look = dd; look.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        D3D11_BLEND_DESC bl{}; auto& t = bl.RenderTarget[0];
        t.BlendEnable = TRUE; t.SrcBlend = D3D11_BLEND_SRC_ALPHA; t.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; t.BlendOp = D3D11_BLEND_OP_ADD;
        t.SrcBlendAlpha = D3D11_BLEND_ONE; t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; t.BlendOpAlpha = D3D11_BLEND_OP_ADD; t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        bool ok = SUCCEEDED(dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), nullptr, &vs)) && SUCCEEDED(dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps))
            && SUCCEEDED(dev->CreateInputLayout(il, 5, a->GetBufferPointer(), a->GetBufferSize(), &layout)) && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &cb))
            && SUCCEEDED(dev->CreateRasterizerState(&rd, &raster)) && SUCCEEDED(dev->CreateDepthStencilState(&dd, &depthOn)) && SUCCEEDED(dev->CreateDepthStencilState(&off, &depthOff)) && SUCCEEDED(dev->CreateDepthStencilState(&look, &depthLook)) && SUCCEEDED(dev->CreateBlendState(&bl, &blend));
        Drop(a); Drop(b);
        if (!ok) { Drop(vs); return fail("the graphics driver refused it"); }
        return true;
    }

    void dropTarget() { Drop(rtv); Drop(dsv); Drop(srv); Drop(color); Drop(depth); Drop(flat); tw = th = 0; }
    bool target(ID3D11Device* dev, int w, int h) {
        if (w == tw && h == th) return true;
        dropTarget();
        UINT quality = 0;
        D3D11_TEXTURE2D_DESC d{};
        d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.SampleDesc.Count = SUCCEEDED(dev->CheckMultisampleQualityLevels(d.Format, 4, &quality)) && quality ? 4 : 1;
        d.BindFlags = D3D11_BIND_RENDER_TARGET;
        samples = d.SampleDesc.Count;
        bool ok = SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &color)) && SUCCEEDED(dev->CreateRenderTargetView(color, nullptr, &rtv));
        d.Format = DXGI_FORMAT_D32_FLOAT; d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ok = ok && SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &depth)) && SUCCEEDED(dev->CreateDepthStencilView(depth, nullptr, &dsv));
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.SampleDesc.Count = 1;
        ok = ok && SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &flat)) && SUCCEEDED(dev->CreateShaderResourceView(flat, nullptr, &srv));
        if (!ok) { dropTarget(); error = "3D view: no memory for the picture"; return false; }
        error.clear();
        tw = w; th = h;
        return true;
    }
};
