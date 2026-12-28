// A macro named like a builtin (old EconDyn models define a 5-argument TREND)
// is renamed to a unique name, and every use of the builtin's name -- the
// calls in the model and the output variable in the macro's own body -- means
// the macro under its new name.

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

const char *kControls =
    "INITIAL TIME=0\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
    "FINAL TIME=10\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
    "TIME STEP=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
    "SAVEPER=TIME STEP\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";

void CheckRenamed(const std::string &mdl) {
  const uint32_t len = static_cast<uint32_t>(mdl.size());
  const std::string xmile = Take(convert_mdl_to_xmile(mdl.c_str(), len, "m.mdl", false, 0, true));
  CHECK(xmile.find("<macro name=\"TREND_1\">") != std::string::npos);
  CHECK(xmile.find("<eqn>TREND_1</eqn>") != std::string::npos);
  CHECK(xmile.find("<stock name=\"TREND_1\">") != std::string::npos);
  CHECK(xmile.find("<eqn>TREND_1(x, 3, 0.1, 0.5, 1)</eqn>") != std::string::npos);
  CHECK(xmile.find("Untranslated") == std::string::npos);
  const std::string mdlOut = Take(convert_to_mdl(mdl.c_str(), len, "m.mdl", 0));
  CHECK(mdlOut.find(":MACRO: TREND_1(") != std::string::npos);
  CHECK(mdlOut.find("TREND_1(x, 3, 0.1, 0.5, 1)") != std::string::npos);
}

}  // namespace

TEST(MacroNameConflict_colon_macro_named_like_a_builtin_is_renamed) {
  std::string mdl =
      "{UTF-8}\r\n"
      ":MACRO: TREND(ITM,THT,INTREND,RDTH,TS)\r\n"
      "TREND=INTEG((ITM-TREND)/THT,INTREND+RDTH+TS)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      ":END OF MACRO:\r\n"
      "x=Time\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "y=TREND(x,3,0.1,0.5,1)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";
  CheckRenamed(mdl + kControls);
}

// The DOS-era spelling: `MACRO name(` and `END_OF_MACRO`, no colons.
TEST(MacroNameConflict_old_style_macro_is_read_and_renamed) {
  std::string mdl =
      "{UTF-8}\r\n"
      "MACRO TREND(ITM,THT,INTREND,RDTH,TIME_STEP)\r\n"
      "      { ITM--INPUT TO TREND MACRO }\r\n"
      "TREND=INTEG((ITM-TREND)/THT,INTREND+RDTH+TIME_STEP)\r\n     ~ ~ TREND FUNCTION |\r\n"
      "END_OF_MACRO\r\n\r\n"
      "x=Time\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "y=TREND(x,3,0.1,0.5,1)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";
  CheckRenamed(mdl + kControls);
}

// The same old models box each group name between the banner's bars.
TEST(BoxedGroupBanner_name_is_read_from_inside_the_box) {
  std::string mdl =
      "{UTF-8}\r\n"
      "********************\r\n"
      "**                **\r\n"
      "**   Shipping     **\r\n"
      "**                **\r\n"
      "********************~\r\n"
      "      1.2 Shipping\r\n"
      "      |\r\n"
      "x=Time\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "********************\r\n"
      "**   Orders       **\r\n"
      "********************~\r\n"
      "      |\r\n"
      "y=x*2\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";
  const std::string all = mdl + kControls;
  const std::string xmile =
      Take(convert_mdl_to_xmile(all.c_str(), static_cast<uint32_t>(all.size()), "m.mdl", false, 0, false));
  CHECK(xmile.find("<model name=\"Shipping\">") != std::string::npos);
  CHECK(xmile.find("<model name=\"Orders\">") != std::string::npos);
  CHECK(xmile.find("Unnamed") == std::string::npos);
  CHECK(xmile.find("<doc>1.2 Shipping</doc>") != std::string::npos);
}

// A macro whose name is not taken keeps it.
TEST(MacroNameConflict_unique_macro_name_is_kept) {
  std::string mdl =
      "{UTF-8}\r\n"
      ":MACRO: JTREND(ITM,THT)\r\n"
      "JTREND=INTEG((ITM-JTREND)/THT,ITM)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      ":END OF MACRO:\r\n"
      "y=JTREND(Time,3)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";
  const std::string all = mdl + kControls;
  const std::string xmile =
      Take(convert_mdl_to_xmile(all.c_str(), static_cast<uint32_t>(all.size()), "m.mdl", false, 0, true));
  CHECK(xmile.find("<macro name=\"JTREND\">") != std::string::npos);
  CHECK(xmile.find("JTREND_1") == std::string::npos);
}
