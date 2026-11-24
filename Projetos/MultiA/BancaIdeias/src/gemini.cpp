#include "gemini.hpp"
#include "json_mini.hpp"
#include <string>

#ifdef _WIN32
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winhttp.h>

static std::wstring to_wide(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
#else
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unistd.h>
#ifndef USE_CURL_CLI
#include <curl/curl.h>
static size_t curl_write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    auto *out = static_cast<std::string *>(userdata);
    out->append(static_cast<const char *>(ptr), size * nmemb);
    return size * nmemb;
}
#endif
#endif

LlmResponse call_gemini_api(
    const std::string &api_key,
    const std::string &model,
    const std::string &system_prompt,
    const std::string &user_prompt
) {
    LlmResponse res{false, 0, ""};

    std::string body;
    if (model.rfind("gemma", 0) == 0) {
        std::string combined = "[INSTRUCOES DO SEU PAPEL]\n" + system_prompt + "\n\n[DEBATE]\n" + user_prompt;
        body = "{\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"" +
               json_mini::escape(combined) +
               "\"}]}],\"generationConfig\":{\"temperature\":0.85,\"maxOutputTokens\":4096}}";
    } else {
        body = "{\"system_instruction\":{\"parts\":[{\"text\":\"" +
               json_mini::escape(system_prompt) +
               "\"}]},\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"" +
               json_mini::escape(user_prompt) +
               "\"}]}],\"generationConfig\":{\"temperature\":0.85,\"maxOutputTokens\":4096}}";
    }

#ifdef _WIN32
    HINTERNET hSession = WinHttpOpen(L"BancaIdeias-CPP20/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        res.text = "[ERRO] WinHttpOpen falhou.";
        return res;
    }

    WinHttpSetTimeouts(hSession, 10000, 10000, 15000, 45000);

    HINTERNET hConnect = WinHttpConnect(hSession, L"generativelanguage.googleapis.com",
                                        INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        res.text = "[ERRO] WinHttpConnect falhou.";
        return res;
    }

    std::string path_str = "/v1beta/models/" + model + ":generateContent?key=" + api_key;
    std::wstring wpath = to_wide(path_str);

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", wpath.c_str(),
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.text = "[ERRO] WinHttpOpenRequest falhou.";
        return res;
    }

    const wchar_t *headers = L"Content-Type: application/json\r\n";
    BOOL sent = WinHttpSendRequest(hRequest, headers, (DWORD)-1L,
                                   (LPVOID)body.data(), (DWORD)body.size(),
                                   (DWORD)body.size(), 0);
    if (!sent || !WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.text = "[ERRO] Falha na requisicao HTTPS para o Gemini.";
        return res;
    }

    DWORD status = 0, sz = sizeof(status);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    res.status_code = (int)status;

    std::string raw;
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        std::string chunk(avail, '\0');
        DWORD read_bytes = 0;
        if (WinHttpReadData(hRequest, &chunk[0], avail, &read_bytes) && read_bytes > 0) {
            raw.append(chunk.data(), read_bytes);
        } else {
            break;
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
#else
    std::string url = "https://generativelanguage.googleapis.com/v1beta/models/" + model +
                      ":generateContent?key=" + api_key;
    std::string raw;
    long status = 0;

#ifndef USE_CURL_CLI
    CURL *curl = curl_easy_init();
    if (!curl) {
        res.text = "[ERRO] curl_easy_init falhou.";
        return res;
    }
    struct curl_slist *hdrs = curl_slist_append(nullptr, "Content-Type: application/json");
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 45L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &raw);
    CURLcode rc = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    res.status_code = (int)status;
    if (rc != CURLE_OK) {
        res.text = std::string("[ERRO] Falha HTTPS (libcurl): ") + curl_easy_strerror(rc);
        return res;
    }
#else
    char tmp_path[] = "/tmp/banca_req_XXXXXX";
    int fd = mkstemp(tmp_path);
    if (fd < 0) {
        res.text = "[ERRO] Falha ao criar arquivo temporario.";
        return res;
    }
    write(fd, body.data(), body.size());
    close(fd);

    std::string cmd = "curl -sS -w \"\\n%{http_code}\" --max-time 45 -X POST "
                      "-H \"Content-Type: application/json\" --data-binary @" +
                      std::string(tmp_path) + " \"" + url + "\"";
    FILE *fp = popen(cmd.c_str(), "r");
    std::string out;
    if (fp) {
        char buf[4096];
        size_t n = 0;
        while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) out.append(buf, n);
        pclose(fp);
    }
    unlink(tmp_path);

    size_t nl = out.rfind('\n');
    if (nl != std::string::npos) {
        status = std::strtol(out.substr(nl + 1).c_str(), nullptr, 10);
        raw = out.substr(0, nl);
    } else {
        raw = out;
    }
    res.status_code = (int)status;
#endif
#endif

    res.text = json_mini::extract_gemini_text(raw);
    res.ok = (res.status_code >= 200 && res.status_code < 300);
    return res;
}
