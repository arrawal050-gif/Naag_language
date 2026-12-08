#pragma once

#include <string>
#include <vector>

namespace naag {

enum class TokenType {
  // Keywords
  SHURU,
  KHATAM,
  MAAN_LO,
  DIKHA,
  PUCH,
  NUMBER,
  TEXT,
  SAHI,
  GALAT,
  KHALI,
  AND,
  OR,
  NOT,
  AGAR,
  TOH,
  NAHI_TO,
  WARNA,
  JAB_TAK,
  BAS_KAR,
  AGLA,
  KAAM,
  WAPAS,
  LAMBAI,
  JODO,
  LAO,
  HAR_EK,
  IN,
  TRY,
  PAKDO,
  RANDOM_NUM,
  BAR_BAR,
  RUKO,
  SAAF_KARO,
  SORT_KARO,

  // Operators
  PLUS,
  MINUS,
  STAR,
  STAR_STAR,
  SLASH,
  PERCENT,
  EQUAL_EQUAL,
  BANG_EQUAL,
  GREATER,
  LESS,
  GREATER_EQUAL,
  LESS_EQUAL,
  EQUAL,

  // Delimiters
  LPAREN,
  RPAREN,
  LBRACE,
  RBRACE,
  LBRACKET,
  RBRACKET,
  COMMA,
  COLON,
  ARROW,
  QUESTION,

  // Literals & Identifiers
  IDENTIFIER,
  STRING_LITERAL,
  NUMBER_LITERAL,

  // End of file
  END_OF_FILE
};

struct Token {
  TokenType type;
  std::string lexeme;
  int line;
  int column = 1;
};

class Lexer {
public:
  explicit Lexer(std::string source);
  std::vector<Token> tokenize();

private:
  std::string source_;
  size_t pos_ = 0;
  int line_ = 1;
  int column_ = 1;

  bool isAtEnd() const;
  char peek() const;
  char peekNext() const;
  char advance();
  void skipWhitespaceAndComments();
  Token scanString();
  Token scanNumber();
  Token scanIdentifierOrKeyword();
};

} // namespace naag
