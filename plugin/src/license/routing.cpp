// gFM Core – Lizenzmodul: Zuordnung Datei → Lösung (Block 12, M3), siehe routing.h
#include "license/routing.h"

#include <algorithm>

#include "util/util.h"

namespace gfm::license {

std::string routing_file_name(const std::string& name) {
    std::string s = name;
    const size_t slash = s.find_last_of("/\\");
    if (slash != std::string::npos) s = s.substr(slash + 1);
    const auto space = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && space(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t start = 0;
    while (start < s.size() && space(static_cast<unsigned char>(s[start]))) ++start;
    s = utf::to_lower_ascii(s.substr(start));
    const std::string ext = ".fmp12";
    if (s.size() > ext.size() && s.compare(s.size() - ext.size(), ext.size(), ext) == 0) s.resize(s.size() - ext.size());
    return s;
}

void Routing::assign(const std::string& key, const std::string& callingFile, const std::vector<std::string>& files) {
    if (std::find(keys_.begin(), keys_.end(), key) == keys_.end()) keys_.push_back(key);
    std::vector<std::string> all = files;
    all.push_back(callingFile);
    for (const std::string& f : all) {
        const std::string n = routing_file_name(f);
        if (!n.empty()) files_[n] = key;
    }
}

Routing::Result Routing::resolve(const std::string& callingFile, std::string& key) const {
    const auto it = files_.find(routing_file_name(callingFile));
    if (it != files_.end()) {
        key = it->second;
        return Result::File;
    }
    if (keys_.size() == 1) {
        key = keys_.front();
        return Result::Single;
    }
    key.clear();
    return keys_.empty() ? Result::None : Result::Ambiguous;
}

std::vector<std::string> Routing::files_of(const std::string& key) const {
    std::vector<std::string> out;
    for (const auto& [file, k] : files_)
        if (k == key) out.push_back(file);
    return out;
}

}  // namespace gfm::license
