#include "ai_client.h"

#include <windows.h>
#include <winhttp.h>

#include <cctype>
#include <cstdlib>

#include <nlohmann/json.hpp>

#include "log.h"

namespace lior {

using json = nlohmann::json;

namespace {

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

struct HttpHandle {
    HINTERNET h = nullptr;
    ~HttpHandle() {
        if (h) WinHttpCloseHandle(h);
    }
    operator HINTERNET() const { return h; }
};

struct UrlParts {
    bool https = false;
    std::wstring host;
    INTERNET_PORT port = 80;
    std::wstring path = L"/";
};

bool parseUrl(const std::string& url, UrlParts& out, std::string* err) {
    auto schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) {
        if (err) *err = "URL invalida (falta http:// ou https://): " + url;
        return false;
    }
    std::string scheme = url.substr(0, schemeEnd);
    for (char& c : scheme) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    out.https = (scheme == "https");
    size_t hostStart = schemeEnd + 3;
    size_t pathStart = url.find('/', hostStart);
    std::string hostPort =
        (pathStart == std::string::npos) ? url.substr(hostStart) : url.substr(hostStart, pathStart - hostStart);
    if (pathStart != std::string::npos) out.path = widen(url.substr(pathStart));
    auto colon = hostPort.rfind(':');
    if (colon != std::string::npos && colon + 1 < hostPort.size()) {
        bool digits = true;
        for (size_t i = colon + 1; i < hostPort.size(); ++i)
            if (!isdigit(static_cast<unsigned char>(hostPort[i]))) digits = false;
        if (digits) {
            out.port = static_cast<INTERNET_PORT>(atoi(hostPort.c_str() + colon + 1));
            hostPort = hostPort.substr(0, colon);
        }
    }
    if (out.port == 80 && out.https) out.port = 443;
    if (!out.https && out.port == 443) out.port = 80;
    if (hostPort.empty()) {
        if (err) *err = "URL sem host: " + url;
        return false;
    }
    out.host = widen(hostPort);
    return true;
}

} // namespace

std::string aiChat(const AiSettings& settings,
                   const std::vector<std::pair<std::string, std::string>>& messages,
                   std::string* err) {
    UrlParts url;
    if (!parseUrl(settings.baseUrl, url, err)) return {};

    HttpHandle session;
    session.h = WinHttpOpen(L"LiorEngine/0.2", WINHTTP_ACCESS_TYPE_NO_PROXY,
                            WINHTTP_NO_PROXY_BYPASS, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) {
        if (err) *err = "WinHttpOpen falhou";
        return {};
    }
    int timeoutMs = settings.timeoutSec * 1000;
    WinHttpSetTimeouts(session, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    HttpHandle connect;
    connect.h = WinHttpConnect(session, url.host.c_str(), url.port, 0);
    if (!connect.h) {
        if (err) *err = "Falha ao conectar (WinHttpConnect): " + settings.baseUrl;
        return {};
    }

    HttpHandle request;
    request.h = WinHttpOpenRequest(connect, L"POST", url.path.c_str(), nullptr,
                                   WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                   url.https ? WINHTTP_FLAG_SECURE : 0);
    if (!request.h) {
        if (err) *err = "WinHttpOpenRequest falhou";
        return {};
    }

    std::wstring headers = L"Content-Type: application/json\r\n";
    if (!settings.apiKey.empty()) {
        headers += L"Authorization: Bearer " + widen(settings.apiKey) + L"\r\n";
    }

    json body;
    body["model"] = settings.model;
    body["temperature"] = 0.7;
    json arr = json::array();
    for (const auto& m : messages) arr.push_back({{"role", m.first}, {"content", m.second}});
    body["messages"] = arr;
    std::string payload = body.dump();

    if (!WinHttpSendRequest(request, headers.c_str(), static_cast<DWORD>(-1),
                            const_cast<char*>(payload.data()),
                            static_cast<DWORD>(payload.size()),
                            static_cast<DWORD>(payload.size()), 0)) {
        if (err) *err = "Envio falhou (WinHttpSendRequest). Verifique a URL e a rede.";
        return {};
    }
    if (!WinHttpReceiveResponse(request, nullptr)) {
        if (err) *err = "Resposta nao recebida";
        return {};
    }

    DWORD status = 0;
    DWORD statusLen = sizeof(status);
    WinHttpQueryHeaders(request,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusLen,
                        WINHTTP_NO_HEADER_INDEX);

    std::string response;
    char buf[4096];
    DWORD got = 0;
    while (WinHttpReadData(request, buf, sizeof(buf), &got) && got > 0) {
        response.append(buf, got);
        got = 0;
    }

    if (status >= 400) {
        if (err) {
            *err = "HTTP " + std::to_string(status);
            if (!response.empty()) *err += ": " + response.substr(0, 400);
        }
        return {};
    }

    auto parsed = json::parse(response, nullptr, false);
    if (parsed.is_discarded()) {
        if (err) *err = "Resposta nao e JSON valido";
        return {};
    }
    try {
        if (parsed.contains("choices") && parsed["choices"].is_array() &&
            !parsed["choices"].empty()) {
            const auto& msg = parsed["choices"][0];
            if (msg.contains("message") && msg["message"].contains("content"))
                return msg["message"]["content"].get<std::string>();
        }
        if (parsed.contains("message") && parsed["message"].contains("content")) {
            // formato nativo do Ollama
            return parsed["message"]["content"].get<std::string>();
        }
        if (err) *err = "Sem 'choices[0].message.content' na resposta: " + response.substr(0, 300);
    } catch (const std::exception& ex) {
        if (err) *err = std::string("Erro ao ler resposta: ") + ex.what();
    }
    return {};
}

} // namespace lior
