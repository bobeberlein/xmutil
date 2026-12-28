// VensimParse.cpp : Read an mdl file into an XModel object
// we use an in-memory string to simplify look ahead/back
// we include the tokenizer here because it is as easy as setting
// up regular expressions for Flex and more easily understood

#include "VensimParse.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include <stdexcept>

#include "../Mdl/MDLGenerator.h"
#include "../Symbol/ExpressionList.h"
#include "../Symbol/LeftHandSide.h"
#include "../Symbol/Variable.h"
#define YYSTYPE VensimParse
#include "../XMUtil.h"
#include "VYacc.tab.hpp"
#include "VensimView.h"

VensimParse *VPObject = NULL;

namespace {

// A Vensim group banner names the group by its whole path: levels separated by
// '.', with a leading '.' on the outermost one (".Physics",
// ".Physics.Forcing", ".Physics.Forcing.Aerosols+CO+BC" -- all three appear in
// C-LEARN v77). The group itself is named by its last level only; this fold
// ('.' -> '-') is the key VensimParse looks parent paths up by. The fold drops
// a leading separator rather than emitting a leading '-'.
std::string FlattenGroupPath(const std::string &path) {
  std::string out;
  for (char c : path) {
    if (c != '.')
      out.push_back(c);
    else if (!out.empty())
      out.push_back('-');
  }
  return out;
}

// The path one level up, or "" when the banner names a top-level group.
std::string ParentGroupPath(const std::string &path) {
  const std::string::size_type sep = path.rfind('.');
  if (sep == std::string::npos)
    return std::string();
  return path.substr(0, sep);
}

}  // namespace

VensimParse::VensimParse(Model *model) {
#if YYDEBUG
  vpyydebug = 0;
#endif
  // Same process-global invariant XmileReader carries, and the same reason for
  // enforcing it at runtime: the bison actions reach the parser only through
  // VPObject, an assert evaporates under NDEBUG, and a second parser that took
  // the global over would leave the first resolving names against nothing.
  if (VPObject)
    throw std::runtime_error("VensimParse: another Vensim parse is already active in this process");
  VPObject = this;
  _model = model;
  pSymbolNameSpace = model->GetNameSpace();
  bLongName = false;
  // mInMacro gates whether a parsed equation joins the most recent group banner
  // (group membership is suppressed inside :MACRO: bodies). It is only ever set
  // true/false at macro start/end, so without this initialization it holds
  // uninitialized garbage and the !mInMacro group-assignment guard in AddFullEq
  // fails for ordinary (non-macro) models, dropping every variable's group.
  mInMacro = false;
  ReadyFunctions();
}
VensimParse::~VensimParse(void) {
  // Only the parser that claimed the global may clear it.
  if (VPObject == this)
    VPObject = NULL;
}

void RegisterXmutilFunctions(SymbolNameSpace *sns) {
  // Common Function table shared by VensimParse and XmileReader. Each ctor
  // self-registers in sns via Symbol's base ctor; the namespace owns the
  // resulting allocations after ConfirmAllAllocations.
  try {
    new FunctionMin(sns);
    new FunctionMax(sns);
    new FunctionInteg(sns);
    new FunctionActiveInitial(sns);
    new FunctionInitial(sns);
    new FunctionReInitial(sns);
    new FunctionSampleIfTrue(sns);
    new FunctionPulse(sns);
    new FunctionPulseTrain(sns);
    new FunctionQuantum(sns);
    new FunctionIfThenElse(sns);
    new FunctionLog(sns);
    new FunctionZidz(sns);
    new FunctionXidz(sns);
    new FunctionLookupInv(sns);
    new FunctionWithLookup(sns);  // but WITH_LOOKUP is treated specially by parser
    new FunctionStep(sns);
    new FunctionTabbedArray(sns);
    // RAMP's end-time argument is optional in XMILE (ramp(slope, start[, end])),
    // so the XMILE reader accepts 2 or 3 args though Vensim writes exactly 3.
    FunctionRamp *ramp = new FunctionRamp(sns);
    ramp->SetArgRange(2, 3);
    new FunctionLn(sns);
    new FunctionSmooth(sns);
    new FunctionSmoothI(sns);
    new FunctionSmooth3(sns);
    new FunctionSmooth3I(sns);
    // TREND's and DELAY FIXED's initial-value argument is optional in XMILE
    // (trend(input, avg[, init]); delay(input, delay[, init])), so the XMILE
    // reader accepts 2 or 3 args though Vensim writes exactly 3.
    FunctionTrend *trend = new FunctionTrend(sns);
    trend->SetArgRange(2, 3);
    new FunctionFrcst(sns);
    new FunctionDelay1(sns);
    new FunctionDelay1I(sns);
    new FunctionDelay3(sns);
    new FunctionDelay3I(sns);
    FunctionDelay *delayFixed = new FunctionDelay(sns);
    delayFixed->SetArgRange(2, 3);
    new FunctionDelayN(sns);
    new FunctionSmoothN(sns);
    new FunctionDelayConveyor(sns);
    new FunctionVectorReorder(sns);
    new FunctionVectorLookup(sns);
    new FunctionElmCount(sns);
    new FunctionRandomBinomial(sns);
    new FunctionRandomNormal(sns);
    new FunctionRandomPoisson(sns);
    new FunctionLookupArea(sns);
    new FunctionLookupExtrapolate(sns);
    new FunctionGetDataAtTime(sns);
    new FunctionGetDataLastTime(sns);
    new FunctionModulo(sns);
    new FunctionNPV(sns);
    new FunctionSum(sns);
    new FunctionProd(sns);
    new FunctionVMax(sns);
    new FunctionVMin(sns);
    new FunctionTimeBase(sns);
    new FunctionVectorSelect(sns);
    new FunctionVectorElmMap(sns);
    new FunctionVectorSortOrder(sns);
    new FunctionGame(sns);
    new FunctionRandom01(sns);
    // RANDOM UNIFORM's trailing seed is optional in XMILE (uniform(min, max[,
    // seed])); the reorder-free translation is sound for either count, so the
    // XMILE reader accepts 2 or 3 args. The reorder-dependent RANDOM NORMAL is
    // deliberately left strict -- a reduced-arity call would mistranslate.
    FunctionRandomUniform *randUniform = new FunctionRandomUniform(sns);
    randUniform->SetArgRange(2, 3);
    new FunctionRandomPink(sns);
    new FunctionAbs(sns);
    new FunctionExp(sns);
    new FunctionSqrt(sns);
    new FunctionNAN(sns);

    new FunctionCosine(sns);
    new FunctionSine(sns);
    new FunctionTangent(sns);
    new FunctionArcCosine(sns);
    new FunctionArcSine(sns);
    new FunctionArcTangent(sns);
    new FunctionInterger(sns);

    new FunctionGetDirectData(sns);
    new FunctionGetDataMean(sns);

    new FunctionAllocateByPriority(sns);

    sns->ConfirmAllAllocations();
  } catch (...) {
    log("Failed to initialize symbol table");
  }
}

