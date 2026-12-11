#pragma once
#include <iostream>
#include <string>
#include <vector>

class Lexer
{
  public:
    enum Token
    {

        KEYWORD,
        IDENTIFIER,

        SYMBOLS,
        STRING,
        INT,
        CHAR,
        BOOL,
        AUTO,
        DOUBLE,
        VOID,
    };
    struct Tokens
    {
        Token TokenType;
        std::string Value;
        std::string SourceFile;
        size_t Line = 1;
        size_t Column = 1;
    };

    inline static std::vector<std::string> Symbol{"->", "<", ">", "==", "=",  "!=", ">=", "<=", "[",
                                                  "]", "(", ")",  "||", "!",  "&&", ";", "++", "--",
                                                  "+=", "-=", "*=", "/=", "%=", "+", "-", "*", "/", "%",
                                                  "\"\"", ",", ".", ":", "~"};
    inline static std::vector<std::string> Keywords{
        "fn",   "if",   "else", "for",    "while", "match", "case", "break", "continue", "const", "global", "var",  "auto",  "return",   "import", "else if",
        "class", "public", "private"};
    inline static std::vector<Tokens> tokens;
    inline static std::string CurrentFile;
    inline static size_t CurrentLine = 1;
    inline static size_t CurrentColumn = 1;

  public:
    static void AddToken(Token type, const std::string& value)
    {
        tokens.push_back({type, value, CurrentFile, CurrentLine, CurrentColumn});
    }

    void lexer(const std::string &input, size_t &i);
    void keywords(const std::string &input, size_t &i);
    void Symbols(const std::string &input, size_t &i);
    void ParseString(const std::string &input, size_t &i);
    void ParseInt(const std::string &input, size_t &i);
    void ParseDouble(const std::string &input, size_t &i);
    void ParseChar(const std::string &input, size_t &i);
    void ParseBool(const std::string &input, size_t &i);
};
