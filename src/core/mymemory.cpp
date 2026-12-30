#include "core/mymemory.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <initializer_list>
#include <stdexcept>
#include <utility>

// JSON
#include <nlohmann/json.hpp>

#include "core/http.h"

using json = nlohmann::json;

// What it takes at once, in bytes of UTF-8: about 166 Japanese characters
static constexpr size_t MAX_BYTES = 500;

static constexpr const char* USED_UP =
    "Today's free MyMemory translations are used up. They come back tomorrow. "
    "With an email address in Settings > General it translates ten times as much a day. "
    "With a key, DeepL translates more, and better.";

std::vector<std::string> mymemory_pieces(std::string_view text){
    // Where a piece is best cut, best first: after any of these
    static const std::array<std::initializer_list<std::string_view>, 4> CUTS{{
        {"\n"}, {"。", "！", "？", "!", "?", ". "}, {"、", "，", ", "}, {" ", "　"},
    }};
    std::vector<std::string> pieces;
    while (text.size() > MAX_BYTES){
        const std::string_view reach = text.substr(0, MAX_BYTES);
        size_t cut = 0;
        for (const auto& marks : CUTS){
            for (std::string_view mark : marks){
                const size_t at = reach.rfind(mark);
                if (at != std::string_view::npos) cut = std::max(cut, at + mark.size());
            }
            if (cut > 0) break;
        }
        if (cut == 0){
            // Not in the middle of a character: its later bytes are 10xxxxxx
            cut = MAX_BYTES;
            while (cut > 1 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
        }
        pieces.emplace_back(text.substr(0, cut));
        text.remove_prefix(cut);
    }
    if (!text.empty()) pieces.emplace_back(text);
    return pieces;
}

// Its translations can have HTML's escapes in them, e.g. "I&#39;m"
static std::string unescaped(std::string_view text){
    static constexpr std::pair<std::string_view, std::string_view> NAMED[] = {
        {"&quot;", "\""}, {"&apos;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&nbsp;", " "}, {"&amp;", "&"},
    };
    std::string out;
    while (!text.empty()){
        const auto named = std::ranges::find_if(NAMED, [&](const auto& n){ return text.starts_with(n.first); });
        if (named != std::end(NAMED)){
            out += named->second;
            text.remove_prefix(named->first.size());
            continue;
        }
        // By number, of which only ASCII ones come, e.g. "&#39;"
        if (text.starts_with("&#")){
            int code = 0;
            const char* const end = text.data() + text.size();
            const auto [after, error] = std::from_chars(text.data() + 2, end, code);
            if (error == std::errc() && after != end && *after == ';' && code >= 32 && code < 127){
                out += static_cast<char>(code);
                text.remove_prefix(static_cast<size_t>(after - text.data()) + 1);
                continue;
            }
        }
        out += text.front();
        text.remove_prefix(1);
    }
    return out;
}

// A status as a number: MyMemory writes it as 200 or as "403"
static int status_of(const json& status){
    if (status.is_number_integer()) return status.get<int>();
    int value = 0;
    if (status.is_string()){
        const std::string text = status.get<std::string>();
        std::from_chars(text.data(), text.data() + text.size(), value);
    }
    return value;
}

std::string parse_mymemory(std::string_view body){
    // {"responseData": {"translatedText": "..."}, "responseStatus": 200,
    //  "responseDetails": "", "matches": [{"translation": "..."}, ...]}
    std::string translation;
    int status = 0;
    try {
        const json answer = json::parse(body);
        const json& translated = answer.at("responseData").at("translatedText");
        if (translated.is_string()) translation = translated.get<std::string>();
        status = status_of(answer.at("responseStatus"));
        // None of its own, but something close that others translated
        if (status == 200 && translation.empty())
            if (const auto matches = answer.find("matches"); matches != answer.end() && matches->is_array() && !matches->empty())
                translation = matches->front().value("translation", "");
    } catch (const json::exception& e){
        throw std::runtime_error(std::string("MyMemory answered in a way Kodama doesn't understand.\n\n") + e.what());
    }

    // It says what went wrong in the translation's place
    if (status == 429 || translation.starts_with("MYMEMORY WARNING")) throw std::runtime_error(USED_UP);
    if (status != 200)
        throw std::runtime_error(translation.empty() ? std::format("MyMemory answered with an error ({}).", status)
                                                     : std::format("MyMemory couldn't: {}", translation));
    if (translation.empty()) throw std::runtime_error("MyMemory has no translation for it.");
    return unescaped(translation);
}

// Whether it has the parts of an address: a name, one @, and a domain with
// a dot inside it
static bool looks_like_email(std::string_view email){
    const size_t at = email.find('@');
    if (at == 0 || at == std::string_view::npos || email.find('@', at + 1) != std::string_view::npos) return false;
    if (email.find_first_of(" \t\r\n") != std::string_view::npos) return false;
    const std::string_view domain = email.substr(at + 1);
    const size_t dot = domain.rfind('.');
    return dot != std::string_view::npos && dot > 0 && dot + 1 < domain.size();
}

std::string mymemory_url(std::string_view piece, Language language, std::string_view email){
    std::string url = std::format("https://api.mymemory.translated.net/get?q={}&langpair={}%7Cen", url_encode(piece),
                                  language_info(language).mymemory);
    if (looks_like_email(email)) url += "&de=" + url_encode(email);
    return url;
}

std::string mymemory_translate(std::string_view text, Language language, std::string_view email){
    std::string translation;
    for (const std::string& piece : mymemory_pieces(text)){
        // Only line breaks and spaces, e.g. between two paragraphs
        const bool blank = piece.find_first_not_of(" \t\r\n") == std::string::npos;
        if (!blank){
            try {
                translation += parse_mymemory(http_get(mymemory_url(piece, language, email)));
            } catch (const HttpError& e){
                if (e.status == 429) throw std::runtime_error(USED_UP);
                throw std::runtime_error(e.status >= 500
                    ? std::format("MyMemory is having problems (HTTP {}). Try again later.", e.status)
                    : std::format("MyMemory answered with an error (HTTP {}).", e.status));
            }
        }
        translation += piece.ends_with('\n') ? '\n' : ' ';
    }
    translation.erase(translation.find_last_not_of(" \n") + 1);
    return translation;
}
