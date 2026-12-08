#include "compiler.hpp"
#include "pkg.hpp"
#include "stdlib.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace naag {

Compiler::Compiler(std::vector<Token> tokens, std::string sourceDir)
    : tokens_(std::move(tokens)), sourceDir_(std::move(sourceDir)) {}

bool Compiler::isAtEnd() const { return peek().type == TokenType::END_OF_FILE; }

const Token &Compiler::peek() const { return tokens_[pos_]; }

const Token &Compiler::peekNext() const {
  if (pos_ + 1 >= tokens_.size()) {
    return tokens_.back();
  }
  return tokens_[pos_ + 1];
}

const Token &Compiler::previous() const { return tokens_[pos_ - 1]; }

const Token &Compiler::advance() {
  if (!isAtEnd()) {
    ++pos_;
  }
  return previous();
}

bool Compiler::check(TokenType type) const {
  if (isAtEnd())
    return false;
  return peek().type == type;
}

bool Compiler::match(TokenType type) {
  if (check(type)) {
    advance();
    return true;
  }
  return false;
}

const Token &Compiler::consume(TokenType type,
                               const std::string &errorMessage) {
  if (check(type)) {
    return advance();
  }
  throw std::runtime_error("Line " + std::to_string(peek().line) + ", Col " +
                           std::to_string(peek().column) + ": " + errorMessage);
}

void Compiler::emit(OpCode op, uint32_t operand, int line) {
  currentCode_->push_back(Instruction{op, operand, line});
}

size_t Compiler::emitJump(OpCode op, int line) {
  emit(op, 0, line);
  return currentCode_->size() - 1;
}

void Compiler::patchJump(size_t instrIndex) {
  (*currentCode_)[instrIndex].operand =
      static_cast<uint32_t>(currentCode_->size());
}

void Compiler::optimizeCodeBlock(std::vector<Instruction> &code) {
  if (code.empty()) return;
  bool changed = true;
  while (changed) {
    changed = false;
    std::vector<bool> isJumpTarget(code.size() + 1, false);
    for (const auto &ins : code) {
      if (ins.op == OpCode::OP_JUMP || ins.op == OpCode::OP_JUMP_IF_FALSE || ins.op == OpCode::OP_TRY_BEGIN) {
        if (ins.operand < isJumpTarget.size()) isJumpTarget[ins.operand] = true;
      }
    }

    std::vector<Instruction> out;
    out.reserve(code.size());
    std::vector<uint32_t> indexMap(code.size() + 1, 0);

    size_t i = 0;
    while (i < code.size()) {
      indexMap[i] = static_cast<uint32_t>(out.size());
      // Fold PUSH_CONST A, PUSH_CONST B, BIN_OP (if no internal jump targets)
      if (i + 2 < code.size() &&
          !isJumpTarget[i + 1] && !isJumpTarget[i + 2] &&
          code[i].op == OpCode::OP_PUSH_CONST &&
          code[i + 1].op == OpCode::OP_PUSH_CONST &&
          (code[i + 2].op == OpCode::OP_ADD || code[i + 2].op == OpCode::OP_SUB ||
           code[i + 2].op == OpCode::OP_MUL || code[i + 2].op == OpCode::OP_DIV ||
           code[i + 2].op == OpCode::OP_MOD)) {
        const Value &va = chunk_.constants[code[i].operand];
        const Value &vb = chunk_.constants[code[i + 1].operand];
        if (std::holds_alternative<double>(va) && std::holds_alternative<double>(vb)) {
          double a = std::get<double>(va);
          double b = std::get<double>(vb);
          double res = 0.0;
          bool valid = true;
          if (code[i + 2].op == OpCode::OP_ADD) res = a + b;
          else if (code[i + 2].op == OpCode::OP_SUB) res = a - b;
          else if (code[i + 2].op == OpCode::OP_MUL) res = a * b;
          else if (code[i + 2].op == OpCode::OP_DIV) { if (b == 0.0) valid = false; else res = a / b; }
          else if (code[i + 2].op == OpCode::OP_MOD) { if (b == 0.0) valid = false; else res = std::fmod(a, b); }
          if (valid && std::isfinite(res)) {
            uint32_t cIdx = chunk_.addConstant(res);
            out.push_back(Instruction{OpCode::OP_PUSH_CONST, cIdx, code[i].line});
            indexMap[i + 1] = indexMap[i];
            indexMap[i + 2] = indexMap[i];
            i += 3;
            changed = true;
            continue;
          }
        }
      }
      // Fold PUSH_CONST A, OP_NEG
      if (i + 1 < code.size() && !isJumpTarget[i + 1] &&
          code[i].op == OpCode::OP_PUSH_CONST && code[i + 1].op == OpCode::OP_NEG) {
        const Value &va = chunk_.constants[code[i].operand];
        if (std::holds_alternative<double>(va)) {
          double res = -std::get<double>(va);
          if (std::isfinite(res)) {
            uint32_t cIdx = chunk_.addConstant(res);
            out.push_back(Instruction{OpCode::OP_PUSH_CONST, cIdx, code[i].line});
            indexMap[i + 1] = indexMap[i];
            i += 2;
            changed = true;
            continue;
          }
        }
      }
      out.push_back(code[i]);
      ++i;
    }
    indexMap[code.size()] = static_cast<uint32_t>(out.size());
    for (auto &ins : out) {
      if (ins.op == OpCode::OP_JUMP || ins.op == OpCode::OP_JUMP_IF_FALSE || ins.op == OpCode::OP_TRY_BEGIN) {
        if (ins.operand < indexMap.size()) ins.operand = indexMap[ins.operand];
      }
    }
    code = std::move(out);
  }
}

BytecodeChunk Compiler::compile() {
  currentCode_ = &chunk_.code;
  parseProgram();
  optimizeCodeBlock(chunk_.code);
  for (auto &fn : chunk_.functions) {
    optimizeCodeBlock(fn.code);
  }
  return std::move(chunk_);
}

void Compiler::parseProgram() {
  while (check(TokenType::KAAM) || check(TokenType::LAO)) {
    if (match(TokenType::KAAM)) {
      parseFunctionDecl();
    } else if (match(TokenType::LAO)) {
      parseImport();
    }
  }

  if (match(TokenType::SHURU)) {
    if (check(TokenType::LBRACE)) {
      parseBlock();
      consume(TokenType::KHATAM, "'}' ke baad 'khatam' likhna zaroori hai.");
    } else {
      parseStatementsUntil(TokenType::KHATAM);
      consume(TokenType::KHATAM, "Program band karne ke liye 'khatam' likhna zaroori hai.");
    }
    if (!isAtEnd()) {
      throw std::runtime_error(
          "Line " + std::to_string(peek().line) +
          ": 'khatam' ke baad kuch aur code nahi hona chahiye.");
    }
  } else {
    // Kid-friendly mode: shuru { ... } khatam is optional!
    while (!isAtEnd()) {
      parseStatement();
    }
  }

  int haltLine = (pos_ > 0) ? previous().line : peek().line;
  emit(OpCode::OP_HALT, 0, haltLine);
}

