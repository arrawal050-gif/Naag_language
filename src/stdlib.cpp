#include "stdlib.hpp"
#include "platform.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <mmsystem.h>
#include <direct.h>
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace naag {

namespace {

[[noreturn]] void stdlibError(int line, const std::string &msg) {
  throw std::runtime_error("Runtime Error (Line " + std::to_string(line) +
                           "): " + msg);
}

double expectNumber(const Value &v, int line, const std::string &ctx) {
  if (!std::holds_alternative<double>(v)) {
    stdlibError(line, ctx + " ke liye number value chahiye.");
  }
  return std::get<double>(v);
}

std::string expectString(const Value &v, int line, const std::string &ctx) {
  if (!std::holds_alternative<std::string>(v)) {
    stdlibError(line, ctx + " ke liye text value chahiye.");
  }
  return std::get<std::string>(v);
}

ListPtr expectList(const Value &v, int line, const std::string &ctx) {
  if (!std::holds_alternative<ListPtr>(v) || !std::get<ListPtr>(v)) {
    stdlibError(line, ctx + " ke liye ek list chahiye.");
  }
  return std::get<ListPtr>(v);
}

TablePtr expectTable(const Value &v, int line, const std::string &ctx) {
  if (!std::holds_alternative<TablePtr>(v) || !std::get<TablePtr>(v)) {
    stdlibError(line, ctx + " ke liye ek valid table chahiye.");
  }
  return std::get<TablePtr>(v);
}

// --- CSV helpers ---
std::vector<std::string> parseCsvLine(const std::string &lineStr) {
  std::vector<std::string> fields;
  std::string field;
  bool inQuotes = false;

  for (size_t i = 0; i < lineStr.size(); ++i) {
    char c = lineStr[i];
    if (inQuotes) {
      if (c == '"') {
        if (i + 1 < lineStr.size() && lineStr[i + 1] == '"') {
          field.push_back('"');
          ++i;
        } else {
          inQuotes = false;
        }
      } else {
        field.push_back(c);
      }
    } else {
      if (c == '"') {
        inQuotes = true;
      } else if (c == ',') {
        fields.push_back(field);
        field.clear();
      } else if (c == '\r') {
        // ignore CR
      } else {
        field.push_back(c);
      }
    }
  }
  fields.push_back(field);
  return fields;
}

std::string escapeCsvField(const std::string &field) {
  if (field.find(',') != std::string::npos ||
      field.find('"') != std::string::npos ||
      field.find('\n') != std::string::npos) {
    std::string out = "\"";
    for (char c : field) {
      if (c == '"')
        out += "\"\"";
      else
        out.push_back(c);
    }
    out.push_back('"');
    return out;
  }
  return field;
}

// --- Web module state & helpers ---
struct WebResponse {
  bool hasResponse = false;
  int statusCode = 200;
  std::string contentType = "text/html; charset=UTF-8";
  std::string body;
};

struct WebPageState {
  std::string title = "Naag Web App";
  std::string bodyHtml;
  std::string staticDir;
  std::unordered_map<std::string, std::string> getRoutes;
  std::unordered_map<std::string, std::string> postRoutes;
  WebResponse pendingResponse;
};

WebPageState &getWebState() {
  static WebPageState state;
  return state;
}

FunctionInvoker &getInvoker() {
  static FunctionInvoker invoker;
  return invoker;
}

std::string escapeJson(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      out.push_back(c);
      break;
    }
  }
  return out;
}

std::string valueToJson(const Value &val) {
  if (std::holds_alternative<std::nullptr_t>(val)) {
    return "null";
  }
  if (std::holds_alternative<bool>(val)) {
    return std::get<bool>(val) ? "true" : "false";
  }
  if (std::holds_alternative<double>(val)) {
    return valueToString(val);
  }
  if (std::holds_alternative<std::string>(val)) {
    return "\"" + escapeJson(std::get<std::string>(val)) + "\"";
  }
  if (std::holds_alternative<ListPtr>(val)) {
    const auto &list = std::get<ListPtr>(val);
    if (!list)
      return "[]";
    std::string out = "[";
    for (size_t i = 0; i < list->items.size(); ++i) {
      if (i > 0)
        out += ", ";
      out += valueToJson(list->items[i]);
    }
    out += "]";
    return out;
  }
  if (std::holds_alternative<DictPtr>(val)) {
    const auto &dict = std::get<DictPtr>(val);
    if (!dict)
      return "{}";
    std::string out = "{";
    bool first = true;
    for (const auto &kv : dict->items) {
      if (!first)
        out += ", ";
      first = false;
      out += "\"" + escapeJson(kv.first) + "\": " + valueToJson(kv.second);
    }
    out += "}";
    return out;
  }
  return "\"" + escapeJson(valueToString(val)) + "\"";
}

std::string getMimeType(const std::string &path) {
  auto dot = path.rfind('.');
  if (dot == std::string::npos)
    return "application/octet-stream";
  std::string ext = path.substr(dot);
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  if (ext == ".html" || ext == ".htm")
    return "text/html; charset=UTF-8";
  if (ext == ".css")
    return "text/css; charset=UTF-8";
  if (ext == ".js")
    return "application/javascript; charset=UTF-8";
  if (ext == ".json")
    return "application/json; charset=UTF-8";
  if (ext == ".png")
    return "image/png";
  if (ext == ".jpg" || ext == ".jpeg")
    return "image/jpeg";
  if (ext == ".gif")
    return "image/gif";
  if (ext == ".svg")
    return "image/svg+xml";
  if (ext == ".ico")
    return "image/x-icon";
  return "application/octet-stream";
}

std::string replacePlaceholders(std::string html, const DictPtr &data) {
  if (!data)
    return html;
  for (const auto &kv : data->items) {
    std::string token = "{{" + kv.first + "}}";
    std::string valStr = valueToString(kv.second);
    size_t pos = 0;
    while ((pos = html.find(token, pos)) != std::string::npos) {
      html.replace(pos, token.size(), valStr);
      pos += valStr.size();
    }
  }
  return html;
}

std::string escapeHtml(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    switch (c) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '\'':
      out += "&#39;";
      break;
    default:
      out.push_back(c);
      break;
    }
  }
  return out;
}

std::string escapeJsSingleQuote(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    if (c == '\\')
      out += "\\\\";
    else if (c == '\'')
      out += "\\'";
    else if (c == '\n')
      out += "\\n";
    else if (c == '\r') {
    } else
      out.push_back(c);
  }
  return out;
}

std::string buildFullHtml(const WebPageState &state) {
  std::ostringstream html;
  html << "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n"
       << "  <meta charset=\"UTF-8\">\n"
       << "  <meta name=\"viewport\" content=\"width=device-width, "
          "initial-scale=1.0\">\n"
       << "  <title>" << escapeHtml(state.title) << "</title>\n"
       << "  <style>\n"
       << "    body { font-family: 'Segoe UI', system-ui, sans-serif; "
          "background: #0f172a; color: #e2e8f0; "
       << "display: flex; justify-content: center; align-items: center; "
          "min-height: 100vh; margin: 0; }\n"
       << "    .card { background: #1e293b; border: 1px solid #334155; "
          "border-radius: 16px; padding: 2.2rem 2.6rem; "
       << "max-width: 640px; width: 90%; box-shadow: 0 20px 50px "
          "rgba(0,0,0,0.45); }\n"
       << "    h1 { color: #38bdf8; margin-top: 0; font-size: 1.9rem; }\n"
       << "    p { line-height: 1.65; color: #cbd5e1; font-size: 1.05rem; }\n"
       << "    button { background: linear-gradient(135deg, #0ea5e9, #6366f1); "
          "color: #fff; border: none; "
       << "border-radius: 10px; padding: 0.75rem 1.4rem; font-size: 1rem; "
          "font-weight: 600; cursor: pointer; "
       << "margin-top: 0.8rem; margin-right: 0.6rem; transition: transform "
          "0.12s ease; }\n"
       << "    button:hover { transform: translateY(-1px); filter: "
          "brightness(1.08); }\n"
       << "  </style>\n"
       << "</head>\n<body>\n  <div class=\"card\">\n"
       << state.bodyHtml << "  </div>\n</body>\n</html>\n";
  return html.str();
}

// --- Game module state & Win32 GDI helpers ---
struct GameRect {
  double x = 0, y = 0, w = 0, h = 0;
  std::string color;
};

struct GameCoin {
  double x = 0, y = 0;
  double points = 10;
  bool collected = false;
};

struct GameEnemy {
  double startX = 0, x = 0, y = 0, w = 0, h = 0;
  double patrolDist = 100;
  double speed = 2;
  double dir = 1;
  bool alive = true;
};

struct GamePlayer {
  bool created = false;
  double startX = 50, startY = 100;
  double x = 50, y = 100, w = 32, h = 44;
  double vx = 0, vy = 0;
  bool onGround = false;
  double score = 0;
  bool alive = true;
  std::string color = "#e52521";
};

struct GameState {
  int width = 800;
  int height = 500;
  std::string title = "Naag Game";
  std::string bgColor = "#5c94fc";
  GamePlayer player;
  double gravity = 0.65;
  double jumpForce = 13.5;
  double moveSpeed = 5.0;
  bool cameraFollow = false;
  double cameraX = 0.0;
  std::vector<GameRect> platforms;
  std::vector<GameCoin> coins;
  std::vector<GameEnemy> enemies;
};

GameState &getGameState() {
  static GameState gs;
  return gs;
}

#ifdef _WIN32
COLORREF parseColorRef(const std::string &c) {
  if (c.size() == 7 && c[0] == '#') {
    try {
      unsigned long hex = std::stoul(c.substr(1), nullptr, 16);
      int r = static_cast<int>((hex >> 16) & 0xFF);
      int g = static_cast<int>((hex >> 8) & 0xFF);
      int b = static_cast<int>(hex & 0xFF);
      return RGB(r, g, b);
    } catch (...) {
    }
  }
  std::string lc = c;
  std::transform(lc.begin(), lc.end(), lc.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  if (lc == "red")
    return RGB(229, 37, 33);
  if (lc == "green")
    return RGB(67, 176, 71);
  if (lc == "blue")
    return RGB(4, 156, 216);
  if (lc == "sky")
    return RGB(92, 148, 252);
  if (lc == "yellow")
    return RGB(251, 208, 0);
  if (lc == "gold")
    return RGB(255, 215, 0);
  if (lc == "brown")
    return RGB(160, 82, 45);
  if (lc == "orange")
    return RGB(255, 140, 0);
  if (lc == "purple")
    return RGB(147, 51, 234);
  if (lc == "white")
    return RGB(255, 255, 255);
  if (lc == "black")
    return RGB(20, 20, 20);
  return RGB(92, 148, 252);
}

bool aabbOverlap(double ax, double ay, double aw, double ah, double bx,
                 double by, double bw, double bh) {
  return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

LRESULT CALLBACK NaagGameWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                 LPARAM lParam) {
  if (msg == WM_DESTROY || msg == WM_CLOSE) {
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcA(hwnd, msg, wParam, lParam);
}
#endif

// --- ML & AI helpers ---
struct RegressionModel {
  std::vector<double> weights;
  double bias = 0.0;
};

struct KNNModel {
  std::vector<std::vector<double>> X;
  std::vector<Value> y;
  int k = 3;
};

struct MLPNet {
  int inSize = 0;
  int hidSize = 0;
  int outSize = 0;
  double lr = 0.1;
  std::vector<std::vector<double>> W1; // hid x in
  std::vector<double> b1;              // hid
  std::vector<std::vector<double>> W2; // out x hid
  std::vector<double> b2;              // out
};

struct MLStore {
  std::vector<RegressionModel> regressions;
  std::vector<KNNModel> knns;
  std::vector<MLPNet> mlps;
};

MLStore &getMLStore() {
  static MLStore store;
  return store;
}

double sigmoidFn(double x) {
  if (x > 40.0) return 1.0;
  if (x < -40.0) return 0.0;
  return 1.0 / (1.0 + std::exp(-x));
}

std::vector<std::vector<double>> extract2DNumbers(const Value &v, int line,
                                                  const std::string &ctx) {
  ListPtr outer = expectList(v, line, ctx);
  std::vector<std::vector<double>> mat;
  mat.reserve(outer->items.size());
  for (const auto &rowVal : outer->items) {
    ListPtr rowList = expectList(rowVal, line, ctx);
    std::vector<double> row;
    row.reserve(rowList->items.size());
    for (const auto &cell : rowList->items) {
      row.push_back(expectNumber(cell, line, ctx));
    }
    mat.push_back(std::move(row));
  }
  return mat;
}

std::vector<double> extract1DNumbers(const Value &v, int line,
                                     const std::string &ctx) {
  ListPtr list = expectList(v, line, ctx);
  std::vector<double> vec;
  vec.reserve(list->items.size());
  for (const auto &item : list->items) {
    vec.push_back(expectNumber(item, line, ctx));
  }
  return vec;
}

int getModelId(const Value &v, const std::string &expectedType, int line,
               const std::string &ctx) {
  if (!std::holds_alternative<DictPtr>(v) || !std::get<DictPtr>(v)) {
    stdlibError(line, ctx + " ke liye valid model object chahiye.");
  }
  const auto &items = std::get<DictPtr>(v)->items;
  auto itType = items.find("__type");
  auto itId = items.find("__id");
  if (itType == items.end() || itId == items.end() ||
      valueToString(itType->second) != expectedType ||
      !std::holds_alternative<double>(itId->second)) {
    stdlibError(line, ctx + " ke liye '" + expectedType + "' model chahiye.");
  }
  return static_cast<int>(std::get<double>(itId->second));
}

std::string extractJsonStringField(const std::string &json,
                                   const std::string &key) {
  std::string needle = "\"" + key + "\"";
  size_t pos = json.find(needle);
  if (pos == std::string::npos) return "";
  pos = json.find(':', pos + needle.size());
  if (pos == std::string::npos) return "";
  pos = json.find('"', pos + 1);
  if (pos == std::string::npos) return "";
  ++pos;
  std::string out;
  while (pos < json.size()) {
    char c = json[pos++];
    if (c == '\\' && pos < json.size()) {
      char esc = json[pos++];
      switch (esc) {
      case 'n': out.push_back('\n'); break;
      case 'r': out.push_back('\r'); break;
      case 't': out.push_back('\t'); break;
      case '"': out.push_back('"'); break;
      case '\\': out.push_back('\\'); break;
      default: out.push_back(esc); break;
      }
    } else if (c == '"') {
      break;
    } else {
      out.push_back(c);
    }
  }
  return out;
}

std::string httpPostLocal(const std::string &host, int port,
                          const std::string &path,
                          const std::string &jsonBody) {
#ifdef _WIN32
  WSADATA wsaData;
  if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
    return "";
  }
  SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sock == INVALID_SOCKET) {
    WSACleanup();
    return "";
  }
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<u_short>(port));
  inet_pton(AF_INET, host.c_str(), &addr.sin_addr);

  if (connect(sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) ==
      SOCKET_ERROR) {
    closesocket(sock);
    WSACleanup();
    return "";
  }

  std::ostringstream req;
  req << "POST " << path << " HTTP/1.1\r\n"
      << "Host: " << host << ":" << port << "\r\n"
      << "Content-Type: application/json\r\n"
      << "Content-Length: " << jsonBody.size() << "\r\n"
      << "Connection: close\r\n\r\n"
      << jsonBody;
  std::string reqStr = req.str();
  send(sock, reqStr.data(), static_cast<int>(reqStr.size()), 0);

  std::string resp;
  char buf[4096];
  int n = 0;
  while ((n = recv(sock, buf, sizeof(buf), 0)) > 0) {
    resp.append(buf, static_cast<size_t>(n));
  }
  closesocket(sock);
  WSACleanup();

  size_t bodyPos = resp.find("\r\n\r\n");
  if (bodyPos != std::string::npos) {
    return resp.substr(bodyPos + 4);
  }
  return resp;
