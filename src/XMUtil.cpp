// XMUtil.cpp : Defines the entry point for the console application.
//
#include "XMUtil.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "Dynamo/DynamoParse.h"
#include "Model.h"
#include "PowerSim/SipReader.h"
#include "Unicode.h"
#include "Vensim/VensimParse.h"

#ifdef WITH_UI
#include <QApplication>

#include "UI/Main_Window.h"
#endif

std::string StringFromDouble(double val) {
  char buf[128];
  sprintf(buf, "%g", val);
  return std::string(buf);
}

// Reproduces std::to_chars(double) byte for byte. libc++ marks the
// floating-point to_chars unavailable below macOS 13.3 and the Intel Mac build
// targets 10.15, so it cannot be called there; using this everywhere keeps the
// emitted text identical across platforms. It was checked against libc++'s
// to_chars on ~37M doubles (random bit patterns, every power of two and its
// neighbours, large integers, decimal scales) with no differences.
namespace {
// `digits` (no decimal point) times 10^(exp - ndigits + 1). Built without a
// decimal point so a non-C LC_NUMERIC (Qt sets the user locale) cannot break it.
bool DigitsRoundTrip(const std::string &digits, int exp, double val) {
  char buf[48];
  snprintf(buf, sizeof(buf), "%se%d", digits.c_str(), exp - static_cast<int>(digits.size()) + 1);
  return strtod(buf, nullptr) == val;
}
}  // namespace

std::string ShortestDouble(double val) {
  if (std::isnan(val))
    return std::signbit(val) ? "-nan" : "nan";
  if (std::isinf(val))
    return val < 0 ? "-inf" : "inf";
  if (val == 0)
    return std::signbit(val) ? "-0" : "0";
  const double mag = std::fabs(val);
  // At an exact power of two the gap to the next double below is half the gap
  // above, so the nearest P-digit decimal can fall just outside the round-trip
  // interval while the next P-digit decimal up is inside it.
  int frexp_exp;
  const bool asymmetric = std::frexp(mag, &frexp_exp) == 0.5;

  // Shortest significant digits that round-trip, and the decimal exponent of
  // the first one. %.*e is correctly rounded, so it yields the nearest
  // candidate at each precision.
  std::string digits;
  int exp = 0;
  for (int prec = 1; prec <= 17; prec++) {
    char buf[48];
    snprintf(buf, sizeof(buf), "%.*e", prec - 1, mag);
    digits.clear();
    const char *p = buf;
    for (; *p != 'e'; p++)
      if (*p >= '0' && *p <= '9')
        digits += *p;
    exp = atoi(p + 1);
    if (prec == 17 || DigitsRoundTrip(digits, exp, mag))
      break;
    if (asymmetric) {
      std::string up = digits;
      int up_exp = exp;
      int i = prec - 1;
      for (; i >= 0 && up[i] == '9'; i--)
        up[i] = '0';
      if (i >= 0) {
        up[i]++;
      } else {
        up.insert(up.begin(), '1');
        up.pop_back();
        up_exp++;
      }
      if (DigitsRoundTrip(up, up_exp, mag)) {
        digits = up;
        exp = up_exp;
        break;
      }
    }
  }
  while (digits.size() > 1 && digits.back() == '0')
    digits.pop_back();
  const int n = static_cast<int>(digits.size());

  std::string sci(1, digits[0]);
  if (n > 1)
    sci += "." + digits.substr(1);
  char ebuf[8];
  snprintf(ebuf, sizeof(ebuf), "e%c%02d", exp < 0 ? '-' : '+', std::abs(exp));
  sci += ebuf;

  std::string fixed;
  if (exp < 0)
    fixed = "0." + std::string(-exp - 1, '0') + digits;
  else if (n > exp + 1)
    fixed = digits.substr(0, exp + 1) + "." + digits.substr(exp + 1);
  else
    fixed = digits + std::string(exp + 1 - n, '0');

  // Fixed wins ties. When fixed would pad the shortest digits with zeros,
  // to_chars prints the double's exact integer value instead (as "%.0f" does),
  // e.g. 72057594037927928 rather than 72057594037927930. Same length either way.
  std::string out;
  if (fixed.size() > sci.size()) {
    out = sci;
  } else if (exp + 1 > n) {
    char ibuf[400];
    snprintf(ibuf, sizeof(ibuf), "%.0f", mag);
    out = ibuf;
  } else {
    out = fixed;
  }
  return val < 0 ? "-" + out : out;
}

