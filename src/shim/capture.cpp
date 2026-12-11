#include "capture.h"

#include <objbase.h>
#include <shlobj.h>
#include <wincodec.h>

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>

#include "log.h"
#include "shim.h"
#include "window.h"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace capture {
namespace {

std::atomic<bool> g_wanted{false};

template <typename T>
void Release(T*& p) {
  if (p) p->Release();
  p = nullptr;
}

// [Capture] Folder, or Pictures\Flanker; created if needed. Empty if neither works.
std::wstring Folder() {
  std::wstring folder;
  if (!shim::config.captureFolder.empty()) {
    const std::string& f = shim::config.captureFolder;
    const int n = MultiByteToWideChar(CP_ACP, 0, f.c_str(), -1, nullptr, 0);
    folder.resize(size_t(n > 0 ? n - 1 : 0));
    if (n > 1) MultiByteToWideChar(CP_ACP, 0, f.c_str(), -1, folder.data(), n);
  } else {
    PWSTR pictures = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &pictures))) folder = std::wstring(pictures) + L"\\Flanker";
    CoTaskMemFree(pictures);
  }
  if (folder.empty()) return folder;
  if (SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr) != ERROR_SUCCESS &&
      GetFileAttributesW(folder.c_str()) == INVALID_FILE_ATTRIBUTES)
    return {};
  return folder;
}

// Flanker 2026-12-11 14-03-22.png, with (2) etc. if that exists.
std::wstring NewName(const std::wstring& folder) {
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t base[64];
  std::swprintf(base, 64, L"Flanker %04u-%02u-%02u %02u-%02u-%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                t.wSecond);
  for (int i = 1;; ++i) {
    std::wstring path = folder + L"\\" + base;
    if (i > 1) path += L" (" + std::to_wstring(i) + L")";
    path += L".png";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return path;
  }
}

// rows: BGR, top row first, `stride` bytes each.
HRESULT WritePng(const std::wstring& path, const std::vector<uint8_t>& rows, int w, int h, UINT stride) {
  IWICImagingFactory* factory = nullptr;
  IWICStream* stream = nullptr;
  IWICBitmapEncoder* encoder = nullptr;
  IWICBitmapFrameEncode* frame = nullptr;
  IPropertyBag2* options = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
  if (SUCCEEDED(hr)) hr = factory->CreateStream(&stream);
  if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
  if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
  if (SUCCEEDED(hr)) hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
  if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, &options);
  if (SUCCEEDED(hr)) hr = frame->Initialize(options);
  if (SUCCEEDED(hr)) hr = frame->SetSize(UINT(w), UINT(h));
  WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
  if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
  if (SUCCEEDED(hr) && format != GUID_WICPixelFormat24bppBGR) hr = E_FAIL;
  if (SUCCEEDED(hr))
    hr = frame->WritePixels(UINT(h), stride, UINT(rows.size()), const_cast<BYTE*>(rows.data()));
  if (SUCCEEDED(hr)) hr = frame->Commit();
  if (SUCCEEDED(hr)) hr = encoder->Commit();
  Release(options);
  Release(frame);
  Release(encoder);
  Release(stream);
  Release(factory);
  if (FAILED(hr)) DeleteFileW(path.c_str());
  return hr;
}

