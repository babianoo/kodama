// Tests for make_transcript(), transcript_part() and has_invented_repeat(). No
// framework, like sample_ring_test.cpp.

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "core/transcript.h"

static int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)){ \
        std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

// The unsure words' text, to check them by
static std::vector<std::string> unsure_text(const Transcript& transcript){
    std::vector<std::string> words;
    for (const UnsureWord& word : transcript.unsure)
        words.push_back(transcript.text.substr(word.begin, word.end - word.begin));
    return words;
}

static void test_japanese(){
    // 猫 is E7 8C AB, written in two tokens: the word is both, as likely
    // as the less likely
    const std::vector<TranscriptToken> tokens{
        {" 今日", 0.95f}, {"は", 0.9f}, {"\xE7\x8C", 0.3f}, {"\xAB", 0.99f}, {"が", 0.4f},
        {"好き", 0.97f}, {"だね。", 0.2f}, {"」", 0.1f},
    };
    const Transcript transcript = make_transcript(tokens);
    CHECK(transcript.text == "今日は猫が好きだね。」");
    // Without the 。, and the 」 alone isn't a word
    CHECK((unsure_text(transcript) == std::vector<std::string>{"猫", "が", "だね"}));
    CHECK(transcript.unsure.size() == 3);
    if (transcript.unsure.size() == 3){
        CHECK((transcript.unsure[0] == UnsureWord{9, 12, 0.3f}));
        CHECK(transcript.unsure[1].p == 0.4f);
        CHECK(transcript.unsure[2].p == 0.2f);
    }
}

static void test_latin(){
    // Pieces of a word run on into it; its comma and spaces aren't part
    const std::vector<TranscriptToken> tokens{
        {" Hello", 0.9f}, {" wor", 0.3f}, {"ld", 0.9f}, {",", 0.1f}, {" there", 0.6f}, {" ok ", 0.2f},
    };
    const Transcript transcript = make_transcript(tokens);
    CHECK(transcript.text == "Hello world, there ok");
    CHECK((unsure_text(transcript) == std::vector<std::string>{"world", "ok"}));
}

static void test_threshold(){
    const std::vector<TranscriptToken> tokens{{"a", 0.5f}, {" b", 0.49f}};
    // At the threshold is sure
    CHECK((unsure_text(make_transcript(tokens)) == std::vector<std::string>{"b"}));
    CHECK(make_transcript(tokens, 0.1f).unsure.empty());
    CHECK(make_transcript(tokens, 0.6f).unsure.size() == 2);
}

static void test_empty(){
    CHECK(make_transcript({}).text.empty());
    const std::vector<TranscriptToken> spaces{{" ", 0.1f}, {"\n", 0.1f}};
    const Transcript blank = make_transcript(spaces);
    CHECK(blank.text.empty() && blank.unsure.empty());
}

static void test_cut_off(){
    // Ends partway through a character: still a word, as it is
    const std::vector<TranscriptToken> tokens{{"猫", 0.9f}, {"\xE7\x8C", 0.2f}};
    const Transcript transcript = make_transcript(tokens);
    CHECK(transcript.text == "猫\xE7\x8C");
    CHECK(transcript.unsure.size() == 1);
    if (transcript.unsure.size() == 1) CHECK(transcript.unsure[0].begin == 3 && transcript.unsure[0].end == 5);
}

static void test_times(){
    // A kanji in two tokens is over with its second; one without a time of its
    // own has the one before's. The space at the start isn't in the text.
    const std::vector<TranscriptToken> tokens{
        {" ", 0.9f, 0.1}, {"\xE7\x8C", 0.9f, 0.3}, {"\xAB", 0.9f, 0.5}, {"が", 0.9f}, {"好き", 0.9f, 1.2},
    };
    const Transcript transcript = make_transcript(tokens);
    CHECK((transcript.times == std::vector<TimedPiece>{{3, 0.5}, {6, 0.5}, {12, 1.2}}));
    // None without any, and no part of it then
    const Transcript untimed = make_transcript(std::vector<TranscriptToken>{{"猫", 0.9f}});
    CHECK(untimed.times.empty() && !transcript_part(untimed, 0, 1));
}

// What transcript says from from to to
static std::string part(const Transcript& transcript, double from, double to){
    const std::optional<Transcript> said = transcript_part(transcript, from, to);
    return said ? said->text : "(no times)";
}

static void test_parts(){
    // As whisper timed it, with a pause before ウ and one after ！
    const std::vector<TranscriptToken> tokens{
        {"気", 0.9f, 10.98}, {"を", 0.9f, 11.16}, {"付", 0.2f, 11.28}, {"けて", 0.9f, 11.58}, {"！", 0.9f, 12.88},
        {"ウ", 0.9f, 16.20}, {"イン", 0.9f, 17.28}, {"ク", 0.3f, 17.36}, {"だ", 0.9f, 17.52}, {"！", 0.9f, 18.82},
        {"「", 0.9f, 18.9}, {"どう", 0.9f, 22.12}, {"した", 0.9f, 22.38}, {"」", 0.9f, 22.4}, {"の", 0.9f, 22.6},
    };
    const Transcript t = make_transcript(tokens);
    CHECK(part(t, 0, 30) == t.text);
    // The pauses can be cut anywhere, and the ！ comes along though whisper
    // has it at the end of one
    CHECK(part(t, 10, 12) == "気を付けて！" && part(t, 9, 15) == "気を付けて！");
    CHECK(part(t, 16, 20) == "ウインクだ！" && part(t, 13, 18) == "ウインクだ！");
    // The bracket goes with what's in it
    CHECK(part(t, 21, 22.38) == "「どうした」");
    // A little off at the end of a sentence, on either side
    CHECK(part(t, 11.5, 17.4) == "ウインクだ！" && part(t, 15.9, 17.4) == "ウインクだ！");
    // But not so far off that a word is left out on purpose
    CHECK(part(t, 16, 17.35) == "ウインク");
    // Inside one it's cut where the selection is, at the nearer side of a word
    CHECK(part(t, 10, 11.14) == "気を" && part(t, 10, 11.0) == "気");
    CHECK(part(t, 16.3, 17.25) == "イン");
    // One short word, next to the end of a sentence
    CHECK(part(t, 17.37, 17.52) == "だ！");
    // In a pause there's nothing, and nowhere near it either
    CHECK(part(t, 13, 15).empty() && part(t, 0, 5).empty() && part(t, 25, 28).empty() && part(t, 11, 11).empty());

    // The words it wasn't sure of are where they are in the part
    const std::optional<Transcript> wink = transcript_part(t, 16, 20);
    CHECK(wink && (unsure_text(*wink) == std::vector<std::string>{"ク"}) && wink->times.empty());

    // Less than half of one long word
    const Transcript thanks = make_transcript(std::vector<TranscriptToken>{{"ありがとうございました", 0.9f, 1.0}});
    CHECK(part(thanks, 0.1, 0.3) == "ありがとうございました");

    // Spaces are between words, not in the part
    const Transcript spanish = make_transcript(std::vector<TranscriptToken>{
        {" ¿", 0.9f, 0.1}, {"Qué", 0.9f, 0.4}, {" ha", 0.9f, 0.6}, {"ces", 0.9f, 0.9}, {"?", 0.9f, 1.0}, {" Nada", 0.9f, 2.0},
        {" más", 0.9f, 2.5}, {".", 0.9f, 2.6}});
    CHECK(part(spanish, 0, 1.2) == "¿Qué haces?" && part(spanish, 1.3, 3) == "Nada más." && part(spanish, 0.45, 1) == "haces?");
}

static void test_invented_repeats(){
    // As whisper wrote them, for lines said once, in as many seconds
    CHECK(has_invented_repeat("El torneo más importante del año tiene lugar en diciembre en los campos de polo de Las "
                              "Cañitas. El torneo más importante del año tiene lugar en diciembre en los campos de "
                              "polo de Las Cañitas.", 6.72));
    CHECK(has_invented_repeat("亚马逊河也是地球上最宽的河流,有些河段的宽度可达6英里。亚马逊河也是地球上最宽的河流,"
                              "有些河段的宽度可达6英里。亚马逊河也是地球上最宽的河流,有些河段的宽度可达6英里。", 7.56));
    // Only its end, and just long enough
    CHECK(has_invented_repeat("もう、一人だけ走ってばかり一人だけ走ってばかり", 3));
    // Written a little differently each time, and cut off the last time
    CHECK(has_invented_repeat("The train leaves at nine. the train leaves at nine, The tr", 2));
    // After something people do say over and over
    CHECK(has_invented_repeat("はい、はい、はい、はい、はい、はい、はい、はい、はい、はい。"
                              "明日の朝には着くと思います。明日の朝には着くと思います。", 5));

    // There was time to say it twice
    CHECK(!has_invented_repeat("もう、一人だけ走ってばかり一人だけ走ってばかり", 6));
    // People say these over and over, however fast
    CHECK(!has_invented_repeat("ちょっと待って、ちょっと待って！", 1));
    CHECK(!has_invented_repeat("はい、はい、はい、はい、はい、はい、はい、はい、はい、はい", 1));
    CHECK(!has_invented_repeat("逃げちゃダメだ、逃げちゃダメだ、逃げちゃダメだ、逃げちゃダメだ、逃げちゃダメだ", 1));
    CHECK(!has_invented_repeat("No, no, no, por favor, por favor.", 1));
    // The same words, but not one right after the other
    CHECK(!has_invented_repeat("一人だけ走ってばかりで、また一人だけ走ってばかり", 1));
    CHECK(!has_invented_repeat("一人だけ走ってばかり", 1));
    CHECK(!has_invented_repeat("", 1));
    CHECK(!has_invented_repeat("。。。。。。。。。。。。。。。。。。。。。。。。", 1));
    // Ends partway through a character
    CHECK(!has_invented_repeat("猫\xE7\x8C", 0.1));
}

int main(){
    test_japanese();
    test_latin();
    test_threshold();
    test_empty();
    test_cut_off();
    test_times();
    test_parts();
    test_invented_repeats();
    if (failures == 0) std::puts("All transcript tests passed");
    return failures == 0 ? 0 : 1;
}