#else
  int sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock < 0) return "";

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<uint16_t>(port));
  inet_pton(AF_INET, host.c_str(), &addr.sin_addr);

  if (connect(sock, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) < 0) {
    close(sock);
    return "";
  }

  std::ostringstream req;
  req << "POST " << path << " HTTP/1.1\r\n"
      << "Host: " << host << ":" << port << "\r\n"
      << "Content-Type: application/json\r\n"
      << "Content-Length: " << jsonBody.size() << "\r\n"
      << "Connection: close\r\n\r\n"
      << jsonBody;
  std::string reqStr = req.str();
  send(sock, reqStr.data(), reqStr.size(), 0);

  std::string resp;
  char buf[4096];
  ssize_t n = 0;
  while ((n = recv(sock, buf, sizeof(buf), 0)) > 0) {
    resp.append(buf, static_cast<size_t>(n));
  }
  close(sock);

  size_t bodyPos = resp.find("\r\n\r\n");
  if (bodyPos != std::string::npos) {
    return resp.substr(bodyPos + 4);
  }
  return resp;
#endif
}

// --- JSON Parser, WinHTTP Client & Serial Port helpers ---
class JsonParser {
public:
  explicit JsonParser(const std::string &src, int line)
      : s_(src), line_(line) {}

  Value parse() {
    skipWs();
    if (pos_ >= s_.size()) {
      stdlibError(line_, "json_padho: Khali JSON string mili.");
    }
    Value v = parseValue();
    skipWs();
    return v;
  }

private:
  const std::string &s_;
  size_t pos_ = 0;
  int line_ = 0;

  void skipWs() {
    while (pos_ < s_.size() &&
           std::isspace(static_cast<unsigned char>(s_[pos_]))) {
      ++pos_;
    }
  }

  Value parseValue() {
    skipWs();
    if (pos_ >= s_.size()) {
      stdlibError(line_, "json_padho: Unexpected end of JSON.");
    }
    char c = s_[pos_];
    if (c == '{') return parseObject();
    if (c == '[') return parseArray();
    if (c == '"') return parseString();
    if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
      pos_ += 4;
      return true;
    }
    if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
      pos_ += 5;
      return false;
    }
    if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
      pos_ += 4;
      return nullptr;
    }
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
      return parseNumber();
    }
    stdlibError(line_, std::string("json_padho: Invalid JSON character '") + c + "'.");
  }

  std::string parseString() {
    ++pos_; // skip '"'
    std::string out;
    while (pos_ < s_.size()) {
      char c = s_[pos_++];
      if (c == '"') return out;
      if (c == '\\' && pos_ < s_.size()) {
        char esc = s_[pos_++];
        switch (esc) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        default: out.push_back(esc); break;
        }
      } else {
        out.push_back(c);
      }
    }
    stdlibError(line_, "json_padho: Unterminated JSON string.");
  }

  double parseNumber() {
    size_t start = pos_;
    if (s_[pos_] == '-') ++pos_;
    while (pos_ < s_.size() &&
           (std::isdigit(static_cast<unsigned char>(s_[pos_])) ||
            s_[pos_] == '.' || s_[pos_] == 'e' || s_[pos_] == 'E' ||
            s_[pos_] == '+' || s_[pos_] == '-')) {
      ++pos_;
    }
    try {
      return std::stod(s_.substr(start, pos_ - start));
    } catch (...) {
      stdlibError(line_, "json_padho: Invalid JSON number.");
    }
  }

  Value parseArray() {
    ++pos_; // skip '['
    auto list = std::make_shared<ValueList>();
    skipWs();
    if (pos_ < s_.size() && s_[pos_] == ']') {
      ++pos_;
      return list;
    }
    while (pos_ < s_.size()) {
      list->items.push_back(parseValue());
      skipWs();
      if (pos_ < s_.size() && s_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (pos_ < s_.size() && s_[pos_] == ']') {
        ++pos_;
        return list;
      }
      stdlibError(line_, "json_padho: Array mein ',' ya ']' missing hai.");
    }
    stdlibError(line_, "json_padho: Unterminated JSON array.");
  }

  Value parseObject() {
    ++pos_; // skip '{'
    auto dict = std::make_shared<ValueDict>();
    skipWs();
    if (pos_ < s_.size() && s_[pos_] == '}') {
      ++pos_;
      return dict;
    }
    while (pos_ < s_.size()) {
      skipWs();
      if (pos_ >= s_.size() || s_[pos_] != '"') {
        stdlibError(line_, "json_padho: Object key string honi chahiye.");
      }
      std::string key = parseString();
      skipWs();
      if (pos_ >= s_.size() || s_[pos_] != ':') {
        stdlibError(line_, "json_padho: Key ke baad ':' missing hai.");
      }
      ++pos_;
      dict->items[key] = parseValue();
      skipWs();
      if (pos_ < s_.size() && s_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (pos_ < s_.size() && s_[pos_] == '}') {
        ++pos_;
        return dict;
      }
      stdlibError(line_, "json_padho: Object mein ',' ya '}' missing hai.");
    }
    stdlibError(line_, "json_padho: Unterminated JSON object.");
  }
};

std::string httpRequestUrl(const std::string &url, const std::string &method,
                           const std::string &body, int line) {
#ifndef _WIN32
  (void)url;
  (void)method;
  (void)body;
  stdlibError(line, "http_get/http_post abhi Windows WinHTTP par supported hai.");
#else
  std::wstring wUrl(url.begin(), url.end());
  URL_COMPONENTS uc{};
  uc.dwStructSize = sizeof(uc);
  wchar_t hostBuf[256] = {};
  wchar_t pathBuf[2048] = {};
  uc.lpszHostName = hostBuf;
  uc.dwHostNameLength = 256;
  uc.lpszUrlPath = pathBuf;
  uc.dwUrlPathLength = 2048;

  if (!WinHttpCrackUrl(wUrl.c_str(), 0, 0, &uc)) {
    stdlibError(line, "Invalid URL: " + url);
  }

  HINTERNET hSession = WinHttpOpen(L"Naag-HTTP/1.0",
                                   WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME,
                                   WINHTTP_NO_PROXY_BYPASS, 0);
  if (!hSession) stdlibError(line, "WinHTTP session open nahi ho paaya.");

  HINTERNET hConnect = WinHttpConnect(hSession, uc.lpszHostName, uc.nPort, 0);
  if (!hConnect) {
    WinHttpCloseHandle(hSession);
    stdlibError(line, "Server se connect nahi ho paaya: " + url);
  }

  std::wstring wMethod(method.begin(), method.end());
  DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
  HINTERNET hRequest = WinHttpOpenRequest(
      hConnect, wMethod.c_str(), uc.lpszUrlPath, nullptr, WINHTTP_NO_REFERER,
      WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
  if (!hRequest) {
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    stdlibError(line, "HTTP request nahi ban paayi.");
  }

  const wchar_t *hdrs = (method == "POST") ? L"Content-Type: application/json\r\n" : WINHTTP_NO_ADDITIONAL_HEADERS;
  DWORD hdrLen = (method == "POST") ? static_cast<DWORD>(-1L) : 0;
  LPVOID bodyPtr = body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char *>(body.data());
  DWORD bodyLen = static_cast<DWORD>(body.size());

  BOOL sent = WinHttpSendRequest(hRequest, hdrs, hdrLen, bodyPtr, bodyLen, bodyLen, 0);
  if (!sent || !WinHttpReceiveResponse(hRequest, nullptr)) {
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    stdlibError(line, "HTTP request fail ho gayi: " + url);
  }

  std::string resp;
  DWORD avail = 0;
  while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
    std::string chunk(avail, '\0');
    DWORD readBytes = 0;
    if (WinHttpReadData(hRequest, &chunk[0], avail, &readBytes)) {
      resp.append(chunk.data(), readBytes);
    }
  }

  WinHttpCloseHandle(hRequest);
  WinHttpCloseHandle(hConnect);
  WinHttpCloseHandle(hSession);
  return resp;
#endif
}

#ifdef _WIN32
struct SerialStore {
  std::vector<HANDLE> handles;
};
SerialStore &getSerialStore() {
  static SerialStore s;
  return s;
}
#endif

// --- Module registries ---
const std::unordered_map<std::string, std::unordered_map<std::string, int>> &
getModules() {
  static const std::unordered_map<std::string,
                                  std::unordered_map<std::string, int>>
      kModules = {{"math_box",
                   {{"total", 1},
                    {"average", 1},
                    {"sabse_bada", 1},
                    {"sabse_chhota", 1},
                    {"power", 2},
                    {"root", 1}}},
                  {"file_box",
                   {{"file_padho", 1},
                    {"file_likho", 2},
                    {"file_jodo", 2},
                    {"script_path", 1}}},
                  {"table",
                   {{"csv_kholo", 1},
                    {"rows_gino", 1},
                    {"filter_bada", 3},
                    {"table_dikhao", 1},
                    {"csv_save", 2}}},
                  {"web",
                   {{"page_banao", 1},
                    {"heading", 1},
                    {"para", 1},
                    {"button", 2},
                    {"static_folder", 1},
                    {"html_bhejo", 2},
                    {"json_bhejo", 1},
                    {"route_get", 2},
                    {"route_post", 2},
                    {"site_chalao", 1},
                    {"http_get", 1},
                    {"http_post", 2}}},
                  {"game",
                   {{"game_window", 4},
                    {"player_banao", 5},
                    {"gravity_lagao", 2},
                    {"platform_banao", 5},
                    {"coin_banao", 3},
                    {"enemy_banao", 6},
                    {"camera_follow", 1},
                    {"game_chalao", 0}}},
                  {"ml_box",
                   {{"train_regression", 2},
                    {"predict_regression", 2},
                    {"train_knn", 3},
                    {"predict_knn", 2},
                    {"kmeans_cluster", 3},
                    {"neural_banao", 4},
                    {"neural_train", 4},
                    {"neural_predict", 2}}},
                  {"ai_box",
                   {{"ai_local_pucho", 2}, {"ai_gemini_pucho", 2}}},
                  {"json_box",
                   {{"json_padho", 1}, {"json_likho", 1}}},
                  {"system",
                   {{"chalao", 1},
                    {"files_dikhao", 1},
                    {"file_hai", 1},
                    {"folder_banao", 1},
                    {"samay", 0},
                    {"env_pucho", 1}}},
                  {"text_box",
                   {{"tukde", 2},
                    {"jod_do", 2},
                    {"badlo", 3},
                    {"dhundo", 2},
                    {"chhota", 1},
                    {"bada", 1},
                    {"saaf_text", 1}}},
                  {"awaz",
                   {{"bolo", 1}, {"awaz_bajao", 1}, {"beep", 2}}},
                  {"hardware",
                   {{"serial_kholo", 2},
                    {"serial_likho", 2},
                    {"serial_padho", 1},
                    {"serial_band", 1}}},
                  {"ffi_box",
                   {{"ffi_open", 1},
                    {"ffi_bind", 3},
                    {"ffi_call", 2},
                    {"ffi_close", 1}}},
                  {"task_box",
                   {{"task_spawn", 2},
                    {"task_wait", 1},
                    {"task_done", 1},
                    {"task_cancel", 1}}}};
  return kModules;
}

struct FfiLibEntry {
  platform::LibHandle handle = nullptr;
  bool open = false;
};
struct FfiFuncEntry {
  int libId = -1;
  void *sym = nullptr;
  std::string sig;
  std::string retType;
  std::vector<std::string> argTypes;
};
struct FfiStore {
  std::vector<FfiLibEntry> libs;
  std::vector<FfiFuncEntry> funcs;
};
FfiStore &getFfiStore() {
  static FfiStore s;
  return s;
}

bool isValidCSymbol(const std::string &sym) {
  if (sym.empty() || sym.size() > 128) return false;
  if (!std::isalpha(static_cast<unsigned char>(sym[0])) && sym[0] != '_') return false;
  for (unsigned char c : sym) {
    if (!std::isalnum(c) && c != '_') return false;
  }
  return true;
}

bool isAllowedFfiType(const std::string &t, bool allowVoid) {
  if (t == "void") return allowVoid;
  return t == "i32" || t == "i64" || t == "u32" || t == "f64" || t == "bool" || t == "str";
}

void parseFfiSignature(const std::string &sig, std::string &retOut, std::vector<std::string> &argsOut, int line) {
  size_t colon = sig.find(':');
  if (colon == std::string::npos) {
    stdlibError(line, "Invalid FFI signature '" + sig + "' (expected 'ret:arg1,arg2' or 'ret:void').");
  }
  retOut = sig.substr(0, colon);
  if (!isAllowedFfiType(retOut, true)) {
    stdlibError(line, "Unsupported FFI return type '" + retOut + "'.");
  }
  std::string rest = sig.substr(colon + 1);
  argsOut.clear();
  if (rest.empty() || rest == "void") return;
  std::istringstream iss(rest);
  std::string part;
  while (std::getline(iss, part, ',')) {
    if (!isAllowedFfiType(part, false)) {
      stdlibError(line, "Unsupported FFI argument type '" + part + "'.");
    }
    argsOut.push_back(part);
  }
}

int32_t toI32(const Value &v, int line) {
  double d = expectNumber(v, line, "ffi_call(i32)");
  if (!std::isfinite(d) || d < -2147483648.0 || d > 2147483647.0) {
    stdlibError(line, "FFI i32 range overflow.");
  }
  return static_cast<int32_t>(d);
}
int64_t toI64(const Value &v, int line) {
  double d = expectNumber(v, line, "ffi_call(i64)");
  if (!std::isfinite(d) || d < -9007199254740991.0 || d > 9007199254740991.0) {
    stdlibError(line, "FFI i64 precision/range overflow.");
  }
  return static_cast<int64_t>(d);
}
uint32_t toU32(const Value &v, int line) {
  double d = expectNumber(v, line, "ffi_call(u32)");
  if (!std::isfinite(d) || d < 0.0 || d > 4294967295.0) {
    stdlibError(line, "FFI u32 range overflow.");
  }
  return static_cast<uint32_t>(d);
}
double toF64(const Value &v, int line) {
  double d = expectNumber(v, line, "ffi_call(f64)");
  if (!std::isfinite(d)) stdlibError(line, "FFI f64 must be finite.");
  return d;
}
int toCBool(const Value &v, int line) {
  if (!std::holds_alternative<bool>(v)) {
    stdlibError(line, "FFI bool argument ke liye sahi/galat chahiye.");
  }
  return std::get<bool>(v) ? 1 : 0;
}
const std::string &toCStr(const Value &v, int line) {
  if (!std::holds_alternative<std::string>(v)) {
    stdlibError(line, "FFI str argument ke liye text chahiye.");
  }
  return std::get<std::string>(v);
}

Value deepCloneValue(const Value &v) {
  if (std::holds_alternative<ListPtr>(v)) {
    const auto &src = std::get<ListPtr>(v);
    if (!src) return ListPtr(nullptr);
    auto dst = std::make_shared<ValueList>();
    dst->items.reserve(src->items.size());
    for (const auto &it : src->items) dst->items.push_back(deepCloneValue(it));
    return dst;
  }
  if (std::holds_alternative<DictPtr>(v)) {
    const auto &src = std::get<DictPtr>(v);
    if (!src) return DictPtr(nullptr);
    auto dst = std::make_shared<ValueDict>();
    for (const auto &kv : src->items) dst->items[kv.first] = deepCloneValue(kv.second);
    return dst;
  }
  if (std::holds_alternative<TablePtr>(v)) {
    const auto &src = std::get<TablePtr>(v);
    if (!src) return TablePtr(nullptr);
    auto dst = std::make_shared<TableData>(*src);
    return dst;
  }
  return v;
}

struct TaskEntry {
  std::atomic<bool> done{false};
  std::atomic<bool> cancel{false};
  Value result{nullptr};
  std::string error;
  std::thread worker;
};

struct TaskStore {
  static constexpr size_t kMaxActiveTasks = 64;
  std::mutex mtx;
  std::vector<std::shared_ptr<TaskEntry>> tasks;

  ~TaskStore() {
    std::vector<std::shared_ptr<TaskEntry>> copy;
    {
      std::lock_guard<std::mutex> lk(mtx);
      copy = tasks;
    }
    for (auto &t : copy) {
      if (t) {
        t->cancel.store(true, std::memory_order_relaxed);
        if (t->worker.joinable()) t->worker.join();
      }
    }
  }
};

TaskStore &getTaskStore() {
  static TaskStore s;
  return s;
}

TaskSpawner &getTaskSpawner() {
  static TaskSpawner sp;
  return sp;
}

std::string &getScriptDirStorage() {
  static std::string scriptDir;
  return scriptDir;
}

} // namespace