std::string SpaceToUnderBar(const std::string &s) {
  std::string rval;
  for (const char *tv = s.c_str(); *tv; tv++) {
    if (*tv == ' ')
      rval.push_back('_');
    else
      rval.push_back(*tv);
  }
  return rval;
}

std::string QuotedSpaceToUnderBar(const std::string &s) {
  std::string rval;
  bool needquote = false;
  for (const char *tv = s.c_str(); *tv; tv++) {
    if (*tv == ' ')
      rval.push_back('_');
    else {
      if (*tv == '.')
        needquote = true;
      rval.push_back(*tv);
    }
  }
  if (needquote)
    rval = "\"" + rval + "\"";
  return rval;
}

bool StringMatch(const std::string &f, const std::string &s) {
  if (f.size() != s.size())
    return false;
  const char *tv1 = f.c_str();
  const char *tv2 = s.c_str();
  char c1, c2;
  for (; (c1 = *tv1); tv1++, tv2++) {
    c2 = *tv2;
    if (c1 != c2) {
      if (c1 >= 'A' && c1 <= 'Z')
        c1 += ('a' - 'A');
      if (c2 >= 'A' && c2 <= 'Z')
        c2 += ('a' - 'A');
      if (c1 != c2)
        return false;
    }
  }
  return true;
}

void PointFromAngle(double startx, double starty, double endx, double endy, double angle, double &pointx,
                    double &pointy) {
  const double kPi = 3.14159265358979;
  double chordx = endx - startx;
  double chordy = endy - starty;
  pointx = (startx + endx) / 2;
  pointy = (starty + endy) / 2;
  double chord2 = chordx * chordx + chordy * chordy;
  if (chord2 < 1e-12)
    return;
  // Takeoff direction in screen coordinates: the angle counts counter-clockwise
  // with y pointing down, hence the negated sine.
  double tx = cos(angle * kPi / 180);
  double ty = -sin(angle * kPi / 180);
  // The arc lies entirely on the side of the chord the takeoff direction points
  // to; a takeoff along the chord (cross == 0) is a straight connector.
  double cross = chordx * ty - chordy * tx;
  if (std::fabs(cross) < 1e-9 * sqrt(chord2))
    return;
  // The center sits on the normal to the takeoff direction at the start, at the
  // distance that makes it equidistant from both ends.
  double nx = -ty;
  double ny = tx;
  double ndotc = nx * chordx + ny * chordy;
  double r = chord2 / (2 * ndotc);  // signed: negative flips the normal
  double centerx = startx + nx * r;
  double centery = starty + ny * r;
  double radius = std::fabs(r);
  // The arc midpoint is on the chord's perpendicular bisector, on the takeoff
  // side of the chord.
  double px = -chordy / sqrt(chord2);
  double py = chordx / sqrt(chord2);
  if (px * tx + py * ty < 0) {
    px = -px;
    py = -py;
  }
  // The bisector meets the circle at center +/- p * radius. The chord midpoint
  // lies strictly inside the circle on that same line, so the + intersection is
  // always beyond it, i.e. on the takeoff side -- whether the arc is minor or
  // major.
  pointx = centerx + px * radius;
  pointy = centery + py * radius;
}