void VensimParse::ReadyFunctions() {
  RegisterXmutilFunctions(pSymbolNameSpace);
}
Equation *VensimParse::AddEq(LeftHandSide *lhs, Expression *ex, ExpressionList *exl, int tok) {
  if (exl) {
    if (exl->Length() == 1) {
      ex = exl->GetExp(0);
      delete exl;
    } else { /* only a list of numbers is valid here - throw exception for anything else */
      ExpressionNumberTable *ent = new ExpressionNumberTable(pSymbolNameSpace);
      int n = exl->Length();
      int i;
      for (i = 0; i < n; i++) {
        ex = exl->GetExp(i);
        if (ex->GetType() == EXPTYPE_Operator && ex->GetArg(0) == NULL && *ex->GetOperator() == '-') {
          // alloe unary minus here
          ent->AddValue(0, -ex->GetArg(1)->Eval(NULL));  // note eval does not need context for number
        } else if (ex->GetType() != EXPTYPE_Number) {
          mSyntaxError.str = "Expecting only comma delimited numbers ";
          throw mSyntaxError;
        } else
          ent->AddValue(0, ex->Eval(NULL));  // note eval does not need context for number
        delete ex;
      }
      delete exl;
      ex = ent;
    }
  }
  return new Equation(pSymbolNameSpace, lhs, ex, tok);
}
Equation *VensimParse::AddTable(LeftHandSide *lhs, Expression *ex, ExpressionTable *tbl, bool legacy) {
  if (!tbl) {
    // this is an exogenous data entry - treat as a table on time and give the table value 1 at all times if we have
    // that info
    tbl = new ExpressionTable(this->pSymbolNameSpace);
    tbl->AddPair(0, 1);
    tbl->AddPair(1, 1);
    Variable *var = this->FindVariable("TIME");
    if (!var)
      var = new Variable(this->pSymbolNameSpace, "TIME");
    ex = new ExpressionVariable(this->pSymbolNameSpace, var, NULL);
  }
  if (legacy)
    tbl->TransformLegacy();
  if (!ex)
    return new Equation(pSymbolNameSpace, lhs, tbl, '(');
  // with lookup is just a table embedded in a variable - actually the norm for XMILE
  // Function* wl = static_cast<Function*>(pSymbolNameSpace->Find("WITH LOOKUP"));
  Expression *rhs = new ExpressionLookup(pSymbolNameSpace, ex, tbl);
  return new Equation(pSymbolNameSpace, lhs, rhs, '=');
}

/* a full eq cleans up the temporary memory space and
  also assigns the equation to the Variable  - not that inside
  of macros there is a separate symbol space this is going
  against */
void VensimParse::AddFullEq(Equation *eq, UnitExpression *un) {
  pSymbolNameSpace->ConfirmAllAllocations();  // now independently allocated
  pActiveVar = eq->GetVariable();
  // The equation just read was defined with `==`.
  if (mVensimLex.TakeUnchangeable() && pActiveVar)
    pActiveVar->MarkUnchangeable();
  if (pActiveGroup && pActiveVar->GetAllEquations().empty() && !mInMacro) {
    pActiveGroup->vVariables.push_back(pActiveVar);
    pActiveVar->SetGroup(pActiveGroup);
  }
  pActiveVar->AddEq(eq);
  if (un) {
    if (!pActiveVar->AddUnits(un))
      delete un;
  }
}

