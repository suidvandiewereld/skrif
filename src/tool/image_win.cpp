#include "image.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace skrif {

using Microsoft::WRL::ComPtr;

static IWICImagingFactory* factory() {
    static ComPtr<IWICImagingFactory> wic = [] {
        ComPtr<IWICImagingFactory> f;
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
        return f;
    }();
    return wic.Get();
}

bool decodePngRgb(const std::wstring& path, int& width, int& height, std::vector<uint8_t>& rgb) {
    IWICImagingFactory* wic = factory();
    if (!wic) return false;
    ComPtr<IWICBitmapDecoder> dec;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) return false;
    if (FAILED(dec->GetFrame(0, &frame))) return false;
    wic->CreateFormatConverter(&conv);
    if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat24bppRGB, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    rgb.resize(size_t(w) * h * 3);
    if (FAILED(conv->CopyPixels(nullptr, w * 3, UINT(rgb.size()), rgb.data()))) return false;
    width = int(w);
    height = int(h);
    return true;
}

std::vector<uint8_t> encodePng(int w, int h, const uint8_t* bgra) {
    std::vector<uint8_t> out;
    IWICImagingFactory* wic = factory();
    ComPtr<IStream> stream;
    if (!wic || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return out;
    ComPtr<IWICBitmapEncoder> enc;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) ||
        FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(enc->CreateNewFrame(&frame, nullptr)) ||
        FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(UINT(w), UINT(h))) ||
        FAILED(frame->SetPixelFormat(&fmt)) ||
        FAILED(frame->WritePixels(UINT(h), UINT(w * 4), UINT(w * h * 4), const_cast<BYTE*>(bgra))) ||
        FAILED(frame->Commit()) ||
        FAILED(enc->Commit()))
        return out;
    STATSTG st{};
    stream->Stat(&st, STATFLAG_NONAME);
    out.resize(size_t(st.cbSize.QuadPart));
    LARGE_INTEGER zero{};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    ULONG got = 0;
    stream->Read(out.data(), ULONG(out.size()), &got);
    out.resize(got);
    return out;
}

}
