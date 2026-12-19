#define _UNICODE
#define _WIN32_WINNT 0x0601
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <gdiplus.h>
#include <stdint.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <limits>
using namespace Gdiplus;

static const wchar_t *APP_TITLE = L"GIF-Overlay";
static const wchar_t *MAIN_CLASS = L"GIFOverlay.Main";
static const wchar_t *LEGACY_MAIN_CLASS = L"NeonchikiGifOverlay.Main";
static const wchar_t *OVERLAY_CLASS = L"GIFOverlay.Surface";
static const wchar_t *SETTINGS_CLASS = L"GIFOverlay.Settings";
static const wchar_t *LIBRARY_CLASS = L"GIFOverlay.Library";
static const wchar_t *API_HOST = L"one-bit.bond";
static const wchar_t *API_LIST_PATH = L"/api/overlay_presets.php?action=list";
static const UINT WM_TRAY = WM_APP + 10, WM_LIB_LIST_DONE = WM_APP + 20,
                  WM_LIB_OPERATION_DONE = WM_APP + 21;
static const UINT TIMER_SAVE = 31, TIMER_REDRAW = 32, TIMER_TOPMOST = 33, TIMER_SETTINGS = 34,
                  TIMER_HOVER = 35;
static const int HOTKEY_TOGGLE = 1, HOTKEY_PANEL = 2;
static const int ID_TRAY_ADD = 1001, ID_TRAY_SETTINGS = 1002, ID_TRAY_LIBRARY = 1003,
                 ID_TRAY_TOGGLE = 1004, ID_TRAY_EXIT = 1006;
static const int IDC_ITEMS = 1101, IDC_ADD = 1102, IDC_REMOVE = 1103, IDC_GIF_SCALE = 1104,
                 IDC_BAR_SCALE = 1105, IDC_TOOLBAR = 1106, IDC_COLOR_BAR = 1107,
                 IDC_COLOR_BORDER = 1108;
static const int IDC_PRESET_BLACK = 1109, IDC_PRESET_WHITE = 1110, IDC_PRESET_PINK = 1111,
                 IDC_MOUSE_COUNT = 1112, IDC_KEY_COUNT = 1113, IDC_TOTAL_COUNT = 1114,
                 IDC_RESET = 1115;
static const int IDC_AUTOSTART = 1116, IDC_OPEN_LIBRARY = 1117, IDC_LOCK_POSITION = 1118,
                 IDC_GIF_SCALE_LABEL = 1119, IDC_BAR_SCALE_LABEL = 1120, IDC_GIF_SCALE_EDIT = 1121,
                 IDC_BAR_SCALE_EDIT = 1122, IDC_HOVER_DELAY_EDIT = 1123,
                 IDC_HOVER_TRANSPARENCY_EDIT = 1124;
static const int IDC_LIB_QUERY = 1201, IDC_LIB_REFRESH = 1202, IDC_LIB_LIST = 1203,
                 IDC_LIB_DOWNLOAD = 1204, IDC_LIB_PUBLISH = 1205, IDC_LIB_TOKEN = 1206,
                 IDC_LIB_SAVE_TOKEN = 1207;
static const int IDC_LIB_NAME = 1208, IDC_LIB_DESCRIPTION = 1209, IDC_LIB_OPEN_SECURITY = 1210,
                 IDC_LIB_STATUS = 1211;

struct Overlay {
  std::wstring path;
  int x = 90, y = 90;
  double gifScale = 1.0, barScale = 1.0;
  COLORREF barColor = RGB(24, 27, 34), borderColor = RGB(238, 242, 248);
  bool showBar = true;
  bool locked = false, hovering = false, fadeActive = false, dragging = false;
  ULONGLONG hoverStartMs = 0;
  HWND hwnd = nullptr;
  std::unique_ptr<Image> image;
  GUID frameDimension{};
  UINT frameCount = 1, frameIndex = 0;
  std::vector<UINT> frameDelays;
};
struct Preset {
  int id = 0;
  std::wstring name, author, description, barHex, borderHex;
  double barScale = 1.0, gifScale = 1.0;
  uint64_t downloads = 0;
};
struct JsonValue {
  enum Type { Null, Bool, Number, String, Array, Object } type = Null;
  std::wstring text;
  std::vector<JsonValue> array;
  std::map<std::wstring, JsonValue> object;
  const JsonValue *get(const std::wstring &k) const {
    auto i = object.find(k);
    return i == object.end() ? nullptr : &i->second;
  }
  std::wstring stringValue(const std::wstring &d = L"") const {
    return type == String || type == Number ? text : d;
  }
  uint64_t numberValue(uint64_t d = 0) const {
    if (type != Number && type != String)
      return d;
    try {
      return std::stoull(text);
    } catch (...) {
      return d;
    }
  }
  double doubleValue(double d = 0) const {
    if (type != Number && type != String)
      return d;
    try {
      return std::stod(text);
    } catch (...) {
      return d;
    }
  }
  bool boolValue(bool d = false) const {
    return type == Bool ? text == L"true" : d;
  }
};
class JsonParser {
  const std::wstring &s;
  size_t p = 0;
  void ws() {
    while (p < s.size() && (s[p] == L' ' || s[p] == L'\n' || s[p] == L'\r' || s[p] == L'\t'))
      ++p;
  }
  bool consume(wchar_t c) {
    ws();
    if (p < s.size() && s[p] == c) {
      ++p;
      return true;
    }
    return false;
  }
  std::wstring str() {
    if (!consume(L'"'))
      return L"";
    std::wstring o;
    while (p < s.size()) {
      wchar_t c = s[p++];
      if (c == L'"')
        break;
      if (c != L'\\') {
        o.push_back(c);
        continue;
      }
      if (p >= s.size())
        break;
      wchar_t e = s[p++];
      switch (e) {
      case L'"':
        o.push_back(L'"');
        break;
      case L'\\':
        o.push_back(L'\\');
        break;
      case L'/':
        o.push_back(L'/');
        break;
      case L'b':
        o.push_back(L'\b');
        break;
      case L'f':
        o.push_back(L'\f');
        break;
      case L'n':
        o.push_back(L'\n');
        break;
      case L'r':
        o.push_back(L'\r');
        break;
      case L't':
        o.push_back(L'\t');
        break;
      case L'u': {
        if (p + 4 <= s.size()) {
          unsigned code = 0;
          for (int i = 0; i < 4; ++i) {
            wchar_t h = s[p++];
            code <<= 4;
            if (h >= L'0' && h <= L'9')
              code += h - L'0';
            else if (h >= L'a' && h <= L'f')
              code += h - L'a' + 10;
            else if (h >= L'A' && h <= L'F')
              code += h - L'A' + 10;
          }
          o.push_back((wchar_t)code);
        }
        break;
      }
      default:
        o.push_back(e);
        break;
      }
    }
    return o;
  }
  JsonValue value() {
    ws();
    JsonValue v;
    if (p >= s.size())
      return v;
    if (s[p] == L'"') {
      v.type = JsonValue::String;
      v.text = str();
      return v;
    }
    if (s[p] == L'{') {
      ++p;
      v.type = JsonValue::Object;
      ws();
      if (consume(L'}'))
        return v;
      do {
        ws();
        std::wstring k = str();
        consume(L':');
        v.object[k] = value();
        ws();
      } while (consume(L','));
      consume(L'}');
      return v;
    }
    if (s[p] == L'[') {
      ++p;
      v.type = JsonValue::Array;
      ws();
      if (consume(L']'))
        return v;
      do {
        v.array.push_back(value());
        ws();
      } while (consume(L','));
      consume(L']');
      return v;
    }
    if (s.compare(p, 4, L"true") == 0) {
      p += 4;
      v.type = JsonValue::Bool;
      v.text = L"true";
      return v;
    }
    if (s.compare(p, 5, L"false") == 0) {
      p += 5;
      v.type = JsonValue::Bool;
      v.text = L"false";
      return v;
    }
    if (s.compare(p, 4, L"null") == 0) {
      p += 4;
      return v;
    }
    size_t a = p;
    while (p < s.size() && (s[p] == L'-' || s[p] == L'+' || s[p] == L'.' || s[p] == L'e' ||
                            s[p] == L'E' || (s[p] >= L'0' && s[p] <= L'9')))
      ++p;
    if (p > a) {
      v.type = JsonValue::Number;
      v.text = s.substr(a, p - a);
      return v;
    }
    ++p;
    return v;
  }

public:
  explicit JsonParser(const std::wstring &x) : s(x) {}
  JsonValue parse() {
    return value();
  }
};

static HINSTANCE gInstance = nullptr;
static HWND gMain = nullptr, gSettings = nullptr, gLibrary = nullptr;
static HICON gTrayIcon = nullptr;
static NOTIFYICONDATAW gTray{};
static HFONT gFont = nullptr, gBoldFont = nullptr;
static HBRUSH gBackgroundBrush = nullptr;
static bool gDark = false, gVisible = true, gCounterDirty = false, gApiBusy = false;
static int gHoverDelayMs = 3000, gHoverTransparencyPercent = 50;
static Overlay *gHookDragOverlay = nullptr;
static POINT gHookDragOffset{};
static ULONG_PTR gGdiToken = 0;
static HHOOK gMouseHook = nullptr, gKeyboardHook = nullptr;
static uint64_t gMouseClicks = 0, gKeyClicks = 0;
static std::vector<std::unique_ptr<Overlay>> gOverlays;
static Overlay *gSelected = nullptr;
static std::vector<Preset> gPresets;
static std::wstring gAppData, gIniPath, gSavedToken;
static HANDLE gSingleInstance = nullptr;
static COLORREF gCustomColors[16]{};