void Compiler::parseBlock() {
  consume(TokenType::LBRACE, "'{' lagana zaroori hai.");
  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    parseStatement();
  }
  consume(TokenType::RBRACE, "Block band karne ke liye '}' missing hai.");
}

void Compiler::parseStatementsUntil(TokenType stop1, TokenType stop2, TokenType stop3) {
  while (!isAtEnd() && !check(stop1) &&
         (stop2 == TokenType::END_OF_FILE || !check(stop2)) &&
         (stop3 == TokenType::END_OF_FILE || !check(stop3))) {
    parseStatement();
  }
}

bool Compiler::parseFlexibleBlock(bool allowToh) {
  if (allowToh) {
    match(TokenType::TOH);
  }
  if (check(TokenType::LBRACE)) {
    parseBlock();
    return true;
  }
  parseStatementsUntil(TokenType::KHATAM);
  consume(TokenType::KHATAM, "Block band karne ke liye 'khatam' likhna zaroori hai.");
  return false;
}

Compiler::NaagType Compiler::parseTypeAnnotation() {
  NaagType t;
  if (match(TokenType::NUMBER)) {
    t.kind = TypeKind::NUMBER;
  } else if (match(TokenType::TEXT)) {
    t.kind = TypeKind::TEXT;
  } else if (match(TokenType::KHALI)) {
    t.kind = TypeKind::KHALI;
    t.nullable = true;
  } else if (match(TokenType::IDENTIFIER)) {
    const std::string &name = previous().lexeme;
    if (name == "integer" || name == "float") {
      t.kind = TypeKind::NUMBER;
    } else if (name == "string") {
      t.kind = TypeKind::TEXT;
    } else if (name == "bool") {
      t.kind = TypeKind::BOOL;
    } else if (name == "list") {
      t.kind = TypeKind::LIST;
      if (match(TokenType::LESS)) {
        NaagType inner = parseTypeAnnotation();
        if (inner.kind == TypeKind::LIST || inner.kind == TypeKind::DICT) {
          throw std::runtime_error("Line " + std::to_string(previous().line) +
                                   ": Nested generic element type '" + inner.toString() + "' is not supported.");
        }
        t.elemKind = inner.kind;
        consume(TokenType::GREATER, "Generic type ke baad '>' lagana zaroori hai.");
      }
    } else if (name == "dict") {
      t.kind = TypeKind::DICT;
    } else if (name == "any") {
      t.kind = TypeKind::ANY;
    } else {
      throw std::runtime_error("Line " + std::to_string(previous().line) + ", Col " +
                               std::to_string(previous().column) + ": Anjaan type '" + name +
                               "'! Supported: number, text, bool, list, list<T>, dict, khali, any.");
    }
  } else {
    throw std::runtime_error("Line " + std::to_string(peek().line) + ", Col " +
                             std::to_string(peek().column) + ": Valid type naam chahiye.");
  }
  if (match(TokenType::QUESTION)) {
    t.nullable = true;
  }
  return t;
}

bool Compiler::isTypeCompatible(const NaagType &expected, const NaagType &actual) const {
  if (expected.kind == TypeKind::ANY || actual.kind == TypeKind::ANY) return true;
  if (actual.kind == TypeKind::KHALI) {
    return expected.nullable || expected.kind == TypeKind::KHALI;
  }
  if (expected.kind != actual.kind) return false;
  if (expected.kind == TypeKind::LIST && expected.elemKind != TypeKind::ANY) {
    if (actual.mixedList) return false;
    if (actual.elemKind != TypeKind::ANY && expected.elemKind != actual.elemKind) {
      return false;
    }
  }
  return true;
}

