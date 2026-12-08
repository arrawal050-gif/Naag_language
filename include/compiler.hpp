#pragma once

#include "bytecode.hpp"
#include "token.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace naag {

class Compiler {
public:
  explicit Compiler(std::vector<Token> tokens, std::string sourceDir = "");
  BytecodeChunk compile();

private:
  struct LoopContext {
    size_t loopStart;
    std::vector<size_t> breakJumps;
    size_t tryDepth = 0;
  };

  enum class TypeKind { ANY, NUMBER, TEXT, BOOL, KHALI, LIST, DICT };

  struct NaagType {
    TypeKind kind = TypeKind::ANY;
    TypeKind elemKind = TypeKind::ANY;
    bool nullable = false;
    bool mixedList = false;

    std::string toString() const {
      std::string s = "any";
      switch (kind) {
      case TypeKind::NUMBER: s = "number"; break;
      case TypeKind::TEXT: s = "text"; break;
      case TypeKind::BOOL: s = "bool"; break;
      case TypeKind::KHALI: s = "khali"; break;
      case TypeKind::DICT: s = "dict"; break;
      case TypeKind::LIST:
        s = "list";
        if (elemKind != TypeKind::ANY) {
          NaagType sub{elemKind, TypeKind::ANY, false};
          s += "<" + sub.toString() + ">";
        }
        break;
      case TypeKind::ANY: s = "any"; break;
      }
      if (nullable && kind != TypeKind::ANY && kind != TypeKind::KHALI) {
        s += "?";
      }
      return s;
    }
  };

  struct FunctionSig {
    std::vector<NaagType> paramTypes;
    NaagType returnType;
  };

  std::vector<Token> tokens_;
  size_t pos_ = 0;
  std::string sourceDir_;
  BytecodeChunk chunk_;
  std::vector<Instruction> *currentCode_ = nullptr;
  std::vector<LoopContext> loopStack_;
  std::unordered_map<std::string, uint32_t> functionMap_;
  std::unordered_map<std::string, FunctionSig> functionSigs_;
  std::unordered_map<std::string, NaagType> declaredVarTypes_;
  std::unordered_map<std::string, NaagType> inferredVarTypes_;
  std::unordered_map<std::string, int> nativeMap_;
  std::vector<std::string> activeImportStack_;
  std::unordered_map<std::string, bool> loadedSourceModules_;
  bool inFunction_ = false;
  NaagType currentReturnType_;
  NaagType lastExprType_;
  int forEachCounter_ = 0;
  int moduleInitCounter_ = 0;
  size_t tryDepth_ = 0;
  size_t funcTryBase_ = 0;

  NaagType parseTypeAnnotation();
  bool isTypeCompatible(const NaagType &expected, const NaagType &actual) const;
  void compileSourceModule(const std::string &modulePath, int line);
  void optimizeCodeBlock(std::vector<Instruction> &code);

  bool isAtEnd() const;
  const Token &peek() const;
  const Token &peekNext() const;
  const Token &previous() const;
  const Token &advance();
  bool check(TokenType type) const;
  bool match(TokenType type);
  const Token &consume(TokenType type, const std::string &errorMessage);

  void emit(OpCode op, uint32_t operand = 0, int line = 0);
  size_t emitJump(OpCode op, int line);
  void patchJump(size_t instrIndex);

  void parseProgram();
  void parseBlock();
  void parseStatementsUntil(TokenType stop1,
                            TokenType stop2 = TokenType::END_OF_FILE,
                            TokenType stop3 = TokenType::END_OF_FILE);
  bool parseFlexibleBlock(bool allowToh = true);
  void parseStatement();
  void parseImport();
  void parseFunctionDecl();
  void parseIfStatement();
  void parseWhileStatement();
  void parseForEachStatement();
  void parseRepeatStatement();
  void parseTryStatement();
  void parseExpression();
  void parseOr();
  void parseAnd();
  void parseNot();
  void parseEquality();
  void parseComparison();
  void parseTerm();
  void parseFactor();
  void parsePower();
  void parseUnary();
  void parsePostfix();
  void parsePrimary();
};

} // namespace naag
