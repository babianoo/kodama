#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// JSON
#include <nlohmann/json_fwd.hpp>

#include "core/word_entry.h"

// What a dictionary's definitions say, without how they're laid out. Shared
// by looking words up (word_lookup.h) and by making the dictionary file,
// which lists the English words in them (english_index.h).

// A row's definitions (Dictionary::definitions()) as plain senses, for
// showing in the app and editing on a card: each sense's glosses and its
// parts of speech. Jitendex and wty mark those up, which is what's read here;
// from another dictionary's structured content, each definition is one
// sense holding its text.
std::vector<WordSense> plain_senses(const nlohmann::json& definitions);

// What wty writes between a verb and the pronouns on its end
inline constexpr std::string_view COMBINED = " combined with ";

// What kind of word a row's rules are for: "v", or "n" for a noun's "np"
// (plural) and "ns" (singular) too
std::string_view word_class(std::string_view rules);

// The verb a row is only a form of with pronouns on it, e.g. ayudar for
// ayúdame's "second-person singular imperative of ayudar combined with me".
// Nothing if any of its senses says more than that.
std::optional<std::string> only_a_form_of(std::string_view rules, const std::vector<WordSense>& senses);