void VensimParse::RecordTranslationError(const std::string &what) {
  int line = 0;
  const std::string text = mVensimLex.CurrentLineText(&line);
  _model->AddTranslationError(what + " at line " + std::to_string(line) + ", equation skipped: " + text);
}

int VensimParse::yyerror(const char *str) {
  mSyntaxError.str = str;
  throw mSyntaxError;
}

static std::string compress_whitespace(const std::string &s) {
  std::string rval;
  const char *tv = s.c_str();
  for (; *tv; tv++) {
    if (*tv != ' ' && *tv != '\t' && *tv != '\n' && *tv != '\r')
      break;
  }
  for (; *tv; tv++) {
    if (*tv == '~')
      break;  // some comments have supplementary in them
    if (*tv == ' ' || *tv == '\t' || *tv == '\n' || *tv == '\r') {
      rval.push_back('_');
      for (; tv[1]; tv++) {
        if (tv[1] != ' ' && tv[1] != '\t' && tv[1] != '\n' && tv[1] != '\r')
          break;
      }
    } else if ((*tv >= 'A' && *tv <= 'Z') || (*tv >= 'a' && *tv <= 'z'))
      rval.push_back(*tv);  // otherwise ignore
  }
  while (!rval.empty() && rval.back() == '_')
    rval.pop_back();
  return rval;
}