void StdLib::setFunctionInvoker(FunctionInvoker invoker) {
  getInvoker() = std::move(invoker);
}

void StdLib::setTaskSpawner(TaskSpawner spawner) {
  getTaskSpawner() = std::move(spawner);
}

void StdLib::setScriptDir(const std::string &dir) {
  getScriptDirStorage() = dir;
}

const std::string &StdLib::getScriptDir() {
  return getScriptDirStorage();
}

bool StdLib::isValidModule(const std::string &moduleName) {
  const auto &mods = getModules();
  return mods.find(moduleName) != mods.end();
}

const std::unordered_map<std::string, int> &
StdLib::getModuleFunctions(const std::string &moduleName) {
  const auto &mods = getModules();
  auto it = mods.find(moduleName);
  if (it == mods.end()) {
    throw std::runtime_error("Anjaan module '" + moduleName + "'.");
  }
  return it->second;
}

int StdLib::getFunctionArity(const std::string &fnName) {
  for (const auto &kv : getModules()) {
    auto it = kv.second.find(fnName);
    if (it != kv.second.end()) {
      return it->second;
    }
  }
  return -1;
}

std::string StdLib::getFunctionModule(const std::string &fnName) {
  for (const auto &kv : getModules()) {
    if (kv.second.find(fnName) != kv.second.end()) {
      return kv.first;
    }
  }
  return "";
}

