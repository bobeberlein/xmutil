#ifndef _XMUTIL_XMUTIL_H
#define _XMUTIL_XMUTIL_H

#include <cstdint>
#include <string>

#include "Log.h"

#ifdef WIN32
// XMUtil.h - globally included - generally for help with
// memory leak detection
//
#if defined(rollyourown) && defined(_DEBUG) && defined(__cplusplus)
#include <new>
extern void AddTrack(void *p, size_t size, const char *file, int line);
extern void RemoveTrack(void *p);
/* specialized placement new to track allocations */
inline void *__cdecl operator new(size_t size, const char *file, int line) {
  void *ptr = (void *)malloc(size);
  if (!ptr)
    throw std::bad_alloc();
  AddTrack(ptr, size, file, line);
  return (ptr);
};
inline void *__cdecl operator new[](size_t size, const char *file, int line) {
  void *ptr = (void *)malloc(size);
  if (!ptr)
    throw std::bad_alloc();
  AddTrack(ptr, size, file, line);
  return (ptr);
};
/* matching placement delete for exception handling */
inline void __cdecl operator delete(void *p, const char *file, int line) {
  RemoveTrack(p);
  free(p);
}
inline void __cdecl operator delete[](void *p, const char *file, int line) {
  RemoveTrack(p);
  free(p);
}
inline void __cdecl operator delete(void *p) {
  RemoveTrack(p);
  free(p);
};
inline void __cdecl operator delete[](void *p) {
  RemoveTrack(p);
  free(p);
};

#define XDEBUG_NEW new (__FILE__, __LINE__)
#define new XDEBUG_NEW
#define XDEBUG_DELETE delete
#define delete XDEBUG_DELETE
#elif defined(_DEBUG)
#define _CRTDBG_MAP_ALLOC
#include <crtdbg.h>
#include <stdlib.h>
#define DBG_NEW new (_CLIENT_BLOCK, __FILE__, __LINE__)
#define new DBG_NEW
#endif
#endif

#ifdef WIN32
#define XMUTIL_EXPORT
#else
#define XMUTIL_EXPORT __attribute__((visibility("default")))
#endif

extern "C" {
// returns NULL on error or a string containing XMILE that the caller now owns
XMUTIL_EXPORT char *convert_mdl_to_xmile(const char *mdlSource, uint32_t mdlSourceLen, const char *fileName,
                                         bool isCompact, int isLongName, bool isAsSectors);

// returns NULL on error or a string containing Vensim .mdl that the caller now owns
XMUTIL_EXPORT char *convert_to_mdl(const char *mdlSource, uint32_t mdlSourceLen, const char *fileName, int isLongName);

// returns NULL on error or a string containing XMILE that the caller now owns.
// isLongName and isAsSectors are both accepted for API symmetry with
// convert_mdl_to_xmile and neither is consumed. isLongName: the v1 reader has
// no use for it -- the corpus does not exercise the distinction and PrintXMILE
// reads naming state from the populated Model. isAsSectors: XMILE input is
// always emitted in the single-<model> sector form, because the module
// decomposition `false` would select emits sibling <model> elements that this
// tool's own reader rejects.
XMUTIL_EXPORT char *convert_xmile_to_xmile(const char *source, uint32_t len, const char *fileName, int isLongName,
                                           bool isAsSectors);

// returns NULL on error or a string containing Vensim .mdl that the caller now
// owns. isLongName is accepted for API symmetry; see convert_xmile_to_xmile.
XMUTIL_EXPORT char *convert_xmile_to_mdl(const char *source, uint32_t len, const char *fileName, int isLongName);

// Powersim Studio .sip (a binary compound file) in. The project is lowered to
// XMILE and then read exactly like XMILE input, so both behave as
// convert_xmile_to_xmile / convert_xmile_to_mdl afterwards. Returns NULL on
// error (reasons go to the log), else a string the caller now owns.
XMUTIL_EXPORT char *convert_sip_to_xmile(const char *source, uint32_t len, const char *fileName);
XMUTIL_EXPORT char *convert_sip_to_mdl(const char *source, uint32_t len, const char *fileName);
}

// Reading options for Vensim input that the C entry points do not take as
// arguments (set once per process, e.g. from the CLI): skip the sketch views,
// read numbered DYNAMO-style section banners as modules and sectors (see
// VensimParse::ApplySectionBanner), drop every group so the XMILE output is
// one flat model, and make those sections nested modules instead of sectors.
void SetVensimReadOptions(bool ignoreViews, bool dynamoSections, bool ignoreGroups = false,
                          bool sectionModules = false);

// Text that is valid UTF-8 and holds only characters XML 1.0 allows: a byte
// that is not part of a well-formed UTF-8 sequence is read as Windows-1252
// (old Vensim files are often in that encoding; 0x9C is "oe"), U+FFFD where
// that code page leaves it undefined, and a control character other than tab,
// CR and LF is dropped. *repaired, when given, receives how many bytes changed.
std::string ValidXmlText(const std::string &text, int *repaired = nullptr);

// utility functions
std::string StringFromDouble(double val);
// The shortest decimal string that parses back to exactly `val`
// (std::to_chars output). StringFromDouble's "%g" (~6 significant digits) is fine for
// sketch coordinates but lossy for values like lookup-table samples, where a
// re-parse must recover the identical double. Shared by the XMILE writer's
// lookup samples, FormatMDLNumber's non-integer tail, and
// ExpressionNumber::OutputComputable so all three emit identical text.
std::string ShortestDouble(double val);
std::string SpaceToUnderBar(const std::string &s);
std::string QuotedSpaceToUnderBar(const std::string &s);
bool StringMatch(const std::string &f, const std::string &s);  // asciii only;
double AngleFromPoints(double startx, double starty, double pointx, double pointy, double endx, double endy);
// Inverse of AngleFromPoints: the point midway along the arc that leaves
// (startx,starty) at takeoff `angle` (XMILE convention: degrees, 0 at 3 o'clock,
// counter-clockwise, screen y down) and ends at (endx,endy). Returns the chord
// midpoint when the angle describes a straight line.
void PointFromAngle(double startx, double starty, double endx, double endy, double angle, double &pointx,
                    double &pointy);
#endif