bool VensimParse::ProcessFile(const std::string &filename, const char *contents, size_t contentsLen) {
  sFilename = filename;
  mMacroRenames.clear();

  if (true) {
    bool noerr = true;
    mVensimLex.Initialize(contents, contentsLen);
    int endtok = mVensimLex.GetEndToken();
    // now we call the bison built parser which will call back to VensimLex
    // for the tokenizing -
    int rval;
    do {
      rval = 0;
      try {
        mVensimLex.GetReady();
        rval = vpyyparse();
        if (rval == '~') {  // comment follows
          if (!FindNextEq(true))
            break;
        } else if (rval == '|') {
        } else if (rval == VPTT_groupstar && bDynamoSections && ApplySectionBanner(mVensimLex.GroupWasDynamoBanner())) {
          // handled as a numbered module/sector, or an unnumbered subheading
        } else if (rval == VPTT_groupstar) {
          // The banner names the group by its whole path; the level above it is
          // the only thing that can own it. Owning each new banner by the
          // PREVIOUS one instead -- which is what this did -- turned every
          // model into a single linear chain regardless of what the file said,
          // so a flat model came back nested, ".Control" was adopted by
          // whatever user group was emitted last, and C-LEARN's real
          // three-level forest arrived as a ~50-deep spine.
          const std::string path = *mVensimLex.CurToken();
          const std::string parent = FlattenGroupPath(ParentGroupPath(path));
          ModelGroup *group_owner = NULL;
          if (!parent.empty()) {
            auto found = mGroupsByPath.find(parent);
            if (found != mGroupsByPath.end())
              group_owner = found->second;
          }
          // A path whose intermediate level was never itself declared as a
          // banner (C-LEARN has ".Input.Policy1" with no ".Input") leaves the
          // group at the root rather than synthesizing the missing level: an
          // invented group holds no variables, and a group with no variables
          // is not emitted by either writer.
          //
          // A nested group is named by its own level only (".Top.Mod1" is
          // "Mod1"); Model::AdjustGroupNames numbers any name that comes out
          // taken. A '.' that names no owner is part of the name itself
          // ("jf28.mdl, April 30, 2005"), which keeps its folded whole.
          const std::string flat = FlattenGroupPath(path);
          std::string leaf = flat;
          if (group_owner)
            leaf = path.substr(path.rfind('.') + 1);
          if (leaf.empty())
            leaf = flat;
          _model->Groups().push_back(new ModelGroup(leaf, group_owner));
          if (!mGroupsByPath.count(flat))
            mGroupsByPath[flat] = _model->Groups().back();
          _model->Groups().back()->sComment = mVensimLex.GroupComment();
          pActiveGroup = _model->Groups().back();
        } else if (rval != endtok) {
          log("Unknown terminal token %d\n", rval);
          if (!FindNextEq(false))
            break;
        }

      } catch (VensimParseSyntaxError &e) {
        log("%s\n", e.str.c_str());
        log("Error at line %d position %d in file %s\n", mVensimLex.LineNumber(), mVensimLex.Position(),
            sFilename.c_str());
        log(".... skipping the associated variable and looking for the next usable content.\n");
        RecordTranslationError(e.str);
        pSymbolNameSpace->DeleteAllUnconfirmedAllocations();
        mVensimLex.TakeUnchangeable();  // the failed equation's `==`, if any
        noerr = false;
        if (!FindNextEq(false))
          break;

      } catch (...) {
        RecordTranslationError("unreadable content");
        pSymbolNameSpace->DeleteAllUnconfirmedAllocations();
        mVensimLex.TakeUnchangeable();  // the failed equation's `==`, if any
        noerr = false;
        if (!FindNextEq(false))
          break;
      }
    } while (rval != endtok);
    char buf[BUFLEN];  // plenty big for sketch info
    if (rval == endtok)
      this->mVensimLex.BufferReadLine(buf, BUFLEN);  // get the marker line
    if (bIgnoreViews && strncmp(buf, "\\\\\\---///", 9) == 0) {
      // Pass over every view unread, up to the settings marker that follows
      // the last one, so the settings (integration method) are still read.
      while (strncmp(buf, "///---\\\\\\", 9) != 0) {
        if (!this->mVensimLex.ReadLine(buf, BUFLEN)) {
          buf[0] = 0;
          break;
        }
      }
    }
    while (true) {  // read in the sketch information
      if (strncmp(buf, "\\\\\\---///", 9) != 0)
        break;
      this->mVensimLex.ReadLine(buf, BUFLEN);  // version line
      if (strncmp(buf, "V300 ", 5) && strncmp(buf, "V364 ", 5)) {
        log("Unrecognized version - can't read sketch info\n");
        noerr = false;
        break;
      }
      VensimView *view = new VensimView;

      _model->AddView(view);
      // next the title
      this->mVensimLex.ReadLine(buf, BUFLEN);
      view->SetTitle(buf +
                     1);  // skip the star - we can try to name modules with this eventually subject to name collisions
      this->mVensimLex.ReadLine(buf, BUFLEN);  // default font info - we can try to grab this later
      int pos = 0;
      char *tv = buf;
      for (; pos < 8; pos++) {
        tv = strchr(tv, '|');
        if (tv)
          tv++;
        else
          break;
      }
      // the following does not really help
      // if (tv)
      //{
      // int ppix = 72;
      // int ppiy = 72;
      // sscanf(tv,"%d,%d",&ppix,&ppiy);
      // _xratio = 72.0 / (double)ppix;
      // _yratio = 72.0 / (double)ppiy;
      //}
      // else
      {
        _xratio = 1.0;
        _yratio = 1.0;
      }
      view->ReadView(this, buf);  // will return with buf populated at next view
    }
    // there may be options at the end
    if (strncmp(buf, "///---\\\\\\", 9) == 0) {
      while (this->mVensimLex.ReadLine(buf, BUFLEN))  // looking for settings maker
      {
        if (strncmp(buf, ":L\177<%^E!@", 9) == 0) {
          while (this->mVensimLex.ReadLine(buf, BUFLEN)) {
            int type;
            char *curpos = GetIntChar(buf, type, ':');
            if (type == 15)  // fourth entry is integration type
            {
              int im;
              for (int i = 0; i < 4; i++)
                curpos = GetInt(curpos, im);
              Integration_Type it = Integration_Type_EULER;
              switch (im) {
              case 0:
              case 2:
              default:
                it = Integration_Type_EULER;
                break;
              case 1:
              case 5:
                it = Integration_Type_RK4;
                break;
              case 3:
              case 4:
                it = Integration_Type_RK2;
                break;
              }
              _model->SetIntegrationType(it);
            } else if (type == 22)  // units equialences
            {
              _model->UnitEquivs().push_back(UnitEquiv::ParseMdlPayload(curpos));
            }
          }
          break;
        }
      }
    }
    _model->SetMacroFunctions(mMacroFunctions);

    if (bLongName) {
      // try to replace variable names with long names from the documentaion
      std::vector<Variable *> vars = _model->GetVariables(NULL);  // all symbols that are variables
      for (Variable *var : vars) {
        // The control variables keep their names: the writers find the
        // simulation's start, stop, dt and save interval by them.
        if (MDLGenerator::IsControlVar(var->GetName()))
          continue;
        std::string alt = compress_whitespace(var->Comment());
        if (alt == "Backlog") {
          bLongName = true;
        }
        const bool stock = IsIntegVariable(var);
        if (!alt.empty() && alt.size() < 80)
          alt = LongNameCase(alt, stock);
        if (!alt.empty() && alt.size() < 80 && pSymbolNameSpace->Rename(var, alt)) {
          var->SetAlternateName(alt);
          if (stock)
            var->MarkStockNameCase();
        }
      }
    }
    if (!noerr) {
      log("warning: writing output file, but we had errors. check the result carefully.\n");
    }
    return true;  // got something - try to put something out
  } else
    return false;
}

char *VensimParse::GetIntChar(char *s, int &val, char c) {
  char *tv;
  for (tv = s; *tv; tv++) {
    if (*tv == c) {
      *tv++ = '\0';
      break;
    }
  }
  val = atoi(s);
  return tv;
}
char *VensimParse::GetInt(char *s, int &val) {
  char *tv;
  for (tv = s; *tv; tv++) {
    if (*tv == ',') {
      *tv++ = '\0';
      break;
    }
  }
  val = atoi(s);
  return tv;
}
char *VensimParse::GetString(char *s, std::string &name) {
  char *tv = s;
  if (*tv == '\"') {
    for (tv++; *tv; tv++) {
      if (*tv == '\"') {
        tv++;
        assert(*tv == ',');
        *tv++ = '\0';
        break;
      } else if (*tv == '\\' && tv[1] == '\"')
        tv++;
    }
  } else {
    for (tv = s; *tv; tv++) {
      if (*tv == ',') {
        *tv++ = '\0';
        break;
      }
    }
  }
  name = s;
  return tv;
}

