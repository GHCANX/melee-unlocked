// The one HTTPS request of Lunar Melee uploads (lunar_upload.h): POST https://api.lunarmelee.com/api/uploads with
// the raw .slp or .zip as the body. WinHTTP, as crash_relay_post.h; Linux builds get it from their WinHTTP layer
// (port/linux/compat), which does not keep Retry-After, so the uploader's own backoff is used there.
// Header-only.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <string>
#include <vector>
#include "lunar_upload.h"

namespace lunar {

inline std::wstring http_widen(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
// X-Filename: Lunar reads it URI-encoded when it is not plain ASCII (safe_name already keeps it ASCII).
inline std::string http_uri_encode(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
    else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
  }
  return out;
}

inline Reply http_send(const Request& req) {
  Reply reply;
  if (!req.body) return reply;
  const std::wstring agent = http_widen(req.user_agent.empty() ? std::string("MeleeUnlocked") : req.user_agent);
  HINTERNET session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
  if (!session) session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
  if (!session) return reply;
  // Resolve, connect, send, receive. Lunar checks a zip of 100 replays before it answers: a long receive.
  WinHttpSetTimeouts(session, 15000, 15000, 120000, 180000);
  const std::wstring host = http_widen(kHost), path = http_widen(kUploadPath);
  if (HINTERNET connect = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0)) {
    if (HINTERNET request = WinHttpOpenRequest(connect, L"POST", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)) {
      const std::wstring headers = L"Content-Type: application/octet-stream\r\nX-Client-Id: " + http_widen(req.client_id) +
                                   L"\r\nX-Filename: " + http_widen(http_uri_encode(req.filename)) + L"\r\nAccept: application/json\r\n";
      const DWORD size = (DWORD)req.body->size();
      if (WinHttpSendRequest(request, headers.c_str(), (DWORD)-1, (LPVOID)req.body->data(), size, size, 0) &&
          WinHttpReceiveResponse(request, nullptr)) {
        DWORD code = 0, len = sizeof code;
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr);
        reply.status = (int)code;
        DWORD retry = 0; len = sizeof retry;
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_RETRY_AFTER | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &retry, &len, nullptr))
          reply.retry_after = std::to_string(retry);
        // The answer: a batch of up to 100 results, well under a megabyte.
        for (;;) {
          DWORD avail = 0;
          if (!WinHttpQueryDataAvailable(request, &avail) || avail == 0) break;
          std::string chunk(avail, '\0');
          DWORD got = 0;
          if (!WinHttpReadData(request, chunk.data(), avail, &got) || got == 0) break;
          reply.body.append(chunk.data(), got);
          if (reply.body.size() > (8u << 20)) break;
        }
      }
      WinHttpCloseHandle(request);
    }
    WinHttpCloseHandle(connect);
  }
  WinHttpCloseHandle(session);
  return reply;
}

}  // namespace lunar
