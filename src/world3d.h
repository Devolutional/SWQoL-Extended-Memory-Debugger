// The world map in 3D: the game's own land and buildings (rom\data\tiles\*.xml and the .mesh files they name), the sea, every loaded
// vehicle built from its blocks, and people, all in metres. Draws into a texture that ImGui shows.
#pragma once
#include <condition_variable>
#include <deque>
#include "blockart.h"
#include "xmldoc.h"

struct LandVertex { V3 p; u32 color; V3 n; };                 // the same 28 bytes as in a .mesh file
struct LandMesh { std::vector<LandVertex> v; std::vector<u32> i; };

// Reads tiles in the background. Near ones with their buildings, far ones as simplified land.
class LandLoader {
public:
    enum { NEAR_, MID, FAR_, LODS };
    struct Done { std::string name; int lod; LandMesh mesh; };
    void start() { if (!th.joinable()) { quit = false; th = std::thread([this] { run(); }); } }
    void stop() { { std::lock_guard<std::mutex> g(mu); quit = true; jobs.clear(); } cv.notify_all(); if (th.joinable()) th.join(); }
    ~LandLoader() { stop(); }
    void folder(const std::string& f) { std::lock_guard<std::mutex> g(mu); rom = f; }
    void ask(const std::string& name, int lod) { { std::lock_guard<std::mutex> g(mu); jobs.push_back({name, lod}); } cv.notify_one(); }
    size_t waiting() { std::lock_guard<std::mutex> g(mu); return jobs.size() + busy; }
    bool take(Done& d) { std::lock_guard<std::mutex> g(mu); if (done.empty()) return false; d = std::move(done.front()); done.pop_front(); return true; }

private:
    std::mutex mu; std::condition_variable cv; std::thread th; bool quit = false; int busy = 0; std::string rom;
    std::deque<std::pair<std::string, int>> jobs; std::deque<Done> done;
    std::unordered_map<std::string, std::shared_ptr<const BlockArt::Mesh>> files; size_t held = 0;

    void run() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        for (;;) {
            std::pair<std::string, int> j; std::string dir;
            { std::unique_lock<std::mutex> l(mu); cv.wait(l, [&] { return quit || !jobs.empty(); }); if (quit) return; j = jobs.front(); jobs.pop_front(); dir = rom; busy = 1; }
            Done d{j.first, j.second, build(dir, j.first, j.second)};
            std::lock_guard<std::mutex> g(mu); done.push_back(std::move(d)); busy = 0;
        }
    }
    const BlockArt::Mesh& file(const std::string& dir, const std::string& name) {
        auto& m = files[name]; if (m) return *m; std::string path = dir + "\\rom\\" + name, s; for (char& c : path) if (c == '/') c = '\\'; ReadAll(path, s);
        m = BlockArt::read(s); held += m->v.size(); return *m;
    }
    LandMesh build(const std::string& dir, const std::string& name, int lod) {
        LandMesh o; std::string s, e; if (!ReadAll(dir + "\\rom\\data\\tiles\\" + name + ".xml", s)) return o; auto root = XParser::parse(s, &e); auto* list = root ? root->child("meshes") : nullptr; if (!list) return o;
        if (held > 3000000) { files.clear(); held = 0; }
        bool first = true;   // the first mesh of a tile is its land
        for (auto& x : list->kids) {
            if (x->tag != "mesh") continue; if (!first && lod != NEAR_) break; first = false; const auto& m = file(dir, x->get("file_name")); if (m.v.empty()) continue;
            float t[4][4]; const XNode* k = x->child("transform"); for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) { const char key[] = {char('0' + r), char('0' + c), 0}; t[r][c] = k ? k->num(key, r == c) : r == c; }
            auto turn = [&](V3 p, float w) { return V3{p.x * t[0][0] + p.y * t[1][0] + p.z * t[2][0] + w * t[3][0], p.x * t[0][1] + p.y * t[1][1] + p.z * t[2][1] + w * t[3][1], p.x * t[0][2] + p.y * t[1][2] + p.z * t[2][2] + w * t[3][2]}; };
            const u32 at = (u32)o.v.size(); for (auto& p : m.v) o.v.push_back({turn(p.p, 1), p.color | 0xFF000000u, turn(p.n, 0)}); for (u32 i : m.i) o.i.push_back(at + i); for (u32 i : m.glass) o.i.push_back(at + i);
        }
        if (lod != NEAR_) simplify(o, lod == MID ? 14.f : 45.f);
        return o;
    }
    // All corners in one cell of a grid become one.
    static void simplify(LandMesh& m, float cell) {
        struct Sum { double p[3] = {}, c[3] = {}; V3 n; int count = 0; }; std::vector<Sum> sums; std::unordered_map<u64, u32> at; std::vector<u32> to(m.v.size());
        for (size_t i = 0; i < m.v.size(); ++i) {
            auto& v = m.v[i]; auto q = [&](float f) { return (u64)((int64_t)floorf(f / cell) + (1 << 20)) & 0x1FFFFF; }; const u64 key = q(v.p.x) << 42 | q(v.p.y) << 21 | q(v.p.z);
            auto f = at.emplace(key, (u32)sums.size()); if (f.second) sums.emplace_back(); Sum& s = sums[to[i] = f.first->second]; s.p[0] += v.p.x; s.p[1] += v.p.y; s.p[2] += v.p.z; for (int k = 0; k < 3; ++k) s.c[k] += v.color >> k * 8 & 255; s.n = s.n + v.n; ++s.count;
        }
        LandMesh o; for (auto& s : sums) { const double k = 1.0 / s.count; const float l = sqrtf(Dot(s.n, s.n)); o.v.push_back({{float(s.p[0] * k), float(s.p[1] * k), float(s.p[2] * k)}, 0xFF000000u | (u32)(s.c[2] * k) << 16 | (u32)(s.c[1] * k) << 8 | (u32)(s.c[0] * k), l > 1e-6f ? s.n * (1 / l) : V3{0, 1, 0}}); }
        std::unordered_set<u64> have; for (size_t i = 0; i + 2 < m.i.size(); i += 3) { const u32 a = to[m.i[i]], b = to[m.i[i + 1]], c = to[m.i[i + 2]]; if (a == b || b == c || a == c) continue; u32 s[3] = {a, b, c}; std::sort(s, s + 3); if (!have.insert((u64)s[0] << 42 ^ (u64)s[1] << 21 ^ s[2]).second) continue; o.i.push_back(a); o.i.push_back(b); o.i.push_back(c); }
        m = std::move(o);
    }
};