Variable *VensimParse::FindVariable(const std::string &name) {
  Variable *var = static_cast<Variable *>(pSymbolNameSpace->Find(name));
  if (var && var->isType() == Symtype_Variable)
    return var;
  return NULL;
}

Variable *VensimParse::InsertVariable(const std::string &rawName) {
  // Inside a macro, `name$` names the model's own `name`. The macro's local
  // namespace keeps it as `name` (XMILE, where the macro is written next, has
  // no such reference and knows Time, TIME STEP, ... as builtins under their
  // plain names); the mark lets the .mdl writer restore the `$`.
  std::string name = rawName;
  bool globalReference = false;
  if (mInMacro && !name.empty() && name.back() == '$') {
    name.pop_back();
    while (!name.empty() && (name.back() == ' ' || name.back() == '_'))
      name.pop_back();
    globalReference = !name.empty();
    if (!globalReference)
      name = rawName;
  }
  if (!mMacroRenames.empty()) {
    std::string *canon = SymbolNameSpace::ToLowerSpace(name);
    auto it = mMacroRenames.find(*canon);
    delete canon;
    // Only where the renamed macro (or, in its body, its output) is visible:
    // another macro's namespace still has the builtin under the old name.
    if (it != mMacroRenames.end() && pSymbolNameSpace->Find(it->second))
      name = it->second;
  }
  Variable *var = static_cast<Variable *>(pSymbolNameSpace->Find(name));
  if (var && var->isType() != Symtype_Variable && var->isType() != Symtype_Function) {
    mSyntaxError.str = "Type meaning mismatch for " + name;
    throw mSyntaxError;
  }
  if (!var) {
    var = new Variable(pSymbolNameSpace, name);
    // this will insert it into the name space for hash lookup as well
  }
  if (globalReference && var->isType() == Symtype_Variable)
    var->MarkMacroGlobalReference();
  return var;
}
Units *VensimParse::InsertUnits(const std::string &name) {
  std::string uname = ">" + name;  // an illegal variable name since we allow the same names to be used for vars and
                                   // units - could use a separate namespace
  Units *u = static_cast<Units *>(pSymbolNameSpace->Find(uname));
  if (u && u->isType() != Symtype_Units) {
    mSyntaxError.str = "Type meaning mismatch for " + name;
    throw mSyntaxError;
  }
  if (!u) {
    u = new Units(pSymbolNameSpace, uname);
  }
  return u;
}

UnitExpression *VensimParse::InsertUnitExpression(Units *u) {
  UnitExpression *uni = new UnitExpression(pSymbolNameSpace, u);
  return uni;
}

// find the beginning of the next equation - for error recovery
bool VensimParse::FindNextEq(bool want_comment) {
  if (want_comment && this->pActiveVar) {
    std::string comment = mVensimLex.GetComment("|");
    if (!comment.empty())  // multile appearances okay - take last non empty
      this->pActiveVar->SetComment(comment);
  }
  // just zip through to the first | then whatever follows is it
  bool rval = mVensimLex.FindToken("|");
  if (rval) {  // if eof file then give up
    if (mVensimLex.EndOfFile())
      return false;
  }
  return rval;
}

LeftHandSide *VensimParse::AddExceptInterp(ExpressionVariable *var, SymbolListList *except, int interpmode) {
  return new LeftHandSide(pSymbolNameSpace, var, NULL, except, interpmode);
}
SymbolList *VensimParse::SymList(SymbolList *in, Variable *add, bool bang, Variable *end) {
  SymbolList *sl;
  if (in)
    sl = in->Append(add, bang);
  else
    sl = new SymbolList(pSymbolNameSpace, add, bang);
  if (end) { /* actually shortcut for (axx-ayy) */
    int i, j;
    Variable *v;
    std::string start = add->GetName();
    std::string finish = end->GetName();
    for (i = start.length(); --i > 0;) {
      if (start[i - 1] < '0' || start[i - 1] > '9')
        break;
    }
    for (j = finish.length(); --j > 0;) {
      if (finish[j - 1] < '0' || finish[j - 1] > '9')
        break;
    }
    int low = atoi(start.c_str() + i);
    int high = atoi(finish.c_str() + j);
    if (i != j || start.compare(0, j, finish, 0, j) || low >= high) {
      mSyntaxError.str = "Bad subscript range specification";
      throw mSyntaxError;
    }
    start.erase(i, std::string::npos);
    for (i = low + 1; i < high; i++) {
      finish = start + std::to_string(i);
      v = static_cast<Variable *>(pSymbolNameSpace->Find(finish));
      if (!v)
        v = new Variable(pSymbolNameSpace, finish);
      sl->Append(v, bang);
    }
    sl->Append(end, bang);
  }
  return sl;
}

