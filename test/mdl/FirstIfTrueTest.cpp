// FIRST IF TRUE is the older spelling of IF THEN ELSE; the Vensim reader
// reads it as that function rather than an untranslated call.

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

}  // namespace

TEST(FirstIfTrue_reads_as_if_then_else) {
  const std::string mdl =
      "{UTF-8}\r\n"
      "x=FIRST_IF_TRUE(Time >= 5, 1, 0)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "y=FIRST IF TRUE(x > 0, 2, 3)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "INITIAL TIME=0\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "FINAL TIME=10\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "TIME STEP=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "SAVEPER=TIME STEP\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";
  const uint32_t len = static_cast<uint32_t>(mdl.size());
  const std::string xmile = Take(convert_mdl_to_xmile(mdl.c_str(), len, "f.mdl", false, 0, true));
  CHECK(xmile.find("<eqn>( IF TIME &gt;= 5 THEN 1 ELSE 0 )</eqn>") != std::string::npos);
  CHECK(xmile.find("<eqn>( IF x &gt; 0 THEN 2 ELSE 3 )</eqn>") != std::string::npos);
  CHECK(xmile.find("Untranslated") == std::string::npos);
  CHECK(xmile.find("name=\"FIRST") == std::string::npos);  // no stray variable for the name
  const std::string mdlOut = Take(convert_to_mdl(mdl.c_str(), len, "f.mdl", 0));
  CHECK(mdlOut.find("IF THEN ELSE(Time >= 5, 1, 0)") != std::string::npos);
}

// A model that uses TIME STEP without defining it (no .Control section) used
// to crash the XMILE writer, which reads the control values by name.
TEST(UndefinedControlVariable_does_not_crash_the_xmile_writer) {
  const std::string mdl = "{UTF-8}\r\nx=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\ny=x/TIME STEP\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";
  const std::string xmile =
      Take(convert_mdl_to_xmile(mdl.c_str(), static_cast<uint32_t>(mdl.size()), "t.mdl", false, 0, true));
  CHECK(!xmile.empty());
  CHECK(xmile.find("<aux name=\"y\">") != std::string::npos);
}

// TIME BASE(a, b) is (a + b * TIME) in XMILE; parenthesized so it stays one
// operand. The .mdl writer keeps Vensim's own function.
TEST(TimeBase_is_written_as_a_parenthesized_sum) {
  const std::string mdl =
      "{UTF-8}\r\n"
      "s=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "a=-1800\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "x=2*TIME BASE(a,s)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "y=TIME_BASE(a,s+1)\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "FINAL TIME=10\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "TIME STEP=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\n"
      "\x1a";  // DOS end-of-file mark, not content
  const uint32_t len = static_cast<uint32_t>(mdl.size());
  const std::string xmile = Take(convert_mdl_to_xmile(mdl.c_str(), len, "t.mdl", false, 0, true));
  CHECK(xmile.find("<eqn>2*(a + s * TIME)</eqn>") != std::string::npos);
  CHECK(xmile.find("<eqn>(a + (s+1) * TIME)</eqn>") != std::string::npos);
  const std::string mdlOut = Take(convert_to_mdl(mdl.c_str(), len, "t.mdl", 0));
  CHECK(mdlOut.find("TIME BASE(a, s)") != std::string::npos);
}

// Old models open with notes far longer than the 1K comments once allowed.
TEST(LongComment_before_an_equation_is_skipped) {
  std::string mdl = "{UTF-8}\r\n{" + std::string(12000, 'n') + "}\r\nx=1\r\n\t~\t\r\n\t~\t\r\n\t|\r\n";
  const std::string xmile =
      Take(convert_mdl_to_xmile(mdl.c_str(), static_cast<uint32_t>(mdl.size()), "c.mdl", false, 0, true));
  CHECK(xmile.find("<aux name=\"x\">") != std::string::npos);
  CHECK(xmile.find("Translation errors") == std::string::npos);
}

// An equation the reader skips is listed in the root model's <doc>, with its
// line (CR-only breaks counted) and text, so the translation carries it.
TEST(TranslationErrors_are_written_to_the_root_model_doc) {
  const std::string mdl = "{UTF-8}\rx=1\r\t~\t\r\t~\t\r\t|\ry=x+*2\r\t~\t\r\t~\t\r\t|\rz=x\r\t~\t\r\t~\t\r\t|\r";
  const std::string xmile =
      Take(convert_mdl_to_xmile(mdl.c_str(), static_cast<uint32_t>(mdl.size()), "e.mdl", false, 0, true));
  const size_t model = xmile.find("<model>");
  const size_t docAt = xmile.find("<doc>Translation errors");
  CHECK(model != std::string::npos && docAt != std::string::npos && docAt > model);
  CHECK(xmile.find("syntax error at line 6, equation skipped: y=x+*2") != std::string::npos);
  CHECK(xmile.find("<aux name=\"z\">") != std::string::npos);
}