Value StdLib::callNative(const std::string &fnName,
                         const std::vector<Value> &args, int line) {
  // --- math_box ---
  if (fnName == "total") {
    ListPtr list = expectList(args[0], line, "total");
    double sum = 0.0;
    for (const auto &item : list->items) {
      sum += expectNumber(item, line, "total");
    }
    return sum;
  }
  if (fnName == "average") {
    ListPtr list = expectList(args[0], line, "average");
    if (list->items.empty()) {
      stdlibError(line, "Khali list ka average nahi nikal sakte.");
    }
    double sum = 0.0;
    for (const auto &item : list->items) {
      sum += expectNumber(item, line, "average");
    }
    return sum / static_cast<double>(list->items.size());
  }
  if (fnName == "sabse_bada") {
    ListPtr list = expectList(args[0], line, "sabse_bada");
    if (list->items.empty()) {
      stdlibError(line, "Khali list mein sabse_bada nahi mil sakta.");
    }
    double mx = expectNumber(list->items[0], line, "sabse_bada");
    for (size_t i = 1; i < list->items.size(); ++i) {
      double v = expectNumber(list->items[i], line, "sabse_bada");
      if (v > mx)
        mx = v;
    }
    return mx;
  }
  if (fnName == "sabse_chhota") {
    ListPtr list = expectList(args[0], line, "sabse_chhota");
    if (list->items.empty()) {
      stdlibError(line, "Khali list mein sabse_chhota nahi mil sakta.");
    }
    double mn = expectNumber(list->items[0], line, "sabse_chhota");
    for (size_t i = 1; i < list->items.size(); ++i) {
      double v = expectNumber(list->items[i], line, "sabse_chhota");
      if (v < mn)
        mn = v;
    }
    return mn;
  }
  if (fnName == "power") {
    double base = expectNumber(args[0], line, "power");
    double exp = expectNumber(args[1], line, "power");
    return std::pow(base, exp);
  }
  if (fnName == "root") {
    double num = expectNumber(args[0], line, "root");
    if (num < 0.0) {
      stdlibError(line, "Negative number ka square root nahi nikal sakte.");
    }
    return std::sqrt(num);
  }

  // --- file_box ---
  if (fnName == "file_padho") {
    std::string path = expectString(args[0], line, "file_padho");
    std::ifstream in(path);
    if (!in) {
      stdlibError(line, "File padhne ke liye khul nahi paayi: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
  }
  if (fnName == "file_likho") {
    std::string path = expectString(args[0], line, "file_likho");
    std::string content = valueToString(args[1]);
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
      stdlibError(line, "File likhne ke liye khul nahi paayi: " + path);
    }
    out << content;
    return true;
  }
  if (fnName == "file_jodo") {
    std::string path = expectString(args[0], line, "file_jodo");
    std::string content = valueToString(args[1]);
    std::ofstream out(path, std::ios::app);
    if (!out) {
      stdlibError(line, "File mein jodne ke liye khul nahi paayi: " + path);
    }
    out << content;
    return true;
  }
  if (fnName == "script_path") {
    std::string rel = expectString(args[0], line, "script_path");
    std::filesystem::path relPath(rel);
    if (relPath.is_absolute() || getScriptDirStorage().empty()) {
      return rel;
    }
    std::filesystem::path base(getScriptDirStorage());
    if (rel.empty() || rel == ".") {
      return base.lexically_normal().string();
    }
    return (base / relPath).lexically_normal().string();
  }

  // --- table ---
  if (fnName == "csv_kholo") {
    std::string path = expectString(args[0], line, "csv_kholo");
    std::ifstream in(path);
    if (!in) {
      stdlibError(line, "CSV file khul nahi paayi: " + path);
    }
    auto tbl = std::make_shared<TableData>();
    std::string lineStr;
    if (std::getline(in, lineStr)) {
      tbl->headers = parseCsvLine(lineStr);
    }
    while (std::getline(in, lineStr)) {
      if (lineStr.empty() || lineStr == "\r")
        continue;
      auto row = parseCsvLine(lineStr);
      row.resize(tbl->headers.size());
      tbl->rows.push_back(std::move(row));
    }
    return tbl;
  }
  if (fnName == "rows_gino") {
    TablePtr tbl = expectTable(args[0], line, "rows_gino");
    return static_cast<double>(tbl->rows.size());
  }
  if (fnName == "filter_bada") {
    TablePtr tbl = expectTable(args[0], line, "filter_bada");
    std::string colName = expectString(args[1], line, "filter_bada");
    double minVal = expectNumber(args[2], line, "filter_bada");

    int colIdx = -1;
    for (size_t i = 0; i < tbl->headers.size(); ++i) {
      if (tbl->headers[i] == colName) {
        colIdx = static_cast<int>(i);
        break;
      }
    }
    if (colIdx < 0) {
      stdlibError(line, "Table mein column '" + colName + "' nahi mila.");
    }

    auto outTbl = std::make_shared<TableData>();
    outTbl->headers = tbl->headers;
    for (const auto &row : tbl->rows) {
      if (static_cast<size_t>(colIdx) < row.size()) {
        try {
          size_t parsed = 0;
          double cellVal = std::stod(row[colIdx], &parsed);
          if (parsed > 0 && cellVal > minVal) {
            outTbl->rows.push_back(row);
          }
        } catch (...) {
          // Skip non-numeric cells
        }
      }
    }
    return outTbl;
  }
  if (fnName == "table_dikhao") {
    TablePtr tbl = expectTable(args[0], line, "table_dikhao");
    if (tbl->headers.empty()) {
      std::cout << "(Khali Table)\n";
      return nullptr;
    }
    std::vector<size_t> widths(tbl->headers.size(), 0);
    for (size_t c = 0; c < tbl->headers.size(); ++c) {
      widths[c] = tbl->headers[c].size();
    }
    for (const auto &row : tbl->rows) {
      for (size_t c = 0; c < tbl->headers.size() && c < row.size(); ++c) {
        widths[c] = std::max(widths[c], row[c].size());
      }
    }

    auto printSep = [&]() {
      std::cout << "+";
      for (size_t w : widths) {
        std::cout << std::string(w + 2, '-') << "+";
      }
      std::cout << "\n";
    };

    auto printRow = [&](const std::vector<std::string> &row) {
      std::cout << "|";
      for (size_t c = 0; c < widths.size(); ++c) {
        std::string cell = (c < row.size()) ? row[c] : "";
        std::cout << " " << cell << std::string(widths[c] - cell.size(), ' ')
                  << " |";
      }
      std::cout << "\n";
    };

    printSep();
    printRow(tbl->headers);
    printSep();
    for (const auto &row : tbl->rows) {
      printRow(row);
    }
    printSep();
    return nullptr;
  }
  if (fnName == "csv_save") {
    TablePtr tbl = expectTable(args[0], line, "csv_save");
    std::string path = expectString(args[1], line, "csv_save");
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
      stdlibError(line, "CSV save karne ke liye file khul nahi paayi: " + path);
    }
    auto writeRow = [&](const std::vector<std::string> &row) {
      for (size_t i = 0; i < row.size(); ++i) {
        if (i > 0)
          out << ",";
        out << escapeCsvField(row[i]);
      }
      out << "\n";
    };
    writeRow(tbl->headers);
    for (const auto &row : tbl->rows) {
      writeRow(row);
    }
    return true;
  }

  // --- web ---
  if (fnName == "page_banao") {
    getWebState().title = expectString(args[0], line, "page_banao");
    getWebState().bodyHtml.clear();
    return nullptr;
  }
  if (fnName == "heading") {
    std::string txt = valueToString(args[0]);
    getWebState().bodyHtml += "    <h1>" + escapeHtml(txt) + "</h1>\n";
    return nullptr;
  }
  if (fnName == "para") {
    std::string txt = valueToString(args[0]);
    getWebState().bodyHtml += "    <p>" + escapeHtml(txt) + "</p>\n";
    return nullptr;
  }
  if (fnName == "button") {
    std::string label = valueToString(args[0]);
    std::string msg = valueToString(args[1]);
    getWebState().bodyHtml += "    <button onclick=\"alert('" +
                              escapeJsSingleQuote(msg) + "')\">" +
                              escapeHtml(label) + "</button>\n";
    return nullptr;
  }
  if (fnName == "static_folder") {
    getWebState().staticDir = expectString(args[0], line, "static_folder");
    return nullptr;
  }
  if (fnName == "html_bhejo") {
    std::string filePath = expectString(args[0], line, "html_bhejo");
    if (!std::holds_alternative<DictPtr>(args[1])) {
      stdlibError(line, "html_bhejo ka dusra argument ek dict hona chahiye.");
    }
    DictPtr data = std::get<DictPtr>(args[1]);

    std::ifstream in(filePath, std::ios::binary);
    if (!in && !getWebState().staticDir.empty()) {
      std::string altPath = getWebState().staticDir + "/" + filePath;
      in.open(altPath, std::ios::binary);
    }
    if (!in) {
      stdlibError(line, "HTML file nahi mili: " + filePath);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string rendered = replacePlaceholders(ss.str(), data);

    getWebState().pendingResponse =
        WebResponse{true, 200, "text/html; charset=UTF-8", rendered};
    return rendered;
  }
  if (fnName == "json_bhejo") {
    std::string jsonStr = valueToJson(args[0]);
    getWebState().pendingResponse =
        WebResponse{true, 200, "application/json; charset=UTF-8", jsonStr};
    return jsonStr;
  }
  if (fnName == "route_get") {
    std::string path = expectString(args[0], line, "route_get");
    std::string cb = expectString(args[1], line, "route_get");
    getWebState().getRoutes[path] = cb;
    return nullptr;
  }
  if (fnName == "route_post") {
    std::string path = expectString(args[0], line, "route_post");
    std::string cb = expectString(args[1], line, "route_post");
    getWebState().postRoutes[path] = cb;
    return nullptr;
  }
  if (fnName == "site_chalao") {
    double portNum = expectNumber(args[0], line, "site_chalao");
    int port = static_cast<int>(portNum);
    if (port <= 0 || port > 65535) {
      stdlibError(line, "Port number 1 se 65535 ke beech hona chahiye.");
    }

    auto handleHttpRequest = [&](const std::string &rawReq) -> std::string {
      std::string method = "GET";
      std::string rawTarget = "/";
      std::istringstream reqLineStream(rawReq);
      reqLineStream >> method >> rawTarget;

      std::string reqPath = rawTarget;
      std::string queryStr;
      auto qPos = rawTarget.find('?');
      if (qPos != std::string::npos) {
        reqPath = rawTarget.substr(0, qPos);
        queryStr = rawTarget.substr(qPos + 1);
      }

      std::string reqBody;
      auto bodyPos = rawReq.find("\r\n\r\n");
      if (bodyPos != std::string::npos) {
        reqBody = rawReq.substr(bodyPos + 4);
      }

      auto reqDict = std::make_shared<ValueDict>();
      reqDict->items["method"] = method;
      reqDict->items["path"] = reqPath;
      reqDict->items["query"] = queryStr;
      reqDict->items["body"] = reqBody;

      WebResponse resp;
      auto &ws = getWebState();

      const auto &routeMap = (method == "POST") ? ws.postRoutes : ws.getRoutes;
      auto rit = routeMap.find(reqPath);
      if (rit != routeMap.end() && getInvoker()) {
        ws.pendingResponse = WebResponse{};
        try {
          Value ret = getInvoker()(rit->second, {reqDict}, line);
          if (ws.pendingResponse.hasResponse) {
            resp = ws.pendingResponse;
          } else if (std::holds_alternative<DictPtr>(ret) ||
                     std::holds_alternative<ListPtr>(ret)) {
            resp = WebResponse{true, 200, "application/json; charset=UTF-8",
                               valueToJson(ret)};
          } else {
            resp = WebResponse{true, 200, "text/html; charset=UTF-8",
                               valueToString(ret)};
          }
        } catch (const std::exception &ex) {
          resp = WebResponse{true, 500, "text/plain; charset=UTF-8",
                             std::string("Server Error: ") + ex.what()};
        }
      } else if (!ws.staticDir.empty() &&
                 reqPath.find("..") == std::string::npos) {
        std::string fileReq = (reqPath == "/") ? "/index.html" : reqPath;
        std::string fullPath = ws.staticDir + fileReq;
        std::ifstream fin(fullPath, std::ios::binary);
        if (fin) {
          std::ostringstream fss;
          fss << fin.rdbuf();
          resp = WebResponse{true, 200, getMimeType(fullPath), fss.str()};
        }
      }

      if (!resp.hasResponse && !ws.bodyHtml.empty() && reqPath == "/") {
        resp = WebResponse{true, 200, "text/html; charset=UTF-8",
                           buildFullHtml(ws)};
      }

      if (!resp.hasResponse) {
        resp = WebResponse{true, 404, "text/plain; charset=UTF-8",
                           "404 Not Found: " + reqPath};
      }

      std::string statusText = (resp.statusCode == 200) ? "OK"
                               : (resp.statusCode == 500)
                                   ? "Internal Server Error"
                                   : "Not Found";
      std::ostringstream out;
      out << "HTTP/1.1 " << resp.statusCode << " " << statusText << "\r\n"
          << "Content-Type: " << resp.contentType << "\r\n"
          << "Content-Length: " << resp.body.size() << "\r\n"
          << "Connection: close\r\n\r\n"
          << resp.body;
      return out.str();
    };

    auto makeHttpError = [](int status, const char *statusText) -> std::string {
      std::string body = std::to_string(status) + " " + statusText;
      std::ostringstream out;
      out << "HTTP/1.1 " << status << " " << statusText << "\r\n"
          << "Content-Type: text/plain; charset=UTF-8\r\n"
          << "Content-Length: " << body.size() << "\r\n"
          << "Connection: close\r\n\r\n"
          << body;
      return out.str();
    };

    auto processHttpClient = [&](auto recvFn, auto sendAllFn) {
      constexpr size_t kMaxHttpRequestBytes = 4U * 1024U * 1024U;
      constexpr size_t kMaxHttpHeaderBytes = 64U * 1024U;
      std::string rawReq;
      char reqBuf[4096];
      size_t headerEnd = std::string::npos;
      size_t contentLength = 0;

      while (true) {
        int received = recvFn(reqBuf, sizeof(reqBuf));
        if (received <= 0) {
          return; // Client disconnected or timed out before completing request
        }
        size_t chunkLen = static_cast<size_t>(received);
        if (rawReq.size() > kMaxHttpRequestBytes ||
            chunkLen > kMaxHttpRequestBytes - rawReq.size()) {
          sendAllFn(makeHttpError(413, "Payload Too Large"));
          return;
        }
        rawReq.append(reqBuf, chunkLen);

        if (headerEnd == std::string::npos) {
          headerEnd = rawReq.find("\r\n\r\n");
          if (headerEnd == std::string::npos) {
            if (rawReq.size() > kMaxHttpHeaderBytes) {
              sendAllFn(makeHttpError(431, "Request Header Fields Too Large"));
              return;
            }
            continue;
          }
          if (headerEnd > kMaxHttpHeaderBytes) {
            sendAllFn(makeHttpError(431, "Request Header Fields Too Large"));
            return;
          }

          // Parse Content-Length line-by-line (case-insensitive)
          std::string hdrs = rawReq.substr(0, headerEnd);
          size_t lineStart = 0;
          bool hasContentLength = false;
          while (lineStart <= hdrs.size()) {
            size_t lineEnd = hdrs.find("\r\n", lineStart);
            if (lineEnd == std::string::npos) lineEnd = hdrs.size();
            std::string hdrLine = hdrs.substr(lineStart, lineEnd - lineStart);
            lineStart = lineEnd + 2;

            size_t colon = hdrLine.find(':');
            if (colon == std::string::npos) continue;
            std::string key = hdrLine.substr(0, colon);
            std::transform(key.begin(), key.end(), key.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (key == "content-length") {
              std::string val = hdrLine.substr(colon + 1);
              size_t first = val.find_first_not_of(" \t");
              size_t last = val.find_last_not_of(" \t");
              if (first == std::string::npos) {
                sendAllFn(makeHttpError(400, "Bad Request"));
                return;
              }
              val = val.substr(first, last - first + 1);
              for (unsigned char ch : val) {
                if (!std::isdigit(ch)) {
                  sendAllFn(makeHttpError(400, "Bad Request"));
                  return;
                }
              }
              uint64_t parsedLen = 0;
              bool overflowed = false;
              for (unsigned char ch : val) {
                uint64_t digit = static_cast<uint64_t>(ch - '0');
                if (parsedLen > (kMaxHttpRequestBytes - digit) / 10ULL) {
                  overflowed = true;
                  break;
                }
                parsedLen = parsedLen * 10ULL + digit;
              }
              size_t maxBody = kMaxHttpRequestBytes - (headerEnd + 4);
              if (overflowed || parsedLen > maxBody) {
                sendAllFn(makeHttpError(413, "Payload Too Large"));
                return;
              }
              if (hasContentLength && parsedLen != contentLength) {
                sendAllFn(makeHttpError(400, "Bad Request"));
                return;
              }
              hasContentLength = true;
              contentLength = static_cast<size_t>(parsedLen);
            }
          }
        }

        if (headerEnd != std::string::npos &&
            rawReq.size() >= headerEnd + 4 + contentLength) {
          rawReq.resize(headerEnd + 4 + contentLength);
          break;
        }
      }

      std::string response = handleHttpRequest(rawReq);
      sendAllFn(response);
    };

#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
      stdlibError(line, "Winsock2 start karne mein dikkat aayi.");
    }
    SOCKET serverSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverSock == INVALID_SOCKET) {
      WSACleanup();
      stdlibError(line, "Socket banane mein dikkat aayi.");
    }
    int opt = 1;
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char *>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<u_short>(port));

    if (bind(serverSock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) ==
        SOCKET_ERROR) {
      closesocket(serverSock);
      WSACleanup();
      stdlibError(line, "Port " + std::to_string(port) +
                            " par server bind nahi ho paaya.");
    }
    if (listen(serverSock, SOMAXCONN) == SOCKET_ERROR) {
      closesocket(serverSock);
      WSACleanup();
      stdlibError(line,
                  "Port " + std::to_string(port) + " par listen fail ho gaya.");
    }

    std::cout << "Naag Web Server chal raha hai: http://localhost:" << port
              << "\n"
              << "(Band karne ke liye Ctrl+C dabayein)\n"
              << std::flush;

    while (true) {
      SOCKET clientSock = accept(serverSock, nullptr, nullptr);
      if (clientSock == INVALID_SOCKET)
        continue;
      DWORD timeoutMs = 5000;
      setsockopt(clientSock, SOL_SOCKET, SO_RCVTIMEO,
                 reinterpret_cast<const char *>(&timeoutMs), sizeof(timeoutMs));
      processHttpClient(
          [&](char *buf, size_t len) -> int {
            return recv(clientSock, buf, static_cast<int>(len), 0);
          },
          [&](const std::string &resp) {
            size_t sentTotal = 0;
            while (sentTotal < resp.size()) {
              int n = send(clientSock, resp.data() + sentTotal,
                           static_cast<int>(resp.size() - sentTotal), 0);
              if (n <= 0) break;
              sentTotal += static_cast<size_t>(n);
            }
          });
      shutdown(clientSock, SD_SEND);
      closesocket(clientSock);
    }
    closesocket(serverSock);
    WSACleanup();
#else
    int serverSock = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSock < 0) {
      stdlibError(line, "Socket banane mein dikkat aayi.");
    }
    int opt = 1;
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<uint16_t>(port));

    if (bind(serverSock, reinterpret_cast<struct sockaddr *>(&addr),
             sizeof(addr)) < 0) {
      close(serverSock);
      stdlibError(line, "Port " + std::to_string(port) +
                            " par server bind nahi ho paaya.");
    }
    if (listen(serverSock, 16) < 0) {
      close(serverSock);
      stdlibError(line,
                  "Port " + std::to_string(port) + " par listen fail ho gaya.");
    }

    std::cout << "Naag Web Server chal raha hai: http://localhost:" << port
              << "\n"
              << "(Band karne ke liye Ctrl+C dabayein)\n"
              << std::flush;

    while (true) {
      int clientSock = accept(serverSock, nullptr, nullptr);
      if (clientSock < 0)
        continue;
      struct timeval tv{};
      tv.tv_sec = 5;
      tv.tv_usec = 0;
      setsockopt(clientSock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
      processHttpClient(
          [&](char *buf, size_t len) -> int {
            ssize_t r = recv(clientSock, buf, len, 0);
            return (r <= 0) ? -1 : static_cast<int>(r);
          },
          [&](const std::string &resp) {
            size_t sentTotal = 0;
            while (sentTotal < resp.size()) {
              ssize_t n = send(clientSock, resp.data() + sentTotal,
                               resp.size() - sentTotal, 0);
              if (n <= 0) break;
              sentTotal += static_cast<size_t>(n);
            }
          });
      shutdown(clientSock, SHUT_WR);
      close(clientSock);
    }
    close(serverSock);
#endif
    return nullptr;
  }

  // --- game ---
  if (fnName == "game_window") {
    auto &gs = getGameState();
    gs = GameState{};
    gs.width = static_cast<int>(expectNumber(args[0], line, "game_window"));
    gs.height = static_cast<int>(expectNumber(args[1], line, "game_window"));
    gs.title = expectString(args[2], line, "game_window");
    gs.bgColor = expectString(args[3], line, "game_window");
    return nullptr;
  }
  if (fnName == "player_banao") {
    auto &gs = getGameState();
    gs.player.created = true;
    gs.player.startX = expectNumber(args[0], line, "player_banao");
    gs.player.startY = expectNumber(args[1], line, "player_banao");
    gs.player.x = gs.player.startX;
    gs.player.y = gs.player.startY;
    gs.player.w = expectNumber(args[2], line, "player_banao");
    gs.player.h = expectNumber(args[3], line, "player_banao");
    gs.player.color = expectString(args[4], line, "player_banao");
    gs.player.vx = 0;
    gs.player.vy = 0;
    gs.player.onGround = false;
    gs.player.score = 0;
    gs.player.alive = true;

    auto pDict = std::make_shared<ValueDict>();
    pDict->items["x"] = gs.player.x;
    pDict->items["y"] = gs.player.y;
    pDict->items["w"] = gs.player.w;
    pDict->items["h"] = gs.player.h;
    pDict->items["score"] = gs.player.score;
    pDict->items["alive"] = gs.player.alive;
    return pDict;
  }
  if (fnName == "gravity_lagao") {
    auto &gs = getGameState();
    gs.gravity = expectNumber(args[0], line, "gravity_lagao");
    gs.jumpForce = std::abs(expectNumber(args[1], line, "gravity_lagao"));
    return nullptr;
  }
  if (fnName == "platform_banao") {
    GameRect r;
    r.x = expectNumber(args[0], line, "platform_banao");
    r.y = expectNumber(args[1], line, "platform_banao");
    r.w = expectNumber(args[2], line, "platform_banao");
    r.h = expectNumber(args[3], line, "platform_banao");
    r.color = expectString(args[4], line, "platform_banao");
    getGameState().platforms.push_back(std::move(r));
    return nullptr;
  }
  if (fnName == "coin_banao") {
    GameCoin c;
    c.x = expectNumber(args[0], line, "coin_banao");
    c.y = expectNumber(args[1], line, "coin_banao");
    c.points = expectNumber(args[2], line, "coin_banao");
    c.collected = false;
    getGameState().coins.push_back(c);
    return nullptr;
  }
  if (fnName == "enemy_banao") {
    GameEnemy e;
    e.startX = expectNumber(args[0], line, "enemy_banao");
    e.x = e.startX;
    e.y = expectNumber(args[1], line, "enemy_banao");
    e.w = expectNumber(args[2], line, "enemy_banao");
    e.h = expectNumber(args[3], line, "enemy_banao");
    e.patrolDist = expectNumber(args[4], line, "enemy_banao");
    e.speed = expectNumber(args[5], line, "enemy_banao");
    e.dir = 1.0;
    e.alive = true;
    getGameState().enemies.push_back(e);
    return nullptr;
  }
  if (fnName == "camera_follow") {
    (void)args[0];
    getGameState().cameraFollow = true;
    return nullptr;
  }
  if (fnName == "game_chalao") {
#ifndef _WIN32
    stdlibError(
        line, "'lao \"game\"' abhi sirf Windows Win32 GDI par supported hai.");
#else
    auto &gs = getGameState();
    HINSTANCE hInst = GetModuleHandleA(nullptr);
    const char *kClassName = "NaagGameWindowClass";

    WNDCLASSA wc{};
    wc.lpfnWndProc = NaagGameWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kClassName;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    RegisterClassA(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect{0, 0, gs.width, gs.height};
    AdjustWindowRect(&rect, style, FALSE);

    HWND hwnd = CreateWindowExA(0, kClassName, gs.title.c_str(), style,
                                CW_USEDEFAULT, CW_USEDEFAULT,
                                rect.right - rect.left, rect.bottom - rect.top,
                                nullptr, nullptr, hInst, nullptr);

    if (!hwnd) {
      stdlibError(line, "Game window khul nahi paaya.");
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    HDC hdcWindow = GetDC(hwnd);
    HDC hdcBack = CreateCompatibleDC(hdcWindow);
    HBITMAP hbmBack = CreateCompatibleBitmap(hdcWindow, gs.width, gs.height);
    HBITMAP hbmOld = static_cast<HBITMAP>(SelectObject(hdcBack, hbmBack));
    HFONT hFont =
        CreateFontA(20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                    DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    HFONT hSmallFont =
        CreateFontA(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");

    bool running = true;
    MSG msg{};
    while (running) {
      ULONGLONG frameStart = GetTickCount64();

      while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
          running = false;
          break;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
      }
      if (!running)
        break;

      if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
        running = false;
        break;
      }

      // Input & Physics
      if (gs.player.created && gs.player.alive) {
        gs.player.vx = 0.0;
        if ((GetAsyncKeyState(VK_LEFT) & 0x8000) ||
            (GetAsyncKeyState('A') & 0x8000)) {
          gs.player.vx = -gs.moveSpeed;
        }
        if ((GetAsyncKeyState(VK_RIGHT) & 0x8000) ||
            (GetAsyncKeyState('D') & 0x8000)) {
          gs.player.vx = gs.moveSpeed;
        }
        if (((GetAsyncKeyState(VK_SPACE) & 0x8000) ||
             (GetAsyncKeyState('W') & 0x8000) ||
             (GetAsyncKeyState(VK_UP) & 0x8000)) &&
            gs.player.onGround) {
          gs.player.vy = -gs.jumpForce;
          gs.player.onGround = false;
        }

        gs.player.vy = std::min(gs.player.vy + gs.gravity, 18.0);

        // Horizontal step + collision
        gs.player.x += gs.player.vx;
        if (gs.player.x < 0.0)
          gs.player.x = 0.0;
        for (const auto &p : gs.platforms) {
          if (aabbOverlap(gs.player.x, gs.player.y, gs.player.w, gs.player.h,
                          p.x, p.y, p.w, p.h)) {
            if (gs.player.vx > 0.0)
              gs.player.x = p.x - gs.player.w;
            else if (gs.player.vx < 0.0)
              gs.player.x = p.x + p.w;
          }
        }

        // Vertical step + collision
        double prevBottom = gs.player.y + gs.player.h;
        gs.player.y += gs.player.vy;
        gs.player.onGround = false;
        for (const auto &p : gs.platforms) {
          if (aabbOverlap(gs.player.x, gs.player.y, gs.player.w, gs.player.h,
                          p.x, p.y, p.w, p.h)) {
            if (gs.player.vy > 0.0) {
              gs.player.y = p.y - gs.player.h;
              gs.player.vy = 0.0;
              gs.player.onGround = true;
            } else if (gs.player.vy < 0.0) {
              gs.player.y = p.y + p.h;
              gs.player.vy = 0.0;
            }
          }
        }

        // Fall off screen reset
        if (gs.player.y > gs.height + 100.0) {
          gs.player.x = gs.player.startX;
          gs.player.y = gs.player.startY;
          gs.player.vx = 0.0;
          gs.player.vy = 0.0;
          gs.cameraX = 0.0;
        }

        // Coins
        for (auto &c : gs.coins) {
          if (!c.collected &&
              aabbOverlap(gs.player.x, gs.player.y, gs.player.w, gs.player.h,
                          c.x - 12.0, c.y - 12.0, 24.0, 24.0)) {
            c.collected = true;
            gs.player.score += c.points;
          }
        }

        // Enemies
        for (auto &e : gs.enemies) {
          if (!e.alive)
            continue;
          e.x += e.dir * e.speed;
          if (e.x >= e.startX + e.patrolDist) {
            e.x = e.startX + e.patrolDist;
            e.dir = -1.0;
          } else if (e.x <= e.startX) {
            e.x = e.startX;
            e.dir = 1.0;
          }

          if (aabbOverlap(gs.player.x, gs.player.y, gs.player.w, gs.player.h,
                          e.x, e.y, e.w, e.h)) {
            if (gs.player.vy > 0.0 && prevBottom <= e.y + e.h * 0.55) {
              e.alive = false;
              gs.player.vy = -gs.jumpForce * 0.7;
              gs.player.score += 50.0;
            } else {
              gs.player.x = gs.player.startX;
              gs.player.y = gs.player.startY;
              gs.player.vx = 0.0;
              gs.player.vy = 0.0;
              gs.cameraX = 0.0;
            }
          }
        }

        if (gs.cameraFollow) {
          gs.cameraX = std::max(0.0, gs.player.x - gs.width * 0.35);
        }
      }

      // Render backbuffer
      HBRUSH bgBrush = CreateSolidBrush(parseColorRef(gs.bgColor));
      RECT fullRect{0, 0, gs.width, gs.height};
      FillRect(hdcBack, &fullRect, bgBrush);
      DeleteObject(bgBrush);

      int cam = static_cast<int>(gs.cameraX);

      // Platforms
      for (const auto &p : gs.platforms) {
        int px = static_cast<int>(p.x) - cam;
        int py = static_cast<int>(p.y);
        int pw = static_cast<int>(p.w);
        int ph = static_cast<int>(p.h);
        if (px + pw < 0 || px > gs.width)
          continue;
        HBRUSH br = CreateSolidBrush(parseColorRef(p.color));
        RECT pr{px, py, px + pw, py + ph};
        FillRect(hdcBack, &pr, br);
        DeleteObject(br);
      }

      // Coins
      HBRUSH coinBrush = CreateSolidBrush(RGB(255, 215, 0));
      HPEN coinPen = CreatePen(PS_SOLID, 2, RGB(218, 165, 32));
      HGDIOBJ oldBrush = SelectObject(hdcBack, coinBrush);
      HGDIOBJ oldPen = SelectObject(hdcBack, coinPen);
      for (const auto &c : gs.coins) {
        if (c.collected)
          continue;
        int cx = static_cast<int>(c.x) - cam;
        int cy = static_cast<int>(c.y);
        if (cx + 14 < 0 || cx - 14 > gs.width)
          continue;
        Ellipse(hdcBack, cx - 12, cy - 12, cx + 12, cy + 12);
      }
      SelectObject(hdcBack, oldBrush);
      SelectObject(hdcBack, oldPen);
      DeleteObject(coinBrush);
      DeleteObject(coinPen);

      // Enemies
      for (const auto &e : gs.enemies) {
        if (!e.alive)
          continue;
        int ex = static_cast<int>(e.x) - cam;
        int ey = static_cast<int>(e.y);
        int ew = static_cast<int>(e.w);
        int eh = static_cast<int>(e.h);
        if (ex + ew < 0 || ex > gs.width)
          continue;
        HBRUSH eBrush = CreateSolidBrush(RGB(139, 69, 19));
        RECT er{ex, ey, ex + ew, ey + eh};
        FillRect(hdcBack, &er, eBrush);
        DeleteObject(eBrush);

        HBRUSH eyeBrush = CreateSolidBrush(RGB(255, 255, 255));
        RECT e1{ex + 5, ey + 7, ex + 11, ey + 14};
        RECT e2{ex + ew - 11, ey + 7, ex + ew - 5, ey + 14};
        FillRect(hdcBack, &e1, eyeBrush);
        FillRect(hdcBack, &e2, eyeBrush);
        DeleteObject(eyeBrush);
      }

      // Player
      if (gs.player.created && gs.player.alive) {
        int px = static_cast<int>(gs.player.x) - cam;
        int py = static_cast<int>(gs.player.y);
        int pw = static_cast<int>(gs.player.w);
        int ph = static_cast<int>(gs.player.h);
        HBRUSH pBrush = CreateSolidBrush(parseColorRef(gs.player.color));
        RECT pr{px, py, px + pw, py + ph};
        FillRect(hdcBack, &pr, pBrush);
        DeleteObject(pBrush);

        HBRUSH eyeBrush = CreateSolidBrush(RGB(255, 255, 255));
        RECT eye{px + pw - 11, py + 8, px + pw - 5, py + 15};
        FillRect(hdcBack, &eye, eyeBrush);
        DeleteObject(eyeBrush);
      }

      // Score HUD
      SetBkMode(hdcBack, TRANSPARENT);
      SetTextColor(hdcBack, RGB(255, 255, 255));
      HGDIOBJ oldFont = SelectObject(hdcBack, hFont);
      std::string hud =
          "SCORE: " + std::to_string(static_cast<long long>(gs.player.score));
      TextOutA(hdcBack, 16, 12, hud.c_str(), static_cast<int>(hud.size()));

      SelectObject(hdcBack, hSmallFont);
      const char *hint =
          "Move: Arrows / A,D  |  Jump: Space / W / Up  |  Quit: ESC";
      TextOutA(hdcBack, 16, 38, hint, static_cast<int>(strlen(hint)));
      SelectObject(hdcBack, oldFont);

      BitBlt(hdcWindow, 0, 0, gs.width, gs.height, hdcBack, 0, 0, SRCCOPY);

      ULONGLONG elapsed = GetTickCount64() - frameStart;
      if (elapsed < 16) {
        Sleep(static_cast<DWORD>(16 - elapsed));
      }
    }

    SelectObject(hdcBack, hbmOld);
    DeleteObject(hbmBack);
    DeleteDC(hdcBack);
    DeleteObject(hFont);
    DeleteObject(hSmallFont);
    ReleaseDC(hwnd, hdcWindow);
    if (IsWindow(hwnd)) {
      DestroyWindow(hwnd);
    }
    return nullptr;
#endif
  }

  // --- ml_box ---
  if (fnName == "train_regression") {
    ListPtr xList = expectList(args[0], line, "train_regression");
    std::vector<double> yVec = extract1DNumbers(args[1], line, "train_regression");
    if (xList->items.empty() || xList->items.size() != yVec.size()) {
      stdlibError(line, "train_regression: X aur y ka size barabar aur non-empty hona chahiye.");
    }

    std::vector<std::vector<double>> X;
    if (std::holds_alternative<ListPtr>(xList->items[0])) {
      X = extract2DNumbers(args[0], line, "train_regression");
    } else {
      for (const auto &v : xList->items) {
        X.push_back({expectNumber(v, line, "train_regression")});
      }
    }
    size_t n = X.size();
    size_t d = X[0].size();

    // Standardize features for stable gradient descent
    std::vector<double> mean(d, 0.0), stddev(d, 1.0);
    for (size_t j = 0; j < d; ++j) {
      for (size_t i = 0; i < n; ++i) mean[j] += X[i][j];
      mean[j] /= static_cast<double>(n);
      double var = 0.0;
      for (size_t i = 0; i < n; ++i) {
        double diff = X[i][j] - mean[j];
        var += diff * diff;
      }
      stddev[j] = std::sqrt(var / static_cast<double>(n));
      if (stddev[j] < 1e-9) stddev[j] = 1.0;
    }

    std::vector<double> wNorm(d, 0.0);
    double bNorm = 0.0;
    double lr = 0.05;
    for (int epoch = 0; epoch < 3000; ++epoch) {
      std::vector<double> gradW(d, 0.0);
      double gradB = 0.0;
      for (size_t i = 0; i < n; ++i) {
        double pred = bNorm;
        for (size_t j = 0; j < d; ++j) {
          pred += wNorm[j] * ((X[i][j] - mean[j]) / stddev[j]);
        }
        double err = pred - yVec[i];
        gradB += err;
        for (size_t j = 0; j < d; ++j) {
          gradW[j] += err * ((X[i][j] - mean[j]) / stddev[j]);
        }
      }
      bNorm -= lr * (gradB / static_cast<double>(n));
      for (size_t j = 0; j < d; ++j) {
        wNorm[j] -= lr * (gradW[j] / static_cast<double>(n));
      }
    }

    RegressionModel model;
    model.weights.resize(d);
    model.bias = bNorm;
    for (size_t j = 0; j < d; ++j) {
      model.weights[j] = wNorm[j] / stddev[j];
      model.bias -= model.weights[j] * mean[j];
    }

    int id = static_cast<int>(getMLStore().regressions.size());
    getMLStore().regressions.push_back(std::move(model));

    auto handle = std::make_shared<ValueDict>();
    handle->items["__type"] = std::string("regression");
    handle->items["__id"] = static_cast<double>(id);
    return handle;
  }
  if (fnName == "predict_regression") {
    int id = getModelId(args[0], "regression", line, "predict_regression");
    const auto &model = getMLStore().regressions[static_cast<size_t>(id)];
    std::vector<double> x;
    if (std::holds_alternative<double>(args[1])) {
      x.push_back(std::get<double>(args[1]));
    } else {
      x = extract1DNumbers(args[1], line, "predict_regression");
    }
    if (x.size() != model.weights.size()) {
      stdlibError(line, "predict_regression: feature count match nahi karta.");
    }
    double pred = model.bias;
    for (size_t j = 0; j < x.size(); ++j) {
      pred += model.weights[j] * x[j];
    }
    return pred;
  }
  if (fnName == "train_knn") {
    auto X = extract2DNumbers(args[0], line, "train_knn");
    ListPtr yList = expectList(args[1], line, "train_knn");
    int k = static_cast<int>(expectNumber(args[2], line, "train_knn"));
    if (X.empty() || X.size() != yList->items.size() || k <= 0) {
      stdlibError(line, "train_knn: valid X, y aur positive k chahiye.");
    }
    KNNModel knn;
    knn.X = std::move(X);
    knn.y = yList->items;
    knn.k = k;

    int id = static_cast<int>(getMLStore().knns.size());
    getMLStore().knns.push_back(std::move(knn));

    auto handle = std::make_shared<ValueDict>();
    handle->items["__type"] = std::string("knn");
    handle->items["__id"] = static_cast<double>(id);
    return handle;
  }
  if (fnName == "predict_knn") {
    int id = getModelId(args[0], "knn", line, "predict_knn");
    const auto &knn = getMLStore().knns[static_cast<size_t>(id)];
    auto pt = extract1DNumbers(args[1], line, "predict_knn");

    std::vector<std::pair<double, size_t>> dists;
    dists.reserve(knn.X.size());
    for (size_t i = 0; i < knn.X.size(); ++i) {
      if (knn.X[i].size() != pt.size()) {
        stdlibError(line, "predict_knn: point dimensions match nahi karte.");
      }
      double sumSq = 0.0;
      for (size_t j = 0; j < pt.size(); ++j) {
        double diff = knn.X[i][j] - pt[j];
        sumSq += diff * diff;
      }
      dists.push_back({std::sqrt(sumSq), i});
    }
    std::sort(dists.begin(), dists.end(),
              [](const auto &a, const auto &b) { return a.first < b.first; });

    int limit = std::min(knn.k, static_cast<int>(dists.size()));
    std::unordered_map<std::string, int> counts;
    std::unordered_map<std::string, Value> labelMap;
    for (int i = 0; i < limit; ++i) {
      const Value &lbl = knn.y[dists[static_cast<size_t>(i)].second];
      std::string key = valueToString(lbl);
      counts[key]++;
      labelMap[key] = lbl;
    }
    std::string bestKey;
    int bestCount = -1;
    for (const auto &kv : counts) {
      if (kv.second > bestCount) {
        bestCount = kv.second;
        bestKey = kv.first;
      }
    }
    return labelMap[bestKey];
  }
  if (fnName == "kmeans_cluster") {
    auto X = extract2DNumbers(args[0], line, "kmeans_cluster");
    int k = static_cast<int>(expectNumber(args[1], line, "kmeans_cluster"));
    int epochs = static_cast<int>(expectNumber(args[2], line, "kmeans_cluster"));
    if (X.empty() || k <= 0 || static_cast<size_t>(k) > X.size()) {
      stdlibError(line, "kmeans_cluster: valid data aur 1 <= k <= N chahiye.");
    }
    size_t n = X.size();
    size_t d = X[0].size();
    std::vector<std::vector<double>> centroids(X.begin(), X.begin() + k);
    std::vector<int> labels(n, 0);

    for (int ep = 0; ep < epochs; ++ep) {
      for (size_t i = 0; i < n; ++i) {
        double bestDist = 1e30;
        int bestC = 0;
        for (int c = 0; c < k; ++c) {
          double dist = 0.0;
          for (size_t j = 0; j < d; ++j) {
            double diff = X[i][j] - centroids[static_cast<size_t>(c)][j];
            dist += diff * diff;
          }
          if (dist < bestDist) {
            bestDist = dist;
            bestC = c;
          }
        }
        labels[i] = bestC;
      }
      std::vector<std::vector<double>> sums(static_cast<size_t>(k),
                                            std::vector<double>(d, 0.0));
      std::vector<int> counts(static_cast<size_t>(k), 0);
      for (size_t i = 0; i < n; ++i) {
        int c = labels[i];
        counts[static_cast<size_t>(c)]++;
        for (size_t j = 0; j < d; ++j) {
          sums[static_cast<size_t>(c)][j] += X[i][j];
        }
      }
      for (int c = 0; c < k; ++c) {
        if (counts[static_cast<size_t>(c)] > 0) {
          for (size_t j = 0; j < d; ++j) {
            centroids[static_cast<size_t>(c)][j] =
                sums[static_cast<size_t>(c)][j] / counts[static_cast<size_t>(c)];
          }
        }
      }
    }

    auto outCentroids = std::make_shared<ValueList>();
    for (const auto &cent : centroids) {
      auto row = std::make_shared<ValueList>();
      for (double val : cent) row->items.emplace_back(val);
      outCentroids->items.emplace_back(std::move(row));
    }
    auto outLabels = std::make_shared<ValueList>();
    for (int lbl : labels) outLabels->items.emplace_back(static_cast<double>(lbl));

    auto res = std::make_shared<ValueDict>();
    res->items["centroids"] = std::move(outCentroids);
    res->items["labels"] = std::move(outLabels);
    return res;
  }
  if (fnName == "neural_banao") {
    int inSz = static_cast<int>(expectNumber(args[0], line, "neural_banao"));
    int hidSz = static_cast<int>(expectNumber(args[1], line, "neural_banao"));
    int outSz = static_cast<int>(expectNumber(args[2], line, "neural_banao"));
    double lr = expectNumber(args[3], line, "neural_banao");
    if (inSz <= 0 || hidSz <= 0 || outSz <= 0 || lr <= 0.0) {
      stdlibError(line, "neural_banao: sizes aur learning rate positive hone chahiye.");
    }

    MLPNet net;
    net.inSize = inSz;
    net.hidSize = hidSz;
    net.outSize = outSz;
    net.lr = lr;

    static thread_local std::mt19937 rng(42);
    std::normal_distribution<double> dist1(0.0, std::sqrt(1.0 / inSz));
    std::normal_distribution<double> dist2(0.0, std::sqrt(1.0 / hidSz));

    net.W1.assign(static_cast<size_t>(hidSz), std::vector<double>(static_cast<size_t>(inSz)));
    net.b1.assign(static_cast<size_t>(hidSz), 0.0);
    for (int i = 0; i < hidSz; ++i)
      for (int j = 0; j < inSz; ++j)
        net.W1[static_cast<size_t>(i)][static_cast<size_t>(j)] = dist1(rng);

    net.W2.assign(static_cast<size_t>(outSz), std::vector<double>(static_cast<size_t>(hidSz)));
    net.b2.assign(static_cast<size_t>(outSz), 0.0);
    for (int i = 0; i < outSz; ++i)
      for (int j = 0; j < hidSz; ++j)
        net.W2[static_cast<size_t>(i)][static_cast<size_t>(j)] = dist2(rng);

    int id = static_cast<int>(getMLStore().mlps.size());
    getMLStore().mlps.push_back(std::move(net));

    auto handle = std::make_shared<ValueDict>();
    handle->items["__type"] = std::string("mlp");
    handle->items["__id"] = static_cast<double>(id);
    return handle;
  }
  if (fnName == "neural_train") {
    int id = getModelId(args[0], "mlp", line, "neural_train");
    auto &net = getMLStore().mlps[static_cast<size_t>(id)];
    auto X = extract2DNumbers(args[1], line, "neural_train");
    auto Y = extract2DNumbers(args[2], line, "neural_train");
    int epochs = static_cast<int>(expectNumber(args[3], line, "neural_train"));
    if (X.empty() || X.size() != Y.size() || epochs <= 0) {
      stdlibError(line, "neural_train: valid X, Y aur epochs > 0 chahiye.");
    }

    int logStep = std::max(1, epochs / 5);
    double lastLoss = 0.0;
    std::vector<double> hid(static_cast<size_t>(net.hidSize));
    std::vector<double> out(static_cast<size_t>(net.outSize));
    std::vector<double> dOut(static_cast<size_t>(net.outSize));
    std::vector<double> dHid(static_cast<size_t>(net.hidSize));

    for (int ep = 1; ep <= epochs; ++ep) {
      double totalLoss = 0.0;
      for (size_t s = 0; s < X.size(); ++s) {
        // Forward
        for (int h = 0; h < net.hidSize; ++h) {
          double z = net.b1[static_cast<size_t>(h)];
          for (int i = 0; i < net.inSize; ++i) {
            z += net.W1[static_cast<size_t>(h)][static_cast<size_t>(i)] * X[s][static_cast<size_t>(i)];
          }
          hid[static_cast<size_t>(h)] = std::tanh(z);
        }
        for (int o = 0; o < net.outSize; ++o) {
          double z = net.b2[static_cast<size_t>(o)];
          for (int h = 0; h < net.hidSize; ++h) {
            z += net.W2[static_cast<size_t>(o)][static_cast<size_t>(h)] * hid[static_cast<size_t>(h)];
          }
          out[static_cast<size_t>(o)] = sigmoidFn(z);
          double diff = out[static_cast<size_t>(o)] - Y[s][static_cast<size_t>(o)];
          totalLoss += 0.5 * diff * diff;
          dOut[static_cast<size_t>(o)] = diff * out[static_cast<size_t>(o)] * (1.0 - out[static_cast<size_t>(o)]);
        }

        // Backprop
        for (int h = 0; h < net.hidSize; ++h) {
          double sum = 0.0;
          for (int o = 0; o < net.outSize; ++o) {
            sum += dOut[static_cast<size_t>(o)] * net.W2[static_cast<size_t>(o)][static_cast<size_t>(h)];
          }
          double hv = hid[static_cast<size_t>(h)];
          dHid[static_cast<size_t>(h)] = sum * (1.0 - hv * hv);
        }

        for (int o = 0; o < net.outSize; ++o) {
          net.b2[static_cast<size_t>(o)] -= net.lr * dOut[static_cast<size_t>(o)];
          for (int h = 0; h < net.hidSize; ++h) {
            net.W2[static_cast<size_t>(o)][static_cast<size_t>(h)] -=
                net.lr * dOut[static_cast<size_t>(o)] * hid[static_cast<size_t>(h)];
          }
        }
        for (int h = 0; h < net.hidSize; ++h) {
          net.b1[static_cast<size_t>(h)] -= net.lr * dHid[static_cast<size_t>(h)];
          for (int i = 0; i < net.inSize; ++i) {
            net.W1[static_cast<size_t>(h)][static_cast<size_t>(i)] -=
                net.lr * dHid[static_cast<size_t>(h)] * X[s][static_cast<size_t>(i)];
          }
        }
      }
      lastLoss = totalLoss / static_cast<double>(X.size());
      if (ep == 1 || ep % logStep == 0 || ep == epochs) {
        std::cout << "Epoch " << ep << "/" << epochs << " | Loss: " << lastLoss << "\n";
      }
    }
    return lastLoss;
  }
  if (fnName == "neural_predict") {
    int id = getModelId(args[0], "mlp", line, "neural_predict");
    const auto &net = getMLStore().mlps[static_cast<size_t>(id)];
    auto x = extract1DNumbers(args[1], line, "neural_predict");
    if (static_cast<int>(x.size()) != net.inSize) {
      stdlibError(line, "neural_predict: input size match nahi karta.");
    }
    std::vector<double> hid(static_cast<size_t>(net.hidSize));
    for (int h = 0; h < net.hidSize; ++h) {
      double z = net.b1[static_cast<size_t>(h)];
      for (int i = 0; i < net.inSize; ++i) {
        z += net.W1[static_cast<size_t>(h)][static_cast<size_t>(i)] * x[static_cast<size_t>(i)];
      }
      hid[static_cast<size_t>(h)] = std::tanh(z);
    }
    auto outList = std::make_shared<ValueList>();
    for (int o = 0; o < net.outSize; ++o) {
      double z = net.b2[static_cast<size_t>(o)];
      for (int h = 0; h < net.hidSize; ++h) {
        z += net.W2[static_cast<size_t>(o)][static_cast<size_t>(h)] * hid[static_cast<size_t>(h)];
      }
      outList->items.emplace_back(sigmoidFn(z));
    }
    return outList;
  }

  // --- ai_box ---
  if (fnName == "ai_local_pucho") {
    std::string model = expectString(args[0], line, "ai_local_pucho");
    std::string prompt = expectString(args[1], line, "ai_local_pucho");

    std::string ollamaBody = "{\"model\":\"" + escapeJson(model) +
                             "\",\"prompt\":\"" + escapeJson(prompt) +
                             "\",\"stream\":false}";
    std::string resp = httpPostLocal("127.0.0.1", 11434, "/api/generate", ollamaBody);
    if (!resp.empty()) {
      std::string text = extractJsonStringField(resp, "response");
      if (!text.empty()) return text;
    }

    std::string llamaBody = "{\"model\":\"" + escapeJson(model) +
                            "\",\"messages\":[{\"role\":\"user\",\"content\":\"" +
                            escapeJson(prompt) + "\"}]}";
    resp = httpPostLocal("127.0.0.1", 9931, "/v1/chat/completions", llamaBody);
    if (!resp.empty()) {
      std::string text = extractJsonStringField(resp, "content");
      if (!text.empty()) return text;
    }

    stdlibError(line, "Local AI server (Ollama :11434 ya llama-server :9931) nahi mila.");
  }
  if (fnName == "ai_gemini_pucho") {
#ifndef _WIN32
    stdlibError(line, "'ai_gemini_pucho' abhi Windows WinHTTP par supported hai.");
#else
    std::string apiKey = expectString(args[0], line, "ai_gemini_pucho");
    std::string prompt = expectString(args[1], line, "ai_gemini_pucho");

    std::string body = "{\"contents\":[{\"parts\":[{\"text\":\"" +
                       escapeJson(prompt) + "\"}]}]}";

    HINTERNET hSession = WinHttpOpen(L"Naag-AI-Client/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
      stdlibError(line, "WinHTTP session open nahi ho paaya.");
    }
    HINTERNET hConnect = WinHttpConnect(hSession, L"generativelanguage.googleapis.com",
                                        INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
      WinHttpCloseHandle(hSession);
      stdlibError(line, "Gemini server se connect nahi ho paaya.");
    }

    std::wstring wPath = L"/v1beta/models/gemini-2.5-flash:generateContent?key=" +
                         std::wstring(apiKey.begin(), apiKey.end());
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", wPath.c_str(),
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    if (!hRequest) {
      WinHttpCloseHandle(hConnect);
      WinHttpCloseHandle(hSession);
      stdlibError(line, "Gemini HTTP request nahi ban paayi.");
    }

    const wchar_t *headers = L"Content-Type: application/json\r\n";
    BOOL sent = WinHttpSendRequest(hRequest, headers, static_cast<DWORD>(-1L),
                                   const_cast<char *>(body.data()),
                                   static_cast<DWORD>(body.size()),
                                   static_cast<DWORD>(body.size()), 0);
    if (!sent || !WinHttpReceiveResponse(hRequest, nullptr)) {
      WinHttpCloseHandle(hRequest);
      WinHttpCloseHandle(hConnect);
      WinHttpCloseHandle(hSession);
      stdlibError(line, "Gemini API request fail ho gayi.");
    }

    std::string respStr;
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
      std::string chunkBuf(avail, '\0');
      DWORD readBytes = 0;
      if (WinHttpReadData(hRequest, &chunkBuf[0], avail, &readBytes)) {
        respStr.append(chunkBuf.data(), readBytes);
      }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    std::string answer = extractJsonStringField(respStr, "text");
    if (answer.empty()) {
      std::string errMsg = extractJsonStringField(respStr, "message");
      stdlibError(line, errMsg.empty() ? "Gemini se valid response nahi mila." : ("Gemini Error: " + errMsg));
    }
    return answer;
#endif
  }

  if (fnName == "http_get") {
    std::string url = expectString(args[0], line, "http_get");
    return httpRequestUrl(url, "GET", "", line);
  }
  if (fnName == "http_post") {
    std::string url = expectString(args[0], line, "http_post");
    std::string body = std::holds_alternative<std::string>(args[1])
                           ? std::get<std::string>(args[1])
                           : valueToJson(args[1]);
    return httpRequestUrl(url, "POST", body, line);
  }

  // --- json_box ---
  if (fnName == "json_padho") {
    std::string raw = expectString(args[0], line, "json_padho");
    JsonParser parser(raw, line);
    return parser.parse();
  }
  if (fnName == "json_likho") {
    return valueToJson(args[0]);
  }

  // --- system ---
  if (fnName == "chalao") {
    std::string cmd = expectString(args[0], line, "chalao");
#ifdef _WIN32
    FILE *pipe = _popen(cmd.c_str(), "r");
#else
    FILE *pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) {
      stdlibError(line, "Command chalane mein dikkat aayi: " + cmd);
    }
    std::string output;
    char buf[512];
    while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
      output += buf;
    }
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return output;
  }
  if (fnName == "files_dikhao") {
    std::string folder = expectString(args[0], line, "files_dikhao");
    auto list = std::make_shared<ValueList>();
#ifdef _WIN32
    std::string pattern = folder + "\\*";
    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
      stdlibError(line, "Folder khul nahi paaya: " + folder);
    }
    do {
      std::string name = fd.cFileName;
      if (name != "." && name != "..") {
        list->items.emplace_back(name);
      }
    } while (FindNextFileA(hFind, &fd) != 0);
    FindClose(hFind);