class World3D {
public:
    struct Mesh { ID3D11Buffer *vb = nullptr, *ib = nullptr; UINT count = 0; void release() { Drop(vb); Drop(ib); count = 0; } };
    struct Place { float x[3] = {1, 0, 0}, y[3] = {0, 1, 0}, z[3] = {0, 0, 1}, at[3] = {}; };   // where the axes of a mesh point, and its origin from the middle of the picture
    Orbit cam; float fog = 8000; std::string error;

    static void upload(ID3D11Device* dev, Mesh& m, const LandMesh& s) {
        m.release(); if (s.i.empty()) return; D3D11_BUFFER_DESC d{}; D3D11_SUBRESOURCE_DATA r{}; d.Usage = D3D11_USAGE_IMMUTABLE;
        d.ByteWidth = UINT(s.v.size() * sizeof s.v[0]); d.BindFlags = D3D11_BIND_VERTEX_BUFFER; r.pSysMem = s.v.data(); if (FAILED(dev->CreateBuffer(&d, &r, &m.vb))) return;
        d.ByteWidth = UINT(s.i.size() * 4); d.BindFlags = D3D11_BIND_INDEX_BUFFER; r.pSysMem = s.i.data(); if (FAILED(dev->CreateBuffer(&d, &r, &m.ib))) { m.release(); return; } m.count = (UINT)s.i.size();
    }
    static void box(LandMesh& m, V3 lo, V3 hi, u32 color) {
        for (int f = 0; f < 6; ++f) {
            const int a = f / 2, side = f & 1; const u32 at = (u32)m.v.size(); for (int k = 0; k < 4; ++k) { const int u = k == 1 || k == 2, w = k >= 2; LandVertex v{}; (&v.p.x)[a] = side ? (&hi.x)[a] : (&lo.x)[a]; (&v.p.x)[(a + 1) % 3] = u ? (&hi.x)[(a + 1) % 3] : (&lo.x)[(a + 1) % 3]; (&v.p.x)[(a + 2) % 3] = w ? (&hi.x)[(a + 2) % 3] : (&lo.x)[(a + 2) % 3]; (&v.n.x)[a] = side ? 1.f : -1.f; v.color = color; m.v.push_back(v); }
            for (u32 k : {0, 1, 2, 0, 2, 3}) m.i.push_back(at + k);
        }
    }
    float nearZ() const { return std::max(.05f, std::min(20.f, cam.dist * .02f)); }

