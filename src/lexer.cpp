#include "token.hpp"

#include <cctype>
#include <stdexcept>
#include <unordered_map>

namespace naag {

namespace {
const std::unordered_map<std::string, TokenType> kKeywords = {
    {"shuru", TokenType::SHURU},       {"khatam", TokenType::KHATAM},
    {"maan_lo", TokenType::MAAN_LO},   {"dikha", TokenType::DIKHA},
    {"dikhao", TokenType::DIKHA},      {"puch", TokenType::PUCH},
    {"pucho", TokenType::PUCH},        {"number", TokenType::NUMBER},
    {"text", TokenType::TEXT},         {"sahi", TokenType::SAHI},
    {"galat", TokenType::GALAT},       {"khali", TokenType::KHALI},
    {"and", TokenType::AND},           {"or", TokenType::OR},
    {"not", TokenType::NOT},           {"agar", TokenType::AGAR},
    {"toh", TokenType::TOH},           {"nahi_to", TokenType::NAHI_TO},
    {"warna", TokenType::WARNA},       {"jab_tak", TokenType::JAB_TAK},
    {"bas_kar", TokenType::BAS_KAR},   {"rok_do", TokenType::BAS_KAR},
    {"agla", TokenType::AGLA},         {"aage_badho", TokenType::AGLA},
    {"kaam", TokenType::KAAM},         {"wapas", TokenType::WAPAS},
    {"lambai", TokenType::LAMBAI},     {"jodo", TokenType::JODO},
    {"lao", TokenType::LAO},           {"har_ek", TokenType::HAR_EK},
    {"in", TokenType::IN},             {"try", TokenType::TRY},
    {"koshish", TokenType::TRY},       {"pakdo", TokenType::PAKDO},
    {"random_num", TokenType::RANDOM_NUM}, {"bar_bar", TokenType::BAR_BAR},
    {"repeat", TokenType::BAR_BAR},    {"ruko", TokenType::RUKO},
    {"saaf_karo", TokenType::SAAF_KARO}, {"sort_karo", TokenType::SORT_KARO}};
} // namespace

Lexer::Lexer(std::string source) : source_(std::move(source)) {
  if (source_.size() >= 3 && static_cast<unsigned char>(source_[0]) == 0xEF &&
      static_cast<unsigned char>(source_[1]) == 0xBB &&
      static_cast<unsigned char>(source_[2]) == 0xBF) {
    pos_ = 3;
  }
}

bool Lexer::isAtEnd() const { return pos_ >= source_.size(); }

char Lexer::peek() const {
  if (isAtEnd())
    return '\0';
  return source_[pos_];
}

char Lexer::peekNext() const {
  if (pos_ + 1 >= source_.size())
    return '\0';
  return source_[pos_ + 1];
}

char Lexer::advance() {
  char c = source_[pos_++];
  if (c == '\n') {
    ++line_;
    column_ = 1;
  } else {
    ++column_;
  }
  return c;
}

void Lexer::skipWhitespaceAndComments() {
  while (!isAtEnd()) {
    char c = peek();
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      advance();
    } else if (c == '/' && peekNext() == '/') {
      while (!isAtEnd() && peek() != '\n') {
        advance();
      }
    } else {
      break;
    }
  }
}

Token Lexer::scanString() {
  int startLine = line_;
  int startCol = column_;
  advance(); // consume opening '"'
  std::string value;

  while (!isAtEnd() && peek() != '"') {
    char c = advance();
    if (c == '\\') {
      if (isAtEnd()) {
        throw std::runtime_error("Line " + std::to_string(startLine) +
                                 ", Col " + std::to_string(startCol) +
                                 ": Arre yaar! String literal adhoora reh gaya "
                                 "(unterminated escape).");
      }
      char esc = advance();
      switch (esc) {
      case 'n':
        value.push_back('\n');
        break;
      case 't':
        value.push_back('\t');
        break;
      case 'r':
        value.push_back('\r');
        break;
      case '0':
        value.push_back('\0');
        break;
      case '\\':
        value.push_back('\\');
        break;
      case '"':
        value.push_back('"');
        break;
      default:
        value.push_back(esc);
        break;
      }
    } else {
      value.push_back(c);
    }
  }

  if (isAtEnd()) {
    throw std::runtime_error(
        "Line " + std::to_string(startLine) + ", Col " +
        std::to_string(startCol) +
        ": Arre yaar! String band karna bhool gaye (missing closing '\"').");
  }

  advance(); // consume closing '"'
  return Token{TokenType::STRING_LITERAL, std::move(value), startLine, startCol};
}

Token Lexer::scanNumber() {
  int startLine = line_;
  int startCol = column_;
  std::string numStr;
  bool hasDot = false;

  while (!isAtEnd()) {
    char c = peek();
    if (std::isdigit(static_cast<unsigned char>(c))) {
      numStr.push_back(advance());
    } else if (c == '.' && !hasDot &&
               std::isdigit(static_cast<unsigned char>(peekNext()))) {
      hasDot = true;
      numStr.push_back(advance());
    } else {
      break;
    }
  }

  // Optional scientific notation: e.g. 1e5, 2.5e-3, 1E+4
  if (!isAtEnd() && (peek() == 'e' || peek() == 'E')) {
    char next = peekNext();
    bool hasSign = (next == '+' || next == '-');
    size_t expDigitPos = pos_ + (hasSign ? 2 : 1);
    if (expDigitPos < source_.size() &&
        std::isdigit(static_cast<unsigned char>(source_[expDigitPos]))) {
      numStr.push_back(advance()); // 'e' or 'E'
      if (hasSign) {
        numStr.push_back(advance()); // '+' or '-'
      }
      while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
        numStr.push_back(advance());
      }
    }
  }

  return Token{TokenType::NUMBER_LITERAL, std::move(numStr), startLine, startCol};
}