double AngleFromPoints(double startx, double starty, double pointx, double pointy, double endx, double endy) {
  double thetax;
  if (endx > startx)
    thetax = -atan((endy - starty) / (endx - startx)) * 180 / 3.14159265358979;
  else if (endx < startx)
    thetax = 180 - atan((starty - endy) / (startx - endx)) * 180 / 3.14159265358979;
  else if (endy > starty)
    thetax = 270;
  else
    thetax = 90;
  // straight line connector- use this if geometry fails
  if (pointx == 0 && pointy == 0)
    return thetax;

  // first take the start and end point - the center of the circle is on a line perpindicular
  // to the line between them and intersects it at its midpoint
  double line1x = (startx + endx) / 2;
  double line1y = (starty + endy) / 2;
  double slope1x, slope1y;
  if (startx == endx) {
    slope1x = 1;
    slope1y = 0;
  } else if (starty == endy) {
    slope1x = 0;
    slope1y = 1;
  } else {
    slope1x = endy - starty;  // perpindicular - flip xy
    slope1y = startx - endx;  // flip the sign
  }
  // next do point and end - most likely to have good numerics
  double line2x = (pointx + endx) / 2;
  double line2y = (pointy + endy) / 2;
  double slope2x, slope2y;
  if (pointx == endx) {
    slope2x = 1;
    slope2y = 0;
  } else if (pointy == endy) {
    slope2x = 0;
    slope2y = 1;
  } else {
    slope2x = endy - pointy;  // perpindicular - flip xy
    slope2y = pointx - endx;  // flip the sign
  }
  /* now we solve for delta1 and delta2 such that
     line1y + delta1 * slope1y = line2y + delta2 * slope2y
     line1x + delta1 * slope1x = line2x + delta2 * slope2x
     */
  double delta1, delta2;
  if (slope1y == 0) {
    if (slope2y == 0 || slope1x == 0)
      return thetax;
    delta2 = (line1y - line2y) / slope2y;
    delta1 = (line2x + delta2 * slope2x - line1x) / slope1x;
  } else if (slope1x == 0) {
    if (slope2x == 0)
      return thetax;
    delta2 = (line1x - line2x) / slope2x;
    delta1 = (line2y + delta2 * slope2y - line1y) / slope1y;
  } else if (slope2y == 0) {
    if (slope2x == 0)
      return thetax;
    delta1 = (line2y - line1y) / slope1y;
    delta2 = (line1x + delta1 * slope1x - line2x) / slope2x;
  } else {
    /* now we solve for delta1 and delta2 such that
    line1y + delta1 * slope1y = line2y + delta2 * slope2y
       -> delta1 = (line2y + delta2 * slope2y - line1y)/slope1y
    line1x + delta1 * slope1x = line2x + delta2 * slope2x
       -> line1x + (line2y + delta2 * slope2y - line1y)/slope1y * slope1x = line2x + delta2 * slope2x
       -> line1x + (line2y - line1y)/slope1y * slope1x - line2x =  delta2 * (slope2x - slope1x*slope2y/slope1y)
       ->
    */
    if (abs(slope2x - slope1x * slope2y / slope1y) < 1e-8)
      return thetax;
    delta2 = (line1x + (line2y - line1y) / slope1y * slope1x - line2x) / (slope2x - slope1x * slope2y / slope1y);
    delta1 = (line2y + delta2 * slope2y - line1y) / slope1y;
  }
  double centerx = line1x + delta1 * slope1x;
  double centery = line1y + delta1 * slope1y;
  assert(line2x + delta2 * slope2x - centerx < 1e-8);
  assert(line2y + delta2 * slope2y - centery < 1e-8);
  // arc tan of slope perpeindicular to center start line
  if (abs(centery - starty) < 1e-6) {
    if (pointy > starty)
      return 90;
    return 270;
  }
  if (abs(centerx - startx) < 1e-6) {
    if (pointx > startx)
      return 0;
    return 180;
  }
  thetax = atan2(-(starty - centery), (startx - centerx)) * 180 / 3.14159265358979;
  // this needs to go through the point - so add or subtract 90 to get o
  // find the angle closest to the angle from start to point

  double direct = atan2(-(pointy - starty), (pointx - startx)) * 180 / 3.14159265358979;
  double diff1 = direct - (thetax - 90);
  while (diff1 < 0)
    diff1 += 360;
  while (diff1 > 180)
    diff1 -= 360;
  double diff2 = direct - (thetax + 90);
  while (diff2 < 0)
    diff2 += 360;
  while (diff2 > 180)
    diff2 -= 360;
  if (abs(diff1) < abs(diff2))
    thetax -= 90;
  else
    thetax += 90;
  return thetax;

  if (abs(pointx - startx) > abs(pointy - starty)) {
    if (pointx < startx) {
      // need to end up in quadrant 2 or 3
      if (thetax >= 0)  // in 1 or 2
        thetax += 90;
      else  // in 3 or 4
        thetax -= 90;
    } else  // need to end up in quadrant 1 or 4
    {
      if (thetax >= 0)  // in 1 or 2
        thetax -= 90;
      else  // in 3 or 4
        thetax += 90;
    }
  } else {
    if (pointy < starty) {
      // need to end up in quadrant 3 or 4
      if (thetax >= 0)  // in 1 or 2
      {
        if (thetax < 90)  // 1
          thetax -= 90;
        else
          thetax += 90;
      } else  // in 3 or 4
      {
        if (thetax < -90)
          thetax -= 90;
        else
          thetax += 90;
      }
    } else  // need to end up in quadrant 1 or 2
    {
      if (thetax >= 0)  // in 1 or 2
      {
        if (thetax < 90)  // 1
          thetax += 90;
        else
          thetax -= 90;
      } else  // in 3 or 4
      {
        if (thetax < -90)
          thetax += 90;
        else
          thetax -= 90;
      }
    }
  }
  return thetax;

  // below is wrong - we need to triangulate to get the center then pull out the tangent at the start point

  // case point between start and end
  double a2 = (pointx - startx) * (pointx - startx) + (pointy - starty) * (pointy - starty);
  double b2 = (pointx - endx) * (pointx - endx) + (pointy - endy) * (pointy - endy);
  double c2 = (startx - endx) * (startx - endx) + (starty - endy) * (starty - endy);
  double x = (c2 + (a2 - b2)) / (2 * sqrt(c2));
  double y2 = a2 - x * x;
  double theta = atan(sqrt(y2) / x);
  if (!std::isnan(theta))
    return theta * 180 / 3.141592676;
  theta = atan((endy - starty) / (endx - startx));
  if (!std::isnan(theta))
    return theta * 180 / 3.141592676;
  if (endy < starty)
    return 90;
  return 270;
  return 33;
}

