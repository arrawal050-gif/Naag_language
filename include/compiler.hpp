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

  std::vector<Token> tokens_;
  size_t pos_ = 0;
  std::string sourceDir_;
  BytecodeChunk chunk_;
  std::vector<Instruction> *currentCode_ = nullptr;
  std::vector<LoopContext> loopStack_;
  std::unordered_map<std::string, uint32_t> functionMap_;
  std::unordered_map<std::string, int> nativeMap_;
  std::vector<std::string> activeImportStack_;
  std::unordered_map<std::string, bool> loadedSourceModules_;
  bool inFunction_ = false;
  int forEachCounter_ = 0;
  int moduleInitCounter_ = 0;
  size_t tryDepth_ = 0;
  size_t funcTryBase_ = 0;

  void compileSourceModule(const std::string &modulePath, int line);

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