Token Lexer::scanIdentifierOrKeyword() {
  int startLine = line_;
  int startCol = column_;
  std::string ident;

  while (!isAtEnd()) {
    char c = peek();
    if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
      ident.push_back(advance());
    } else {
      break;
    }
  }

  auto it = kKeywords.find(ident);
  if (it != kKeywords.end()) {
    return Token{it->second, std::move(ident), startLine, startCol};
  }
  return Token{TokenType::IDENTIFIER, std::move(ident), startLine, startCol};
}

std::vector<Token> Lexer::tokenize() {
  std::vector<Token> tokens;

  while (true) {
    skipWhitespaceAndComments();
    if (isAtEnd()) {
      tokens.push_back(Token{TokenType::END_OF_FILE, "", line_, column_});
      break;
    }

    int currentLine = line_;
    int currentCol = column_;
    char c = peek();

    if (c == '"') {
      tokens.push_back(scanString());
      continue;
    }
    if (std::isdigit(static_cast<unsigned char>(c))) {
      tokens.push_back(scanNumber());
      continue;
    }
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
      tokens.push_back(scanIdentifierOrKeyword());
      continue;
    }

    advance();
    switch (c) {
    case '+':
      tokens.push_back(Token{TokenType::PLUS, "+", currentLine, currentCol});
      break;
    case '-':
      if (peek() == '>') {
        advance();
        tokens.push_back(Token{TokenType::ARROW, "->", currentLine, currentCol});
      } else {
        tokens.push_back(Token{TokenType::MINUS, "-", currentLine, currentCol});
      }
      break;
    case '*':
      if (peek() == '*') {
        advance();
        tokens.push_back(Token{TokenType::STAR_STAR, "**", currentLine, currentCol});
      } else {
        tokens.push_back(Token{TokenType::STAR, "*", currentLine, currentCol});
      }
      break;
    case '/':
      tokens.push_back(Token{TokenType::SLASH, "/", currentLine, currentCol});
      break;
    case '%':
      tokens.push_back(Token{TokenType::PERCENT, "%", currentLine, currentCol});
      break;
    case '(':
      tokens.push_back(Token{TokenType::LPAREN, "(", currentLine, currentCol});
      break;
    case ')':
      tokens.push_back(Token{TokenType::RPAREN, ")", currentLine, currentCol});
      break;
    case '{':
      tokens.push_back(Token{TokenType::LBRACE, "{", currentLine, currentCol});
      break;
    case '}':
      tokens.push_back(Token{TokenType::RBRACE, "}", currentLine, currentCol});
      break;
    case '[':
      tokens.push_back(Token{TokenType::LBRACKET, "[", currentLine, currentCol});
      break;
    case ']':
      tokens.push_back(Token{TokenType::RBRACKET, "]", currentLine, currentCol});
      break;
    case ',':
      tokens.push_back(Token{TokenType::COMMA, ",", currentLine, currentCol});
      break;
    case ':':
      tokens.push_back(Token{TokenType::COLON, ":", currentLine, currentCol});
      break;
    case '?':
      tokens.push_back(Token{TokenType::QUESTION, "?", currentLine, currentCol});
      break;
    case '=':
      if (peek() == '=') {
        advance();
        tokens.push_back(Token{TokenType::EQUAL_EQUAL, "==", currentLine, currentCol});
      } else {
        tokens.push_back(Token{TokenType::EQUAL, "=", currentLine, currentCol});
      }
      break;
    case '!':
      if (peek() == '=') {
        advance();
        tokens.push_back(Token{TokenType::BANG_EQUAL, "!=", currentLine, currentCol});
      } else {
        throw std::runtime_error("Line " + std::to_string(currentLine) +
                                 ", Col " + std::to_string(currentCol) +
                                 ": Samajh nahi aaya '!' — kya aap 'not' ya "
                                 "'!=' likhna chahte the?");
      }
      break;
    case '>':
      if (peek() == '=') {
        advance();
        tokens.push_back(Token{TokenType::GREATER_EQUAL, ">=", currentLine, currentCol});
      } else {
        tokens.push_back(Token{TokenType::GREATER, ">", currentLine, currentCol});
      }
      break;
    case '<':
      if (peek() == '=') {
        advance();
        tokens.push_back(Token{TokenType::LESS_EQUAL, "<=", currentLine, currentCol});
      } else {
        tokens.push_back(Token{TokenType::LESS, "<", currentLine, currentCol});
      }
      break;
    default:
      throw std::runtime_error("Line " + std::to_string(currentLine) +
                               ", Col " + std::to_string(currentCol) +
                               ": Anjaan character mila: '" +
                               std::string(1, c) + "'");
    }
  }

  return tokens;
}

} // namespace naag