    // begin, then draw what there is, then sea, then finish. All places count from the middle of the picture.
    bool begin(ID3D11Device* dev, ID3D11DeviceContext* c, int w, int h) {
        if (!ready(dev) || !target(dev, w, h)) return false; ctx = c; const V3 r = cam.right(), u = cam.up(), a = cam.ahead(), e = cam.eye(); const float f = cam.focal();
        auto row = [](float* o, V3 d, float q) { o[0] = d.x; o[1] = d.y; o[2] = d.z; o[3] = q; };
        row(k.m[0], r * (f * h / w), -Dot(r, e) * f * h / w); row(k.m[1], u * f, -Dot(u, e) * f); row(k.m[2], {}, nearZ()); row(k.m[3], a, -Dot(a, e));   // depth runs from 1 at the camera to 0 far away
        const V3 l{.45f, .8f, -.35f}; row(k.light, l * (1 / sqrtf(Dot(l, l))), 0); row(k.eye, e, fog); const ImVec4 sv = ThV(TC_SKY); const float sky[4] = {sv.x, sv.y, sv.z, 1}; memcpy(k.sky, sky, 16);
        D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1}; ctx->ClearRenderTargetView(rtv, sky); ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 0, 0); ctx->OMSetRenderTargets(1, &rtv, dsv); ctx->RSSetViewports(1, &vp); ctx->RSSetState(raster);
        ctx->IASetInputLayout(layout); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->VSSetShader(vs, nullptr, 0); ctx->PSSetShader(ps, nullptr, 0); ctx->GSSetShader(nullptr, nullptr, 0); ctx->VSSetConstantBuffers(0, 1, &cb); ctx->PSSetConstantBuffers(0, 1, &cb);
        ctx->OMSetBlendState(nullptr, nullptr, ~0u); ctx->OMSetDepthStencilState(depthOn, 0); return true;
    }
    void draw(const Mesh& m, const Place& p, u32 tint = 0) {   // tint: ABGR, the alpha says how much of it
        if (!m.count) return; for (int i = 0; i < 3; ++i) { k.w[i][0] = p.x[i]; k.w[i][1] = p.y[i]; k.w[i][2] = p.z[i]; k.w[i][3] = p.at[i]; } for (int i = 0; i < 4; ++i) k.tint[i] = (tint >> i * 8 & 255) / 255.f;
        ctx->UpdateSubresource(cb, 0, nullptr, &k, 0, 0); UINT stride = sizeof(LandVertex), off = 0; ctx->IASetVertexBuffers(0, 1, &m.vb, &stride, &off); ctx->IASetIndexBuffer(m.ib, DXGI_FORMAT_R32_UINT, 0); ctx->DrawIndexed(m.count, 0, 0);
    }
    void water(ID3D11Device* dev, float height) {
        if (!sea.count) { LandMesh m; const float s = 200000; for (int i = 0; i < 4; ++i) m.v.push_back({{i == 1 || i == 2 ? s : -s, 0, i >= 2 ? s : -s}, 0xC8665220u, {0, 1, 0}}); m.i = {0, 1, 2, 0, 2, 3}; upload(dev, sea, m); }
        Place p; p.at[1] = height; ctx->OMSetBlendState(blend, nullptr, ~0u); ctx->OMSetDepthStencilState(depthLook, 0); draw(sea, p); ctx->OMSetBlendState(nullptr, nullptr, ~0u); ctx->OMSetDepthStencilState(depthOn, 0);
    }
    ID3D11ShaderResourceView* finish() {
        ID3D11RenderTargetView* none = nullptr; ctx->OMSetRenderTargets(1, &none, nullptr); if (samples > 1) ctx->ResolveSubresource(flat, 0, color, 0, DXGI_FORMAT_R8G8B8A8_UNORM); else ctx->CopyResource(flat, color); return srv;
    }
    void release() { sea.release(); dropTarget(); Drop(vs); Drop(ps); Drop(layout); Drop(cb); Drop(raster); Drop(blend); Drop(depthOn); Drop(depthLook); }

