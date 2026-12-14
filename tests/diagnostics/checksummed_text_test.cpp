#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

#include <gtest/gtest.h>
#include <unistd.h>

#include "diagnostics/checksummed_text.hpp"

using cvc::diagnostics::appendEndLine;
using cvc::diagnostics::crc32;
using cvc::diagnostics::EReadResult;
using cvc::diagnostics::readSmallFile;
using cvc::diagnostics::verifyEndLine;

TEST(ChecksummedTextTest, TheEndLineHoldsTheCrcOfTheContent) {
    std::array<char, 64> buffer{};
    const char* const content = "CVC-X 1\nline\n";
    std::memcpy(buffer.data(), content, std::strlen(content));

    const std::size_t length = appendEndLine(buffer.data(), std::strlen(content), buffer.size());

    ASSERT_EQ(length, std::strlen(content) + 13U);
    char expected[16];
    std::snprintf(expected, sizeof expected, "END %08x\n", crc32(content, std::strlen(content)));
    EXPECT_EQ(std::string(buffer.data() + std::strlen(content), 13U), expected);
    std::size_t contentLength = 0U;
    ASSERT_TRUE(verifyEndLine(buffer.data(), length, contentLength));
    EXPECT_EQ(contentLength, std::strlen(content));
}

TEST(ChecksummedTextTest, AnEndLineThatDoesNotFitIsNotWritten) {
    std::array<char, 16> buffer{};
    std::memcpy(buffer.data(), "0123456789", 10U);

    EXPECT_EQ(appendEndLine(buffer.data(), 10U, buffer.size()), 0U);
}

TEST(ChecksummedTextTest, AChangedContentFailsTheCheck) {
    std::array<char, 64> buffer{};
    std::memcpy(buffer.data(), "abc\n", 4U);
    const std::size_t length = appendEndLine(buffer.data(), 4U, buffer.size());
    buffer[1] = 'x';

    std::size_t contentLength = 0U;
    EXPECT_FALSE(verifyEndLine(buffer.data(), length, contentLength));
}

TEST(ChecksummedTextTest, ReadsAWholeFileAndRejectsAFileTooLarge) {
    const std::string path = ::testing::TempDir() + "cvc_text_" + std::to_string(::getpid()) + ".txt";
    std::FILE* const file = std::fopen(path.c_str(), "wb");
    ASSERT_NE(file, nullptr);
    ASSERT_EQ(std::fwrite("12345678", 1U, 8U, file), 8U);
    ASSERT_EQ(std::fclose(file), 0);

    std::array<char, 8> exact{};
    std::size_t length = 0U;
    EXPECT_EQ(readSmallFile(path.c_str(), exact.data(), exact.size(), length), EReadResult::kRead);
    EXPECT_EQ(length, 8U);
    std::array<char, 7> small{};
    EXPECT_EQ(readSmallFile(path.c_str(), small.data(), small.size(), length), EReadResult::kFailed);
    EXPECT_EQ(readSmallFile("/nonexistent/cvc_text.txt", exact.data(), exact.size(), length), EReadResult::kNoFile);
    std::remove(path.c_str());
}
