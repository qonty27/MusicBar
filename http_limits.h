#pragma once
#include "safety.h"

namespace mb {
template <class Op> auto awaitHttp(Op op, ULONGLONG until) {
    for (;;) {
        bool stop = stopping;
        if (stop || GetTickCount64() >= until) {
            op.Cancel();
            throw wstring(stop ? ui18::RequestCanceled() : ui18::YandexDidNotRespond());
        }
        if (op.Status() != winrt::Windows::Foundation::AsyncStatus::Started)
            return op.get();
        Sleep(10);
    }
}

inline JsonObject readJson(HttpClient const& client, Uri const& url, const wstring& body, size_t limit,
                           DWORD timeout, bool jsonBody = false) {
    using namespace winrt::Windows::Storage::Streams;
    auto until = GetTickCount64() + timeout;
    if (stopping)
        throw wstring(ui18::RequestCanceled());
    HttpRequestMessage request(body.empty() ? HttpMethod::Get() : HttpMethod::Post(), url);
    if (!body.empty())
        request.Content(
            HttpStringContent(body, UnicodeEncoding::Utf8,
                              jsonBody ? L"application/json" : L"application/x-www-form-urlencoded"));
    auto response =
        awaitHttp(client.SendRequestAsync(request, HttpCompletionOption::ResponseHeadersRead), until);
    int status = int(response.StatusCode());
    if (!response.IsSuccessStatusCode()) {
        if (status == 401 || status == 403)
            throw wstring(ui18::AccessDeniedCheckTheToken());
        throw wstring(L"API · HTTP ") + std::to_wstring(status);
    }
    auto content = response.Content();
    auto size = content.Headers().ContentLength();
    if (size && size.Value() > limit)
        throw wstring(ui18::YandexResponseTooLarge());
    auto stream = awaitHttp(content.ReadAsInputStreamAsync(), until);
    DataReader reader(stream);
    reader.InputStreamOptions(InputStreamOptions::Partial);
    std::string bytes;
    for (;;) {
        auto count = awaitHttp(reader.LoadAsync(32768), until);
        if (!count)
            break;
        if (!fits(bytes.size(), count, limit))
            throw wstring(ui18::YandexResponseTooLarge());
        auto offset = bytes.size();
        bytes.resize(offset + count);
        auto begin = reinterpret_cast<uint8_t*>(bytes.data() + offset);
        reader.ReadBytes(winrt::array_view<uint8_t>(begin, begin + count));
    }
    auto json = JsonObject::Parse(winrt::to_hstring(std::string_view(bytes)));
    return json;
}
}