#else
    DIR *dir = opendir(folder.c_str());
    if (!dir) {
      stdlibError(line, "Folder khul nahi paaya: " + folder);
    }
    struct dirent *ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
      std::string name = ent->d_name;
      if (name != "." && name != "..") {
        list->items.emplace_back(name);
      }
    }
    closedir(dir);
#endif
    return list;
  }
  if (fnName == "file_hai") {
    std::string path = expectString(args[0], line, "file_hai");
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES;
#else
    std::ifstream f(path);
    return f.good();
#endif
  }
  if (fnName == "folder_banao") {
    std::string path = expectString(args[0], line, "folder_banao");
#ifdef _WIN32
    if (CreateDirectoryA(path.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS) {
      return true;
    }
    return false;
#else
    if (mkdir(path.c_str(), 0755) == 0 || errno == EEXIST) {
      return true;
    }
    return false;
#endif
  }
  if (fnName == "samay") {
    std::time_t now = std::time(nullptr);
    char buf[64];
    std::tm *tmPtr = std::localtime(&now);
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tmPtr);
    return std::string(buf);
  }
  if (fnName == "env_pucho") {
    std::string key = expectString(args[0], line, "env_pucho");
    const char *val = std::getenv(key.c_str());
    return val ? std::string(val) : std::string("");
  }

  // --- text_box ---
  if (fnName == "tukde") {
    std::string s = valueToString(args[0]);
    std::string sep = valueToString(args[1]);
    auto list = std::make_shared<ValueList>();
    if (sep.empty()) {
      for (char c : s) list->items.emplace_back(std::string(1, c));
      return list;
    }
    size_t start = 0;
    size_t pos = 0;
    while ((pos = s.find(sep, start)) != std::string::npos) {
      list->items.emplace_back(s.substr(start, pos - start));
      start = pos + sep.size();
    }
    list->items.emplace_back(s.substr(start));
    return list;
  }
  if (fnName == "jod_do") {
    ListPtr list = expectList(args[0], line, "jod_do");
    std::string sep = valueToString(args[1]);
    std::string out;
    for (size_t i = 0; i < list->items.size(); ++i) {
      if (i > 0) out += sep;
      out += valueToString(list->items[i]);
    }
    return out;
  }
  if (fnName == "badlo") {
    std::string s = valueToString(args[0]);
    std::string from = valueToString(args[1]);
    std::string to = valueToString(args[2]);
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
      s.replace(pos, from.size(), to);
      pos += to.size();
    }
    return s;
  }
  if (fnName == "dhundo") {
    std::string s = valueToString(args[0]);
    std::string sub = valueToString(args[1]);
    size_t pos = s.find(sub);
    return (pos == std::string::npos) ? -1.0 : static_cast<double>(pos);
  }
  if (fnName == "chhota") {
    std::string s = valueToString(args[0]);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
  }
  if (fnName == "bada") {
    std::string s = valueToString(args[0]);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
  }
  if (fnName == "saaf_text") {
    std::string s = valueToString(args[0]);
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
  }

  // --- awaz (Audio & Speech) ---
  if (fnName == "bolo") {
    std::string text = valueToString(args[0]);
#ifdef _WIN32
    std::string safe = text;
    for (char &c : safe) {
      if (c == '\'' || c == '"' || c == '\n' || c == '\r') c = ' ';
    }
    std::string cmd = "powershell -NoProfile -Command \"Add-Type -AssemblyName System.Speech; "
                      "(New-Object System.Speech.Synthesis.SpeechSynthesizer).Speak('" + safe + "')\"";
    std::system(cmd.c_str());
#else
    (void)text;
#endif
    return nullptr;
  }
  if (fnName == "awaz_bajao") {
    std::string path = expectString(args[0], line, "awaz_bajao");
#ifdef _WIN32
    std::string openCmd = "open \"" + path + "\" alias naag_audio";
    mciSendStringA("close naag_audio", nullptr, 0, nullptr);
    if (mciSendStringA(openCmd.c_str(), nullptr, 0, nullptr) != 0) {
      stdlibError(line, "Audio file bajane mein dikkat aayi: " + path);
    }
    mciSendStringA("play naag_audio wait", nullptr, 0, nullptr);
    mciSendStringA("close naag_audio", nullptr, 0, nullptr);
#else
    (void)path;
#endif
    return true;
  }
  if (fnName == "beep") {
    uint32_t freq = static_cast<uint32_t>(expectNumber(args[0], line, "beep"));
    uint32_t dur = static_cast<uint32_t>(expectNumber(args[1], line, "beep"));
#ifdef _WIN32
    Beep(static_cast<DWORD>(freq), static_cast<DWORD>(dur));
#else
    (void)freq;
    (void)dur;
#endif
    return nullptr;
  }

  // --- hardware (Serial / COM Port) ---
  if (fnName == "serial_kholo") {
#ifndef _WIN32
    stdlibError(line, "Serial port abhi Windows par supported hai.");
#else
    std::string portName = expectString(args[0], line, "serial_kholo");
    DWORD baud = static_cast<DWORD>(expectNumber(args[1], line, "serial_kholo"));
    std::string devPath = (portName.rfind("\\\\.\\", 0) == 0) ? portName : ("\\\\.\\" + portName);
    HANDLE hSerial = CreateFileA(devPath.c_str(), GENERIC_READ | GENERIC_WRITE,
                                 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hSerial == INVALID_HANDLE_VALUE) {
      stdlibError(line, "Serial port khul nahi paaya: " + portName);
    }
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    GetCommState(hSerial, &dcb);
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.StopBits = ONESTOPBIT;
    dcb.Parity = NOPARITY;
    SetCommState(hSerial, &dcb);

    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 50;
    timeouts.ReadTotalTimeoutConstant = 200;
    timeouts.ReadTotalTimeoutMultiplier = 10;
    SetCommTimeouts(hSerial, &timeouts);

    int id = static_cast<int>(getSerialStore().handles.size());
    getSerialStore().handles.push_back(hSerial);
    return static_cast<double>(id);
#endif
  }
  if (fnName == "serial_likho") {
#ifndef _WIN32
    stdlibError(line, "Serial port abhi Windows par supported hai.");
#else
    int id = static_cast<int>(expectNumber(args[0], line, "serial_likho"));
    std::string data = valueToString(args[1]);
    if (id < 0 || static_cast<size_t>(id) >= getSerialStore().handles.size() ||
        getSerialStore().handles[static_cast<size_t>(id)] == INVALID_HANDLE_VALUE) {
      stdlibError(line, "Invalid serial port handle.");
    }
    DWORD written = 0;
    WriteFile(getSerialStore().handles[static_cast<size_t>(id)], data.data(),
              static_cast<DWORD>(data.size()), &written, nullptr);
    return static_cast<double>(written);
#endif
  }
  if (fnName == "serial_padho") {
#ifndef _WIN32
    stdlibError(line, "Serial port abhi Windows par supported hai.");
#else
    int id = static_cast<int>(expectNumber(args[0], line, "serial_padho"));
    if (id < 0 || static_cast<size_t>(id) >= getSerialStore().handles.size() ||
        getSerialStore().handles[static_cast<size_t>(id)] == INVALID_HANDLE_VALUE) {
      stdlibError(line, "Invalid serial port handle.");
    }
    char buf[1024];
    DWORD readBytes = 0;
    ReadFile(getSerialStore().handles[static_cast<size_t>(id)], buf, sizeof(buf) - 1, &readBytes, nullptr);
    return std::string(buf, readBytes);
#endif
  }
  if (fnName == "serial_band") {
#ifndef _WIN32
    return nullptr;
#else
    int id = static_cast<int>(expectNumber(args[0], line, "serial_band"));
    if (id >= 0 && static_cast<size_t>(id) < getSerialStore().handles.size() &&
        getSerialStore().handles[static_cast<size_t>(id)] != INVALID_HANDLE_VALUE) {
      CloseHandle(getSerialStore().handles[static_cast<size_t>(id)]);
      getSerialStore().handles[static_cast<size_t>(id)] = INVALID_HANDLE_VALUE;
    }
    return nullptr;
#endif
  }

  // --- ffi_box ---
  if (fnName == "ffi_open") {
    std::string libPath = expectString(args[0], line, "ffi_open");
    if (libPath.empty()) stdlibError(line, "FFI library path khali nahi ho sakta.");
    if (const char *allowed = std::getenv("NAAG_FFI_ALLOWED_DIR")) {
      std::error_code ec1, ec2;
      std::filesystem::path canonAllowed = std::filesystem::weakly_canonical(allowed, ec1);
      std::filesystem::path canonLib = std::filesystem::weakly_canonical(libPath, ec2);
      std::string aStr = canonAllowed.generic_string();
      std::string lStr = canonLib.generic_string();
      if (ec1 || ec2 || lStr.rfind(aStr, 0) != 0) {
        stdlibError(line, "FFI security: library path outside NAAG_FFI_ALLOWED_DIR: " + libPath);
      }
    }
    std::string err;
    platform::LibHandle h = platform::loadDynamicLibrary(libPath, err);
    if (!h) stdlibError(line, "FFI library load fail: " + err);
    auto &store = getFfiStore();
    store.libs.push_back(FfiLibEntry{h, true});
    return static_cast<double>(store.libs.size()); // 1-based handle
  }
  if (fnName == "ffi_bind") {
    int libId = static_cast<int>(expectNumber(args[0], line, "ffi_bind"));
    std::string symName = expectString(args[1], line, "ffi_bind");
    std::string sig = expectString(args[2], line, "ffi_bind");
    auto &store = getFfiStore();
    if (libId <= 0 || static_cast<size_t>(libId) > store.libs.size() || !store.libs[static_cast<size_t>(libId - 1)].open) {
      stdlibError(line, "Invalid ya closed FFI library handle.");
    }
    if (!isValidCSymbol(symName)) {
      stdlibError(line, "Invalid FFI C symbol name: '" + symName + "'.");
    }
    std::string retT;
    std::vector<std::string> argT;
    parseFfiSignature(sig, retT, argT, line);
    std::string err;
    void *sym = platform::getSymbolAddress(store.libs[static_cast<size_t>(libId - 1)].handle, symName, err);
    if (!sym) stdlibError(line, "FFI symbol lookup fail: " + err);
    std::string normSig = retT + ":";
    for (size_t i = 0; i < argT.size(); ++i) {
      if (i > 0) normSig += ",";
      normSig += argT[i];
    }
    store.funcs.push_back(FfiFuncEntry{libId, sym, normSig, retT, argT});
    return static_cast<double>(store.funcs.size()); // 1-based fnId
  }
  if (fnName == "ffi_call") {
    int fnId = static_cast<int>(expectNumber(args[0], line, "ffi_call"));
    if (!std::holds_alternative<ListPtr>(args[1]) || !std::get<ListPtr>(args[1])) {
      stdlibError(line, "ffi_call ka doosra argument ek valid list hona chahiye.");
    }
    auto &store = getFfiStore();
    if (fnId <= 0 || static_cast<size_t>(fnId) > store.funcs.size()) {
      stdlibError(line, "Invalid FFI function handle.");
    }
    const FfiFuncEntry &fn = store.funcs[static_cast<size_t>(fnId - 1)];
    if (fn.libId <= 0 || static_cast<size_t>(fn.libId) > store.libs.size() ||
        !store.libs[static_cast<size_t>(fn.libId - 1)].open) {
      stdlibError(line, "FFI library handle band ho chuka hai; closed handle par call nahi kar sakte.");
    }
    const auto &callArgs = std::get<ListPtr>(args[1])->items;
    if (callArgs.size() != fn.argTypes.size()) {
      stdlibError(line, "FFI argument count mismatch: expected " +
                            std::to_string(fn.argTypes.size()) + ", got " +
                            std::to_string(callArgs.size()) + ".");
    }
    const std::string &s = fn.sig;
    if (s == "i32:i32,i32") {
      auto f = reinterpret_cast<int32_t (*)(int32_t, int32_t)>(fn.sym);
      return static_cast<double>(f(toI32(callArgs[0], line), toI32(callArgs[1], line)));
    }
    if (s == "i64:i64,i64") {
      auto f = reinterpret_cast<int64_t (*)(int64_t, int64_t)>(fn.sym);
      return static_cast<double>(f(toI64(callArgs[0], line), toI64(callArgs[1], line)));
    }
    if (s == "u32:u32,u32") {
      auto f = reinterpret_cast<uint32_t (*)(uint32_t, uint32_t)>(fn.sym);
      return static_cast<double>(f(toU32(callArgs[0], line), toU32(callArgs[1], line)));
    }
    if (s == "f64:f64,f64") {
      auto f = reinterpret_cast<double (*)(double, double)>(fn.sym);
      return f(toF64(callArgs[0], line), toF64(callArgs[1], line));
    }
    if (s == "f64:f64") {
      auto f = reinterpret_cast<double (*)(double)>(fn.sym);
      return f(toF64(callArgs[0], line));
    }
    if (s == "i32:i32") {
      auto f = reinterpret_cast<int32_t (*)(int32_t)>(fn.sym);
      return static_cast<double>(f(toI32(callArgs[0], line)));
    }
    if (s == "i32:str") {
      auto f = reinterpret_cast<int32_t (*)(const char *)>(fn.sym);
      return static_cast<double>(f(toCStr(callArgs[0], line).c_str()));
    }
    if (s == "str:str") {
      auto f = reinterpret_cast<const char *(*)(const char *)>(fn.sym);
      const char *res = f(toCStr(callArgs[0], line).c_str());
      return res ? std::string(res) : std::string("");
    }
    if (s == "bool:bool") {
      auto f = reinterpret_cast<int (*)(int)>(fn.sym);
      return f(toCBool(callArgs[0], line)) != 0;
    }
    if (s == "void:i32") {
      auto f = reinterpret_cast<void (*)(int32_t)>(fn.sym);
      f(toI32(callArgs[0], line));
      return nullptr;
    }
    if (s == "void:") {
      auto f = reinterpret_cast<void (*)()>(fn.sym);
      f();
      return nullptr;
    }
    if (s == "i32:") {
      auto f = reinterpret_cast<int32_t (*)()>(fn.sym);
      return static_cast<double>(f());
    }
    if (s == "f64:") {
      auto f = reinterpret_cast<double (*)()>(fn.sym);
      return f();
    }
    if (s == "str:") {
      auto f = reinterpret_cast<const char *(*)()>(fn.sym);
      const char *res = f();
      return res ? std::string(res) : std::string("");
    }
    stdlibError(line, "Unsupported FFI call trampoline signature: '" + s + "'.");
  }
  if (fnName == "ffi_close") {
    int libId = static_cast<int>(expectNumber(args[0], line, "ffi_close"));
    auto &store = getFfiStore();
    if (libId <= 0 || static_cast<size_t>(libId) > store.libs.size() || !store.libs[static_cast<size_t>(libId - 1)].open) {
      stdlibError(line, "Invalid ya pehle se closed FFI library handle.");
    }
    platform::unloadDynamicLibrary(store.libs[static_cast<size_t>(libId - 1)].handle);
    store.libs[static_cast<size_t>(libId - 1)].open = false;
    store.libs[static_cast<size_t>(libId - 1)].handle = nullptr;
    return nullptr;
  }

  // --- task_box ---
  if (fnName == "task_spawn") {
    std::string fn = expectString(args[0], line, "task_spawn");
    if (!std::holds_alternative<ListPtr>(args[1]) || !std::get<ListPtr>(args[1])) {
      stdlibError(line, "task_spawn ka doosra argument ek valid list hona chahiye.");
    }
    TaskSpawner spawner = getTaskSpawner();
    if (!spawner) {
      stdlibError(line, "Task spawner VM mein initialize nahi hai.");
    }
    std::vector<Value> clonedArgs;
    for (const auto &a : std::get<ListPtr>(args[1])->items) {
      clonedArgs.push_back(deepCloneValue(a));
    }
    auto &ts = getTaskStore();
    auto entry = std::make_shared<TaskEntry>();
    size_t taskId = 0;
    {
      std::lock_guard<std::mutex> lk(ts.mtx);
      size_t active = 0;
      for (const auto &t : ts.tasks) {
        if (t && !t->done.load(std::memory_order_acquire)) ++active;
      }
      if (active >= TaskStore::kMaxActiveTasks) {
        stdlibError(line, "Task limit exceeded (max 64 concurrent tasks).");
      }
      ts.tasks.push_back(entry);
      taskId = ts.tasks.size();
    }
    entry->worker = std::thread([spawner, entry, fn, clonedArgs = std::move(clonedArgs), line]() mutable {
      try {
        Value res = spawner(fn, clonedArgs, line, &entry->cancel);
        entry->result = deepCloneValue(res);
      } catch (const std::exception &ex) {
        entry->error = ex.what();
      } catch (...) {
        entry->error = "Unknown task error.";
      }
      entry->done.store(true, std::memory_order_release);
    });
    return static_cast<double>(taskId);
  }
  if (fnName == "task_wait") {
    int id = static_cast<int>(expectNumber(args[0], line, "task_wait"));
    std::shared_ptr<TaskEntry> entry;
    {
      auto &ts = getTaskStore();
      std::lock_guard<std::mutex> lk(ts.mtx);
      if (id <= 0 || static_cast<size_t>(id) > ts.tasks.size() || !ts.tasks[static_cast<size_t>(id - 1)]) {
        stdlibError(line, "Invalid task handle: " + std::to_string(id));
      }
      entry = ts.tasks[static_cast<size_t>(id - 1)];
    }
    if (entry->worker.joinable()) {
      entry->worker.join();
    }
    if (!entry->error.empty()) {
      stdlibError(line, entry->error);
    }
    return deepCloneValue(entry->result);
  }
  if (fnName == "task_done") {
    int id = static_cast<int>(expectNumber(args[0], line, "task_done"));
    auto &ts = getTaskStore();
    std::lock_guard<std::mutex> lk(ts.mtx);
    if (id <= 0 || static_cast<size_t>(id) > ts.tasks.size() || !ts.tasks[static_cast<size_t>(id - 1)]) {
      stdlibError(line, "Invalid task handle: " + std::to_string(id));
    }
    return ts.tasks[static_cast<size_t>(id - 1)]->done.load(std::memory_order_acquire);
  }
  if (fnName == "task_cancel") {
    int id = static_cast<int>(expectNumber(args[0], line, "task_cancel"));
    auto &ts = getTaskStore();
    std::lock_guard<std::mutex> lk(ts.mtx);
    if (id <= 0 || static_cast<size_t>(id) > ts.tasks.size() || !ts.tasks[static_cast<size_t>(id - 1)]) {
      stdlibError(line, "Invalid task handle: " + std::to_string(id));
    }
    ts.tasks[static_cast<size_t>(id - 1)]->cancel.store(true, std::memory_order_relaxed);
    return nullptr;
  }

  stdlibError(line, "Anjaan native function '" + fnName + "'.");
}

} // namespace naag