SymbolList *VensimParse::MapSymList(SymbolList *in, Variable *range, SymbolList *list) {
  list->SetMapRange(range);
  if (in) {
    in->Append(list);
    return in;
  }
  return list;
}
UnitExpression *VensimParse::UnitsDiv(UnitExpression *num, UnitExpression *denom) {
  return num->Divide(denom);
}
UnitExpression *VensimParse::UnitsMult(UnitExpression *f, UnitExpression *s) {
  return f->Multiply(s);
}
UnitExpression *VensimParse::UnitsRange(UnitExpression *e, double minval, double maxval, double increment) {
  if (e == NULL) {
    e = VPObject->InsertUnitExpression(VPObject->InsertUnits("1"));
  }
  e->SetRange(minval, maxval, increment);
  return e;
}

SymbolListList *VensimParse::ChainSublist(SymbolListList *sll, SymbolList *nsl) {
  if (!sll)
    sll = new SymbolListList(pSymbolNameSpace, nsl);
  else
    sll->Append(nsl);
  return sll;
}
ExpressionList *VensimParse::ChainExpressionList(ExpressionList *el, Expression *e) {
  if (!el)
    el = new ExpressionList(pSymbolNameSpace);
  return el->Append(e);
}
Expression *VensimParse::NumExpression(double num) {
  return new ExpressionNumber(pSymbolNameSpace, num);
}
Expression *VensimParse::LiteralExpression(const char *lit) {
  return new ExpressionLiteral(pSymbolNameSpace, lit);
}
ExpressionVariable *VensimParse::VarExpression(Variable *var, SymbolList *subs) {
  return new ExpressionVariable(pSymbolNameSpace, var, subs);
}
ExpressionSymbolList *VensimParse::SymlistExpression(SymbolList *subs, SymbolList *map) {
  return new ExpressionSymbolList(pSymbolNameSpace, subs, map);
}
Expression *VensimParse::OperatorExpression(int oper, Expression *exp1, Expression *exp2) {
  switch (oper) {
  case '*':
    return new ExpressionMultiply(pSymbolNameSpace, exp1, exp2);
  case '/':
    return new ExpressionDivide(pSymbolNameSpace, exp1, exp2);
  case '+':
    if (!exp1 && exp2 && exp2->GetType() == EXPTYPE_Number)
      return exp2; /* unary plus just ignore */
    return new ExpressionAdd(pSymbolNameSpace, exp1, exp2);
  case '-':
    if (!exp1) {
      if (exp2 && exp2->GetType() == EXPTYPE_Number) {
        exp2->FlipSign();
        return exp2;
      }
      return new ExpressionUnaryMinus(pSymbolNameSpace, exp2, NULL);
    }
    return new ExpressionSubtract(pSymbolNameSpace, exp1, exp2);
  case '^':
    return new ExpressionPower(pSymbolNameSpace, exp1, exp2);
  case '(':
    assert(!exp2);
    return new ExpressionParen(pSymbolNameSpace, exp1, NULL);
  case '<':
  case '>':
  case VPTT_le:
  case VPTT_ge:
  case VPTT_ne:
  case VPTT_and:
  case VPTT_or:
  case '=':
    return new ExpressionLogical(pSymbolNameSpace, exp1, exp2, oper);
  case VPTT_not:
    assert(exp2 == NULL);
    return new ExpressionLogical(pSymbolNameSpace, NULL, exp1, oper);
  default:
    mSyntaxError.str = "Unknown operator internal error ";
    throw mSyntaxError;
  }
}
Expression *VensimParse::FunctionExpression(Function *func, ExpressionList *eargs) {
  if (func->NumberArgs() >= 0 &&
      ((!eargs && func->NumberArgs() > 0) || (eargs && func->NumberArgs() != eargs->Length()))) {
    mSyntaxError.str = "Argument count mismatch for ";
    mSyntaxError.str.append(func->GetName());
    throw mSyntaxError;
  }
  if (func->IsMemoryless() && !func->IsTimeDependent())
    return new ExpressionFunction(pSymbolNameSpace, func, eargs);
  return new ExpressionFunctionMemory(pSymbolNameSpace, func, eargs);
}
Expression *VensimParse::LookupExpression(ExpressionVariable *var, ExpressionList *args) {
  if (args->Length() == 1)
    return new ExpressionLookup(pSymbolNameSpace, var, args->GetExp(0));
  // TABXL(table, x) is the extrapolating-lookup call the MDL writer emits to
  // preserve a graphical function's extrapolate kind (MDL has no
  // definition-level flag). Rewrite it to a lookup on `table` with input `x` and
  // flag it so the post-parse CheckTableUses pass marks table's GF extrapolating;
  // otherwise it would degrade to an UnknownFunction and lose the lookup
  // semantics. The first argument must be a bare variable reference (the table).
  if (args->Length() == 2 && args->GetExp(0)->GetType() == EXPTYPE_Variable) {
    std::string *canon = SymbolNameSpace::ToLowerSpace(var->GetVariable()->GetName());
    bool isTabxl = *canon == "tabxl";
    delete canon;
    if (isTabxl) {
      ExpressionVariable *tableVar = static_cast<ExpressionVariable *>(args->GetExp(0));
      ExpressionLookup *lk = new ExpressionLookup(pSymbolNameSpace, tableVar, args->GetExp(1));
      lk->SetExtrapolate();
      return lk;
    }
  }
  // FIRST IF TRUE is the older spelling of IF THEN ELSE (Forrester's EconDyn
  // models use it throughout), so read it as that function.
  if (args->Length() == 3) {
    std::string *canon = SymbolNameSpace::ToLowerSpace(var->GetVariable()->GetName());
    bool isFirstIfTrue = *canon == "first if true";
    delete canon;
    // Every namespace, a macro's included, has the builtins (ReadyFunctions).
    Symbol *ite = isFirstIfTrue ? pSymbolNameSpace->Find("IF THEN ELSE") : nullptr;
    if (ite && ite->isType() == Symtype_Function)
      return FunctionExpression(static_cast<Function *>(ite), args);
  }
  // really an error so we use uknown function
  const std::string &name = var->GetVariable()->GetName();
  Function *f = new UnknownFunction(new SymbolNameSpace(), name, args->Length());
  return new ExpressionFunction(pSymbolNameSpace, f, args);
}