namespace {

void AppendUtf8(std::string &out, unsigned cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

// Length of the well-formed UTF-8 sequence at s[i] (RFC 3629: no overlongs,
// no surrogates, nothing past U+10FFFF), or 0 when there is none.
size_t Utf8SequenceLength(const std::string &s, size_t i) {
  const unsigned char c = static_cast<unsigned char>(s[i]);
  size_t len;
  unsigned char lo = 0x80, hi = 0xBF;  // allowed range of the second byte
  if (c >= 0xC2 && c <= 0xDF)
    len = 2;
  else if (c >= 0xE0 && c <= 0xEF) {
    len = 3;
    if (c == 0xE0)
      lo = 0xA0;
    else if (c == 0xED)
      hi = 0x9F;
  } else if (c >= 0xF0 && c <= 0xF4) {
    len = 4;
    if (c == 0xF0)
      lo = 0x90;
    else if (c == 0xF4)
      hi = 0x8F;
  } else
    return 0;
  if (i + len > s.size())
    return 0;
  for (size_t k = 1; k < len; k++) {
    const unsigned char t = static_cast<unsigned char>(s[i + k]);
    if (k == 1 ? (t < lo || t > hi) : (t < 0x80 || t > 0xBF))
      return 0;
  }
  return len;
}

}  // namespace

std::string ValidXmlText(const std::string &text, int *repaired) {
  // Windows-1252's 0x80-0x9F; 0 marks the five bytes it leaves undefined.
  static const unsigned short kCp1252[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                             0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                             0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                             0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};
  std::string out;
  out.reserve(text.size());
  int count = 0;
  for (size_t i = 0; i < text.size();) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x80) {
      if (c >= 0x20 || c == '\t' || c == '\n' || c == '\r')
        out.push_back(static_cast<char>(c));
      else
        count++;  // a control character XML 1.0 does not allow
      i++;
      continue;
    }
    const size_t len = Utf8SequenceLength(text, i);
    if (len) {
      out.append(text, i, len);
      i += len;
      continue;
    }
    count++;
    const unsigned cp = c < 0xA0 ? kCp1252[c - 0x80] : c;  // 0xA0-0xFF are Latin-1 alike
    AppendUtf8(out, cp ? cp : 0xFFFD);
    i++;
  }
  if (repaired)
    *repaired = count;
  return out;
}

