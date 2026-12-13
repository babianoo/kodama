#include "core/jisho.h"

#include <stdexcept>

// JSON
#include <nlohmann/json.hpp>

#include "core/http.h"

using json = nlohmann::json;

std::vector<WordEntry> jisho_search(std::string_view keyword){
    const std::string body = http_get(
        "https://jisho.org/api/v1/search/words?keyword=" + url_encode(keyword));

    // Only the fields we use. value() falls back to the default when a
    // field is missing, since Jisho leaves out e.g. "word" for kana-only
    // words. Anything else unexpected throws json::exception.
    std::vector<WordEntry> entries;
    try {
        // Named: a temporary in the loop's header only lives through the
        // loop from GCC 15 on (C++23's P2718). GCC 14, which makes the
        // AppImage, would destroy it first and the loop find nothing.
        const json response = json::parse(body);
        for (const json& item : response.at("data")){
            WordEntry entry;
            entry.source = "jisho.org";
            entry.is_common = item.value("is_common", false);

            for (const json& jp : item.at("japanese")){
                entry.forms.push_back({
                    .word = jp.value("word", ""),
                    .reading = jp.value("reading", ""),
                });
            }

            for (const json& sense : item.at("senses")){
                entry.senses.push_back({
                    .definitions = sense.value("english_definitions", std::vector<std::string>{}),
                    .parts_of_speech = sense.value("parts_of_speech", std::vector<std::string>{}),
                });
            }

            entries.push_back(std::move(entry));
        }
    } catch (const json::exception& e){
        // Callers only need to catch one exception type
        throw std::runtime_error(std::string("jisho.org answered in a way Kodama doesn't understand.\n\n") + e.what());
    }

    return entries;
}
