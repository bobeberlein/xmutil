#ifndef _XMUTIL_VENSIM_VENSIMLEX_H
#define _XMUTIL_VENSIM_VENSIMLEX_H

/* a tokenizer for Vensim files - it is called by VensimPare both
  indirectly throught the Bison generated parser and directly for
  comments and group defs */
#include <string>
#include <vector>

#include "../Symbol/Parse.h"

class VensimLex {
public:
  VensimLex(void);
  ~VensimLex(void);
  void Initialize(const char *content, off_t length);
  std::string *CurToken(void);
  void GetReady(void);
  int yylex(void);
  int GetEndToken(void);
  int LineNumber(void) {
    return iLineNumber;
  }
  int Position(void) {
    return iCurPos - iLineStart;
  }
  // The source line holding the current position, whitespace collapsed and
  // cut to a readable length, and its line number counting CR-only, LF and
  // CRLF breaks alike (LineNumber counts LFs only, so old Mac files are all
  // "line 1").
  std::string CurrentLineText(int *line) const;
  std::string GetComment(const char *tok);
  // The documentation of the group banner just returned as VPTT_groupstar.
  const std::string &GroupComment() const {
    return sGroupComment;
  }
  // Whether that banner was the Dynamo-style {**** ... } form, and its whole
  // text (all lines, stars dropped, whitespace runs collapsed to one space).
  bool GroupWasDynamoBanner() const {
    return bDynamoBanner;
  }
  const std::string &DynamoBannerText() const {
    return sDynamoBannerText;
  }
  bool FindToken(const char *tok);
  bool EndOfFile(void);
  bool BufferReadLine(char *buf, size_t buflen);  // start with buffer then read the line
  bool ReadLine(char *buf, size_t buflen);        // read a line if enough room otherwise part of it
  // Whether an `==` (unchangeable constant) was read since the last call; the
  // flag is cleared by asking.
  bool TakeUnchangeable() {
    bool was = bUnchangeable;
    bUnchangeable = false;
    return was;
  }

private:
  bool bUnchangeable = false;
  // The symbol after a macro keyword is the macro's name, which the parser
  // may rename (VensimParse::MacroHeaderName).
  bool bMacroNameNext = false;
  // The name half of an old-style `MACRO name(` token, returned next.
  std::string sPendingSymbol;
  int OldStyleMacroKeyword(void);
  char GetNextChar(bool store);
  void PushBack(char c, bool store);
  void SyncBuffers(void);
  bool TestTokenMatch(const char *tok, bool update);
  std::string sToken;
  std::string sGroupComment;
  std::string sDynamoBannerText;
  bool bDynamoBanner = false;
  std::string sBuffer;
  const char *ucContent;
  off_t iCurPos, iHoldPos;
  off_t iLineStart, iHoldStart;
  void MarkPosition(void) {
    iHoldPos = iCurPos;
    iHoldStart = iLineStart;
  }
  void ReturnToMark(void) {
    iCurPos = iHoldPos;
    iLineStart = iHoldStart;
    sBuffer.clear();
  }
  int iLineNumber;
  off_t iFileLength;
  int NextToken(void);
  bool IsGetXLSorVDF(void);
  bool KeywordMatch(const char *target);
  void GetDigits(void);
  int iInUnitsComment;  // 0 no, 1 units, 2 comment
  int TestColonKeyword(void);
  int ReadTabbedArray(void);
  bool bInUnits;
};

#endif
