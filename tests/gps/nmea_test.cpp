#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "gps/nmea.hpp"
#include "gps/nmea_line_reader.hpp"

using cvc::gps::CNmeaLineReader;
using cvc::gps::hasValidChecksum;
using cvc::gps::parseRmc;
using cvc::gps::SGpsFix;

namespace {

// The RMC example of the NMEA 0183 descriptions: 12:35:19 UTC on 23 March 1994, 48°07.038' N, 11°31.000' E,
// 22.4 knots.
constexpr std::string_view kExample = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A";

}  // namespace

// SW_GPS_001
TEST(NmeaTest, ChecksIt) {
    EXPECT_TRUE(hasValidChecksum(kExample));
    EXPECT_TRUE(hasValidChecksum("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6a"));
    EXPECT_FALSE(hasValidChecksum("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6B"));
    EXPECT_FALSE(hasValidChecksum("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W"));
    EXPECT_FALSE(hasValidChecksum("GPRMC*00"));
}

// SW_GPS_002
TEST(NmeaTest, ReadsTheFixOfAnRmcSentence) {
    const std::optional<SGpsFix> fix = parseRmc(kExample);

    ASSERT_TRUE(fix.has_value());
    EXPECT_EQ(fix->utcMs, 764426119000);
    EXPECT_NEAR(fix->latitudeDeg, 48.1173, 1e-6);
    EXPECT_NEAR(fix->longitudeDeg, 11.516667, 1e-6);
    EXPECT_NEAR(fix->speedKmh, 41.4848F, 1e-3F);
}

// SW_GPS_002
TEST(NmeaTest, ReadsAnyTalkerAndFractionsOfASecond) {
    const std::optional<SGpsFix> fix = parseRmc("$GNRMC,140509.25,A,3247.6100,N,03459.4150,E,0.50,,021226,,,A*5E");

    ASSERT_TRUE(fix.has_value());
    EXPECT_EQ(fix->utcMs, 1796220309250);
    EXPECT_NEAR(fix->latitudeDeg, 32.793500, 1e-6);
    EXPECT_NEAR(fix->longitudeDeg, 34.990250, 1e-6);
}

// SW_GPS_002
TEST(NmeaTest, SouthAndWestAreNegative) {
    const std::optional<SGpsFix> fix = parseRmc("$GPRMC,000000,A,3352.000,S,15112.000,W,000.0,000.0,010180,,*1B");

    ASSERT_TRUE(fix.has_value());
    EXPECT_LT(fix->latitudeDeg, 0.0);
    EXPECT_LT(fix->longitudeDeg, 0.0);
    EXPECT_EQ(fix->utcMs, 315532800000);  // 1980-01-01.
}

// SW_GPS_002
TEST(NmeaTest, AVoidFixIsNoFix) {
    EXPECT_FALSE(parseRmc("$GPRMC,140509.00,V,,,,,,,021226,,,N*71").has_value());
}

// SW_GPS_001 SW_GPS_002
TEST(NmeaTest, IgnoresOtherSentencesAndBadChecksums) {
    EXPECT_FALSE(parseRmc("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47").has_value());
    EXPECT_FALSE(parseRmc("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*00").has_value());
}

// SW_GPS_001
TEST(NmeaLineReaderTest, AssemblesSentencesFromBytes) {
    CNmeaLineReader reader;
    const std::string_view stream = "noise$GPAAA*00\r\n$GPBBB*00\n";
    std::string_view sentence;
    int found = 0;
    std::string first;
    for (const char character : stream) {
        if (reader.push(character, sentence)) {
            if (found == 0) {
                first = std::string(sentence);
            }
            ++found;
        }
    }

    EXPECT_EQ(found, 2);
    EXPECT_EQ(first, "$GPAAA*00");
    EXPECT_EQ(sentence, "$GPBBB*00");
}

// SW_GPS_001
TEST(NmeaLineReaderTest, DropsASentenceLongerThanTheBuffer) {
    CNmeaLineReader reader;
    std::string_view sentence;
    EXPECT_FALSE(reader.push('$', sentence));
    for (std::size_t i = 0U; i < CNmeaLineReader::kMaxSentence; ++i) {
        EXPECT_FALSE(reader.push('A', sentence));
    }

    EXPECT_FALSE(reader.push('\n', sentence));
}