static bool g_ignoreViews = false;
static bool g_dynamoSections = false;
static bool g_ignoreGroups = false;
static bool g_sectionModules = false;

void SetVensimReadOptions(bool ignoreViews, bool dynamoSections, bool ignoreGroups, bool sectionModules) {
  g_sectionModules = sectionModules;
  g_ignoreViews = ignoreViews;
  g_dynamoSections = dynamoSections;
  g_ignoreGroups = ignoreGroups;
}

namespace {

// File-extension dispatch for the C entry points: case-insensitive match
// anchored at the last '.'. The old length-based slice (strlen > 5, last
// three bytes) misrouted the shortest legal names like "x.dyn" to the
// Vensim parser and missed mixed-case extensions entirely.
bool HasExtension(const char *fileName, const char *ext) {
  const char *dot = strrchr(fileName, '.');
  return dot != nullptr && StringMatch(dot + 1, ext);
}

// The engine reports some failures by throwing (string literals out of
// Variable::AddEq and the subscript machinery, plus std::bad_alloc from any
// allocation). An exception unwinding across the extern "C" boundary is
// undefined behavior, so every conversion entry point catches near the
// boundary and funnels through here (called from a catch block) to log the
// reason and turn it into the documented NULL return.
char *LogConversionFailure() {
  try {
    throw;
  } catch (const char *msg) {
    log("error: %s\n", msg);
  } catch (const std::exception &e) {
    log("error: %s\n", e.what());
  } catch (...) {
    log("error: unexpected exception during conversion\n");
  }
  return nullptr;
}

void LogAll(const std::vector<std::string> &msgs) {
  for (const std::string &m : msgs) {
    log("%s\n", m.c_str());
  }
}

// Parse native (Vensim or Dynamo) source into m, dispatching on the .dyn
// extension, and report the parser's sketch scale ratios. isLongName keeps its
// historical per-parser interpretation -- any non-zero value for Dynamo, but
// exactly 1 for Vensim -- because both C entry points have always behaved that
// way and it is part of the extern "C" contract.
bool ParseNativeInput(Model &m, const char *source, uint32_t len, const char *fileName, int isLongName,
                      bool isAsSectors, double &xscale, double &yscale) {
  if (HasExtension(fileName, "dyn")) {
    DynamoParse dp{&m};
    dp.SetLongName(isLongName != 0);
    m.SetAsSectors(isAsSectors);
    if (!dp.ProcessFile(fileName, source, len)) {
      return false;
    }
    xscale = dp.Xratio();
    yscale = dp.Yratio();
  } else {
    VensimParse vp{&m};
    vp.SetLongName(isLongName == 1);
    vp.SetIgnoreViews(g_ignoreViews);
    vp.SetDynamoSections(g_dynamoSections);
    vp.SetSectionModules(g_sectionModules);
    m.SetAsSectors(isAsSectors);
    if (!vp.ProcessFile(fileName, source, len)) {
      return false;
    }
    xscale = vp.Xratio();
    yscale = vp.Yratio();
  }
  if (g_ignoreGroups) {
    // Flat output: with no groups (and no views) the XMILE writer puts every
    // equation in the one root model.
    for (Variable *var : m.GetVariables(nullptr))
      var->SetGroup(nullptr);
    for (ModelGroup *group : m.Groups())
      delete group;
    m.Groups().clear();
  }
  return true;
}

// Parse XMILE source into m, logging any diagnostics. A successful parse can
// still leave advisory diagnostics in errs (e.g. <gf type="discrete"> mapped
// to continuous); they are surfaced here and not carried forward, so the
// post-Print checks in FinishXmile/FinishMdl only see genuine serialization
// errors. There is no sectors argument to pass along: Model::ParseXMILE marks
// the Model as XMILE-sourced and PrintXMILE emits those as sectors outright.
bool ParseXmileInput(Model &m, const char *source, uint32_t len, const char *fileName) {
  std::vector<std::string> errs;
  bool ok = m.ParseXMILE(fileName, source, len, errs);
  LogAll(errs);
  return ok;
}

// Serialization epilogues: print the model, and on any reported error log and
// return NULL; otherwise return the strdup'd text the caller now owns.
// TODO: expose errs through the C API instead of only logging them.
char *FinishXmile(Model &m, bool isCompact, double xscale, double yscale) {
  std::vector<std::string> errs;
  std::string xmile = m.PrintXMILE(isCompact, errs, xscale, yscale);
  if (!errs.empty()) {
    LogAll(errs);
    return nullptr;
  }
  int repaired = 0;
  xmile = ValidXmlText(xmile, &repaired);
  if (repaired)
    log("warning: %d byte(s) of the model text were not UTF-8 or not allowed in XML; read as Windows-1252 or "
        "dropped\n",
        repaired);
  return strdup(xmile.c_str());
}

// Lower a Powersim .sip to XMILE text and read that into m. Advisory notes
// from the lowering are logged either way.
bool ParseSipInput(Model &m, const char *source, uint32_t len, const char *fileName) {
  std::vector<std::string> errs;
  std::string xmile;
  bool ok = powersim::SipToXmile(source, len, xmile, errs);
  LogAll(errs);
  return ok && ParseXmileInput(m, xmile.c_str(), static_cast<uint32_t>(xmile.size()), fileName);
}

char *FinishMdl(Model &m) {
  std::vector<std::string> errs;
  std::string mdl = m.PrintMDL(errs);
  if (!errs.empty()) {
    LogAll(errs);
    return nullptr;
  }
  return strdup(mdl.c_str());
}

}  // namespace

