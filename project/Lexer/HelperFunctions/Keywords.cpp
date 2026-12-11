#include "../../Include/includes.h"

void Lexer::keywords(const std::string &input, size_t &i)
{
    if (i >= input.size())
    {
        std::cerr << "Lexer Failed: unexpected end of input\n";
        return;
    }
    const size_t start = i;
    while (i < input.size() && (std::isalnum(static_cast<unsigned char>(input[i])) || input[i] == '_'))
    {
        ++i;
    }
    const std::string currentWord = input.substr(start, i - start);

    if (!currentWord.empty())
    {
        if (currentWord == "int")
        {
            Lexer::AddToken(Lexer::INT, currentWord);
        }
        else if (currentWord == "double")
        {
            Lexer::AddToken(Lexer::DOUBLE, currentWord);
        }
        else if (currentWord == "bool")
        {
            Lexer::AddToken(Lexer::BOOL, currentWord);
        }
        else if (currentWord == "char")
        {
            Lexer::AddToken(Lexer::CHAR, currentWord);
        }
        else if (currentWord == "void")
        {
            Lexer::AddToken(Lexer::VOID, currentWord);
        }
        else if (currentWord == "string")
        {
            Lexer::AddToken(Lexer::STRING, currentWord);
        }
        else if (currentWord == "auto")
        {
            Lexer::AddToken(Lexer::AUTO, currentWord);
        }
        else if (currentWord == "true" || currentWord == "false")
        {
            Lexer::AddToken(Lexer::BOOL, currentWord);
        }
        else if (std::find(Keywords.begin(), Keywords.end(), currentWord) != Keywords.end())
        {
            Lexer::AddToken(KEYWORD, currentWord);
        }
        else
        {
            Lexer::AddToken(Lexer::IDENTIFIER, currentWord);
        }
    }
}