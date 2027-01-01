#include "i18n.h"

std::wstring ui18::format(std::wstring_view pattern,
                          std::initializer_list<std::pair<std::wstring_view, std::wstring_view>> args) {
    std::wstring out;
    while (!pattern.empty()) {
        auto open = pattern.find(L'{');
        if (open == pattern.npos)
            break;
        auto close = pattern.find(L'}', open + 1);
        if (close == pattern.npos)
            break;
        out += pattern.substr(0, open);
        auto name = pattern.substr(open + 1, close - open - 1);
        auto value = pattern.substr(open, close - open + 1);
        for (auto& arg : args)
            if (name == arg.first) {
                value = arg.second;
                break;
            }
        out += value;
        pattern.remove_prefix(close + 1);
    }
    out += pattern;
    return out;
}