extern "C" {
// returns NULL on error or a string containing XMILE that the caller now owns
char *convert_mdl_to_xmile(const char *mdlSource, uint32_t mdlSourceLen, const char *fileName, bool isCompact,
                           int isLongName, bool isAsSectors) try {
  Model m{};
  if (fileName == nullptr) {
    fileName = "<in memory>";
  }

  double xscale = 1.0;
  double yscale = 1.0;
  if (!ParseNativeInput(m, mdlSource, mdlSourceLen, fileName, isLongName, isAsSectors, xscale, yscale)) {
    return nullptr;
  }

  m.RunPostParsePipeline();

  // if there is a view then try to make sure everything is defined in
  // the views put unknowns in a heap in the first view at 20,20 but
  // for things that have connections try to put them in the right
  // place
  bool want_complete = false;  // could pass this as an option - but let the reader handle this stuff
  if (want_complete) {
    m.AttachStragglers();
  }

  return FinishXmile(m, isCompact, xscale, yscale);
} catch (...) {
  return LogConversionFailure();
}

// returns NULL on error or a string containing XMILE that the caller now owns
char *convert_xmile_to_xmile(const char *source, uint32_t len, const char *fileName, int isLongName,
                             bool isAsSectors) try {
  Model m{};
  if (fileName == nullptr) {
    fileName = "<in memory>";
  }
  // Neither trailing option is consumed on the XMILE path; both are accepted
  // for API symmetry with convert_mdl_to_xmile so embedders can use a
  // consistent call shape.
  //
  // isLongName: v1 of the XMILE reader has no use for it -- XMILE has no
  // long/short name distinction at the envelope level and PrintXMILE reads
  // naming state from the populated Model.
  //
  // isAsSectors: the sector form is the only form an XMILE-sourced model is
  // emitted in. What `false` selects is the module decomposition, which emits
  // one <model> per group or per view -- a document this project's own reader
  // rejects ("multiple <model> elements are not supported"), so honoring it
  // would mean normalizing XMILE into XMILE nothing here can read back. See
  // Model::PrintXMILE.
  (void)isLongName;
  (void)isAsSectors;

  if (!ParseXmileInput(m, source, len, fileName)) {
    return nullptr;
  }

  m.RunPostParsePipeline();

  // XMILE input does not carry the Vensim sketch x/y scaling factors; emit at
  // unit scale. Embedders that need scale awareness can layer it on top.
  return FinishXmile(m, /*isCompact=*/false, /*xscale=*/1.0, /*yscale=*/1.0);
} catch (...) {
  return LogConversionFailure();
}

// returns NULL on error or a string containing Vensim .mdl that the caller now owns
char *convert_xmile_to_mdl(const char *source, uint32_t len, const char *fileName, int isLongName) try {
  Model m{};
  if (fileName == nullptr) {
    fileName = "<in memory>";
  }
  (void)isLongName;  // see convert_xmile_to_xmile

  if (!ParseXmileInput(m, source, len, fileName)) {
    return nullptr;
  }

  m.RunPostParsePipeline();

  return FinishMdl(m);
} catch (...) {
  return LogConversionFailure();
}

char *convert_sip_to_xmile(const char *source, uint32_t len, const char *fileName) try {
  Model m{};
  if (fileName == nullptr) {
    fileName = "<in memory>";
  }
  if (!ParseSipInput(m, source, len, fileName)) {
    return nullptr;
  }
  m.RunPostParsePipeline();
  return FinishXmile(m, /*isCompact=*/false, /*xscale=*/1.0, /*yscale=*/1.0);
} catch (...) {
  return LogConversionFailure();
}

char *convert_sip_to_mdl(const char *source, uint32_t len, const char *fileName) try {
  Model m{};
  if (fileName == nullptr) {
    fileName = "<in memory>";
  }
  if (!ParseSipInput(m, source, len, fileName)) {
    return nullptr;
  }
  m.RunPostParsePipeline();
  return FinishMdl(m);
} catch (...) {
  return LogConversionFailure();
}

// returns NULL on error or a string containing Vensim .mdl that the caller now owns
char *convert_to_mdl(const char *mdlSource, uint32_t mdlSourceLen, const char *fileName, int isLongName) try {
  Model m{};
  if (fileName == nullptr) {
    fileName = "<in memory>";
  }

  // .mdl output carries no sketch scaling, so the parsed ratios are unused.
  double xscale = 1.0;
  double yscale = 1.0;
  if (!ParseNativeInput(m, mdlSource, mdlSourceLen, fileName, isLongName, /*isAsSectors=*/false, xscale, yscale)) {
    return nullptr;
  }

  m.RunPostParsePipeline();

  return FinishMdl(m);
} catch (...) {
  return LogConversionFailure();
}
}  // extern "C"