void Compiler::compileSourceModule(const std::string &modulePath, int line) {
  std::error_code ec;
  std::filesystem::path canon = std::filesystem::weakly_canonical(std::filesystem::path(modulePath), ec);
  std::string canonStr = ec ? modulePath : canon.string();

  for (const auto &active : activeImportStack_) {
    if (active == canonStr) {
      throw std::runtime_error("Line " + std::to_string(line) +
                               ": Circular module import detected: '" + canonStr + "'.");
    }
  }
  if (loadedSourceModules_.find(canonStr) != loadedSourceModules_.end()) {
    return; // Already imported; avoid repeated execution
  }

  std::ifstream in(canonStr, std::ios::binary);
  if (!in) {
    throw std::runtime_error("Line " + std::to_string(line) +
                             ": Module file khul nahi paayi: '" + canonStr + "'.");
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  std::string modSrc = ss.str();

  Lexer modLexer(modSrc);
  std::vector<Token> modTokens = modLexer.tokenize();

  // Save compiler state for isolated module compilation
  auto savedTokens = std::move(tokens_);
  size_t savedPos = pos_;
  std::string savedDir = sourceDir_;
  auto *savedCode = currentCode_;
  auto savedLoops = std::move(loopStack_);
  auto savedNativeMap = nativeMap_;
  bool savedInFn = inFunction_;
  size_t savedTryDepth = tryDepth_;
  size_t savedTryBase = funcTryBase_;

  // Compile module top-level code into a local vector so chunk_.functions reallocation
  // during parseFunctionDecl() never invalidates currentCode_!
  std::vector<Instruction> initCode;

  tokens_ = std::move(modTokens);
  pos_ = 0;
  sourceDir_ = std::filesystem::path(canonStr).parent_path().string();
  currentCode_ = &initCode;
  loopStack_.clear();
  nativeMap_.clear();
  inFunction_ = false;
  tryDepth_ = 0;
  funcTryBase_ = 0;

  loadedSourceModules_[canonStr] = true;
  activeImportStack_.push_back(canonStr);

  try {
    while (!isAtEnd()) {
      if (match(TokenType::KAAM)) {
        parseFunctionDecl();
      } else if (match(TokenType::SHURU)) {
        if (check(TokenType::LBRACE)) {
          parseBlock();
          consume(TokenType::KHATAM, "'shuru { ... }' ke baad 'khatam' likhna zaroori hai.");
        } else {
          parseStatementsUntil(TokenType::KHATAM);
          consume(TokenType::KHATAM, "'shuru' ke baad 'khatam' likhna zaroori hai.");
        }
      } else {
        parseStatement();
      }
    }
    emit(OpCode::OP_PUSH_NULL, 0, line);
    emit(OpCode::OP_RETURN, 0, line);
  } catch (...) {
    activeImportStack_.pop_back();
    tokens_ = std::move(savedTokens);
    pos_ = savedPos;
    sourceDir_ = savedDir;
    currentCode_ = savedCode;
    loopStack_ = std::move(savedLoops);
    nativeMap_ = std::move(savedNativeMap);
    inFunction_ = savedInFn;
    tryDepth_ = savedTryDepth;
    funcTryBase_ = savedTryBase;
    throw;
  }

  FunctionInfo initFn;
  initFn.name = "__mod_init_" + std::to_string(moduleInitCounter_++);
  initFn.arity = 0;
  initFn.code = std::move(initCode);
  uint32_t initIdx = static_cast<uint32_t>(chunk_.functions.size());
  chunk_.functions.push_back(std::move(initFn));

  activeImportStack_.pop_back();
  tokens_ = std::move(savedTokens);
  pos_ = savedPos;
  sourceDir_ = savedDir;
  currentCode_ = savedCode;
  loopStack_ = std::move(savedLoops);
  nativeMap_ = std::move(savedNativeMap);
  inFunction_ = savedInFn;
  tryDepth_ = savedTryDepth;
  funcTryBase_ = savedTryBase;

  emit(OpCode::OP_CALL, initIdx, line);
  emit(OpCode::OP_POP, 0, line);
}

void Compiler::parseImport() {
  int line = previous().line;
  Token modTok =
      consume(TokenType::STRING_LITERAL, "'lao' ke baad module ka naam string "
                                         "mein likho, jaise lao \"math_box\".");
  if (StdLib::isValidModule(modTok.lexeme)) {
    const auto &funcs = StdLib::getModuleFunctions(modTok.lexeme);
    for (const auto &kv : funcs) {
      nativeMap_[kv.first] = kv.second;
    }
    uint32_t modIdx = chunk_.addConstant(modTok.lexeme);
    emit(OpCode::OP_IMPORT, modIdx, line);
    return;
  }

  // Resolve user source module (.ng file or installed package)
  std::string baseDir = sourceDir_.empty()
                            ? std::filesystem::current_path().string()
                            : sourceDir_;
  std::string spec = modTok.lexeme;
  std::filesystem::path relPath(spec);
  std::string resolvedPath;

  if (spec.size() >= 3 && spec.substr(spec.size() - 3) == ".ng") {
    std::filesystem::path candidate = relPath.is_absolute() ? relPath : (std::filesystem::path(baseDir) / relPath);
    if (std::filesystem::exists(candidate)) {
      resolvedPath = candidate.string();
    }
  } else {
    std::filesystem::path localNg = std::filesystem::path(baseDir) / (spec + ".ng");
    if (std::filesystem::exists(localNg)) {
      resolvedPath = localNg.string();
    } else {
      resolvedPath = resolveInstalledPackageEntry(baseDir, spec);
    }
  }

  if (resolvedPath.empty()) {
    throw std::runtime_error(
        "Line " + std::to_string(line) + ": Anjaan module ya package '" + spec +
        "'! Native modules: math_box, file_box, table, web, game, ml_box, "
        "ai_box, json_box, system, text_box, awaz, hardware.");
  }

  compileSourceModule(resolvedPath, line);
}

void Compiler::parseFunctionDecl() {
  if (inFunction_) {
    throw std::runtime_error(
        "Line " + std::to_string(previous().line) +
        ": Ek function ke andar dusra 'kaam' function nahi bana sakte.");
  }

  Token nameTok =
      consume(TokenType::IDENTIFIER, "'kaam' ke baad function ka naam likho.");
  if (functionMap_.find(nameTok.lexeme) != functionMap_.end()) {
    throw std::runtime_error("Line " + std::to_string(nameTok.line) +
                             ": Function '" + nameTok.lexeme +
                             "' pehle se define hai.");
  }

  consume(TokenType::LPAREN, "Function ke naam ke baad '(' lagao.");
  std::vector<std::string> params;
  std::vector<NaagType> paramTypes;
  if (!check(TokenType::RPAREN)) {
    do {
      Token paramTok =
          consume(TokenType::IDENTIFIER,
                  "Parameter ka naam valid identifier hona chahiye.");
      for (const auto &existing : params) {
        if (existing == paramTok.lexeme) {
          throw std::runtime_error("Line " + std::to_string(paramTok.line) +
                                   ": Duplicate parameter '" + paramTok.lexeme +
                                   "' in function '" + nameTok.lexeme + "'.");
        }
      }
      NaagType pType;
      if (match(TokenType::COLON)) {
        pType = parseTypeAnnotation();
      }
      params.push_back(paramTok.lexeme);
      paramTypes.push_back(pType);
    } while (match(TokenType::COMMA));
  }
  consume(TokenType::RPAREN, "Parameters ke baad ')' lagao.");

  NaagType retType;
  if (match(TokenType::ARROW)) {
    retType = parseTypeAnnotation();
  }

  uint32_t fnIdx = static_cast<uint32_t>(chunk_.functions.size());
  FunctionInfo fn;
  fn.name = nameTok.lexeme;
  fn.arity = static_cast<uint32_t>(params.size());
  fn.params = std::move(params);
  chunk_.functions.push_back(std::move(fn));
  functionMap_[nameTok.lexeme] = fnIdx;
  functionSigs_[nameTok.lexeme] = FunctionSig{paramTypes, retType};

  std::vector<Instruction> *savedCode = currentCode_;
  std::vector<LoopContext> savedLoops = std::move(loopStack_);
  loopStack_.clear();
  bool savedInFn = inFunction_;
  size_t savedTryBase = funcTryBase_;
  auto savedDeclTypes = std::move(declaredVarTypes_);
  auto savedInfTypes = std::move(inferredVarTypes_);
  NaagType savedRetType = currentReturnType_;

  declaredVarTypes_.clear();
  inferredVarTypes_.clear();
  for (size_t i = 0; i < chunk_.functions[fnIdx].params.size(); ++i) {
    if (paramTypes[i].kind != TypeKind::ANY) {
      declaredVarTypes_[chunk_.functions[fnIdx].params[i]] = paramTypes[i];
      inferredVarTypes_[chunk_.functions[fnIdx].params[i]] = paramTypes[i];
    }
  }
  currentReturnType_ = retType;
  currentCode_ = &chunk_.functions[fnIdx].code;
  inFunction_ = true;
  funcTryBase_ = tryDepth_;

  parseFlexibleBlock(false);

  // Auto-return khali if control reaches end of function without explicit wapas
  emit(OpCode::OP_PUSH_NULL, 0, previous().line);
  emit(OpCode::OP_RETURN, 0, previous().line);

  currentCode_ = savedCode;
  loopStack_ = std::move(savedLoops);
  inFunction_ = savedInFn;
  funcTryBase_ = savedTryBase;
  declaredVarTypes_ = std::move(savedDeclTypes);
  inferredVarTypes_ = std::move(savedInfTypes);
  currentReturnType_ = savedRetType;
}

void Compiler::parseStatement() {
  if (check(TokenType::TOH)) {
    throw std::runtime_error(
        "Line " + std::to_string(peek().line) + ", Col " + std::to_string(peek().column) +
        ": 'toh' sirf 'agar', 'jab_tak', 'har_ek' ya 'bar_bar' ki condition ke baad hi aata hai. (Technical: Unexpected 'toh')");
  }
  if (check(TokenType::NAHI_TO) || check(TokenType::WARNA)) {
    throw std::runtime_error(
        "Line " + std::to_string(peek().line) + ", Col " + std::to_string(peek().column) +
        ": '" + peek().lexeme + "' sirf 'agar' ke saath hi use kar sakte hain. (Technical: Unexpected '" + peek().lexeme + "' outside 'agar')");
  }
  if (check(TokenType::PAKDO)) {
    throw std::runtime_error(
        "Line " + std::to_string(peek().line) + ", Col " + std::to_string(peek().column) +
        ": 'pakdo' sirf 'koshish' / 'try' ke baad hi aata hai. (Technical: Unexpected 'pakdo')");
  }
  if (check(TokenType::KHATAM)) {
    throw std::runtime_error(
        "Line " + std::to_string(peek().line) + ", Col " + std::to_string(peek().column) +
        ": Extra 'khatam' mila hai jiske liye koi khula block nahi hai. (Technical: Unexpected 'khatam')");
  }

  if (match(TokenType::LAO)) {
    parseImport();
    return;
  }

  if (match(TokenType::KAAM)) {
    parseFunctionDecl();
    return;
  }

  if (match(TokenType::WAPAS)) {
    int line = previous().line;
    if (!inFunction_) {
      throw std::runtime_error(
          "Line " + std::to_string(line) +
          ": 'wapas' sirf 'kaam' function ke andar hi use kar sakte hain!");
    }
    if (check(TokenType::RBRACE)) {
      emit(OpCode::OP_PUSH_NULL, 0, line);
      lastExprType_ = NaagType{TypeKind::KHALI, TypeKind::ANY, true};
    } else {
      parseExpression();
    }
    if (currentReturnType_.kind != TypeKind::ANY &&
        !isTypeCompatible(currentReturnType_, lastExprType_)) {
      throw std::runtime_error("Line " + std::to_string(line) +
                               ": Function ko '" + currentReturnType_.toString() +
                               "' wapas bhejna tha, lekin '" + lastExprType_.toString() +
                               "' bheja gaya. (Technical: Type error: 'wapas' value type '" +
                               lastExprType_.toString() + "' does not match declared return type '" +
                               currentReturnType_.toString() + "')");
    }
    for (size_t d = tryDepth_; d > funcTryBase_; --d) {
      emit(OpCode::OP_TRY_END, 0, line);
    }
    emit(OpCode::OP_RETURN, 0, line);
    return;
  }

  if (match(TokenType::AGAR)) {
    parseIfStatement();
    return;
  }

  if (match(TokenType::JAB_TAK)) {
    parseWhileStatement();
    return;
  }

  if (match(TokenType::HAR_EK)) {
    parseForEachStatement();
    return;
  }

  if (match(TokenType::BAR_BAR)) {
    parseRepeatStatement();
    return;
  }

  if (match(TokenType::TRY)) {
    parseTryStatement();
    return;
  }

  if (match(TokenType::BAS_KAR)) {
    int line = previous().line;
    if (loopStack_.empty()) {
      throw std::runtime_error(
          "Line " + std::to_string(line) +
          ": 'bas_kar' sirf loop ('jab_tak', 'har_ek', 'bar_bar') ke andar hi use kar sakte hain!");
    }
    for (size_t d = tryDepth_; d > loopStack_.back().tryDepth; --d) {
      emit(OpCode::OP_TRY_END, 0, line);
    }
    size_t brkIdx = emitJump(OpCode::OP_JUMP, line);
    loopStack_.back().breakJumps.push_back(brkIdx);
    return;
  }

  if (match(TokenType::AGLA)) {
    int line = previous().line;
    if (loopStack_.empty()) {
      throw std::runtime_error(
          "Line " + std::to_string(line) +
          ": 'agla' sirf loop ('jab_tak', 'har_ek', 'bar_bar') ke andar hi use kar sakte hain!");
    }
    for (size_t d = tryDepth_; d > loopStack_.back().tryDepth; --d) {
      emit(OpCode::OP_TRY_END, 0, line);
    }
    emit(OpCode::OP_JUMP, static_cast<uint32_t>(loopStack_.back().loopStart),
         line);
    return;
  }

  if (match(TokenType::DIKHA)) {
    int line = previous().line;
    if (isAtEnd() || peek().line != line) {
      throw std::runtime_error(
          "Line " + std::to_string(line) +
          ": 'dikhao' ke baad print karne ke liye koi value likho, jaise: dikhao \"Namaste\".");
    }
    parseExpression();
    emit(OpCode::OP_PRINT, 0, line);
    return;
  }

  if (match(TokenType::MAAN_LO) ||
      (check(TokenType::IDENTIFIER) &&
       (peekNext().type == TokenType::EQUAL || peekNext().type == TokenType::COLON))) {
    bool usedMaanLo = (previous().type == TokenType::MAAN_LO);
    Token nameTok = usedMaanLo
        ? consume(TokenType::IDENTIFIER, "'maan_lo' ke baad variable ka naam likho, jaise: maan_lo naam = \"Anuj\".")
        : advance();
    bool hasAnnotation = false;
    NaagType annotatedType;
    if (match(TokenType::COLON)) {
      hasAnnotation = true;
      annotatedType = parseTypeAnnotation();
      declaredVarTypes_[nameTok.lexeme] = annotatedType;
    }
    consume(TokenType::EQUAL, "Variable ko value dene ke liye '=' lagana zaroori hai.");
    parseExpression();
    auto dit = declaredVarTypes_.find(nameTok.lexeme);
    if (dit != declaredVarTypes_.end() && !isTypeCompatible(dit->second, lastExprType_)) {
      throw std::runtime_error("Line " + std::to_string(nameTok.line) + ", Col " +
                               std::to_string(nameTok.column) +
                               ": Yahan '" + dit->second.toString() +
                               "' chahiye tha, lekin aapne '" + lastExprType_.toString() +
                               "' diya hai. Ek baar apni value check karo. (Technical: Type error: cannot assign '" +
                               lastExprType_.toString() + "' to '" + nameTok.lexeme + ": " +
                               dit->second.toString() + "')");
    }
    inferredVarTypes_[nameTok.lexeme] = hasAnnotation ? annotatedType : lastExprType_;
    uint32_t nameIdx = chunk_.addConstant(nameTok.lexeme);
    emit(OpCode::OP_STORE_VAR, nameIdx, nameTok.line);
    return;
  }

  int line = peek().line;
  parseExpression();

  // Support index assignment: arr[i] = val (including chained arr[i][j] = val)
  if (match(TokenType::EQUAL)) {
    if (currentCode_->empty() ||
        currentCode_->back().op != OpCode::OP_INDEX_GET) {
      throw std::runtime_error(
          "Line " + std::to_string(previous().line) +
          ": '=' ke left side par valid variable ya list index hona chahiye.");
    }
    currentCode_
        ->pop_back();  // remove OP_INDEX_GET, leaving list and index on stack
    parseExpression(); // push value
    emit(OpCode::OP_INDEX_SET, 0, line);
    return;
  }

  emit(OpCode::OP_POP, 0, line);
}

void Compiler::parseIfStatement() {
  int line = previous().line;
  parseExpression();
  size_t falseJump = emitJump(OpCode::OP_JUMP_IF_FALSE, line);

  match(TokenType::TOH);
  bool braceMode = false;
  if (check(TokenType::LBRACE)) {
    braceMode = true;
    parseBlock();
  } else {
    parseStatementsUntil(TokenType::NAHI_TO, TokenType::WARNA, TokenType::KHATAM);
  }

  std::vector<size_t> endJumps;
  endJumps.push_back(emitJump(OpCode::OP_JUMP, previous().line));
  patchJump(falseJump);

  while (match(TokenType::NAHI_TO)) {
    int elifLine = previous().line;
    parseExpression();
    size_t elifFalseJump = emitJump(OpCode::OP_JUMP_IF_FALSE, elifLine);

    match(TokenType::TOH);
    if (check(TokenType::LBRACE)) {
      parseBlock();
    } else {
      braceMode = false;
      parseStatementsUntil(TokenType::NAHI_TO, TokenType::WARNA, TokenType::KHATAM);
    }

    endJumps.push_back(emitJump(OpCode::OP_JUMP, previous().line));
    patchJump(elifFalseJump);
  }

  if (match(TokenType::WARNA)) {
    if (check(TokenType::LBRACE)) {
      parseBlock();
    } else {
      braceMode = false;
      parseStatementsUntil(TokenType::KHATAM);
    }
  }

  if (!braceMode) {
    consume(TokenType::KHATAM, "'agar' block band karne ke liye 'khatam' likhna zaroori hai.");
  }

  for (size_t idx : endJumps) {
    patchJump(idx);
  }
}

void Compiler::parseWhileStatement() {
  int line = previous().line;
  size_t loopStart = currentCode_->size();
  loopStack_.push_back(LoopContext{loopStart, {}, tryDepth_});

  parseExpression();
  size_t exitJump = emitJump(OpCode::OP_JUMP_IF_FALSE, line);

  parseFlexibleBlock(true);

  emit(OpCode::OP_JUMP, static_cast<uint32_t>(loopStart), previous().line);
  patchJump(exitJump);

  for (size_t brkIdx : loopStack_.back().breakJumps) {
    patchJump(brkIdx);
  }
  loopStack_.pop_back();
}

void Compiler::parseForEachStatement() {
  int line = previous().line;
  Token itemTok = consume(TokenType::IDENTIFIER,
                          "'har_ek' ke baad loop variable ka naam likho.");
  consume(TokenType::IN, "'har_ek " + itemTok.lexeme + "' ke baad 'in' likhna zaroori hai.");

  parseExpression(); // list on stack

  int id = forEachCounter_++;
  std::string listVar = "__iter_list_" + std::to_string(id);
  std::string idxVar = "__iter_idx_" + std::to_string(id);

  uint32_t listVarIdx = chunk_.addConstant(listVar);
  uint32_t idxVarIdx = chunk_.addConstant(idxVar);
  uint32_t zeroIdx = chunk_.addConstant(0.0);
  uint32_t oneIdx = chunk_.addConstant(1.0);
  uint32_t itemVarIdx = chunk_.addConstant(itemTok.lexeme);

  emit(OpCode::OP_STORE_VAR, listVarIdx, line);
  emit(OpCode::OP_PUSH_CONST, zeroIdx, line);
  emit(OpCode::OP_STORE_VAR, idxVarIdx, line);

  size_t loopStart = currentCode_->size();
  loopStack_.push_back(LoopContext{loopStart, {}, tryDepth_});

  // Condition: __iter_idx < lambai(__iter_list)
  emit(OpCode::OP_LOAD_VAR, idxVarIdx, line);
  emit(OpCode::OP_LOAD_VAR, listVarIdx, line);
  emit(OpCode::OP_LEN, 0, line);
  emit(OpCode::OP_LT, 0, line);
  size_t exitJump = emitJump(OpCode::OP_JUMP_IF_FALSE, line);

  // item = __iter_list[__iter_idx]
  emit(OpCode::OP_LOAD_VAR, listVarIdx, line);
  emit(OpCode::OP_LOAD_VAR, idxVarIdx, line);
  emit(OpCode::OP_INDEX_GET, 0, line);
  emit(OpCode::OP_STORE_VAR, itemVarIdx, line);

  // Increment __iter_idx before body so 'agla' advances properly
  emit(OpCode::OP_LOAD_VAR, idxVarIdx, line);
  emit(OpCode::OP_PUSH_CONST, oneIdx, line);
  emit(OpCode::OP_ADD, 0, line);
  emit(OpCode::OP_STORE_VAR, idxVarIdx, line);

  parseFlexibleBlock(true);

  emit(OpCode::OP_JUMP, static_cast<uint32_t>(loopStart), previous().line);
  patchJump(exitJump);

  for (size_t brkIdx : loopStack_.back().breakJumps) {
    patchJump(brkIdx);
  }
  loopStack_.pop_back();
}

void Compiler::parseRepeatStatement() {
  int line = previous().line;
  parseExpression(); // count on stack

  int id = forEachCounter_++;
  std::string countVar = "__rep_cnt_" + std::to_string(id);
  std::string idxVar = "__rep_idx_" + std::to_string(id);

  uint32_t countVarIdx = chunk_.addConstant(countVar);
  uint32_t idxVarIdx = chunk_.addConstant(idxVar);
  uint32_t zeroIdx = chunk_.addConstant(0.0);
  uint32_t oneIdx = chunk_.addConstant(1.0);

  emit(OpCode::OP_STORE_VAR, countVarIdx, line);
  emit(OpCode::OP_PUSH_CONST, zeroIdx, line);
  emit(OpCode::OP_STORE_VAR, idxVarIdx, line);

  size_t loopStart = currentCode_->size();
  loopStack_.push_back(LoopContext{loopStart, {}, tryDepth_});

  emit(OpCode::OP_LOAD_VAR, idxVarIdx, line);
  emit(OpCode::OP_LOAD_VAR, countVarIdx, line);
  emit(OpCode::OP_LT, 0, line);
  size_t exitJump = emitJump(OpCode::OP_JUMP_IF_FALSE, line);

  emit(OpCode::OP_LOAD_VAR, idxVarIdx, line);
  emit(OpCode::OP_PUSH_CONST, oneIdx, line);
  emit(OpCode::OP_ADD, 0, line);
  emit(OpCode::OP_STORE_VAR, idxVarIdx, line);

  parseFlexibleBlock(true);

  emit(OpCode::OP_JUMP, static_cast<uint32_t>(loopStart), previous().line);
  patchJump(exitJump);

  for (size_t brkIdx : loopStack_.back().breakJumps) {
    patchJump(brkIdx);
  }
  loopStack_.pop_back();
}

void Compiler::parseTryStatement() {
  int line = previous().line;
  size_t tryBeginIdx = emitJump(OpCode::OP_TRY_BEGIN, line);

  ++tryDepth_;
  if (check(TokenType::LBRACE)) {
    parseBlock();
  } else {
    parseStatementsUntil(TokenType::PAKDO);
  }
  --tryDepth_;

  emit(OpCode::OP_TRY_END, 0, previous().line);
  size_t endJump = emitJump(OpCode::OP_JUMP, previous().line);

  patchJump(tryBeginIdx);

  consume(TokenType::PAKDO, "'koshish' / 'try' ke baad 'pakdo' likhna zaroori hai.");
  Token errTok = consume(TokenType::IDENTIFIER,
                         "'pakdo' ke baad error variable ka naam likho, jaise 'pakdo err'.");
  uint32_t errVarIdx = chunk_.addConstant(errTok.lexeme);
  emit(OpCode::OP_STORE_VAR, errVarIdx, errTok.line);

  parseFlexibleBlock(false);

  patchJump(endJump);
}

void Compiler::parseExpression() { parseOr(); }

void Compiler::parseOr() {
  parseAnd();
  while (match(TokenType::OR)) {
    int line = previous().line;
    parseAnd();
    emit(OpCode::OP_OR, 0, line);
    lastExprType_ = NaagType{TypeKind::BOOL};
  }
}

void Compiler::parseAnd() {
  parseNot();
  while (match(TokenType::AND)) {
    int line = previous().line;
    parseNot();
    emit(OpCode::OP_AND, 0, line);
    lastExprType_ = NaagType{TypeKind::BOOL};
  }
}

void Compiler::parseNot() {
  if (match(TokenType::NOT)) {
    int line = previous().line;
    parseNot();
    emit(OpCode::OP_NOT, 0, line);
    lastExprType_ = NaagType{TypeKind::BOOL};
    return;
  }
  parseEquality();
}

void Compiler::parseEquality() {
  parseComparison();
  while (check(TokenType::EQUAL_EQUAL) || check(TokenType::BANG_EQUAL)) {
    Token op = advance();
    parseComparison();
    if (op.type == TokenType::EQUAL_EQUAL) {
      emit(OpCode::OP_EQ, 0, op.line);
    } else {
      emit(OpCode::OP_NEQ, 0, op.line);
    }
    lastExprType_ = NaagType{TypeKind::BOOL};
  }
}

void Compiler::parseComparison() {
  parseTerm();
  while (check(TokenType::GREATER) || check(TokenType::LESS) ||
         check(TokenType::GREATER_EQUAL) || check(TokenType::LESS_EQUAL)) {
    Token op = advance();
    parseTerm();
    switch (op.type) {
    case TokenType::GREATER:
      emit(OpCode::OP_GT, 0, op.line);
      break;
    case TokenType::LESS:
      emit(OpCode::OP_LT, 0, op.line);
      break;
    case TokenType::GREATER_EQUAL:
      emit(OpCode::OP_GTE, 0, op.line);
      break;
    case TokenType::LESS_EQUAL:
      emit(OpCode::OP_LTE, 0, op.line);
      break;
    default:
      break;
    }
    lastExprType_ = NaagType{TypeKind::BOOL};
  }
}

void Compiler::parseTerm() {
  parseFactor();
  NaagType leftType = lastExprType_;
  while (check(TokenType::PLUS) || check(TokenType::MINUS)) {
    Token op = advance();
    parseFactor();
    NaagType rightType = lastExprType_;
    if (op.type == TokenType::PLUS) {
      if (leftType.kind != TypeKind::ANY && rightType.kind != TypeKind::ANY &&
          leftType.kind != TypeKind::TEXT && rightType.kind != TypeKind::TEXT &&
          (leftType.kind != TypeKind::NUMBER || rightType.kind != TypeKind::NUMBER)) {
        throw std::runtime_error("Line " + std::to_string(op.line) + ", Col " + std::to_string(op.column) +
                                 ": '+' ko '" + leftType.toString() + "' aur '" + rightType.toString() +
                                 "' ke saath nahi jod sakte. (Technical: Type error: '+' not supported between '" +
                                 leftType.toString() + "' and '" + rightType.toString() + "')");
      }
      if (leftType.kind == TypeKind::TEXT || rightType.kind == TypeKind::TEXT) {
        leftType = NaagType{TypeKind::TEXT};
      } else if (leftType.kind == TypeKind::NUMBER && rightType.kind == TypeKind::NUMBER) {
        leftType = NaagType{TypeKind::NUMBER};
      } else {
        leftType = NaagType{TypeKind::ANY};
      }
      emit(OpCode::OP_ADD, 0, op.line);
    } else {
      if ((leftType.kind != TypeKind::ANY && leftType.kind != TypeKind::NUMBER) ||
          (rightType.kind != TypeKind::ANY && rightType.kind != TypeKind::NUMBER)) {
        throw std::runtime_error("Line " + std::to_string(op.line) + ", Col " + std::to_string(op.column) +
                                 ": '-' karne ke liye sirf number chahiye, lekin '" + leftType.toString() +
                                 "' aur '" + rightType.toString() + "' diya gaya hai. (Technical: Type error: '-' requires numbers)");
      }
      leftType = NaagType{TypeKind::NUMBER};
      emit(OpCode::OP_SUB, 0, op.line);
    }
    lastExprType_ = leftType;
  }
}

void Compiler::parseFactor() {
  parsePower();
  NaagType leftType = lastExprType_;
  while (check(TokenType::STAR) || check(TokenType::SLASH) ||
         check(TokenType::PERCENT)) {
    Token op = advance();
    parsePower();
    NaagType rightType = lastExprType_;
    if ((leftType.kind != TypeKind::ANY && leftType.kind != TypeKind::NUMBER) ||
        (rightType.kind != TypeKind::ANY && rightType.kind != TypeKind::NUMBER)) {
      throw std::runtime_error("Line " + std::to_string(op.line) + ", Col " + std::to_string(op.column) +
                               ": '" + op.lexeme + "' hisab ke liye sirf number chahiye. (Technical: Type error: arithmetic operator '" +
                               op.lexeme + "' requires numbers)");
    }
    leftType = NaagType{TypeKind::NUMBER};
    lastExprType_ = leftType;
    switch (op.type) {
    case TokenType::STAR:
      emit(OpCode::OP_MUL, 0, op.line);
      break;
    case TokenType::SLASH:
      emit(OpCode::OP_DIV, 0, op.line);
      break;
    case TokenType::PERCENT:
      emit(OpCode::OP_MOD, 0, op.line);
      break;
    default:
      break;
    }
  }
}

void Compiler::parsePower() {
  parseUnary();
  if (match(TokenType::STAR_STAR)) {
    int line = previous().line;
    parsePower(); // right-associative
    emit(OpCode::OP_POW, 0, line);
  }
}

void Compiler::parseUnary() {
  if (match(TokenType::MINUS)) {
    int line = previous().line;
    parseUnary();
    emit(OpCode::OP_NEG, 0, line);
    return;
  }
  parsePostfix();
}

void Compiler::parsePostfix() {
  parsePrimary();
  while (check(TokenType::LBRACKET) && peek().line == previous().line) {
    advance();
    NaagType baseType = lastExprType_;
    int line = previous().line;
    parseExpression();
    consume(TokenType::RBRACKET,
            "List index ke baad ']' band karna bhool gaye.");
    emit(OpCode::OP_INDEX_GET, 0, line);
    if (baseType.kind == TypeKind::LIST && baseType.elemKind != TypeKind::ANY) {
      lastExprType_ = NaagType{baseType.elemKind};
    } else if (baseType.kind == TypeKind::TEXT) {
      lastExprType_ = NaagType{TypeKind::TEXT};
    } else {
      lastExprType_ = NaagType{TypeKind::ANY};
    }
  }
}

void Compiler::parsePrimary() {
  if (match(TokenType::NUMBER_LITERAL)) {
    const Token &tok = previous();
    double val = 0.0;
    try {
      val = std::stod(tok.lexeme);
    } catch (...) {
      throw std::runtime_error("Line " + std::to_string(tok.line) + ", Col " +
                               std::to_string(tok.column) +
                               ": Number literal range se bahar hai: '" +
                               tok.lexeme + "'.");
    }
    uint32_t idx = chunk_.addConstant(val);
    emit(OpCode::OP_PUSH_CONST, idx, tok.line);
    lastExprType_ = NaagType{TypeKind::NUMBER};
    return;
  }

  if (match(TokenType::STRING_LITERAL)) {
    const Token &tok = previous();
    const std::string &s = tok.lexeme;

    // Auto string interpolation: "Namaste {naam}!" (ignores {{...}} templates)
    std::vector<std::pair<bool, std::string>> parts; // (isVar, text)
    size_t i = 0;
    std::string litBuf;
    while (i < s.size()) {
      if (s[i] == '{') {
        if (i + 1 < s.size() && s[i + 1] == '{') {
          litBuf += "{{";
          i += 2;
          continue;
        }
        size_t close = s.find('}', i + 1);
        if (close != std::string::npos && close > i + 1) {
          std::string ident = s.substr(i + 1, close - (i + 1));
          bool validIdent = (std::isalpha(static_cast<unsigned char>(ident[0])) || ident[0] == '_');
          for (size_t k = 1; k < ident.size() && validIdent; ++k) {
            if (!std::isalnum(static_cast<unsigned char>(ident[k])) && ident[k] != '_') {
              validIdent = false;
            }
          }
          if (validIdent) {
            if (!litBuf.empty()) {
              parts.push_back({false, litBuf});
              litBuf.clear();
            }
            parts.push_back({true, ident});
            i = close + 1;
            continue;
          }
        }
      }
      litBuf.push_back(s[i]);
      ++i;
    }
    if (!litBuf.empty() || parts.empty()) {
      parts.push_back({false, litBuf});
    }

    if (parts.size() == 1 && !parts[0].first) {
      uint32_t idx = chunk_.addConstant(parts[0].second);
      emit(OpCode::OP_PUSH_CONST, idx, tok.line);
    } else {
      for (size_t p = 0; p < parts.size(); ++p) {
        if (parts[p].first) {
          uint32_t varIdx = chunk_.addConstant(parts[p].second);
          emit(OpCode::OP_LOAD_VAR, varIdx, tok.line);
        } else {
          uint32_t strIdx = chunk_.addConstant(parts[p].second);
          emit(OpCode::OP_PUSH_CONST, strIdx, tok.line);
        }
        if (p > 0) {
          emit(OpCode::OP_ADD, 0, tok.line);
        }
      }
    }
    lastExprType_ = NaagType{TypeKind::TEXT};
    return;
  }

  if (match(TokenType::SAHI)) {
    emit(OpCode::OP_PUSH_TRUE, 0, previous().line);
    lastExprType_ = NaagType{TypeKind::BOOL};
    return;
  }

  if (match(TokenType::GALAT)) {
    emit(OpCode::OP_PUSH_FALSE, 0, previous().line);
    lastExprType_ = NaagType{TypeKind::BOOL};
    return;
  }

  if (match(TokenType::KHALI)) {
    emit(OpCode::OP_PUSH_NULL, 0, previous().line);
    lastExprType_ = NaagType{TypeKind::KHALI, TypeKind::ANY, true};
    return;
  }

  if (match(TokenType::LBRACKET)) {
    int line = previous().line;
    uint32_t count = 0;
    TypeKind elemK = TypeKind::ANY;
    bool mixed = false;
    if (!check(TokenType::RBRACKET)) {
      do {
        parseExpression();
        if (count == 0) elemK = lastExprType_.kind;
        else if (elemK != lastExprType_.kind) mixed = true;
        ++count;
      } while (match(TokenType::COMMA));
    }
    consume(TokenType::RBRACKET, "List band karne ke liye ']' missing hai.");
    emit(OpCode::OP_BUILD_LIST, count, line);
    lastExprType_ = NaagType{TypeKind::LIST, mixed ? TypeKind::ANY : elemK, false, mixed};
    return;
  }

  if (match(TokenType::LBRACE)) {
    int line = previous().line;
    uint32_t count = 0;
    if (!check(TokenType::RBRACE)) {
      do {
        parseExpression(); // key
        consume(TokenType::COLON, "Dict mein key ke baad ':' lagana zaroori hai.");
        parseExpression(); // value
        ++count;
      } while (match(TokenType::COMMA));
    }
    consume(TokenType::RBRACE, "Dict band karne ke liye '}' missing hai.");
    emit(OpCode::OP_BUILD_DICT, count, line);
    lastExprType_ = NaagType{TypeKind::DICT};
    return;
  }

  if (match(TokenType::RANDOM_NUM)) {
    int line = previous().line;
    consume(TokenType::LPAREN, "'random_num' ke baad '(' lagao.");
    parseExpression();
    consume(TokenType::COMMA, "'random_num(min, max)' mein ',' lagana zaroori hai.");
    parseExpression();
    consume(TokenType::RPAREN, "'random_num(...)' mein ')' band karna bhool gaye.");
    emit(OpCode::OP_RANDOM, 0, line);
    return;
  }

  if (match(TokenType::RUKO)) {
    int line = previous().line;
    consume(TokenType::LPAREN, "'ruko' ke baad '(' lagao.");
    parseExpression();
    consume(TokenType::RPAREN, "'ruko(...)' mein ')' band karna bhool gaye.");
    emit(OpCode::OP_SLEEP, 0, line);
    return;
  }

  if (match(TokenType::SAAF_KARO)) {
    int line = previous().line;
    consume(TokenType::LPAREN, "'saaf_karo' ke baad '(' lagao.");
    consume(TokenType::RPAREN, "'saaf_karo()' mein ')' band karna bhool gaye.");
    emit(OpCode::OP_CLEAR_SCREEN, 0, line);
    return;
  }

  if (match(TokenType::SORT_KARO)) {
    int line = previous().line;
    consume(TokenType::LPAREN, "'sort_karo' ke baad '(' lagao.");
    parseExpression();
    consume(TokenType::RPAREN, "'sort_karo(...)' mein ')' band karna bhool gaye.");
    emit(OpCode::OP_SORT_LIST, 0, line);
    return;
  }

  if (match(TokenType::IDENTIFIER)) {
    Token tok = previous();
    if (match(TokenType::LPAREN)) {
      uint32_t argCount = 0;
      std::vector<NaagType> argTypes;
      if (!check(TokenType::RPAREN)) {
        do {
          parseExpression();
          argTypes.push_back(lastExprType_);
          ++argCount;
        } while (match(TokenType::COMMA));
      }
      consume(TokenType::RPAREN, "Function call ke baad ')' lagao.");

      auto it = functionMap_.find(tok.lexeme);
      if (it != functionMap_.end()) {
        uint32_t fnIdx = it->second;
        uint32_t expected = chunk_.functions[fnIdx].arity;
        if (argCount != expected) {
          throw std::runtime_error(
              "Line " + std::to_string(tok.line) + ": Function '" + tok.lexeme +
              "' ko " + std::to_string(expected) + " arguments chahiye, par " +
              std::to_string(argCount) + " mile.");
        }
        auto sit = functionSigs_.find(tok.lexeme);
        if (sit != functionSigs_.end()) {
          for (size_t a = 0; a < argTypes.size() && a < sit->second.paramTypes.size(); ++a) {
            if (!isTypeCompatible(sit->second.paramTypes[a], argTypes[a])) {
              throw std::runtime_error(
                  "Line " + std::to_string(tok.line) + ": '" + tok.lexeme + "' ko argument " +
                  std::to_string(a + 1) + " mein '" + sit->second.paramTypes[a].toString() +
                  "' chahiye tha, lekin aapne '" + argTypes[a].toString() +
                  "' diya hai. (Technical: Type error: argument " + std::to_string(a + 1) + ")");
            }
          }
          lastExprType_ = sit->second.returnType;
        } else {
          lastExprType_ = NaagType{TypeKind::ANY};
        }
        emit(OpCode::OP_CALL, fnIdx, tok.line);
        return;
      }

      auto nit = nativeMap_.find(tok.lexeme);
      if (nit != nativeMap_.end()) {
        uint32_t expected = static_cast<uint32_t>(nit->second);
        if (argCount != expected) {
          throw std::runtime_error(
              "Line " + std::to_string(tok.line) + ": Function '" + tok.lexeme +
              "' ko " + std::to_string(expected) + " arguments chahiye, par " +
              std::to_string(argCount) + " mile.");
        }
        lastExprType_ = NaagType{TypeKind::ANY};
        uint32_t nameIdx = chunk_.addConstant(tok.lexeme);
        emit(OpCode::OP_CALL_NATIVE, nameIdx, tok.line);
        return;
      }

      if (StdLib::getFunctionArity(tok.lexeme) >= 0) {
        throw std::runtime_error(
            "Line " + std::to_string(tok.line) + ": Function '" + tok.lexeme +
            "' use karne ke liye pehle 'lao \"" +
            StdLib::getFunctionModule(tok.lexeme) + "\"' likho!");
      }

      throw std::runtime_error("Line " + std::to_string(tok.line) +
                               ": Function '" + tok.lexeme +
                               "' define nahi kiya gaya hai.");
    }

    if (functionMap_.find(tok.lexeme) != functionMap_.end()) {
      uint32_t idx = chunk_.addConstant(tok.lexeme);
      emit(OpCode::OP_PUSH_CONST, idx, tok.line);
      return;
    }

    uint32_t idx = chunk_.addConstant(tok.lexeme);
    emit(OpCode::OP_LOAD_VAR, idx, tok.line);
    auto vit = declaredVarTypes_.find(tok.lexeme);
    if (vit != declaredVarTypes_.end()) {
      lastExprType_ = vit->second;
    } else {
      auto iit = inferredVarTypes_.find(tok.lexeme);
      lastExprType_ = (iit != inferredVarTypes_.end()) ? iit->second : NaagType{TypeKind::ANY};
    }
    return;
  }

  if (match(TokenType::PUCH)) {
  int line = previous().line;
  if (match(TokenType::LPAREN)) {
    if (check(TokenType::RPAREN)) {
      uint32_t emptyIdx = chunk_.addConstant(std::string(""));
      emit(OpCode::OP_PUSH_CONST, emptyIdx, line);
    } else {
      parseExpression();
    }
    consume(TokenType::RPAREN, "'puch(...)' mein ')' band karna bhool gaye.");
  } else if (!isAtEnd() && peek().line == line &&
             peek().type != TokenType::RBRACE &&
             peek().type != TokenType::RBRACKET &&
             peek().type != TokenType::RPAREN &&
             peek().type != TokenType::COMMA &&
             peek().type != TokenType::TOH &&
             peek().type != TokenType::KHATAM &&
             peek().type != TokenType::NAHI_TO &&
             peek().type != TokenType::WARNA &&
             peek().type != TokenType::PAKDO) {
    parseTerm();
  } else {
    uint32_t emptyIdx = chunk_.addConstant(std::string(""));
    emit(OpCode::OP_PUSH_CONST, emptyIdx, line);
  }
  emit(OpCode::OP_INPUT, 0, line);
  lastExprType_ = NaagType{TypeKind::TEXT};
  return;
}

if (match(TokenType::NUMBER)) {
  int line = previous().line;
  consume(TokenType::LPAREN, "'number' ke baad '(' lagao.");
  parseExpression();
  consume(TokenType::RPAREN, "'number(...)' mein ')' band karna bhool gaye.");
  emit(OpCode::OP_TO_NUMBER, 0, line);
  lastExprType_ = NaagType{TypeKind::NUMBER};
  return;
}

if (match(TokenType::TEXT)) {
  int line = previous().line;
  consume(TokenType::LPAREN, "'text' ke baad '(' lagao.");
  parseExpression();
  consume(TokenType::RPAREN, "'text(...)' mein ')' band karna bhool gaye.");
  emit(OpCode::OP_TO_TEXT, 0, line);
  lastExprType_ = NaagType{TypeKind::TEXT};
  return;
}

if (match(TokenType::LAMBAI)) {
  int line = previous().line;
  consume(TokenType::LPAREN, "'lambai' ke baad '(' lagao.");
  parseExpression();
  consume(TokenType::RPAREN, "'lambai(...)' mein ')' band karna bhool gaye.");
  emit(OpCode::OP_LEN, 0, line);
  return;
}

if (match(TokenType::JODO)) {
  int line = previous().line;
  consume(TokenType::LPAREN, "'jodo' ke baad '(' lagao.");
  parseExpression();
  consume(TokenType::COMMA, "'jodo(list, item)' mein ',' lagana zaroori hai.");
  parseExpression();
  consume(TokenType::RPAREN, "'jodo(...)' mein ')' band karna bhool gaye.");
  emit(OpCode::OP_APPEND, 0, line);
  return;
}

if (match(TokenType::LPAREN)) {
  parseExpression();
  consume(TokenType::RPAREN, "Bracket ')' band karna bhool gaye.");
  return;
}

throw std::runtime_error("Line " + std::to_string(peek().line) + ", Col " +
                         std::to_string(peek().column) + ": Yahan '" +
                         peek().lexeme +
                         "' samajh nahi aaya (unexpected token).");
}

} // namespace naag
