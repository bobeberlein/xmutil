// Numbered DYNAMO-style section banners (--dynamo-sections / --section-modules)
// and the UTF-8 repair every XMILE output goes through.

#include <cstdlib>
#include <string>

#include "../../src/XMUtil.h"
#include "../TestHarness.h"

namespace {

std::string Take(char *p) {
  std::string s = p ? p : "";
  free(p);
  return s;
}

std::string DynamoBanner(const std::string &text) {
  return "{****************\r\n " + text + "\r\n ****************}\r\n";
}

const char *kControl =
    "INITIAL TIME=0\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
    "FINAL TIME=10\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
    "TIME STEP=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
    "SAVEPER=TIME STEP\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";

std::string ConvertAsSectionModules(const std::string &mdl) {
  SetVensimReadOptions(/*ignoreViews=*/true, /*dynamoSections=*/true, /*ignoreGroups=*/false,
                       /*sectionModules=*/true);
  std::string xmile =
      Take(convert_mdl_to_xmile(mdl.c_str(), static_cast<uint32_t>(mdl.size()), "s.mdl", false, 0, false));
  SetVensimReadOptions(false, false, false, false);
  return xmile;
}

}  // namespace

// A banner listing several sections names its group after the last one, the
// one whose equations follow; no module name may keep a '.', since a connect
// splits "Module.x" at the first one.
TEST(SectionBanner_several_sections_in_one_banner_take_the_last) {
  const std::string mdl = std::string("{UTF-8}\r\n") +
                          DynamoBanner("0.3 INDEXED PLOTTING MACRO 0.4 LOG BASE 2 MACRO 0.13 FACTORS AND SECTORS") +
                          "x=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\n" + DynamoBanner("1.1 U.S. TRADE") +
                          "y=x\r\n\t~\t\r\n\t~\t\r\n\t|\r\n" + kControl;
  const std::string xmile = ConvertAsSectionModules(mdl);
  CHECK(xmile.find("<model name=\"FACTORS AND SECTORS\">") != std::string::npos);
  CHECK(xmile.find("<doc>0.13</doc>") != std::string::npos);
  CHECK(xmile.find("<model name=\"U-S- TRADE\">") != std::string::npos);
  CHECK(xmile.find("<connect to=\"U-S-_TRADE.x\" from=\"FACTORS_AND_SECTORS.x\"/>") != std::string::npos);
  CHECK(xmile.find("INDEXED") == std::string::npos);
}

TEST(ValidXmlText_repairs_bytes_xml_cannot_hold) {
  int repaired = -1;
  CHECK(ValidXmlText("plain ascii\tand\r\nlines", &repaired) == "plain ascii\tand\r\nlines");
  CHECK(repaired == 0);
  // Well-formed UTF-8 passes through untouched.
  CHECK(ValidXmlText("caf\xC3\xA9 \xE2\x82\xAC") == "caf\xC3\xA9 \xE2\x82\xAC");
  // A stray Windows-1252 byte becomes its character (0x9C is U+0153).
  CHECK(ValidXmlText("Unit/pers\x9C", &repaired) == "Unit/pers\xC5\x93");
  CHECK(repaired == 1);
  // Latin-1 range, an undefined 1252 byte, a truncated sequence, a control.
  CHECK(ValidXmlText("\xE9") == "\xC3\xA9");
  CHECK(ValidXmlText("\x81") == "\xEF\xBF\xBD");
  CHECK(ValidXmlText("a\xE2\x82") == "a\xC3\xA2\xE2\x80\x9A");
  CHECK(ValidXmlText("a\x01"
                     "b",
                     &repaired) == "ab");
  CHECK(repaired == 1);
}

// The repair is applied to the whole XMILE document, so a stray byte in a
// model's units no longer makes the output unreadable.
TEST(ValidXmlText_applies_to_xmile_output) {
  const std::string mdl = std::string("{UTF-8}\r\nx=1\r\n\t~\tUnit/pers\x9C\r\n\t~\t\r\n\t|\r\n") + kControl;
  const std::string xmile =
      Take(convert_mdl_to_xmile(mdl.c_str(), static_cast<uint32_t>(mdl.size()), "u.mdl", false, 0, false));
  CHECK(xmile.find("Unit/pers\xC5\x93") != std::string::npos);
  CHECK(xmile.find("\x9C<") == std::string::npos);
}
