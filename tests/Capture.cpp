// QA only. capture.shot grabs FO4 before FusionUI is painted. A transparent FusionUI client
// opened over the map gets the game's actual composited render target without a desktop window.
#include <F4SE/F4SE.h>
#include "RuntimeSupport.h"
#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <wincodec.h>
#include <fusionui/Abi.h>
#include <atomic>
#include <bit>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <vector>
#include <string_view>
#include <algorithm>
namespace {
using Microsoft::WRL::ComPtr;
using json=nlohmann::json;
std::atomic<int> phase{0};
FUSIONUI_ClientId client{};
const FUSIONUI_HostApi* api{};
UINT width{},height{},format{};
std::vector<BYTE> bgra;
bool grab(const FUSIONUI_Frame& frame) {
    auto* ctx=frame.context;
    if (!ctx || !frame.device) return false;
    ComPtr<ID3D11RenderTargetView> target;
    ctx->OMGetRenderTargets(1,target.GetAddressOf(),nullptr);
    if (!target) return false;
    ComPtr<ID3D11Resource> resource;
    target->GetResource(&resource);
    ComPtr<ID3D11Texture2D> src;
    if (FAILED(resource.As(&src))) return false;
    D3D11_TEXTURE2D_DESC desc{};
    src->GetDesc(&desc);
    width=desc.Width; height=desc.Height; format=desc.Format;
    if (width>8192 || height>8192 || desc.SampleDesc.Count!=1 || desc.ArraySize!=1) return false;
    bool red=desc.Format==DXGI_FORMAT_R8G8B8A8_UNORM || desc.Format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
        desc.Format==DXGI_FORMAT_R8G8B8A8_TYPELESS;
    if (!red && desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM && desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) return false;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    desc.MiscFlags=0;
    desc.BindFlags=0;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(frame.device->CreateTexture2D(&desc,nullptr,&staging))) return false;
    ctx->CopyResource(staging.Get(),src.Get());
    bgra.resize(width*height*4ull);
    D3D11_MAPPED_SUBRESOURCE data{};
    if (FAILED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&data))) return false;
    for (UINT y=0;y<height;++y) {
        auto* in=static_cast<const BYTE*>(data.pData)+data.RowPitch*y;
        auto* dst=bgra.data()+4*width*y;
        for (UINT x=0;x<width;++x,in+=4,dst+=4) {
            dst[0]=in[red?2:0]; dst[1]=in[1]; dst[2]=in[red?0:2]; dst[3]=255;
        }
    }
    ctx->Unmap(staging.Get(),0);
    return true;
}
void render(void*,const FUSIONUI_Frame* frame) {
    if (phase.load()!=1) return;
    try { phase=frame && grab(*frame)?2:3; }
    catch (...) { phase=3; }
}
bool save() {
    wchar_t temp[MAX_PATH+1]{};
    if (!GetTempPathW(MAX_PATH,temp)) return false;
    auto file=std::filesystem::path(temp)/L"RBFO4-QA-01a293d2"/L"composite.png";
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))) return false;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> bitmap;
    WICPixelFormatGUID fmt=GUID_WICPixelFormat32bppBGRA;
    return SUCCEEDED(factory->CreateStream(&stream)) &&
           SUCCEEDED(stream->InitializeFromFilename(file.c_str(),GENERIC_WRITE)) &&
           SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) &&
           SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) &&
           SUCCEEDED(encoder->CreateNewFrame(&bitmap,nullptr)) && SUCCEEDED(bitmap->Initialize(nullptr)) &&
           SUCCEEDED(bitmap->SetSize(width,height)) && SUCCEEDED(bitmap->SetPixelFormat(&fmt)) &&
           fmt==GUID_WICPixelFormat32bppBGRA &&
           SUCCEEDED(bitmap->WritePixels(height,4*width,4*width*height,bgra.data())) &&
           SUCCEEDED(bitmap->Commit()) && SUCCEEDED(encoder->Commit());
}
bool init() {
    if (client) return true;
    auto mod=GetModuleHandleW(L"FusionFramework.dll");
    auto fn=mod?GetProcAddress(mod,"?HostApiTable@game@fusionui@@YAPEBUFUSIONUI_HostApi@@XZ"):nullptr;
    if (!fn) return false;
    using Host=const FUSIONUI_HostApi*(*)();
    api=std::bit_cast<Host>(fn)();
    if (!api || api->abiVersion!=1 || !FUSIONUI_HOST_HAS(api,openOver)) return false;
    FUSIONUI_ClientDesc c{};
    c.size=sizeof(c);c.name="RBMapCapture";c.kind=FUSIONUI_KIND_MODAL;
    c.render=render;c.flags=FUSIONUI_FLAG_PAUSES_GAME;
    client=api->registerClient(&c);
    return client!=0;
}
}
extern "C" __declspec(dllexport) const char* RBMapCapture_FrameV1(const char* input) noexcept {
    try {
        if (!init()) return R"({"error":"FusionUI registration failed"})";
        auto params=json::parse(input);
        if (params.contains("dropTravel")) {
            // Test the real lost-panel path. Resolve the active panel by its
            // owner's status only. This harness never accepts arbitrary UI IDs.
            using Query=const char*(*)(const char*);
            const auto lib=GetModuleHandleW(L"RoadsBetweenFO4.dll");
            const auto status=lib?std::bit_cast<Query>(GetProcAddress(lib,"RoadsBetweenFO4_RouteV1")):nullptr;
            if (!status || phase.load()!=0) return R"({"error":"no idle capture client"})";
            const auto live=json::parse(status(R"({"op":"status"})")).at("travel");
            const auto state=live.at("phase").get<std::string>();
            const auto id=live.at("panelId").get<FUSIONUI_ClientId>();
            if (params.at("dropTravel")!=live.at("sequence") || !live.at("focused").get<bool>() ||
                (state!="choice" && state!="result" && !(state=="moving" && live.at("paused").get<bool>())) ||
                !id || !api->isOpen(id)) return R"({"error":"expected a frozen journey with matching sequence"})";
            api->close(id);
            return R"({"dropped":true})";
        }
        if (params.contains("settings")) {
            if (!FUSIONUI_HOST_HAS(api,settingsPanels) || !FUSIONUI_HOST_HAS(api,openSettings))
                return R"({"error":"no settings API"})";
            std::vector<FUSIONUI_SettingsPanel> rows(api->settingsPanels(nullptr,0));
            const auto count=api->settingsPanels(rows.data(),static_cast<uint32_t>(rows.size()));
            rows.resize(std::min<std::size_t>(count,rows.size()));
            json info{{"registered",false},{"panels",count}};
            const auto op=params.at("settings").get<std::string>();
            for (const auto& row:rows) {
                if (!row.label || std::string_view(row.label)!="Roads Between") continue;
                info["registered"]=true;
                info["selected"]=row.selected!=0;
                info["open"]=api->isOpen(row.id)!=0;
                if (FUSIONUI_HOST_HAS(api,settingsCategory)) info["category"]=api->settingsCategory(row.id);
                if (op=="open") info["opened"]=api->openSettings(row.id)!=0;
                if (op=="close" && api->isOpen(row.id)) api->close(row.id);
                if (params.contains("query") && FUSIONUI_HOST_HAS(api,settingsSearch)) {
                    FUSIONUI_SettingsHit results[100]{};
                    auto hits=api->settingsSearch(params.at("query").get<std::string>().c_str(),results,100);
                    json found=json::array();
                    for (unsigned i=0;i<hits && i<100;++i) if(results[i].id==row.id) found.push_back(results[i].label);
                    info["found"]=std::move(found);
                }
            }
            static thread_local std::string reply;
            reply=info.dump();
            return reply.c_str();
        }
        if (params.contains("x")) {
            api->setCursor(params.at("x"),params.at("y"));
            return R"({"cursor":true})";
        }
        if (params.value("start",false)) {
            if (phase.load()!=0) return R"({"error":"busy"})";
            phase=1;
            if (!api->openOver(client)) { phase=0; return R"({"error":"openOver failed"})"; }
            return R"({"started":true})";
        }
        if (phase.load()==1) return R"({"pending":true})";
        api->close(client);
        const auto prev=phase.exchange(0);
        HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        bool ok=prev==2 && save();
        if (SUCCEEDED(hr)) CoUninitialize();
        static std::string answer;
        answer=json{{"phase",prev},{"saved",ok},{"width",width},{"height",height},{"format",format}}.dump();
        return answer.c_str();
    } catch (...) { return R"({"error":"capture command failed"})"; }
}
F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* f4se) {
    return rb::support::accepts(f4se);
}