void Write(std::vector<uint32_t> pixels, int w, int h, bool bottomUp) {
  const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  const UINT stride = (UINT(w) * 3 + 3) & ~3u;
  std::vector<uint8_t> rows(size_t(stride) * h);
  for (int y = 0; y < h; ++y) {
    const uint32_t* from = &pixels[size_t(bottomUp ? h - 1 - y : y) * w];
    uint8_t* to = &rows[size_t(y) * stride];
    for (int x = 0; x < w; ++x) {
      to[x * 3] = uint8_t(from[x]);
      to[x * 3 + 1] = uint8_t(from[x] >> 8);
      to[x * 3 + 2] = uint8_t(from[x] >> 16);
    }
  }
  const std::wstring folder = Folder();
  HRESULT hr = E_FAIL;
  std::wstring path;
  if (!folder.empty()) {
    path = NewName(folder);
    hr = WritePng(path, rows, w, h, stride);
  }
  if (SUCCEEDED(hr)) {
    const std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
    char shown[MAX_PATH];
    WideCharToMultiByte(CP_ACP, 0, name.c_str(), -1, shown, sizeof(shown), nullptr, nullptr);
    LOG("capture: %dx%d -> %S", w, h, path.c_str());
    window::ShowNote((std::string("screenshot: ") + shown).c_str());
  } else {
    LOG("capture: %dx%d failed (%#lx), folder %S", w, h, hr, folder.c_str());
    window::ShowNote("screenshot failed, see shim_fsim.log");
  }
  if (SUCCEEDED(com)) CoUninitialize();
}

bool g_swallowing = false;  // the hook took PrtScn down, and takes its up too

bool Held(int vk) { return GetAsyncKeyState(vk) < 0; }

LRESULT CALLBACK KeyHook(int code, WPARAM message, LPARAM data) {
  if (code == HC_ACTION) {
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
    if (k->vkCode == VK_SNAPSHOT) {
      const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
      if (down && !g_swallowing) {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        const bool plain = !Held(VK_LWIN) && !Held(VK_RWIN) && !Held(VK_MENU) && !Held(VK_CONTROL) && !Held(VK_SHIFT);
        if (pid == GetCurrentProcessId() && plain) {
          g_swallowing = true;
          Request();
          return 1;
        }
      } else if (g_swallowing) {
        if (!down) g_swallowing = false;
        return 1;  // its auto-repeat and its up
      }
    }
  }
  return CallNextHookEx(nullptr, code, message, data);
}

DWORD WINAPI KeyThread(void*) {
  HMODULE self = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCSTR>(&KeyHook), &self);
  HHOOK hook = SetWindowsHookExA(WH_KEYBOARD_LL, KeyHook, self, 0);
  LOG("capture: PrtScn %s", hook ? "takes screenshots" : "stays with Windows (no keyboard hook)");
  MSG m;
  while (GetMessageA(&m, nullptr, 0, 0) > 0) {
  }
  if (hook) UnhookWindowsHookEx(hook);
  return 0;
}

}  // namespace

void Init() {
  if (HANDLE thread = CreateThread(nullptr, 0, KeyThread, nullptr, 0, nullptr)) CloseHandle(thread);
}

void Request() { g_wanted = true; }

bool Wanted() { return g_wanted; }

void Save(std::vector<uint32_t> pixels, int w, int h, bool bottomUp) {
  if (!g_wanted.exchange(false) || w <= 0 || h <= 0 || pixels.size() < size_t(w) * h) return;
  std::thread(Write, std::move(pixels), w, h, bottomUp).detach();
}

void SaveDib(const void* bits, const BITMAPINFO* bi) {
  const BITMAPINFOHEADER& h = bi->bmiHeader;
  if (!g_wanted || !bits || h.biBitCount != 8 || h.biCompression != BI_RGB) return;
  const int w = h.biWidth, rows = h.biHeight < 0 ? -h.biHeight : h.biHeight;
  const int stride = (w + 3) & ~3;
  std::vector<uint32_t> pixels(size_t(w) * rows);
  const auto* src = static_cast<const uint8_t*>(bits);
  for (int y = 0; y < rows; ++y)
    for (int x = 0; x < w; ++x) {
      const RGBQUAD& q = bi->bmiColors[src[size_t(y) * stride + x]];
      pixels[size_t(y) * w + x] = uint32_t(q.rgbBlue) | uint32_t(q.rgbGreen) << 8 | uint32_t(q.rgbRed) << 16;
    }
  Save(std::move(pixels), w, rows, h.biHeight > 0);
}

}  // namespace capture