private:
    struct Constants { float m[4][4], w[3][4], light[4], eye[4], sky[4], tint[4]; } k{};
    ID3D11DeviceContext* ctx = nullptr; Mesh sea; ID3D11VertexShader* vs = nullptr; ID3D11PixelShader* ps = nullptr; ID3D11InputLayout* layout = nullptr; ID3D11Buffer* cb = nullptr; ID3D11RasterizerState* raster = nullptr; ID3D11BlendState* blend = nullptr;
    ID3D11DepthStencilState *depthOn = nullptr, *depthLook = nullptr; ID3D11Texture2D *color = nullptr, *depth = nullptr, *flat = nullptr; ID3D11RenderTargetView* rtv = nullptr; ID3D11DepthStencilView* dsv = nullptr; ID3D11ShaderResourceView* srv = nullptr; int tw = 0, th = 0; UINT samples = 1;
    template <class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }
    bool ready(ID3D11Device* dev) {
        if (vs) return true; if (!error.empty()) return false;
        static const char src[] = R"(
cbuffer C : register(b0) { row_major float4x4 m; row_major float3x4 w; float4 light, eye, sky, tint; };
struct I { float3 p : POSITION; float4 c : COLOR; float3 n : NORMAL; };
struct O { float4 p : SV_POSITION; float4 c : COLOR; float3 n : NORMAL; float3 at : TEXCOORD0; };
O VS(I i) { O o; float3 q = mul(w, float4(i.p, 1)); o.p = mul(m, float4(q, 1)); o.c = i.c; o.n = mul((float3x3)w, i.n); o.at = q; return o; }
float4 PS(O i) : SV_TARGET {
    float3 n = i.n / max(length(i.n), 1e-4); float3 c = lerp(i.c.rgb, tint.rgb, tint.a) * (0.68 + 0.5 * saturate(dot(n, light.xyz)) + 0.3 * saturate(n.y));
    float d = length(i.at - eye.xyz) / eye.w;
    return float4(lerp(c, sky.rgb, saturate(1 - exp(-d * d * 1.6))), i.c.a);
})";
        ID3DBlob *a = nullptr, *b = nullptr, *e = nullptr;
        if (FAILED(D3DCompile(src, sizeof src - 1, nullptr, nullptr, nullptr, "VS", "vs_4_0", 0, 0, &a, &e)) || FAILED(D3DCompile(src, sizeof src - 1, nullptr, nullptr, nullptr, "PS", "ps_4_0", 0, 0, &b, &e))) { error = "3D map: shader error " + (e ? std::string((char*)e->GetBufferPointer(), e->GetBufferSize()) : std::string()); Drop(a); Drop(e); return false; }
        D3D11_INPUT_ELEMENT_DESC il[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth = sizeof(Constants); bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE; rd.MultisampleEnable = TRUE;
        D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_GREATER; D3D11_DEPTH_STENCIL_DESC look = dd; look.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        D3D11_BLEND_DESC bl{}; auto& t = bl.RenderTarget[0]; t.BlendEnable = TRUE; t.SrcBlend = D3D11_BLEND_SRC_ALPHA; t.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; t.BlendOp = D3D11_BLEND_OP_ADD; t.SrcBlendAlpha = D3D11_BLEND_ONE; t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; t.BlendOpAlpha = D3D11_BLEND_OP_ADD; t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        const bool ok = SUCCEEDED(dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), nullptr, &vs)) && SUCCEEDED(dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)) && SUCCEEDED(dev->CreateInputLayout(il, 3, a->GetBufferPointer(), a->GetBufferSize(), &layout)) && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &cb)) && SUCCEEDED(dev->CreateRasterizerState(&rd, &raster)) && SUCCEEDED(dev->CreateDepthStencilState(&dd, &depthOn)) && SUCCEEDED(dev->CreateDepthStencilState(&look, &depthLook)) && SUCCEEDED(dev->CreateBlendState(&bl, &blend));
        Drop(a); Drop(b); if (!ok) { Drop(vs); error = "3D map: the graphics driver refused it"; } return ok;
    }
    void dropTarget() { Drop(rtv); Drop(dsv); Drop(srv); Drop(color); Drop(depth); Drop(flat); tw = th = 0; }
    bool target(ID3D11Device* dev, int w, int h) {
        if (w == tw && h == th) return true; dropTarget(); UINT q = 0; D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = SUCCEEDED(dev->CheckMultisampleQualityLevels(d.Format, 4, &q)) && q ? 4 : 1; d.BindFlags = D3D11_BIND_RENDER_TARGET; samples = d.SampleDesc.Count;
        bool ok = SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &color)) && SUCCEEDED(dev->CreateRenderTargetView(color, nullptr, &rtv)); d.Format = DXGI_FORMAT_D32_FLOAT; d.BindFlags = D3D11_BIND_DEPTH_STENCIL; ok = ok && SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &depth)) && SUCCEEDED(dev->CreateDepthStencilView(depth, nullptr, &dsv));
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.SampleDesc.Count = 1; ok = ok && SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &flat)) && SUCCEEDED(dev->CreateShaderResourceView(flat, nullptr, &srv)); if (!ok) { dropTarget(); return false; } tw = w; th = h; return true;
    }
};
