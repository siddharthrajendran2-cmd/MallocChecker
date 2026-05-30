#include "clang/Frontend/FrontendPluginRegistry.h"
#include "clang/AST/ASTConsumer.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Lex/Lexer.h"

using namespace clang;

static bool isAllocator(const std::string &Name) {
  if (Name == "malloc"  || Name == "calloc" ||
      Name == "realloc" || Name == "strdup" ||
      Name == "strndup" || Name == "mmap")
    return true;
  if (Name.size() > 6 &&
      Name.substr(Name.size() - 6) == "_alloc")
    return true;
  return false;
}

// ── Get callee name with fallback for builtins/macros ──
static std::string getCalleeName(const CallExpr *CE) {
  if (!CE) return "";
  // Try direct FunctionDecl first
  if (const FunctionDecl *FD =
          dyn_cast_or_null<FunctionDecl>(CE->getCalleeDecl()))
    return FD->getNameAsString();
  // Fallback: unwrap implicit casts and get DeclRefExpr name
  const Expr *Callee = CE->getCallee()->IgnoreParenImpCasts();
  if (const DeclRefExpr *DR = dyn_cast<DeclRefExpr>(Callee))
    return DR->getNameInfo().getAsString();
  return "";
}

class MallocVisitor : public RecursiveASTVisitor<MallocVisitor> {
public:
  explicit MallocVisitor(CompilerInstance &CI, bool Strict)
      : CI(CI), StrictMode(Strict) {}

  bool VisitFunctionDecl(FunctionDecl *FD) {
    if (!FD->hasBody()) return true;
    CompoundStmt *Body = dyn_cast<CompoundStmt>(FD->getBody());
    if (!Body) return true;

    std::vector<Stmt *> Stmts(Body->body_begin(), Body->body_end());

    for (size_t i = 0; i < Stmts.size(); i++) {
      DeclStmt *DS = dyn_cast<DeclStmt>(Stmts[i]);
      if (!DS) continue;

      for (auto *D : DS->decls()) {
        VarDecl *VD = dyn_cast<VarDecl>(D);
        if (!VD || !VD->hasInit()) continue;

        Expr *Init = VD->getInit()->IgnoreParenImpCasts();
        CallExpr *CE = dyn_cast<CallExpr>(Init);
        if (!CE) continue;

        // ── Use robust callee name extraction ──
        std::string FuncName = getCalleeName(CE);
        if (!isAllocator(FuncName)) continue;

        bool hasNullGuard = false;
        std::string VarName = VD->getNameAsString();

        for (size_t j = i + 1; j < Stmts.size(); j++) {

          if (IfStmt *IS = dyn_cast<IfStmt>(Stmts[j])) {
            std::string CondStr;
            llvm::raw_string_ostream OS(CondStr);
            IS->getCond()->printPretty(
                OS, nullptr,
                PrintingPolicy(CI.getASTContext().getLangOpts()));
            if (CondStr.find(VarName) != std::string::npos)
              hasNullGuard = true;
          }

          {
            std::string StmtStr;
            llvm::raw_string_ostream OS(StmtStr);
            Stmts[j]->printPretty(
                OS, nullptr,
                PrintingPolicy(CI.getASTContext().getLangOpts()));
            if (StmtStr.find("assert") != std::string::npos &&
                StmtStr.find(VarName) != std::string::npos)
              hasNullGuard = true;
          }

          if (containsDereference(Stmts[j], VarName)) {
            if (!hasNullGuard)
              emitWarning(CE->getBeginLoc(), FuncName, VarName, VD);
            break;
          }
        }
      }
    }
    return true;
  }

private:
  CompilerInstance &CI;
  bool StrictMode;

  bool containsDereference(Stmt *S, const std::string &VarName) {
    if (!S) return false;
    if (UnaryOperator *UO = dyn_cast<UnaryOperator>(S))
      if (UO->getOpcode() == UO_Deref)
        if (refersToVar(UO->getSubExpr(), VarName)) return true;
    if (ArraySubscriptExpr *AS = dyn_cast<ArraySubscriptExpr>(S))
      if (refersToVar(AS->getBase(), VarName)) return true;
    if (MemberExpr *ME = dyn_cast<MemberExpr>(S))
      if (ME->isArrow())
        if (refersToVar(ME->getBase(), VarName)) return true;
    for (Stmt *Child : S->children())
      if (containsDereference(Child, VarName)) return true;
    return false;
  }

  bool refersToVar(Expr *E, const std::string &VarName) {
    if (!E) return false;
    E = E->IgnoreParenImpCasts();
    if (DeclRefExpr *DR = dyn_cast<DeclRefExpr>(E))
      return DR->getNameInfo().getAsString() == VarName;
    return false;
  }

  void emitWarning(SourceLocation Loc,
                   const std::string &FuncName,
                   const std::string &VarName,
                   VarDecl *VD) {
    DiagnosticsEngine &DE = CI.getDiagnostics();

    auto Level = StrictMode
                   ? DiagnosticsEngine::Error
                   : DiagnosticsEngine::Warning;

    unsigned DiagID = DE.getCustomDiagID(
        Level,
        "return value of '%0' is used without a NULL check; "
        "allocation may fail");

    std::string FixItStr =
        "\nif (!" + VarName +
        ") {\n    /* handle allocation failure */\n    return;\n}";

    SourceManager &SM = CI.getSourceManager();
    LangOptions &LO = CI.getLangOpts();

    SourceLocation SemiLoc = Lexer::findLocationAfterToken(
        VD->getEndLoc(), tok::semi, SM, LO, false);

    if (SemiLoc.isValid())
      DE.Report(Loc, DiagID)
          << FuncName
          << FixItHint::CreateInsertion(SemiLoc, FixItStr);
    else
      DE.Report(Loc, DiagID) << FuncName;
  }
};

class MallocCheckerConsumer : public ASTConsumer {
public:
  explicit MallocCheckerConsumer(CompilerInstance &CI, bool Strict)
      : Visitor(CI, Strict) {}

  void HandleTranslationUnit(ASTContext &Ctx) override {
    Visitor.TraverseDecl(Ctx.getTranslationUnitDecl());
  }

private:
  MallocVisitor Visitor;
};

class MallocCheckerAction : public PluginASTAction {
public:
  std::unique_ptr<ASTConsumer>
  CreateASTConsumer(CompilerInstance &CI, StringRef) override {
    return std::make_unique<MallocCheckerConsumer>(CI, StrictMode);
  }

  bool ParseArgs(const CompilerInstance &,
                 const std::vector<std::string> &Args) override {
    for (const auto &Arg : Args) {
      if (Arg == "strict") {
        StrictMode = true;
      } else {
        llvm::errs() << "malloc-checker: unknown argument: "
                     << Arg << "\n";
        return false;
      }
    }
    return true;
  }

  PluginASTAction::ActionType getActionType() override {
    return AddAfterMainAction;
  }

private:
  bool StrictMode = false;
};

static FrontendPluginRegistry::Add<MallocCheckerAction>
    X("malloc-checker",
      "Warn on unchecked malloc/strdup/mmap return values");
