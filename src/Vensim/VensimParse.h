#ifndef _XMUTIL_VENSIM_VENSIMPARSE_H
#define _XMUTIL_VENSIM_VENSIMPARSE_H
#include <map>
#include <string>

#include "../Function/Function.h"
#include "../Symbol/Equation.h"
#include "../Symbol/Parse.h"
#include "../Symbol/Symbol.h"
#include "../Symbol/Units.h"
#include "VensimLex.h"

#define BUFLEN 4096  // for reading sketch info

class VensimView;

class VensimParseSyntaxError {
public:
  std::string str;
};

class VensimParse {
public:
  VensimParse(Model *model);
  ~VensimParse(void);
  void ReadyFunctions();
  bool ProcessFile(const std::string &filename, const char *contents, size_t contentsLen);
  inline int yylex(void) {
    return mVensimLex.yylex();
  }
  int yyerror(const char *str);
  // Keeps a skipped equation's message, with the source line it was on, for
  // the written model (Model::AddTranslationError).
  void RecordTranslationError(const std::string &what);
  Equation *AddEq(LeftHandSide *lhs, Expression *ex, ExpressionList *exl, int tok);
  Equation *AddTable(LeftHandSide *lhs, Expression *ex, ExpressionTable *table, bool legacy);
  inline SymbolNameSpace *GetSymbolNameSpace(void) {
    return pSymbolNameSpace;
  }
  Variable *InsertVariable(const std::string &name);
  // The name a macro header declares. A macro named like a builtin (or an
  // earlier macro) is given a unique name instead, and from then on the
  // original name means the macro: calls in the model, and the output
  // variable inside its own body, all resolve to the new name.
  std::string MacroHeaderName(const std::string &name);
  Variable *FindVariable(const std::string &name);
  Units *InsertUnits(const std::string &name);
  UnitExpression *InsertUnitExpression(Units *u);
  void AddFullEq(Equation *eq, UnitExpression *un);
  LeftHandSide *AddExceptInterp(ExpressionVariable *var, SymbolListList *except, int interpmode);
  SymbolList *SymList(SymbolList *in, Variable *add, bool bang, Variable *end);
  SymbolList *MapSymList(SymbolList *in, Variable *range, SymbolList *list);
  UnitExpression *UnitsDiv(UnitExpression *num, UnitExpression *denom);
  UnitExpression *UnitsMult(UnitExpression *f, UnitExpression *s);
  UnitExpression *UnitsRange(UnitExpression *e, double minval, double maxval, double increment);
  SymbolListList *ChainSublist(SymbolListList *sll, SymbolList *nsl);
  ExpressionList *ChainExpressionList(ExpressionList *el, Expression *e);
  Expression *NumExpression(double num);
  Expression *LiteralExpression(const char *lit);
  ExpressionVariable *VarExpression(Variable *var, SymbolList *subs);
  ExpressionSymbolList *SymlistExpression(SymbolList *sym, SymbolList *map);
  Expression *OperatorExpression(int oper, Expression *exp1, Expression *exp2);
  Expression *FunctionExpression(Function *func, ExpressionList *eargs);
  Expression *LookupExpression(ExpressionVariable *var, ExpressionList *args);
  ExpressionTable *TablePairs(ExpressionTable *table, double x, double y);
  ExpressionTable *XYTableVec(ExpressionTable *table, double val);
  ExpressionTable *TableRange(ExpressionTable *table, double x1, double y1, double x2, double y2);
  void MacroStart();
  void MacroExpression(Variable *macro, ExpressionList *margs);
  void MacroEnd();

  double Xratio() const {
    return _xratio;
  }
  double Yratio() const {
    return _yratio;
  }
  VensimLex &Lexer() {
    return mVensimLex;
  }
  char *GetInt(char *buf, int &val);
  char *GetIntChar(char *buf, int &val, char c);
  char *GetString(char *buf, std::string &s);

  void SetLongName(bool set) {
    bLongName = set;
  }
  // Skip the sketch section entirely: no views are read. For models whose
  // views hold only graphs and controls, so the groups alone shape the output.
  void SetIgnoreViews(bool set) {
    bIgnoreViews = set;
  }
  // Read Forrester's numbered section banners ({**** 3.10 TITLE }, or a Vensim
  // banner whose comment is numbered) as module N, sector TITLE. See
  // ApplySectionBanner.
  // With dynamo sections, make each section a module nested in its numbered
  // module rather than a sector of it.
  void SetSectionModules(bool set) {
    bSectionModules = set;
  }
  void SetDynamoSections(bool set) {
    bDynamoSections = set;
  }
  bool LongName() const {
    return bLongName;
  }

  bool LetterPolarity() const;
  void SetLetterPolarity(bool set);

private:
  bool FindNextEq(bool want_comment);
  bool ApplySectionBanner(bool dynamoBanner);
  ModelGroup *ModuleGroup(const std::string &number);
  static std::string LongNameCase(const std::string &name, bool stock);
  static bool IsIntegVariable(Variable *var);
  Model *_model;
  std::string sFilename;
  VensimLex mVensimLex;
  VensimParseSyntaxError mSyntaxError;
  SymbolNameSpace *pSymbolNameSpace;
  SymbolNameSpace *pMainSymbolNameSpace;
  Variable *pActiveVar;
  double _xratio;
  double _yratio;
  bool mInMacro;
  bool bLongName;
  bool bIgnoreViews = false;
  bool bDynamoSections = false;
  bool bSectionModules = false;
  // The group the next equations join: the last banner's, or a module or
  // sector chosen by ApplySectionBanner (which may be an earlier group).
  ModelGroup *pActiveGroup = nullptr;
  // Banner groups by their folded path ("Top-Mod1"): a group is named by the
  // last level only, so its owner is found by path, not by name.
  std::map<std::string, ModelGroup *> mGroupsByPath;
  std::vector<MacroFunction *> mMacroFunctions;
  // Folded original macro name -> the unique name it was given.
  std::map<std::string, std::string> mMacroRenames;
};

extern VensimParse *VPObject;

// Populate the namespace with the full xmutil Function table (INTEG, IF THEN
// ELSE, SMOOTH, ZIDZ, XIDZ, ...). Each ctor self-registers via Symbol's base
// ctor. Exposed as a free function so the XMILE reader can call it without
// instantiating a VensimParse; both readers share the same Function set.
extern void RegisterXmutilFunctions(SymbolNameSpace *sns);

#endif