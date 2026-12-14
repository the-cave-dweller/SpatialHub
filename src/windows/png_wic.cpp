/* png_wic.cpp — (Windows, M1 of docs/PORT-WINDOWS.md) glutil.h's PNG functions with the Windows Imaging Component, where
   Linux uses libpng (glutil.cpp, pngsave.cpp): the panel's correction maps, the effects' textures, the viewer's dumps.
   WIC reads PNG, JPEG, BMP and TIFF alike; what it writes here is PNG. Paths are UTF-8. */
#include "glutil.h"

#include <windows.h>
#include <wincodec.h>

#include <cstring>

namespace {

std::wstring widen(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

template <class T>
struct Com {
  T *p = nullptr;
  ~Com() {
    if (p) p->Release();
  }
  T **operator&() { return &p; }
  T *operator->() const { return p; }
  explicit operator bool() const { return p != nullptr; }
};

/* COM on this thread for the call: a thread that already has it keeps its own model */
struct ComThread {
  bool mine = false;
  ComThread() {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    mine = SUCCEEDED(hr);
  }
  ~ComThread() {
    if (mine) CoUninitialize();
  }
};

bool factory(Com<IWICImagingFactory> &f) {
  return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (void **)&f.p));
}

}  // namespace

bool pngLoadRGBA(const std::string &path, int &w, int &h, std::vector<uint8_t> &rgba) {
  rgba.clear();
  w = h = 0;
  ComThread com;
  Com<IWICImagingFactory> wic;
  Com<IWICBitmapDecoder> decoder;
  Com<IWICBitmapFrameDecode> frame;
  Com<IWICFormatConverter> converter;
  if (!factory(wic)) return false;
  const std::wstring file = widen(path);
  if (FAILED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
      FAILED(decoder->GetFrame(0, &frame)) || FAILED(wic->CreateFormatConverter(&converter)) ||
      FAILED(converter->Initialize(frame.p, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom)))
    return false;
  UINT cw = 0, ch = 0;
  if (FAILED(converter->GetSize(&cw, &ch)) || cw == 0 || ch == 0 || cw > 16384 || ch > 16384) return false;
  std::vector<uint8_t> px((size_t)cw * ch * 4);
  if (FAILED(converter->CopyPixels(nullptr, cw * 4, (UINT)px.size(), px.data()))) return false;
  w = (int)cw, h = (int)ch;
  rgba.swap(px);
  return true;
}

bool glPngSave(const std::string &path, int w, int h, const uint8_t *rgbaTopFirst) {
  if (w <= 0 || h <= 0 || !rgbaTopFirst) return false;
  ComThread com;
  Com<IWICImagingFactory> wic;
  Com<IWICStream> stream;
  Com<IWICBitmapEncoder> encoder;
  Com<IWICBitmapFrameEncode> frame;
  if (!factory(wic)) return false;
  const std::wstring file = widen(path);
  if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) ||
      FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
      FAILED(encoder->Initialize(stream.p, WICBitmapEncoderNoCache)) || FAILED(encoder->CreateNewFrame(&frame, nullptr)) ||
      FAILED(frame->Initialize(nullptr)) || FAILED(frame->SetSize((UINT)w, (UINT)h)))
    return false;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
  if (FAILED(frame->SetPixelFormat(&format))) return false;
  const UINT stride = (UINT)w * 4;
  std::vector<uint8_t> row;
  const uint8_t *pixels = rgbaTopFirst;
  if (IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)) {   /* the encoder's choice: the same pixels with R and B swapped */
    row.assign(rgbaTopFirst, rgbaTopFirst + (size_t)stride * h);
    for (size_t i = 0; i + 3 < row.size(); i += 4) std::swap(row[i], row[i + 2]);
    pixels = row.data();
  } else if (!IsEqualGUID(format, GUID_WICPixelFormat32bppRGBA)) {
    return false;
  }
  return SUCCEEDED(frame->WritePixels((UINT)h, stride, stride * (UINT)h, const_cast<BYTE *>(pixels))) &&
         SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}
