#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "dashboard/text_buffer.hpp"

using cvc::dashboard::CTextBuffer;

namespace {

std::string_view view(const CTextBuffer& text) {
    return std::string_view(text.data(), text.size());
}

}  // namespace

// SW_DSP_009
TEST(CTextBufferTest, AppendsFormattedText) {
    CTextBuffer text;
    text.clear();

    text.append("%s=%d", "a", 1);
    text.append(",%s", "b");

    EXPECT_EQ(view(text), "a=1,b");
    EXPECT_FALSE(text.truncated());
}

// SW_DSP_009
TEST(CTextBufferTest, ClearEmptiesIt) {
    CTextBuffer text;
    text.append("abc");

    text.clear();

    EXPECT_EQ(view(text), "");
    EXPECT_STREQ(text.data(), "");
}

// SW_DSP_009
TEST(CTextBufferTest, CutsTextThatDoesNotFit) {
    CTextBuffer text;
    const std::string longText(CTextBuffer::kCapacity + 10U, 'x');

    text.append("%s", longText.c_str());
    text.append("more");

    EXPECT_EQ(text.size(), CTextBuffer::kCapacity - 1U);
    EXPECT_EQ(text.data()[text.size()], '\0');
    EXPECT_TRUE(text.truncated());
}

// SW_DSP_003
TEST(CTextBufferTest, EscapesAJsonString) {
    CTextBuffer text;

    text.appendJsonString("a\"b\\c\nd");

    EXPECT_EQ(view(text), R"("a\"b\\c\u000ad")");
}