ExpressionTable *VensimParse::TablePairs(ExpressionTable *table, double x, double y) {
  if (!table)
    table = new ExpressionTable(pSymbolNameSpace);
  table->AddPair(x, y);
  return table;
}

ExpressionTable *VensimParse::XYTableVec(ExpressionTable *table, double val) {
  if (!table)
    table = new ExpressionTable(pSymbolNameSpace);
  table->AddPair(val, 0);  // fix these after reducing
  return table;
}

ExpressionTable *VensimParse::TableRange(ExpressionTable *table, double x1, double y1, double x2, double y2) {
  table->AddRange(x1, y1, x2, y2);
  return table;
}

void VensimParse::MacroStart() {
  mInMacro = true;
  pMainSymbolNameSpace = pSymbolNameSpace;
  pSymbolNameSpace = new SymbolNameSpace();  // local name space for macro variables and macro name - macro name will go
                                             // into the main name space on close
  ReadyFunctions();                          // against this new name space - somewhat duplicative
}

std::string VensimParse::MacroHeaderName(const std::string &name) {
  SymbolNameSpace *mainNs = mInMacro ? pMainSymbolNameSpace : pSymbolNameSpace;
  Symbol *existing = mainNs->Find(name);
  if (!existing || existing->isType() != Symtype_Function)
    return name;
  std::string unique;
  for (int i = 1;; i++) {
    unique = name + "_" + std::to_string(i);
    if (!mainNs->Find(unique) && !pSymbolNameSpace->Find(unique))
      break;
  }
  std::string *canon = SymbolNameSpace::ToLowerSpace(name);
  mMacroRenames[*canon] = unique;
  delete canon;
  log("Macro %s has the name of a builtin function; it is written as %s and every use of %s refers to it\n",
      name.c_str(), unique.c_str(), name.c_str());
  return unique;
}

void VensimParse::MacroExpression(Variable *name, ExpressionList *margs) {
  // the macro functiongoes against the main name space - everything else is local
  mMacroFunctions.push_back(new MacroFunction(pMainSymbolNameSpace, pSymbolNameSpace, name->GetName(), margs));
}
void VensimParse::MacroEnd() {
  pSymbolNameSpace = pMainSymbolNameSpace;
  mInMacro = false;
}

// A long name follows the SD capitalization convention: a stock has the first
// letter of each word capitalized and the rest lower case ("Household Average
// Discount Rate for Factor"), except that short connecting words (for, of,
// the, ...) stay lower case unless they open the name; any other variable is
// all lower case. Words are separated by spaces or underscores
// (compress_whitespace has already turned the documentation's spaces into
// underscores). Only ASCII letters change, so UTF-8 bytes pass through
// untouched.
std::string VensimParse::LongNameCase(const std::string &name, bool stock) {
  static const std::set<std::string> kSmallWords = {"a",   "an",   "and", "as",   "at",  "but", "by",
                                                    "for", "from", "in",  "into", "nor", "of",  "on",
                                                    "or",  "per",  "the", "to",   "vs",  "with"};
  std::string out = name;
  for (char &c : out) {
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  }
  if (!stock)
    return out;
  size_t start = 0;
  while (start < out.size()) {
    size_t end = out.find_first_of(" _", start);
    if (end == std::string::npos)
      end = out.size();
    char &first = out[start];
    if (end > start && first >= 'a' && first <= 'z' &&
        (start == 0 || kSmallWords.count(out.substr(start, end - start)) == 0))
      first = static_cast<char>(first - 'a' + 'A');
    start = end + 1;
  }
  return out;
}

// A Vensim stock's equation is one top-level INTEG(...). Variable types are
// not marked until the post-parse pipeline, so the long-name pass asks this.
bool VensimParse::IsIntegVariable(Variable *var) {
  VariableContent *content = var->Content();
  if (!content)
    return false;
  for (Equation *eq : content->GetAllEquations()) {
    Expression *exp = eq->GetExpression();
    Function *function = exp ? exp->GetFunction() : nullptr;  // INTEG is a memory function
    if (function && function->GetName() == "INTEG")
      return true;
  }
  return false;
}