static std::wstring AppDataRoot() {
  PWSTR p = nullptr;
  std::wstring o;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p)) && p) {
    o = p;
    CoTaskMemFree(p);
  } else {
    wchar_t t[MAX_PATH]{};
    GetEnvironmentVariableW(L"APPDATA", t, MAX_PATH);
    o = t;
  }
  if (o.empty())
    o = L".";
  return o + L"\\Neonchiki\\GIF Overlay";
}
static bool EnsureDirectory(const std::wstring &p) {
  if (CreateDirectoryW(p.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS)
    return true;
  int r = SHCreateDirectoryExW(nullptr, p.c_str(), nullptr);
  return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS;
}
static std::string WideToUtf8(const std::wstring &s) {
  if (s.empty())
    return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
  std::string o(n, '\0');
  if (n)
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), o.data(), n, nullptr, nullptr);
  return o;
}
static std::wstring Utf8ToWide(const std::string &s) {
  if (s.empty())
    return {};
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
  if (!n)
    n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring o(n, L'\0');
  if (n)
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), o.data(), n);
  return o;
}
static std::wstring BaseName(const std::wstring &p) {
  size_t n = p.find_last_of(L"\\/");
  std::wstring s = n == std::wstring::npos ? p : p.substr(n + 1);
  size_t d = s.find_last_of(L'.');
  if (d != std::wstring::npos && d > 0)
    s.resize(d);
  return s.empty() ? L"GIF" : s;
}
static std::wstring IniRead(const wchar_t *sec, const wchar_t *key, const wchar_t *def = L"") {
  wchar_t b[4096]{};
  GetPrivateProfileStringW(sec, key, def, b, ARRAYSIZE(b), gIniPath.c_str());
  return b;
}
static void IniWrite(const wchar_t *sec, const wchar_t *key, const std::wstring &v) {
  WritePrivateProfileStringW(sec, key, v.c_str(), gIniPath.c_str());
}
static std::wstring ColorHex(COLORREF c) {
  wchar_t b[8]{};
  swprintf(b, 8, L"#%02X%02X%02X", (unsigned)GetRValue(c), (unsigned)GetGValue(c),
           (unsigned)GetBValue(c));
  return b;
}
static COLORREF ParseColor(const std::wstring &s, COLORREF d) {
  if (s.size() != 7 || s[0] != L'#')
    return d;
  unsigned r = 0, g = 0, b = 0;
  if (swscanf(s.c_str() + 1, L"%2x%2x%2x", &r, &g, &b) != 3)
    return d;
  return RGB(r, g, b);
}
static std::wstring ToHex(const BYTE *d, DWORD n) {
  static const wchar_t *h = L"0123456789abcdef";
  std::wstring o;
  o.reserve(n * 2);
  for (DWORD i = 0; i < n; ++i) {
    o.push_back(h[d[i] >> 4]);
    o.push_back(h[d[i] & 15]);
  }
  return o;
}
static bool FromHex(const std::wstring &s, std::vector<BYTE> &o) {
  if (s.empty() || (s.size() & 1))
    return false;
  o.clear();
  o.reserve(s.size() / 2);
  auto nib = [](wchar_t c) -> int {
    if (c >= L'0' && c <= L'9')
      return c - L'0';
    if (c >= L'a' && c <= L'f')
      return c - L'a' + 10;
    if (c >= L'A' && c <= L'F')
      return c - L'A' + 10;
    return -1;
  };
  for (size_t i = 0; i < s.size(); i += 2) {
    int a = nib(s[i]), b = nib(s[i + 1]);
    if (a < 0 || b < 0)
      return false;
    o.push_back((BYTE)((a << 4) | b));
  }
  return true;
}
static std::wstring ProtectToken(const std::wstring &t) {
  if (t.empty())
    return L"";
  DATA_BLOB in{};
  in.pbData = (BYTE *)t.data();
  in.cbData = (DWORD)(t.size() * sizeof(wchar_t));
  DATA_BLOB out{};
  if (!CryptProtectData(&in, L"GIF-Overlay API token", nullptr, nullptr, nullptr,
                        CRYPTPROTECT_UI_FORBIDDEN, &out))
    return L"";
  std::wstring h = ToHex(out.pbData, out.cbData);
  LocalFree(out.pbData);
  return h;
}
static std::wstring UnprotectToken(const std::wstring &h) {
  std::vector<BYTE> b;
  if (!FromHex(h, b) || b.empty())
    return L"";
  DATA_BLOB in{};
  in.pbData = b.data();
  in.cbData = (DWORD)b.size();
  DATA_BLOB out{};
  if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
    return L"";
  std::wstring t((wchar_t *)out.pbData, out.cbData / sizeof(wchar_t));
  LocalFree(out.pbData);
  return t;
}
static void LoadToken() {
  gSavedToken = UnprotectToken(IniRead(L"Library", L"ProtectedToken"));
}
static void SaveToken(const std::wstring &t) {
  gSavedToken = t;
  IniWrite(L"Library", L"ProtectedToken", ProtectToken(t));
}
static bool IsDarkTheme() {
  DWORD v = 1, n = sizeof(v);
  if (RegGetValueW(HKEY_CURRENT_USER,
                   L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                   L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n) != ERROR_SUCCESS)
    return false;
  return v == 0;
}
static void SetThemeResources() {
  gDark = IsDarkTheme();
  if (gBackgroundBrush)
    DeleteObject(gBackgroundBrush);
  gBackgroundBrush = CreateSolidBrush(gDark ? RGB(31, 33, 38) : RGB(247, 248, 251));
}
static bool IsAutoStart() {
  HKEY k = nullptr;
  DWORD t = 0, n = 0;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0,
                    KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
    return false;
  LONG r = RegQueryValueExW(k, L"NeonchikiGifOverlay", nullptr, &t, nullptr, &n);
  RegCloseKey(k);
  return r == ERROR_SUCCESS && t == REG_SZ;
}
static void SetAutoStart(bool on) {
  HKEY k = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0,
                      nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS)
    return;
  if (on) {
    wchar_t e[MAX_PATH]{};
    GetModuleFileNameW(nullptr, e, MAX_PATH);
    std::wstring v = L"\"" + std::wstring(e) + L"\"";
    RegSetValueExW(k, L"NeonchikiGifOverlay", 0, REG_SZ, (const BYTE *)v.c_str(),
                   (DWORD)((v.size() + 1) * sizeof(wchar_t)));
  } else
    RegDeleteValueW(k, L"NeonchikiGifOverlay");
  RegCloseKey(k);
}
static std::wstring CountText(uint64_t n) {
  return std::to_wstring(n);
}
static uint64_t ParseU64(const std::wstring &s, uint64_t d = 0) {
  try {
    size_t n = 0;
    auto v = std::stoull(s, &n);
    return n ? v : d;
  } catch (...) {
    return d;
  }
}
static double ClampScale(double v) {
  if (!std::isfinite(v))
    v = 1.0;
  return std::max(0.1, std::min(10.0, v));
}
static double PreciseScale(double v) {
  return std::round(ClampScale(v) * 100.0) / 100.0;
}
static int ClampHoverDelay(double seconds) {
  if (!std::isfinite(seconds))
    seconds = 3.0;
  seconds = std::clamp(seconds, 0.1, 60.0);
  return (int)std::lround(seconds * 10.0) * 100;
}

static void SaveConfig() {
  if (gIniPath.empty())
    return;
  IniWrite(L"General", L"MouseClicks", CountText(gMouseClicks));
  IniWrite(L"General", L"KeyClicks", CountText(gKeyClicks));
  IniWrite(L"General", L"Visible", gVisible ? L"1" : L"0");
  IniWrite(L"General", L"HoverDelayMs", std::to_wstring(gHoverDelayMs));
  IniWrite(L"General", L"HoverTransparencyPercent", std::to_wstring(gHoverTransparencyPercent));
  IniWrite(L"General", L"ItemCount", std::to_wstring(gOverlays.size()));
  for (size_t i = 0; i < gOverlays.size(); ++i) {
    Overlay &o = *gOverlays[i];
    std::wstring sec = L"Item" + std::to_wstring(i);
    IniWrite(sec.c_str(), L"Path", o.path);
    IniWrite(sec.c_str(), L"X", std::to_wstring(o.x));
    IniWrite(sec.c_str(), L"Y", std::to_wstring(o.y));
    IniWrite(sec.c_str(), L"GifScale", std::to_wstring(o.gifScale));
    IniWrite(sec.c_str(), L"BarScale", std::to_wstring(o.barScale));
    IniWrite(sec.c_str(), L"BarColor", ColorHex(o.barColor));
    IniWrite(sec.c_str(), L"BorderColor", ColorHex(o.borderColor));
    IniWrite(sec.c_str(), L"ShowBar", o.showBar ? L"1" : L"0");
    IniWrite(sec.c_str(), L"Locked", o.locked ? L"1" : L"0");
  }
  for (size_t i = gOverlays.size(); i < 64; ++i) {
    std::wstring sec = L"Item" + std::to_wstring(i);
    WritePrivateProfileStringW(sec.c_str(), nullptr, nullptr, gIniPath.c_str());
  }
}
static void LoadConfig() {
  gAppData = AppDataRoot();
  EnsureDirectory(gAppData);
  EnsureDirectory(gAppData + L"\\Presets");
  gIniPath = gAppData + L"\\settings.ini";
  gMouseClicks = ParseU64(IniRead(L"General", L"MouseClicks"));
  gKeyClicks = ParseU64(IniRead(L"General", L"KeyClicks"));
  gVisible = IniRead(L"General", L"Visible", L"1") != L"0";
  gHoverDelayMs = (int)std::clamp<uint64_t>(
      ParseU64(IniRead(L"General", L"HoverDelayMs", L"3000"), 3000), 100, 60000);
  gHoverTransparencyPercent = (int)std::clamp<uint64_t>(
      ParseU64(IniRead(L"General", L"HoverTransparencyPercent", L"50"), 50), 0, 95);
  int count = (int)std::min<uint64_t>(64, ParseU64(IniRead(L"General", L"ItemCount")));
  for (int i = 0; i < count; ++i) {
    std::wstring sec = L"Item" + std::to_wstring(i), path = IniRead(sec.c_str(), L"Path");
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
      continue;
    auto o = std::make_unique<Overlay>();
    o->path = path;
    o->x = _wtoi(IniRead(sec.c_str(), L"X", L"90").c_str());
    o->y = _wtoi(IniRead(sec.c_str(), L"Y", L"90").c_str());
    o->gifScale = PreciseScale(_wtof(IniRead(sec.c_str(), L"GifScale", L"1").c_str()));
    o->barScale = PreciseScale(_wtof(IniRead(sec.c_str(), L"BarScale", L"1").c_str()));
    o->barColor = ParseColor(IniRead(sec.c_str(), L"BarColor", L"#181B22"), RGB(24, 27, 34));
    o->borderColor =
        ParseColor(IniRead(sec.c_str(), L"BorderColor", L"#EEF2F8"), RGB(238, 242, 248));
    o->showBar = IniRead(sec.c_str(), L"ShowBar", L"1") != L"0";
    o->locked = IniRead(sec.c_str(), L"Locked", L"0") != L"0";
    gOverlays.push_back(std::move(o));
  }
  if (!gOverlays.empty())
    gSelected = gOverlays.front().get();
  LoadToken();
}
static REAL CounterSystemFontSize() {
  static REAL size = []() -> REAL {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0)) {
      int height = metrics.lfMessageFont.lfHeight;
      if (height < 0)
        height = -height;
      if (height > 0)
        return (REAL)std::max(16, height);
    }
    return 17.0f;
  }();
  return size;
}
struct CounterBarMetrics {
  int width = 0, height = 0, paddingX = 0, paddingY = 0;
  REAL fontSize = 0;
};
static CounterBarMetrics GetCounterBarMetrics(const Overlay *o) {
  CounterBarMetrics m;
  double scale = ClampScale(o ? o->barScale : 1.0);
  m.fontSize = CounterSystemFontSize();
  m.paddingX = std::max(8, (int)std::lround(10.0 * scale));
  m.paddingY = std::max(4, (int)std::lround(6.0 * scale));
  int baseHeight = std::max(40, (int)std::ceil((double)m.fontSize * 2.5));
  int minHeight = std::max((int)std::ceil((double)m.fontSize + 2 * m.paddingY),
                           (int)std::ceil((double)m.fontSize * 1.6));
  m.height = std::max(minHeight, (int)std::lround(baseHeight * scale));
  size_t digits = CountText(gMouseClicks + gKeyClicks).size();
  int textWidth = (int)std::ceil(digits * (double)m.fontSize * 0.64);
  m.width = std::max(m.height * 5, textWidth + 2 * m.paddingX);
  return m;
}
static void GetOverlaySize(const Overlay *o, int &w, int &h, int &gw, int &gh, int &bh) {
  gw = 180;
  gh = 150;
  if (o && o->image) {
    gw = std::max(1, (int)std::lround(o->image->GetWidth() * o->gifScale));
    gh = std::max(1, (int)std::lround(o->image->GetHeight() * o->gifScale));
  }
  CounterBarMetrics bar = o && o->showBar ? GetCounterBarMetrics(o) : CounterBarMetrics{};
  bh = bar.height;
  int gap = o && o->showBar ? std::max(1, (int)std::lround(5.0 * o->barScale)) : 0;
  w = std::max(gw, bar.width);
  h = gh + bh + gap;
  w = std::max(1, std::min(w, 9000));
  h = std::max(1, std::min(h, 9000));
}
static std::wstring OverlayLabel() {
  return CountText(gMouseClicks + gKeyClicks);
}
static void RenderOverlay(Overlay *o) {
  if (!o || !o->hwnd || !IsWindowVisible(o->hwnd))
    return;
  int w = 1, h = 1, gw = 1, gh = 1, bh = 0;
  GetOverlaySize(o, w, h, gw, gh, bh);
  HDC screen = GetDC(nullptr);
  if (!screen)
    return;
  HDC mem = CreateCompatibleDC(screen);
  if (!mem) {
    ReleaseDC(nullptr, screen);
    return;
  }
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = w;
  bi.bmiHeader.biHeight = -h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  void *bits = nullptr;
  HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!bmp || !bits) {
    if (bmp)
      DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return;
  }
  HGDIOBJ old = SelectObject(mem, bmp);
  memset(bits, 0, (size_t)w * h * 4);
  {
    Graphics g(mem);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(Color(0, 0, 0, 0));
    int imageX = (w - gw) / 2;
    if (o->image)
      g.DrawImage(o->image.get(), Rect(imageX, 0, gw, gh));
    if (o->showBar && bh > 0) {
      CounterBarMetrics bar = GetCounterBarMetrics(o);
      int gap = std::max(1, (int)std::lround(5.0 * o->barScale)), bw = bar.width, x = (w - bw) / 2,
          y = gh + gap;
      BYTE r = GetRValue(o->barColor), gg = GetGValue(o->barColor), b = GetBValue(o->barColor),
           lum = (BYTE)((299u * r + 587u * gg + 114u * b) / 1000u);
      SolidBrush fill(Color(236, r, gg, b));
      g.FillRectangle(&fill, (REAL)x, (REAL)y, (REAL)bw, (REAL)bh);
      Pen pen(Color(255, GetRValue(o->borderColor), GetGValue(o->borderColor),
                    GetBValue(o->borderColor)),
              (REAL)std::max(1.0, std::min(5.0, o->barScale)));
      g.DrawRectangle(&pen, (REAL)x, (REAL)y, (REAL)std::max(1, bw - 1), (REAL)std::max(1, bh - 1));
      FontFamily fam(L"Segoe UI");
      Font font(&fam, bar.fontSize, FontStyleBold, UnitPixel);
      SolidBrush text(lum > 150 ? Color(255, 28, 30, 36) : Color(255, 248, 250, 253));
      StringFormat fmt;
      fmt.SetAlignment(StringAlignmentCenter);
      fmt.SetLineAlignment(StringAlignmentCenter);
      fmt.SetTrimming(StringTrimmingEllipsisCharacter);
      RectF layout((REAL)(x + bar.paddingX), (REAL)(y + bar.paddingY),
                   (REAL)std::max(1, bw - 2 * bar.paddingX),
                   (REAL)std::max(1, bh - 2 * bar.paddingY));
      std::wstring label = OverlayLabel();
      g.DrawString(label.c_str(), (INT)label.size(), &font, layout, &fmt, &text);
    }
  }
  POINT dst{0, 0};
  RECT wr{};
  GetWindowRect(o->hwnd, &wr);
  dst.x = wr.left;
  dst.y = wr.top;
  SIZE sz{w, h};
  POINT src{0, 0};
  int visiblePercent = o->fadeActive ? 100 - gHoverTransparencyPercent : 100;
  BYTE globalAlpha = (BYTE)std::lround(255.0 * visiblePercent / 100.0);
  BLENDFUNCTION blend{AC_SRC_OVER, 0, globalAlpha, AC_SRC_ALPHA};
  UpdateLayeredWindow(o->hwnd, screen, &dst, &sz, mem, &src, 0, &blend, ULW_ALPHA);
  SelectObject(mem, old);
  DeleteObject(bmp);
  DeleteDC(mem);
  ReleaseDC(nullptr, screen);
}
static void SetupGif(Overlay *o) {
  if (!o || o->path.empty())
    return;
  std::unique_ptr<Image> img(Image::FromFile(o->path.c_str(), FALSE));
  if (!img || img->GetLastStatus() != Ok || !img->GetWidth() || !img->GetHeight())
    return;
  o->image = std::move(img);
  o->frameCount = 1;
  o->frameIndex = 0;
  o->frameDelays.clear();
  UINT n = o->image->GetFrameDimensionsCount();
  if (n > 0 && n < 16) {
    std::vector<GUID> d(n);
    o->image->GetFrameDimensionsList(d.data(), n);
    for (UINT i = 0; i < n; ++i)
      if (IsEqualGUID(d[i], FrameDimensionTime)) {
        o->frameDimension = d[i];
        o->frameCount = std::max(1u, o->image->GetFrameCount(&o->frameDimension));
        break;
      }
  }
  if (o->frameCount > 1) {
    UINT sz = o->image->GetPropertyItemSize(PropertyTagFrameDelay);
    if (sz > 0 && sz < 1024 * 1024) {
      std::vector<BYTE> b(sz);
      PropertyItem *pi = (PropertyItem *)b.data();
      if (o->image->GetPropertyItem(PropertyTagFrameDelay, sz, pi) == Ok && pi->value &&
          pi->length >= sizeof(UINT)) {
        UINT nDelay = pi->length / sizeof(UINT);
        const UINT *d = (const UINT *)pi->value;
        for (UINT i = 0; i < o->frameCount; ++i) {
          UINT ms = d[std::min(i, nDelay - 1)] * 10;
          o->frameDelays.push_back(std::max(20u, std::min(2000u, ms ? ms : 100u)));
        }
      }
    }
    if (o->frameDelays.empty())
      o->frameDelays.assign(o->frameCount, 100);
    o->image->SelectActiveFrame(&o->frameDimension, 0);
  }
}
static void UpdateOverlayInputMode(Overlay *o) {
  if (!o || !o->hwnd)
    return;
  LONG_PTR style = GetWindowLongPtrW(o->hwnd, GWL_EXSTYLE);
  bool passThrough = o->fadeActive;
  LONG_PTR updated =
      passThrough ? (style | WS_EX_TRANSPARENT) : (style & ~(LONG_PTR)WS_EX_TRANSPARENT);
  if (updated != style) {
    SetWindowLongPtrW(o->hwnd, GWL_EXSTYLE, updated);
    SetWindowPos(o->hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  }
}
static void UpdateOverlayWindow(Overlay *o) {
  if (!o || !o->hwnd)
    return;
  UpdateOverlayInputMode(o);
  int w = 1, h = 1, gw = 1, gh = 1, bh = 0;
  GetOverlaySize(o, w, h, gw, gh, bh);
  UINT flags = SWP_NOACTIVATE | (gVisible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
  SetWindowPos(o->hwnd, HWND_TOPMOST, o->x, o->y, w, h, flags);
  RenderOverlay(o);
}
static LRESULT CALLBACK OverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  Overlay *o = (Overlay *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
  if (msg == WM_NCCREATE) {
    CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
    o = (Overlay *)cs->lpCreateParams;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)o);
  }
  switch (msg) {
  case WM_CREATE:
    if (o && o->frameCount > 1)
      SetTimer(hwnd, 1, o->frameDelays.empty() ? 100 : o->frameDelays[0], nullptr);
    return 0;
  case WM_TIMER:
    if (o && o->frameCount > 1 && o->image) {
      o->frameIndex = (o->frameIndex + 1) % o->frameCount;
      o->image->SelectActiveFrame(&o->frameDimension, o->frameIndex);
      SetTimer(hwnd, 1, o->frameDelays.empty() ? 100 : o->frameDelays[o->frameIndex], nullptr);
      RenderOverlay(o);
    }
    return 0;
  case WM_PAINT: {
    PAINTSTRUCT ps{};
    BeginPaint(hwnd, &ps);
    EndPaint(hwnd, &ps);
    RenderOverlay(o);
    return 0;
  }
  case WM_NCHITTEST:
    return o && !o->fadeActive ? HTCLIENT : HTTRANSPARENT;
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_LBUTTONDOWN:
    if (o && !o->locked && !o->fadeActive) {
      o->dragging = true;
      ReleaseCapture();
      SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
    return 0;
  case WM_LBUTTONUP:
    if (o)
      o->dragging = false;
    return 0;
  case WM_MOVE:
    if (o) {
      RECT r{};
      GetWindowRect(hwnd, &r);
      o->x = r.left;
      o->y = r.top;
    }
    return 0;
  case WM_EXITSIZEMOVE:
    if (o) {
      RECT r{};
      GetWindowRect(hwnd, &r);
      o->x = r.left;
      o->y = r.top;
      o->dragging = false;
      if (o->hovering)
        o->hoverStartMs = GetTickCount64();
      SaveConfig();
    }
    return 0;
  case WM_DISPLAYCHANGE:
    if (o)
      UpdateOverlayWindow(o);
    return 0;
  case WM_DESTROY:
    KillTimer(hwnd, 1);
    return 0;
  case WM_NCDESTROY:
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    return DefWindowProcW(hwnd, msg, wp, lp);
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}
static bool CreateOverlayWindow(Overlay *o) {
  if (!o)
    return false;
  SetupGif(o);
  if (!o->image)
    return false;
  int w = 1, h = 1, gw = 1, gh = 1, bh = 0;
  GetOverlaySize(o, w, h, gw, gh, bh);
  o->hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            OVERLAY_CLASS, L"", WS_POPUP, o->x, o->y, w, h, nullptr, nullptr,
                            gInstance, o);
  if (!o->hwnd)
    return false;
  if (!gVisible)
    ShowWindow(o->hwnd, SW_HIDE);
  else
    ShowWindow(o->hwnd, SW_SHOWNOACTIVATE);
  UpdateOverlayWindow(o);
  return true;
}
static void RefreshSettingsList();
static void RefreshSettingsCounters();
static void ShowSettings();
static void ShowLibrary();
static void OpenGifPicker();
static bool AddGif(const std::wstring &path, COLORREF fill = RGB(24, 27, 34),
                   COLORREF border = RGB(238, 242, 248), double barScale = 1.0,
                   double gifScale = 1.0) {
  if (gOverlays.size() >= 64) {
    MessageBoxW(gMain, L"Достигнут лимит: можно разместить до 64 GIF одновременно.", APP_TITLE, 0);
    return false;
  }
  if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
    return false;
  auto o = std::make_unique<Overlay>();
  o->path = path;
  o->barColor = fill;
  o->borderColor = border;
  o->barScale = ClampScale(barScale);
  o->gifScale = ClampScale(gifScale);
  o->x = GetSystemMetrics(SM_XVIRTUALSCREEN) + 70 + (int)(gOverlays.size() % 8) * 34;
  o->y = GetSystemMetrics(SM_YVIRTUALSCREEN) + 90 + (int)(gOverlays.size() % 8) * 34;
  Overlay *raw = o.get();
  gOverlays.push_back(std::move(o));
  if (!CreateOverlayWindow(raw)) {
    gOverlays.pop_back();
    MessageBoxW(gMain,
                L"Не удалось открыть GIF. Убедитесь, что файл является корректной анимацией GIF.",
                APP_TITLE, 0);
    return false;
  }
  gSelected = raw;
  SaveConfig();
  RefreshSettingsList();
  RefreshSettingsCounters();
  return true;
}
static void RemoveSelectedGif() {
  if (!gSelected)
    return;
  if (MessageBoxW(gSettings, L"Удалить выбранную GIF с экрана? Файл на диске не удаляется.",
                  APP_TITLE, MB_YESNO | 0) != IDYES)
    return;
  Overlay *t = gSelected;
  if (t->hwnd)
    DestroyWindow(t->hwnd);
  auto it = std::find_if(gOverlays.begin(), gOverlays.end(),
                         [t](const std::unique_ptr<Overlay> &p) { return p.get() == t; });
  if (it != gOverlays.end())
    gOverlays.erase(it);
  gSelected = gOverlays.empty() ? nullptr : gOverlays.front().get();
  SaveConfig();
  RefreshSettingsList();
}
static void OpenGifPicker() {
  wchar_t file[MAX_PATH]{};
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = gSettings ? gSettings : gMain;
  ofn.lpstrFilter = L"GIF-анимация (*.gif)\0*.gif\0Все файлы (*.*)\0*.*\0\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_HIDEREADONLY;
  ofn.lpstrTitle = L"Добавить GIF на экран";
  if (GetOpenFileNameW(&ofn))
    AddGif(file);
}
static void SetVisible(bool v) {
  gVisible = v;
  for (auto &o : gOverlays)
    if (o->hwnd) {
      if (v) {
        ShowWindow(o->hwnd, SW_SHOWNOACTIVATE);
        UpdateOverlayWindow(o.get());
      } else
        ShowWindow(o->hwnd, SW_HIDE);
    }
  SaveConfig();
}
static void ToggleVisible() {
  SetVisible(!gVisible);
}
static void CreateUiFont() {
  if (gFont)
    DeleteObject(gFont);
  if (gBoldFont)
    DeleteObject(gBoldFont);
  gFont =
      CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
  gBoldFont = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}
static HWND CreateCtl(HWND p, const wchar_t *cls, const wchar_t *txt, DWORD style, int x, int y,
                      int w, int h, int id) {
  HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, h, p,
                           (HMENU)(INT_PTR)id, gInstance, nullptr);
  if (c && gFont)
    SendMessageW(c, WM_SETFONT, (WPARAM)gFont, TRUE);
  return c;
}
static HWND CreateSectionHeader(HWND parent, const wchar_t *text, int x, int y, int width) {
  HWND h = CreateCtl(parent, L"STATIC", text, SS_LEFT, x, y, width, 24, 0);
  if (h && gBoldFont)
    SendMessageW(h, WM_SETFONT, (WPARAM)gBoldFont, TRUE);
  return h;
}
static void ShowTrayMenu() {
  HMENU menu = CreatePopupMenu();
  if (!menu)
    return;
  AppendMenuW(menu, MF_STRING, ID_TRAY_ADD, L"Добавить GIF…");
  AppendMenuW(menu, MF_STRING, ID_TRAY_SETTINGS, L"Настройки");
  AppendMenuW(menu, MF_STRING, ID_TRAY_LIBRARY, L"Библиотека пресетов");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING | (gVisible ? MF_CHECKED : 0), ID_TRAY_TOGGLE,
              gVisible ? L"Скрыть GIF" : L"Показать GIF");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Выход");
  POINT point{};
  GetCursorPos(&point);
  if (gMain)
    SetForegroundWindow(gMain);
  TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, point.x, point.y, 0, gMain, nullptr);
  DestroyMenu(menu);
  if (gMain)
    PostMessageW(gMain, WM_NULL, 0, 0);
}
static void DrawOwnerButton(const DRAWITEMSTRUCT *d) {
  if (!d || !d->hDC)
    return;
  RECT r = d->rcItem;
  bool sel = (d->itemState & ODS_SELECTED) != 0, disabled = (d->itemState & ODS_DISABLED) != 0;
  COLORREF bg = gDark ? RGB(48, 51, 59) : RGB(232, 235, 241),
           fg = gDark ? RGB(238, 240, 244) : RGB(36, 40, 48),
           edge = gDark ? RGB(78, 82, 91) : RGB(199, 204, 213);
  if (sel)
    bg = gDark ? RGB(64, 69, 80) : RGB(216, 223, 233);
  int id = (int)d->CtlID;
  if (id == IDC_COLOR_BAR && gSelected)
    bg = gSelected->barColor;
  else if (id == IDC_COLOR_BORDER && gSelected)
    bg = gSelected->borderColor;
  else if (id == IDC_PRESET_BLACK)
    bg = RGB(25, 27, 32);
  else if (id == IDC_PRESET_WHITE)
    bg = RGB(246, 247, 249);
  else if (id == IDC_PRESET_PINK)
    bg = RGB(246, 202, 214);
  HBRUSH b = CreateSolidBrush(bg);
  FillRect(d->hDC, &r, b);
  DeleteObject(b);
  HPEN p = CreatePen(PS_SOLID, 1, edge);
  HGDIOBJ op = SelectObject(d->hDC, p), ob = SelectObject(d->hDC, GetStockObject(HOLLOW_BRUSH));
  RoundRect(d->hDC, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1, 8, 8);
  SelectObject(d->hDC, op);
  SelectObject(d->hDC, ob);
  DeleteObject(p);
  if (id == IDC_PRESET_BLACK)
    fg = RGB(245, 245, 248);
  else if (id == IDC_PRESET_WHITE || id == IDC_PRESET_PINK)
    fg = RGB(40, 38, 42);
  if ((id == IDC_COLOR_BAR || id == IDC_COLOR_BORDER) && gSelected) {
    int lum = (299 * GetRValue(bg) + 587 * GetGValue(bg) + 114 * GetBValue(bg)) / 1000;
    fg = lum > 150 ? RGB(28, 30, 36) : RGB(248, 250, 253);
  }
  if (disabled)
    fg = gDark ? RGB(135, 139, 148) : RGB(145, 150, 159);
  SetBkMode(d->hDC, TRANSPARENT);
  SetTextColor(d->hDC, fg);
  HFONT old = (HFONT)SelectObject(d->hDC, gFont);
  wchar_t text[256]{};
  GetWindowTextW(d->hwndItem, text, ARRAYSIZE(text));
  DrawTextW(d->hDC, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  SelectObject(d->hDC, old);
  if (d->itemState & ODS_FOCUS)
    DrawFocusRect(d->hDC, &r);
}
static void ApplyChildFonts(HWND h) {
  EnumChildWindows(
      h,
      [](HWND c, LPARAM) -> BOOL {
        SendMessageW(c, WM_SETFONT, (WPARAM)gFont, TRUE);
        return TRUE;
      },
      0);
}
static std::wstring ScaleText(double value) {
  wchar_t buffer[24]{};
  swprintf(buffer, ARRAYSIZE(buffer), L"%.2f", value);
  return buffer;
}
static double ReadDecimalEdit(HWND h, int id, double fallback) {
  int length = GetWindowTextLengthW(GetDlgItem(h, id));
  if (length <= 0 || length > 64)
    return fallback;
  std::wstring text(length + 1, L'\0');
  GetDlgItemTextW(h, id, text.data(), length + 1);
  text.resize(length);
  std::replace(text.begin(), text.end(), L',', L'.');
  wchar_t *end = nullptr;
  double value = std::wcstod(text.c_str(), &end);
  if (end == text.c_str() || !std::isfinite(value))
    return fallback;
  return value;
}
static std::wstring HoverDelayText() {
  wchar_t buffer[24]{};
  swprintf(buffer, ARRAYSIZE(buffer), L"%.1f", gHoverDelayMs / 1000.0);
  return buffer;
}
static void UpdateHoverSettingsControls(HWND h) {
  HWND delay = GetDlgItem(h, IDC_HOVER_DELAY_EDIT);
  if (delay && GetFocus() != delay)
    SetWindowTextW(delay, HoverDelayText().c_str());
  HWND transparency = GetDlgItem(h, IDC_HOVER_TRANSPARENCY_EDIT);
  if (transparency && GetFocus() != transparency)
    SetWindowTextW(transparency, std::to_wstring(gHoverTransparencyPercent).c_str());
}
static void UpdateSelectedControls(HWND h) {
  if (!h)
    return;
  bool has = gSelected != nullptr;
  for (int id : {IDC_REMOVE, IDC_GIF_SCALE, IDC_BAR_SCALE, IDC_GIF_SCALE_EDIT, IDC_BAR_SCALE_EDIT,
                 IDC_TOOLBAR, IDC_LOCK_POSITION, IDC_COLOR_BAR, IDC_COLOR_BORDER, IDC_PRESET_BLACK,
                 IDC_PRESET_WHITE, IDC_PRESET_PINK}) {
    HWND c = GetDlgItem(h, id);
    if (c)
      EnableWindow(c, has);
  }
  if (has) {
    SendDlgItemMessageW(h, IDC_GIF_SCALE, TBM_SETPOS, TRUE,
                        (LPARAM)std::lround(gSelected->gifScale * 100));
    SendDlgItemMessageW(h, IDC_BAR_SCALE, TBM_SETPOS, TRUE,
                        (LPARAM)std::lround(gSelected->barScale * 100));
    if (GetFocus() != GetDlgItem(h, IDC_GIF_SCALE_EDIT))
      SetDlgItemTextW(h, IDC_GIF_SCALE_EDIT, ScaleText(gSelected->gifScale).c_str());
    if (GetFocus() != GetDlgItem(h, IDC_BAR_SCALE_EDIT))
      SetDlgItemTextW(h, IDC_BAR_SCALE_EDIT, ScaleText(gSelected->barScale).c_str());
    SendDlgItemMessageW(h, IDC_TOOLBAR, BM_SETCHECK,
                        gSelected->showBar ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(h, IDC_LOCK_POSITION, BM_SETCHECK,
                        gSelected->locked ? BST_CHECKED : BST_UNCHECKED, 0);
    SetDlgItemTextW(h, IDC_GIF_SCALE_LABEL, (L"GIF: ×" + ScaleText(gSelected->gifScale)).c_str());
    SetDlgItemTextW(h, IDC_BAR_SCALE_LABEL,
                    (L"Панель: ×" + ScaleText(gSelected->barScale) + L" · шрифт фикс.").c_str());
  } else {
    SetDlgItemTextW(h, IDC_GIF_SCALE_LABEL, L"GIF: —");
    SetDlgItemTextW(h, IDC_BAR_SCALE_LABEL, L"Панель: — · шрифт фикс.");
    if (GetFocus() != GetDlgItem(h, IDC_GIF_SCALE_EDIT))
      SetDlgItemTextW(h, IDC_GIF_SCALE_EDIT, L"1.00");
    if (GetFocus() != GetDlgItem(h, IDC_BAR_SCALE_EDIT))
      SetDlgItemTextW(h, IDC_BAR_SCALE_EDIT, L"1.00");
  }
  HWND c = GetDlgItem(h, IDC_COLOR_BAR);
  if (c)
    InvalidateRect(c, nullptr, TRUE);
  c = GetDlgItem(h, IDC_COLOR_BORDER);
  if (c)
    InvalidateRect(c, nullptr, TRUE);
}
static void CommitScaleEdit(HWND h, int id) {
  if (!gSelected)
    return;
  if (id == IDC_GIF_SCALE_EDIT)
    gSelected->gifScale = PreciseScale(ReadDecimalEdit(h, id, gSelected->gifScale));
  else
    gSelected->barScale = PreciseScale(ReadDecimalEdit(h, id, gSelected->barScale));
  UpdateOverlayWindow(gSelected);
  UpdateSelectedControls(h);
  SaveConfig();
}
static void CommitHoverEdit(HWND h, int id) {
  if (id == IDC_HOVER_DELAY_EDIT) {
    gHoverDelayMs = ClampHoverDelay(ReadDecimalEdit(h, id, gHoverDelayMs / 1000.0));
  } else {
    int value = (int)std::lround(ReadDecimalEdit(h, id, gHoverTransparencyPercent));
    gHoverTransparencyPercent = std::clamp(value, 0, 95);
    for (auto &o : gOverlays)
      if (o->fadeActive)
        RenderOverlay(o.get());
  }
  SaveConfig();
  UpdateHoverSettingsControls(h);
}
static void RefreshSettingsList() {
  if (!gSettings || !IsWindow(gSettings))
    return;
  HWND l = GetDlgItem(gSettings, IDC_ITEMS);
  SendMessageW(l, LB_RESETCONTENT, 0, 0);
  int sel = -1;
  for (size_t i = 0; i < gOverlays.size(); ++i) {
    Overlay *o = gOverlays[i].get();
    int n = (int)SendMessageW(l, LB_ADDSTRING, 0, (LPARAM)BaseName(o->path).c_str());
    SendMessageW(l, LB_SETITEMDATA, n, (LPARAM)o);
    if (o == gSelected)
      sel = n;
  }
  if (sel < 0 && !gOverlays.empty()) {
    gSelected = gOverlays.front().get();
    sel = 0;
  }
  if (sel >= 0)
    SendMessageW(l, LB_SETCURSEL, sel, 0);
  UpdateSelectedControls(gSettings);
}
static void RefreshSettingsCounters() {
  if (!gSettings || !IsWindow(gSettings))
    return;
  SetDlgItemTextW(gSettings, IDC_MOUSE_COUNT, (L"Мышь: " + CountText(gMouseClicks)).c_str());
  SetDlgItemTextW(gSettings, IDC_KEY_COUNT, (L"Клавиши: " + CountText(gKeyClicks)).c_str());
  SetDlgItemTextW(gSettings, IDC_TOTAL_COUNT,
                  (L"Всего: " + CountText(gMouseClicks + gKeyClicks)).c_str());
}
static void CenterWindow(HWND h, int w, int ht) {
  RECT r{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
  SetWindowPos(h, nullptr, r.left + (r.right - r.left - w) / 2, r.top + (r.bottom - r.top - ht) / 2,
               w, ht, SWP_NOZORDER | SWP_NOACTIVATE);
}
static LRESULT CALLBACK SettingsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case WM_GETICON:
    return 0;
  case WM_CREATE: {
    SetThemeResources();
    CreateCtl(h, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_HASSTRINGS, 20, 48, 336,
              128, IDC_ITEMS);
    CreateCtl(h, L"BUTTON", L"Добавить GIF…", BS_OWNERDRAW, 20, 184, 162, 34, IDC_ADD);
    CreateCtl(h, L"BUTTON", L"Удалить", BS_OWNERDRAW, 194, 184, 162, 34, IDC_REMOVE);
    CreateCtl(h, L"BUTTON", L"Закрепить GIF", BS_AUTOCHECKBOX, 20, 226, 336, 26, IDC_LOCK_POSITION);
    CreateCtl(h, L"STATIC", L"GIF: ×1.00", SS_LEFT, 20, 292, 245, 22, IDC_GIF_SCALE_LABEL);
    CreateCtl(h, L"EDIT", L"1.00", WS_BORDER | ES_AUTOHSCROLL | ES_RIGHT, 276, 289, 80, 26,
              IDC_GIF_SCALE_EDIT);
    HWND gifScale = CreateCtl(h, TRACKBAR_CLASSW, L"", TBS_AUTOTICKS | TBS_NOTICKS, 20, 319, 336,
                              28, IDC_GIF_SCALE);
    SendMessageW(gifScale, TBM_SETRANGE, TRUE, MAKELONG(10, 1000));
    SendMessageW(gifScale, TBM_SETPAGESIZE, 0, 25);
    CreateCtl(h, L"STATIC", L"Панель: ×1.00 · шрифт фикс.", SS_LEFT, 20, 356, 245, 22,
              IDC_BAR_SCALE_LABEL);
    CreateCtl(h, L"EDIT", L"1.00", WS_BORDER | ES_AUTOHSCROLL | ES_RIGHT, 276, 353, 80, 26,
              IDC_BAR_SCALE_EDIT);
    HWND barScale = CreateCtl(h, TRACKBAR_CLASSW, L"", TBS_AUTOTICKS | TBS_NOTICKS, 20, 383, 336,
                              28, IDC_BAR_SCALE);
    SendMessageW(barScale, TBM_SETRANGE, TRUE, MAKELONG(10, 1000));
    SendMessageW(barScale, TBM_SETPAGESIZE, 0, 25);
    CreateCtl(h, L"BUTTON", L"Показывать счётчик", BS_AUTOCHECKBOX, 20, 420, 336, 26, IDC_TOOLBAR);
    CreateCtl(h, L"BUTTON", L"Заливка", BS_OWNERDRAW, 20, 454, 162, 34, IDC_COLOR_BAR);
    CreateCtl(h, L"BUTTON", L"Обводка", BS_OWNERDRAW, 194, 454, 162, 34, IDC_COLOR_BORDER);
    CreateCtl(h, L"BUTTON", L"Чёрный", BS_OWNERDRAW, 20, 520, 100, 32, IDC_PRESET_BLACK);
    CreateCtl(h, L"BUTTON", L"Белый", BS_OWNERDRAW, 128, 520, 100, 32, IDC_PRESET_WHITE);
    CreateCtl(h, L"BUTTON", L"Розовый", BS_OWNERDRAW, 236, 520, 120, 32, IDC_PRESET_PINK);

    CreateCtl(h, L"STATIC", L"Мышь: 0", SS_LEFT, 382, 50, 338, 22, IDC_MOUSE_COUNT);
    CreateCtl(h, L"STATIC", L"Клавиши: 0", SS_LEFT, 382, 76, 338, 22, IDC_KEY_COUNT);
    CreateCtl(h, L"STATIC", L"Всего: 0", SS_LEFT, 382, 102, 338, 22, IDC_TOTAL_COUNT);
    CreateCtl(h, L"BUTTON", L"Сбросить", BS_OWNERDRAW, 382, 132, 170, 34, IDC_RESET);
    CreateCtl(h, L"STATIC", L"Задержка, с", SS_LEFT, 382, 224, 180, 24, 0);
    CreateCtl(h, L"EDIT", L"3.0", WS_BORDER | ES_AUTOHSCROLL | ES_RIGHT, 590, 220, 78, 26,
              IDC_HOVER_DELAY_EDIT);
    CreateCtl(h, L"STATIC", L"Прозрачность, %", SS_LEFT, 382, 258, 180, 24, 0);
    CreateCtl(h, L"EDIT", L"50", WS_BORDER | ES_AUTOHSCROLL | ES_RIGHT, 590, 254, 78, 26,
              IDC_HOVER_TRANSPARENCY_EDIT);
    CreateCtl(h, L"STATIC",
              L"После задержки GIF пропускает клики. Ctrl + перетаскивание — переместить.", SS_LEFT,
              382, 290, 338, 46, 0);
    CreateCtl(h, L"BUTTON", L"Автозапуск", BS_AUTOCHECKBOX, 382, 392, 338, 26, IDC_AUTOSTART);
    CreateCtl(h, L"BUTTON", L"Библиотека пресетов", BS_OWNERDRAW, 382, 426, 190, 34,
              IDC_OPEN_LIBRARY);
    CreateCtl(h, L"STATIC", L"Alt+Shift+M — настройки", SS_LEFT, 382, 478, 338, 24, 0);
    CreateCtl(h, L"STATIC", L"Alt+Shift+O — показать / скрыть GIF", SS_LEFT, 382, 502, 338, 24, 0);
    CreateCtl(h, L"STATIC", L"Светлая / тёмная тема — как в Windows", SS_LEFT, 382, 526, 338, 24,
              0);
    ApplyChildFonts(h);
    CreateSectionHeader(h, L"GIF на экране", 20, 16, 336);
    CreateSectionHeader(h, L"Счётчики", 382, 16, 338);
    CreateSectionHeader(h, L"Наведение", 382, 190, 338);
    CreateSectionHeader(h, L"Приложение", 382, 358, 338);
    CreateSectionHeader(h, L"Размеры и цвет", 20, 264, 336);
    CreateSectionHeader(h, L"Цветовые пресеты", 20, 493, 336);
    SendDlgItemMessageW(h, IDC_AUTOSTART, BM_SETCHECK, IsAutoStart() ? BST_CHECKED : BST_UNCHECKED,
                        0);
    SetTimer(h, TIMER_SETTINGS, 500, nullptr);
    UpdateHoverSettingsControls(h);
    RefreshSettingsList();
    RefreshSettingsCounters();
    return 0;
  }
  case WM_ERASEBKGND: {
    RECT r{};
    GetClientRect(h, &r);
    FillRect((HDC)w, &r, gBackgroundBrush);
    return 1;
  }
  case WM_CTLCOLORSTATIC: {
    HDC d = (HDC)w;
    SetTextColor(d, gDark ? RGB(235, 237, 242) : RGB(35, 39, 47));
    SetBkColor(d, gDark ? RGB(31, 33, 38) : RGB(247, 248, 251));
    return (LRESULT)gBackgroundBrush;
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX: {
    HDC d = (HDC)w;
    SetTextColor(d, gDark ? RGB(239, 241, 245) : RGB(31, 35, 43));
    SetBkColor(d, gDark ? RGB(42, 45, 52) : RGB(255, 255, 255));
    static HBRUSH b = nullptr;
    if (b)
      DeleteObject(b);
    b = CreateSolidBrush(gDark ? RGB(42, 45, 52) : RGB(255, 255, 255));
    return (LRESULT)b;
  }
  case WM_DRAWITEM:
    DrawOwnerButton((DRAWITEMSTRUCT *)l);
    return TRUE;
  case WM_HSCROLL: {
    if (!gSelected)
      return 0;
    HWND src = (HWND)l;
    int id = GetDlgCtrlID(src);
    if (id == IDC_GIF_SCALE)
      gSelected->gifScale = PreciseScale(SendMessageW(src, TBM_GETPOS, 0, 0) / 100.0);
    else if (id == IDC_BAR_SCALE)
      gSelected->barScale = PreciseScale(SendMessageW(src, TBM_GETPOS, 0, 0) / 100.0);
    UpdateOverlayWindow(gSelected);
    UpdateSelectedControls(h);
    SaveConfig();
    return 0;
  }
  case WM_COMMAND: {
    int id = LOWORD(w), code = HIWORD(w);
    if (id == IDC_ITEMS && code == LBN_SELCHANGE) {
      HWND list = GetDlgItem(h, IDC_ITEMS);
      int i = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
      if (i >= 0)
        gSelected = (Overlay *)SendMessageW(list, LB_GETITEMDATA, i, 0);
      UpdateSelectedControls(h);
      return 0;
    }
    if (id == IDC_ADD) {
      OpenGifPicker();
      return 0;
    }
    if (id == IDC_REMOVE) {
      RemoveSelectedGif();
      return 0;
    }
    if (id == IDC_LOCK_POSITION && code == BN_CLICKED && gSelected) {
      gSelected->locked =
          SendDlgItemMessageW(h, IDC_LOCK_POSITION, BM_GETCHECK, 0, 0) == BST_CHECKED;
      gSelected->dragging = false;
      if (gHookDragOverlay == gSelected)
        gHookDragOverlay = nullptr;
      UpdateOverlayWindow(gSelected);
      SaveConfig();
      return 0;
    }
    if (id == IDC_GIF_SCALE_EDIT && code == EN_KILLFOCUS) {
      CommitScaleEdit(h, id);
      return 0;
    }
    if (id == IDC_BAR_SCALE_EDIT && code == EN_KILLFOCUS) {
      CommitScaleEdit(h, id);
      return 0;
    }
    if ((id == IDC_HOVER_DELAY_EDIT || id == IDC_HOVER_TRANSPARENCY_EDIT) && code == EN_KILLFOCUS) {
      CommitHoverEdit(h, id);
      return 0;
    }
    if (id == IDC_TOOLBAR && gSelected) {
      gSelected->showBar = SendDlgItemMessageW(h, IDC_TOOLBAR, BM_GETCHECK, 0, 0) == BST_CHECKED;
      UpdateOverlayWindow(gSelected);
      SaveConfig();
      return 0;
    }
    if (id == IDC_AUTOSTART && code == BN_CLICKED) {
      SetAutoStart(SendDlgItemMessageW(h, IDC_AUTOSTART, BM_GETCHECK, 0, 0) == BST_CHECKED);
      return 0;
    }
    if (id == IDC_RESET) {
      if (MessageBoxW(h, L"Сбросить счётчики мыши и клавиатуры?", APP_TITLE, MB_YESNO | 0) ==
          IDYES) {
        gMouseClicks = 0;
        gKeyClicks = 0;
        SaveConfig();
        RefreshSettingsCounters();
        for (auto &o : gOverlays)
          RenderOverlay(o.get());
      }
      return 0;
    }
    if (id == IDC_COLOR_BAR || id == IDC_COLOR_BORDER) {
      if (!gSelected)
        return 0;
      CHOOSECOLORW cc{};
      cc.lStructSize = sizeof(cc);
      cc.hwndOwner = h;
      cc.lpCustColors = gCustomColors;
      cc.Flags = CC_FULLOPEN | CC_RGBINIT;
      cc.rgbResult = id == IDC_COLOR_BAR ? gSelected->barColor : gSelected->borderColor;
      if (ChooseColorW(&cc)) {
        if (id == IDC_COLOR_BAR)
          gSelected->barColor = cc.rgbResult;
        else
          gSelected->borderColor = cc.rgbResult;
        UpdateOverlayWindow(gSelected);
        SaveConfig();
        InvalidateRect(GetDlgItem(h, id), nullptr, TRUE);
      }
      return 0;
    }
    if (id == IDC_PRESET_BLACK || id == IDC_PRESET_WHITE || id == IDC_PRESET_PINK) {
      if (!gSelected)
        return 0;
      if (id == IDC_PRESET_BLACK) {
        gSelected->barColor = RGB(25, 27, 32);
        gSelected->borderColor = RGB(245, 247, 250);
      } else if (id == IDC_PRESET_WHITE) {
        gSelected->barColor = RGB(246, 247, 249);
        gSelected->borderColor = RGB(39, 43, 50);
      } else {
        gSelected->barColor = RGB(246, 202, 214);
        gSelected->borderColor = RGB(181, 91, 118);
      }
      UpdateOverlayWindow(gSelected);
      SaveConfig();
      InvalidateRect(h, nullptr, TRUE);
      return 0;
    }
    if (id == IDC_OPEN_LIBRARY) {
      ShowLibrary();
      return 0;
    }
    return 0;
  }
  case WM_TIMER:
    if (w == TIMER_SETTINGS) {
      RefreshSettingsCounters();
      UpdateHoverSettingsControls(h);
      if (gSelected)
        UpdateSelectedControls(h);
    }
    return 0;
  case WM_SETTINGCHANGE:
    SetThemeResources();
    InvalidateRect(h, nullptr, TRUE);
    return 0;
  case WM_CLOSE:
    ShowWindow(h, SW_HIDE);
    return 0;
  case WM_DESTROY:
    KillTimer(h, TIMER_SETTINGS);
    return 0;
  case WM_NCDESTROY:
    gSettings = nullptr;
    return DefWindowProcW(h, m, w, l);
  }
  return DefWindowProcW(h, m, w, l);
}

static std::wstring UrlEncode(const std::wstring &s) {
  std::string u = WideToUtf8(s);
  std::wstring o;
  const wchar_t *h = L"0123456789ABCDEF";
  for (unsigned char c : u) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
        c == '_' || c == '.' || c == '~')
      o.push_back((wchar_t)c);
    else if (c == ' ')
      o.push_back(L'+');
    else {
      o.push_back(L'%');
      o.push_back(h[c >> 4]);
      o.push_back(h[c & 15]);
    }
  }
  return o;
}
static bool HttpRequest(const wchar_t *method, const std::wstring &path,
                        const std::wstring &headers, const std::vector<BYTE> &body, DWORD &status,
                        std::vector<BYTE> &response) {
  status = 0;
  response.clear();
  HINTERNET s = WinHttpOpen(L"GIF-Overlay/1.1.3", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!s)
    return false;
  WinHttpSetTimeouts(s, 5000, 5000, 10000, 10000);
  HINTERNET c = WinHttpConnect(s, API_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0);
  if (!c) {
    WinHttpCloseHandle(s);
    return false;
  }
  HINTERNET r = WinHttpOpenRequest(c, method, path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
  if (!r) {
    WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return false;
  }
  BOOL ok = WinHttpSendRequest(r, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                               headers.empty() ? 0 : (DWORD)-1,
                               body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(),
                               (DWORD)body.size(), (DWORD)body.size(), 0);
  if (ok)
    ok = WinHttpReceiveResponse(r, nullptr);
  if (ok) {
    DWORD n = sizeof(status);
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &n, WINHTTP_NO_HEADER_INDEX);
  }
  bool good = ok != FALSE;
  while (good) {
    DWORD n = 0;
    if (!WinHttpQueryDataAvailable(r, &n)) {
      good = false;
      break;
    }
    if (!n)
      break;
    if (response.size() + n > 12 * 1024 * 1024) {
      good = false;
      break;
    }
    size_t old = response.size();
    response.resize(old + n);
    DWORD got = 0;
    if (!WinHttpReadData(r, response.data() + old, n, &got)) {
      good = false;
      break;
    }
    response.resize(old + got);
    if (!got)
      break;
  }
  WinHttpCloseHandle(r);
  WinHttpCloseHandle(c);
  WinHttpCloseHandle(s);
  return good;
}
static std::wstring JsonError(const std::vector<BYTE> &d) {
  std::string s(d.begin(), d.end());
  JsonValue v = JsonParser(Utf8ToWide(s)).parse();
  const JsonValue *e = v.get(L"error");
  return e ? e->stringValue(L"Ошибка сервера") : L"Ошибка сервера";
}
struct ListResult {
  bool ok = false;
  std::wstring error;
  std::vector<Preset> presets;
};
struct OperationResult {
  bool ok = false;
  int kind = 0;
  std::wstring message;
  Preset preset;
  std::wstring path;
};
static std::wstring QueryValue(HWND h, int id) {
  int n = GetWindowTextLengthW(GetDlgItem(h, id));
  std::wstring v(n + 1, L'\0');
  GetDlgItemTextW(h, id, v.data(), n + 1);
  v.resize(n);
  return v;
}
static ListResult FetchPresetList(const std::wstring &q) {
  ListResult r;
  DWORD status = 0;
  std::vector<BYTE> d;
  std::wstring path = API_LIST_PATH;
  if (!q.empty())
    path += L"&q=" + UrlEncode(q);
  if (!HttpRequest(L"GET", path, L"", {}, status, d)) {
    r.error = L"Не удалось подключиться к серверу. Проверьте интернет и повторите.";
    return r;
  }
  std::string raw(d.begin(), d.end());
  JsonValue root = JsonParser(Utf8ToWide(raw)).parse();
  const JsonValue *success = root.get(L"success");
  if (status != 200 || !success || !success->boolValue()) {
    const JsonValue *e = root.get(L"error");
    r.error = e ? e->stringValue(L"Сервер отклонил запрос") : L"Сервер отклонил запрос";
    return r;
  }
  const JsonValue *a = root.get(L"presets");
  if (a && a->type == JsonValue::Array)
    for (const auto &v : a->array) {
      Preset p;
      const JsonValue *x;
      if ((x = v.get(L"id")))
        p.id = (int)x->numberValue();
      if ((x = v.get(L"name")))
        p.name = x->stringValue();
      if ((x = v.get(L"author")))
        p.author = x->stringValue();
      if ((x = v.get(L"description")))
        p.description = x->stringValue();
      if ((x = v.get(L"bar_color")))
        p.barHex = x->stringValue(L"#181B22");
      if ((x = v.get(L"border_color")))
        p.borderHex = x->stringValue(L"#EEF2F8");
      if ((x = v.get(L"bar_scale")))
        p.barScale = x->doubleValue(1);
      if ((x = v.get(L"gif_scale")))
        p.gifScale = x->doubleValue(1);
      if ((x = v.get(L"downloads")))
        p.downloads = x->numberValue();
      r.presets.push_back(std::move(p));
    }
  r.ok = true;
  return r;
}
static void SetLibraryStatus(const std::wstring &t) {
  if (gLibrary && IsWindow(gLibrary))
    SetDlgItemTextW(gLibrary, IDC_LIB_STATUS, t.c_str());
}
static void RefreshLibraryAsync() {
  if (!gLibrary || gApiBusy)
    return;
  gApiBusy = true;
  SetLibraryStatus(L"Загружаем общую библиотеку…");
  EnableWindow(GetDlgItem(gLibrary, IDC_LIB_REFRESH), FALSE);
  HWND h = gLibrary;
  std::wstring q = QueryValue(h, IDC_LIB_QUERY);
  std::thread([h, q]() {
    ListResult *r = new ListResult(FetchPresetList(q));
    if (!PostMessageW(h, WM_LIB_LIST_DONE, 0, (LPARAM)r))
      delete r;
  }).detach();
}
static std::wstring SafeFilename(std::wstring s) {
  for (auto &c : s)
    if (c < L' ' || wcschr(L"\\/:*?\"<>|", c))
      c = L'_';
  while (!s.empty() && (s.back() == L'.' || s.back() == L' '))
    s.pop_back();
  if (s.empty())
    s = L"GIF-Preset";
  if (s.size() > 64)
    s.resize(64);
  return s;
}
static bool WriteBytes(const std::wstring &p, const std::vector<BYTE> &d) {
  HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                         nullptr);
  if (f == INVALID_HANDLE_VALUE)
    return false;
  DWORD written = 0;
  bool ok = WriteFile(f, d.data(), (DWORD)d.size(), &written, nullptr) && written == d.size();
  CloseHandle(f);
  return ok;
}
static std::vector<BYTE> ReadBytes(const std::wstring &p) {
  std::vector<BYTE> v;
  HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE)
    return v;
  LARGE_INTEGER n{};
  if (!GetFileSizeEx(f, &n) || n.QuadPart < 0 || n.QuadPart > 8 * 1024 * 1024) {
    CloseHandle(f);
    return v;
  }
  v.resize((size_t)n.QuadPart);
  DWORD got = 0;
  bool ok = v.empty() || ReadFile(f, v.data(), (DWORD)v.size(), &got, nullptr);
  CloseHandle(f);
  if (!ok || got != v.size())
    v.clear();
  return v;
}
static void AddTextField(std::vector<BYTE> &b, const std::string &boundary, const std::string &name,
                         const std::string &value) {
  std::string h =
      "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"\r\n\r\n";
  b.insert(b.end(), h.begin(), h.end());
  b.insert(b.end(), value.begin(), value.end());
  b.push_back('\r');
  b.push_back('\n');
}
static void StartDownloadAsync(const Preset &p) {
  if (gApiBusy)
    return;
  gApiBusy = true;
  SetLibraryStatus(L"Скачиваем GIF-пресет…");
  HWND h = gLibrary;
  std::thread([h, p]() {
    OperationResult *r = new OperationResult();
    r->kind = 1;
    r->preset = p;
    DWORD status = 0;
    std::vector<BYTE> d;
    std::wstring path = L"/api/overlay_presets.php?action=download&id=" + std::to_wstring(p.id);
    bool ok = HttpRequest(L"GET", path, L"", {}, status, d);
    if (!ok || status != 200 || d.size() < 43 || !(d[0] == 'G' && d[1] == 'I' && d[2] == 'F')) {
      r->ok = false;
      r->message = L"Не удалось загрузить GIF из библиотеки.";
    } else {
      EnsureDirectory(gAppData + L"\\Presets");
      r->path =
          gAppData + L"\\Presets\\" + std::to_wstring(p.id) + L"_" + SafeFilename(p.name) + L".gif";
      r->ok = WriteBytes(r->path, d);
      r->message = r->ok ? L"Пресет скачан и добавлен на экран."
                         : L"Не удалось сохранить GIF в папке приложения.";
    }
    if (!PostMessageW(h, WM_LIB_OPERATION_DONE, 0, (LPARAM)r))
      delete r;
  }).detach();
}
static void StartUploadAsync(const std::wstring &path, const std::wstring &token,
                             const std::wstring &name, const std::wstring &desc,
                             const std::wstring &fill, const std::wstring &border, double barScale,
                             double gifScale) {
  if (gApiBusy)
    return;
  if (token.empty()) {
    MessageBoxW(gLibrary,
                L"Сначала вставьте API-токен с правом presets.write и нажмите «Сохранить токен».",
                APP_TITLE, 0);
    return;
  }
  gApiBusy = true;
  SetLibraryStatus(L"Публикуем GIF-пресет…");
  HWND h = gLibrary;
  std::thread([h, path, token, name, desc, fill, border, barScale, gifScale]() {
    OperationResult *r = new OperationResult();
    r->kind = 2;
    std::vector<BYTE> gif = ReadBytes(path);
    if (gif.size() < 43 || !(gif[0] == 'G' && gif[1] == 'I' && gif[2] == 'F')) {
      r->ok = false;
      r->message = L"Файл не является GIF-анимацией или превышает 8 МБ.";
    } else {
      std::string boundary = "----GIFOverlay" + std::to_string(GetTickCount64());
      std::vector<BYTE> body;
      AddTextField(body, boundary, "name", WideToUtf8(name));
      AddTextField(body, boundary, "description", WideToUtf8(desc));
      AddTextField(body, boundary, "bar_color", WideToUtf8(fill));
      AddTextField(body, boundary, "border_color", WideToUtf8(border));
      AddTextField(body, boundary, "bar_scale", std::to_string(barScale));
      AddTextField(body, boundary, "gif_scale", std::to_string(gifScale));
      std::string fh = "--" + boundary +
                       "\r\nContent-Disposition: form-data; name=\"gif\"; "
                       "filename=\"preset.gif\"\r\nContent-Type: image/gif\r\n\r\n";
      body.insert(body.end(), fh.begin(), fh.end());
      body.insert(body.end(), gif.begin(), gif.end());
      body.push_back('\r');
      body.push_back('\n');
      std::string end = "--" + boundary + "--\r\n";
      body.insert(body.end(), end.begin(), end.end());
      std::wstring headers = L"Content-Type: multipart/form-data; boundary=" +
                             std::wstring(boundary.begin(), boundary.end()) +
                             L"\r\nAuthorization: Bearer " + token + L"\r\n";
      DWORD status = 0;
      std::vector<BYTE> resp;
      bool ok = HttpRequest(L"POST", L"/api/overlay_presets.php?action=publish", headers, body,
                            status, resp);
      if (ok && status == 200) {
        std::string raw(resp.begin(), resp.end());
        JsonValue root = JsonParser(Utf8ToWide(raw)).parse();
        const JsonValue *s = root.get(L"success");
        r->ok = s && s->boolValue();
        r->message = r->ok ? L"Пресет опубликован и доступен всем пользователям." : JsonError(resp);
      } else if (ok) {
        std::string raw(resp.begin(), resp.end());
        JsonValue root = JsonParser(Utf8ToWide(raw)).parse();
        const JsonValue *e = root.get(L"error");
        r->ok = false;
        r->message = e ? e->stringValue(L"Ошибка публикации") : L"Ошибка публикации";
        if (status == 401)
          r->message = L"Токен недействителен или истёк. Создайте новый API-токен.";
        if (status == 403)
          r->message = L"У токена нет права presets.write. Создайте токен с этим правом в "
                       L"настройках аккаунта.";
      } else {
        r->ok = false;
        r->message = L"Не удалось подключиться к серверу.";
      }
    }
    if (!PostMessageW(h, WM_LIB_OPERATION_DONE, 0, (LPARAM)r))
      delete r;
  }).detach();
}
static Preset *SelectedPreset() {
  if (!gLibrary)
    return nullptr;
  int row = ListView_GetNextItem(GetDlgItem(gLibrary, IDC_LIB_LIST), -1, LVNI_SELECTED);
  if (row < 0 || (size_t)row >= gPresets.size())
    return nullptr;
  return &gPresets[row];
}
static void FillPresetList() {
  if (!gLibrary)
    return;
  HWND l = GetDlgItem(gLibrary, IDC_LIB_LIST);
  ListView_DeleteAllItems(l);
  for (size_t i = 0; i < gPresets.size(); ++i) {
    LVITEMW it{};
    it.mask = LVIF_TEXT;
    it.iItem = (int)i;
    it.pszText = (LPWSTR)gPresets[i].name.c_str();
    ListView_InsertItem(l, &it);
    ListView_SetItemText(l, (int)i, 1, (LPWSTR)gPresets[i].author.c_str());
    std::wstring d = std::to_wstring(gPresets[i].downloads);
    ListView_SetItemText(l, (int)i, 2, (LPWSTR)d.c_str());
  }
  SetLibraryStatus(L"В библиотеке: " + std::to_wstring(gPresets.size()) +
                   L" пресетов. Выберите запись для загрузки.");
}
static void SaveLibraryTokenFromUi() {
  if (!gLibrary)
    return;
  std::wstring t = QueryValue(gLibrary, IDC_LIB_TOKEN);
  SaveToken(t);
  SetLibraryStatus(t.empty() ? L"Сохранённый токен удалён."
                             : L"API-токен зашифрован и сохранён для этой учётной записи Windows.");
}
static void ApplyLibraryListTheme(HWND h) {
  HWND list = GetDlgItem(h, IDC_LIB_LIST);
  if (!list)
    return;
  COLORREF background = gDark ? RGB(42, 45, 52) : RGB(255, 255, 255);
  COLORREF foreground = gDark ? RGB(239, 241, 245) : RGB(31, 35, 43);
  ListView_SetBkColor(list, background);
  ListView_SetTextBkColor(list, background);
  ListView_SetTextColor(list, foreground);
  InvalidateRect(list, nullptr, TRUE);
}
static LRESULT CALLBACK LibraryProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case WM_GETICON:
    return 0;
  case WM_CREATE: {
    SetThemeResources();
    CreateCtl(h, L"STATIC", L"Поиск", SS_LEFT, 18, 51, 58, 24, 0);
    CreateCtl(h, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 82, 47, 490, 30, IDC_LIB_QUERY);
    CreateCtl(h, L"BUTTON", L"Обновить", BS_OWNERDRAW, 590, 47, 130, 30, IDC_LIB_REFRESH);
    HWND list =
        CreateCtl(h, WC_LISTVIEWW, L"", WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                  18, 86, 702, 220, IDC_LIB_LIST);
    ListView_SetExtendedListViewStyle(list,
                                      LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.pszText = (LPWSTR)L"Пресет";
    col.cx = 320;
    ListView_InsertColumn(list, 0, &col);
    col.pszText = (LPWSTR)L"Автор";
    col.cx = 210;
    ListView_InsertColumn(list, 1, &col);
    col.pszText = (LPWSTR)L"Загрузок";
    col.cx = 130;
    ListView_InsertColumn(list, 2, &col);
    CreateCtl(h, L"BUTTON", L"Скачать выбранный", BS_OWNERDRAW, 18, 316, 170, 34, IDC_LIB_DOWNLOAD);
    CreateCtl(h, L"STATIC", L"", SS_LEFT, 202, 321, 518, 24, IDC_LIB_STATUS);
    CreateCtl(h, L"STATIC", L"Название", SS_LEFT, 18, 404, 70, 24, 0);
    CreateCtl(h, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 92, 400, 258, 28, IDC_LIB_NAME);
    CreateCtl(h, L"STATIC", L"Описание", SS_LEFT, 364, 404, 78, 24, 0);
    CreateCtl(h, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 448, 400, 272, 28, IDC_LIB_DESCRIPTION);
    CreateCtl(h, L"STATIC", L"API-токен", SS_LEFT, 18, 442, 108, 24, 0);
    HWND token = CreateCtl(h, L"EDIT", L"", WS_BORDER | ES_PASSWORD | ES_AUTOHSCROLL, 134, 438, 440,
                           28, IDC_LIB_TOKEN);
    if (!gSavedToken.empty())
      SetWindowTextW(token, gSavedToken.c_str());
    CreateCtl(h, L"BUTTON", L"Сохранить токен", BS_OWNERDRAW, 586, 438, 134, 30,
              IDC_LIB_SAVE_TOKEN);
    CreateCtl(h, L"BUTTON", L"Настройки API", BS_OWNERDRAW, 18, 484, 185, 34,
              IDC_LIB_OPEN_SECURITY);
    CreateCtl(h, L"BUTTON", L"Опубликовать GIF", BS_OWNERDRAW, 214, 484, 185, 34, IDC_LIB_PUBLISH);
    CreateCtl(h, L"STATIC", L"Нужен токен с правом presets.write.", SS_LEFT, 18, 532, 702, 28,
              IDC_LIB_STATUS);
    ApplyChildFonts(h);
    CreateSectionHeader(h, L"GIF-Overlay · библиотека", 18, 14, 702);
    CreateSectionHeader(h, L"Публикация", 18, 366, 702);
    ApplyLibraryListTheme(h);
    return 0;
  }
  case WM_ERASEBKGND: {
    RECT r{};
    GetClientRect(h, &r);
    FillRect((HDC)w, &r, gBackgroundBrush);
    return 1;
  }
  case WM_CTLCOLORSTATIC: {
    HDC d = (HDC)w;
    SetTextColor(d, gDark ? RGB(235, 237, 242) : RGB(35, 39, 47));
    SetBkColor(d, gDark ? RGB(31, 33, 38) : RGB(247, 248, 251));
    return (LRESULT)gBackgroundBrush;
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX: {
    HDC d = (HDC)w;
    SetTextColor(d, gDark ? RGB(239, 241, 245) : RGB(31, 35, 43));
    SetBkColor(d, gDark ? RGB(42, 45, 52) : RGB(255, 255, 255));
    static HBRUSH b = nullptr;
    if (b)
      DeleteObject(b);
    b = CreateSolidBrush(gDark ? RGB(42, 45, 52) : RGB(255, 255, 255));
    return (LRESULT)b;
  }
  case WM_DRAWITEM:
    DrawOwnerButton((DRAWITEMSTRUCT *)l);
    return TRUE;
  case WM_COMMAND: {
    int id = LOWORD(w);
    if (id == IDC_LIB_REFRESH) {
      RefreshLibraryAsync();
      return 0;
    }
    if (id == IDC_LIB_SAVE_TOKEN) {
      SaveLibraryTokenFromUi();
      return 0;
    }
    if (id == IDC_LIB_OPEN_SECURITY) {
      ShellExecuteW(h, L"open", L"https://dashboard.one-bit.bond/security", nullptr, nullptr,
                    SW_SHOWNORMAL);
      return 0;
    }
    if (id == IDC_LIB_DOWNLOAD) {
      Preset *p = SelectedPreset();
      if (p)
        StartDownloadAsync(*p);
      else
        SetLibraryStatus(L"Сначала выберите GIF-пресет из списка.");
      return 0;
    }
    if (id == IDC_LIB_PUBLISH) {
      if (!gSelected) {
        SetLibraryStatus(L"Сначала добавьте и выберите GIF в настройках.");
        return 0;
      }
      std::wstring name = QueryValue(h, IDC_LIB_NAME);
      if (name.empty())
        name = BaseName(gSelected->path);
      StartUploadAsync(gSelected->path, gSavedToken, name, QueryValue(h, IDC_LIB_DESCRIPTION),
                       ColorHex(gSelected->barColor), ColorHex(gSelected->borderColor),
                       gSelected->barScale, gSelected->gifScale);
      return 0;
    }
    return 0;
  }
  case WM_NOTIFY: {
    NMHDR *n = (NMHDR *)l;
    if (n && n->idFrom == IDC_LIB_LIST && n->code == LVN_ITEMACTIVATE) {
      Preset *p = SelectedPreset();
      if (p)
        StartDownloadAsync(*p);
    }
    return 0;
  }
  case WM_LIB_LIST_DONE: {
    std::unique_ptr<ListResult> r((ListResult *)l);
    gApiBusy = false;
    EnableWindow(GetDlgItem(h, IDC_LIB_REFRESH), TRUE);
    if (r->ok) {
      gPresets = std::move(r->presets);
      FillPresetList();
    } else
      SetLibraryStatus(r->error);
    return 0;
  }
  case WM_LIB_OPERATION_DONE: {
    std::unique_ptr<OperationResult> r((OperationResult *)l);
    gApiBusy = false;
    SetLibraryStatus(r->message);
    if (r->ok && r->kind == 1) {
      AddGif(r->path, ParseColor(r->preset.barHex, RGB(24, 27, 34)),
             ParseColor(r->preset.borderHex, RGB(238, 242, 248)), r->preset.barScale,
             r->preset.gifScale);
      RefreshLibraryAsync();
    } else if (r->ok && r->kind == 2) {
      MessageBoxW(h, r->message.c_str(), APP_TITLE, 0);
      RefreshLibraryAsync();
    } else if (!r->ok)
      MessageBoxW(h, r->message.c_str(), APP_TITLE, 0);
    return 0;
  }
  case WM_SETTINGCHANGE:
    SetThemeResources();
    InvalidateRect(h, nullptr, TRUE);
    return 0;
  case WM_CLOSE:
    ShowWindow(h, SW_HIDE);
    return 0;
  case WM_NCDESTROY:
    gLibrary = nullptr;
    return DefWindowProcW(h, m, w, l);
  }
  return DefWindowProcW(h, m, w, l);
}
static void ShowSettings() {
  if (!gSettings) {
    gSettings =
        CreateWindowExW(WS_EX_APPWINDOW, SETTINGS_CLASS, APP_TITLE,
                        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
                        CW_USEDEFAULT, 760, 610, nullptr, nullptr, gInstance, nullptr);
    if (!gSettings)
      return;
    CenterWindow(gSettings, 760, 610);
  }
  RefreshSettingsList();
  RefreshSettingsCounters();
  ShowWindow(gSettings, SW_SHOW);
  SetForegroundWindow(gSettings);
}
static void ShowLibrary() {
  if (!gLibrary) {
    gLibrary =
        CreateWindowExW(WS_EX_APPWINDOW, LIBRARY_CLASS, L"GIF-Overlay — библиотека",
                        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
                        CW_USEDEFAULT, 760, 620, nullptr, nullptr, gInstance, nullptr);
    if (!gLibrary)
      return;
    CenterWindow(gLibrary, 760, 620);
  }
  ShowWindow(gLibrary, SW_SHOW);
  SetForegroundWindow(gLibrary);
  if (!gApiBusy)
    RefreshLibraryAsync();
}
static void IncrementMouse() {
  if (gMouseClicks < UINT64_MAX)
    ++gMouseClicks;
  gCounterDirty = true;
  SetTimer(gMain, TIMER_SAVE, 500, nullptr);
  SetTimer(gMain, TIMER_REDRAW, 50, nullptr);
}
static void IncrementKey() {
  if (gKeyClicks < UINT64_MAX)
    ++gKeyClicks;
  gCounterDirty = true;
  SetTimer(gMain, TIMER_SAVE, 500, nullptr);
  SetTimer(gMain, TIMER_REDRAW, 50, nullptr);
}
static void UpdateHoverStates() {
  POINT cursor{};
  bool haveCursor = GetCursorPos(&cursor) != FALSE;
  ULONGLONG now = GetTickCount64();
  for (auto &entry : gOverlays) {
    Overlay *o = entry.get();
    bool inside = false;
    if (haveCursor && gVisible && o->hwnd && IsWindowVisible(o->hwnd)) {
      RECT r{};
      if (GetWindowRect(o->hwnd, &r))
        inside = PtInRect(&r, cursor) != FALSE;
    }
    if (inside) {
      if (!o->hovering) {
        o->hovering = true;
        o->hoverStartMs = now;
      }
      if (!o->fadeActive && !o->dragging && now - o->hoverStartMs >= (ULONGLONG)gHoverDelayMs) {
        o->fadeActive = true;
        UpdateOverlayWindow(o);
      }
    } else if (o->hovering || o->fadeActive) {
      o->hovering = false;
      o->hoverStartMs = 0;
      if (o->fadeActive) {
        o->fadeActive = false;
        UpdateOverlayWindow(o);
      }
    }
  }
}
static bool MousePointInOverlay(const Overlay *o, POINT point) {
  if (!o || !o->hwnd || !IsWindowVisible(o->hwnd))
    return false;
  RECT r{};
  return GetWindowRect(o->hwnd, &r) && PtInRect(&r, point);
}
static LRESULT CALLBACK LowMouseProc(int code, WPARAM w, LPARAM l) {
  if (code == HC_ACTION) {
    MSLLHOOKSTRUCT *m = (MSLLHOOKSTRUCT *)l;
    if (m && !(m->flags & LLMHF_INJECTED)) {
      bool down =
          w == WM_LBUTTONDOWN || w == WM_RBUTTONDOWN || w == WM_MBUTTONDOWN || w == WM_XBUTTONDOWN;
      if (down)
        IncrementMouse();
      if (w == WM_LBUTTONDOWN && (GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
        for (auto it = gOverlays.rbegin(); it != gOverlays.rend(); ++it) {
          Overlay *o = it->get();
          if (!o->locked && o->fadeActive && MousePointInOverlay(o, m->pt)) {
            RECT r{};
            GetWindowRect(o->hwnd, &r);
            gHookDragOverlay = o;
            gHookDragOffset = {m->pt.x - r.left, m->pt.y - r.top};
            return 1;
          }
        }
      }
      if (gHookDragOverlay) {
        bool stillExists = std::any_of(gOverlays.begin(), gOverlays.end(),
                                       [](const auto &o) { return o.get() == gHookDragOverlay; });
        if (!stillExists || gHookDragOverlay->locked || !gHookDragOverlay->hwnd) {
          gHookDragOverlay = nullptr;
        } else if (w == WM_MOUSEMOVE && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
          SetWindowPos(gHookDragOverlay->hwnd, HWND_TOPMOST, m->pt.x - gHookDragOffset.x,
                       m->pt.y - gHookDragOffset.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
          return 1;
        } else if (w == WM_LBUTTONUP) {
          Overlay *o = gHookDragOverlay;
          gHookDragOverlay = nullptr;
          RECT r{};
          if (GetWindowRect(o->hwnd, &r)) {
            o->x = r.left;
            o->y = r.top;
          }
          SaveConfig();
          return 1;
        }
      }
    }
  }
  return CallNextHookEx(gMouseHook, code, w, l);
}
static std::map<DWORD, bool> gKeysDown;
static LRESULT CALLBACK LowKeyboardProc(int code, WPARAM w, LPARAM l) {
  if (code == HC_ACTION) {
    KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)l;
    if (k && !(k->flags & LLKHF_INJECTED)) {
      if (w == WM_KEYDOWN || w == WM_SYSKEYDOWN) {
        if (!gKeysDown[k->vkCode]) {
          gKeysDown[k->vkCode] = true;
          IncrementKey();
        }
      } else if (w == WM_KEYUP || w == WM_SYSKEYUP)
        gKeysDown[k->vkCode] = false;
    }
  }
  return CallNextHookEx(gKeyboardHook, code, w, l);
}
static void EnsureTopmost() {
  if (!gVisible)
    return;
  for (auto &o : gOverlays)
    if (o->hwnd && IsWindowVisible(o->hwnd))
      SetWindowPos(o->hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case WM_GETICON:
    return 0;
  case WM_CREATE: {
    gMain = h;
    gTray = {};
    gTray.cbSize = sizeof(gTray);
    gTray.hWnd = h;
    gTray.uID = 1;
    gTray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    gTray.uCallbackMessage = WM_TRAY;
    gTrayIcon = LoadIconW(nullptr, IDI_APPLICATION);
    gTray.hIcon = gTrayIcon;
    wcsncpy(gTray.szTip, L"GIF-Overlay", ARRAYSIZE(gTray.szTip) - 1);
    Shell_NotifyIconW(NIM_ADD, &gTray);
    gTray.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &gTray);
    RegisterHotKey(h, HOTKEY_TOGGLE, MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'O');
    RegisterHotKey(h, HOTKEY_PANEL, MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'M');
    SetTimer(h, TIMER_TOPMOST, 3000, nullptr);
    SetTimer(h, TIMER_HOVER, 50, nullptr);
    return 0;
  }
  case WM_TRAY: {
    UINT event = LOWORD(l);
    if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU || event == NIN_KEYSELECT)
      ShowTrayMenu();
    else if (event == WM_LBUTTONUP || event == WM_LBUTTONDBLCLK || event == NIN_SELECT)
      ShowSettings();
    return 0;
  }
  case WM_COMMAND:
    switch (LOWORD(w)) {
    case ID_TRAY_ADD:
      OpenGifPicker();
      return 0;
    case ID_TRAY_SETTINGS:
      ShowSettings();
      return 0;
    case ID_TRAY_LIBRARY:
      ShowLibrary();
      return 0;
    case ID_TRAY_TOGGLE:
      ToggleVisible();
      return 0;
    case ID_TRAY_EXIT:
      PostMessageW(h, WM_CLOSE, 0, 0);
      return 0;
    }
    return 0;
  case WM_HOTKEY:
    if (w == HOTKEY_TOGGLE)
      ToggleVisible();
    else if (w == HOTKEY_PANEL) {
      if (gSettings && IsWindowVisible(gSettings))
        ShowWindow(gSettings, SW_HIDE);
      else
        ShowSettings();
    }
    return 0;
  case WM_TIMER:
    if (w == TIMER_SAVE) {
      KillTimer(h, TIMER_SAVE);
      SaveConfig();
      gCounterDirty = false;
    }
    if (w == TIMER_REDRAW) {
      KillTimer(h, TIMER_REDRAW);
      for (auto &o : gOverlays)
        RenderOverlay(o.get());
      RefreshSettingsCounters();
    }
    if (w == TIMER_TOPMOST)
      EnsureTopmost();
    if (w == TIMER_HOVER)
      UpdateHoverStates();
    return 0;
  case WM_SETTINGCHANGE:
  case WM_THEMECHANGED:
  case WM_SYSCOLORCHANGE:
    SetThemeResources();
    if (gSettings)
      InvalidateRect(gSettings, nullptr, TRUE);
    if (gLibrary) {
      ApplyLibraryListTheme(gLibrary);
      InvalidateRect(gLibrary, nullptr, TRUE);
    }
    return 0;
  case WM_CLOSE:
    SaveConfig();
    if (gSettings)
      DestroyWindow(gSettings);
    if (gLibrary)
      DestroyWindow(gLibrary);
    for (auto &o : gOverlays)
      if (o->hwnd)
        DestroyWindow(o->hwnd);
    gOverlays.clear();
    if (gMouseHook) {
      UnhookWindowsHookEx(gMouseHook);
      gMouseHook = nullptr;
    }
    if (gKeyboardHook) {
      UnhookWindowsHookEx(gKeyboardHook);
      gKeyboardHook = nullptr;
    }
    KillTimer(h, TIMER_SAVE);
    KillTimer(h, TIMER_REDRAW);
    KillTimer(h, TIMER_TOPMOST);
    KillTimer(h, TIMER_HOVER);
    gHookDragOverlay = nullptr;
    UnregisterHotKey(h, HOTKEY_TOGGLE);
    UnregisterHotKey(h, HOTKEY_PANEL);
    Shell_NotifyIconW(NIM_DELETE, &gTray);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    gMain = nullptr;
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
static bool RegisterAppClasses() {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.hInstance = gInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpfnWndProc = MainProc;
  wc.lpszClassName = MAIN_CLASS;
  if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    return false;
  wc = {};
  wc.cbSize = sizeof(wc);
  wc.hInstance = gInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpfnWndProc = OverlayProc;
  wc.lpszClassName = OVERLAY_CLASS;
  wc.style = CS_HREDRAW | CS_VREDRAW;
  if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    return false;
  wc = {};
  wc.cbSize = sizeof(wc);
  wc.hInstance = gInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
  wc.lpfnWndProc = SettingsProc;
  wc.lpszClassName = SETTINGS_CLASS;
  if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    return false;
  wc = {};
  wc.cbSize = sizeof(wc);
  wc.hInstance = gInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
  wc.lpfnWndProc = LibraryProc;
  wc.lpszClassName = LIBRARY_CLASS;
  if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    return false;
  return true;
}
int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
  gInstance = instance;
  SetProcessDPIAware();
  gSingleInstance = CreateMutexW(nullptr, TRUE, L"Local\\Neonchiki.GifOverlay.SingleInstance");
  if (gSingleInstance && GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND existing = FindWindowW(MAIN_CLASS, nullptr);
    if (!existing)
      existing = FindWindowExW(HWND_MESSAGE, nullptr, MAIN_CLASS, nullptr);
    if (!existing)
      existing = FindWindowExW(HWND_MESSAGE, nullptr, LEGACY_MAIN_CLASS, nullptr);
    if (existing)
      PostMessageW(existing, WM_COMMAND, ID_TRAY_SETTINGS, 0);
    CloseHandle(gSingleInstance);
    return 0;
  }
  INITCOMMONCONTROLSEX ic{};
  ic.dwSize = sizeof(ic);
  ic.dwICC = ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&ic);
  GdiplusStartupInput startup;
  if (GdiplusStartup(&gGdiToken, &startup, nullptr) != Ok)
    return 1;
  CreateUiFont();
  SetThemeResources();
  LoadConfig();
  if (!RegisterAppClasses()) {
    MessageBoxW(nullptr, L"Не удалось зарегистрировать окна приложения.", APP_TITLE, MB_OK);
    return 1;
  }
  gMain = CreateWindowExW(WS_EX_TOOLWINDOW, MAIN_CLASS, APP_TITLE, WS_POPUP, 0, 0, 1, 1, nullptr,
                          nullptr, instance, nullptr);
  if (!gMain) {
    MessageBoxW(nullptr, L"Не удалось запустить приложение.", APP_TITLE, MB_OK);
    return 1;
  }
  for (auto it = gOverlays.begin(); it != gOverlays.end();) {
    if (!CreateOverlayWindow(it->get()))
      it = gOverlays.erase(it);
    else
      ++it;
  }
  gSelected = gOverlays.empty() ? nullptr : gOverlays.front().get();
  gMouseHook = SetWindowsHookExW(WH_MOUSE_LL, LowMouseProc, instance, 0);
  gKeyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowKeyboardProc, instance, 0);
  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  SaveConfig();
  if (gSettings)
    DestroyWindow(gSettings);
  if (gLibrary)
    DestroyWindow(gLibrary);
  if (gBackgroundBrush)
    DeleteObject(gBackgroundBrush);
  if (gFont)
    DeleteObject(gFont);
  if (gBoldFont)
    DeleteObject(gBoldFont);
  if (gGdiToken)
    GdiplusShutdown(gGdiToken);
  if (gSingleInstance) {
    ReleaseMutex(gSingleInstance);
    CloseHandle(gSingleInstance);
  }
  return (int)msg.wParam;
}