bool VensimParse::LetterPolarity() const {
  return _model->LetterPolarity();
}
void VensimParse::SetLetterPolarity(bool set) {
  _model->SetLetterPolarity(set);
}

namespace {

std::string CollapseSpace(const std::string &s) {
  std::string out;
  for (char c : s) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      if (!out.empty() && out.back() != ' ')
        out.push_back(' ');
    } else {
      out.push_back(c);
    }
  }
  while (!out.empty() && out.back() == ' ')
    out.pop_back();
  return out;
}

// "N.M rest" or "N. rest" at the start of text: module N, section M (empty
// for a module heading), and what follows. False when text is not numbered.
bool ParseSectionNumber(const std::string &text, std::string &module, std::string &section, std::string &rest) {
  size_t i = 0;
  while (i < text.size() && isdigit(static_cast<unsigned char>(text[i])))
    i++;
  if (i == 0 || i >= text.size() || text[i] != '.')
    return false;
  module = text.substr(0, i);
  size_t j = ++i;
  while (j < text.size() && isdigit(static_cast<unsigned char>(text[j])))
    j++;
  section = text.substr(i, j - i);
  // "1.17ADEQUACY" is not a section number; "1.17 ADEQUACY" and "9." are.
  if (j < text.size() && text[j] != ' ')
    return false;
  rest = CollapseSpace(text.substr(j));
  if (!rest.empty() && rest[0] == ' ')
    rest.erase(0, 1);
  return true;
}

// A banner may list several sections of module N in a row, only the last of
// which has equations under it ("0.3 INDEXED PLOTTING MACRO 0.4 LOGARITHM ...
// 0.13 FACTORS AND SECTORS"). Move section/rest on to the last " N.M " in
// rest, if any.
void TakeLastSection(const std::string &module, std::string &section, std::string &rest) {
  const std::string mark = module + ".";
  for (size_t p = rest.rfind(mark); p != std::string::npos && p > 0; p = rest.rfind(mark, p - 1)) {
    std::string m, s, r;
    if (rest[p - 1] == ' ' && ParseSectionNumber(rest.substr(p), m, s, r) && m == module && !s.empty()) {
      section = s;
      rest = r;
      return;
    }
  }
}

}  // namespace

// Forrester's EconDyn models number their sections the way the DYNAMO
// listings did: "N.M TITLE" is section M of module N, and "N. HEADING" opens
// module N -- often with its first section in the same banner ("2. HOUSEHOLD
// SECTOR 2.1 UTILITY"). Module N becomes a root group named "Module N" (the
// heading kept as its documentation) and each section a sector group named by
// its title, owned by the module (ModelGroup::bSector), documented with its
// number. Unnumbered Dynamo banners are subheadings within a section and leave
// the active group alone. Returns false to hand the banner to the ordinary
// Vensim group path (an unnumbered Vensim banner).
bool VensimParse::ApplySectionBanner(bool dynamoBanner) {
  const std::string text = CollapseSpace(dynamoBanner ? mVensimLex.DynamoBannerText() : mVensimLex.GroupComment());
  std::string module, section, rest;
  if (!ParseSectionNumber(text, module, section, rest))
    return dynamoBanner;
  ModelGroup *owner = ModuleGroup(module);
  if (section.empty()) {
    // A module heading, possibly followed by its first section: find
    // " N.<digits> " (same N) inside the heading.
    std::string heading = rest;
    std::string tail;
    const std::string mark = module + ".";
    for (size_t p = 0; (p = rest.find(mark, p)) != std::string::npos; p++) {
      if ((p == 0 || rest[p - 1] == ' ') && p + mark.size() < rest.size() &&
          isdigit(static_cast<unsigned char>(rest[p + mark.size()]))) {
        heading = CollapseSpace(rest.substr(0, p));
        tail = rest.substr(p);
        break;
      }
    }
    if (owner->sComment.empty())
      owner->sComment = heading;
    std::string tailModule;
    if (tail.empty() || !ParseSectionNumber(tail, tailModule, section, rest) || section.empty()) {
      pActiveGroup = owner;
      return true;
    }
  }
  TakeLastSection(module, section, rest);
  // A group name becomes a module name, and a connect splits "Module.x" at
  // the first '.', so none may remain in the title ("U.S. TRADE").
  std::string title = rest.empty() ? "Section " + module + "-" + section : rest;
  std::replace(title.begin(), title.end(), '.', '-');
  ModelGroup *sector = new ModelGroup(title, owner);
  sector->bSector = !bSectionModules;
  sector->sComment = module + "." + section;
  _model->Groups().push_back(sector);
  pActiveGroup = sector;
  return true;
}

// The root group standing for module N, created on first use.
ModelGroup *VensimParse::ModuleGroup(const std::string &number) {
  const std::string name = "Module " + number;
  for (ModelGroup *g : _model->Groups()) {
    if (!g->pOwner && !g->bSector && g->sName == name)
      return g;
  }
  ModelGroup *g = new ModelGroup(name, nullptr);
  g->bContainer = true;
  _model->Groups().push_back(g);
  return g;
}
