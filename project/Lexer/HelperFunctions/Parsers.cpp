#include "../../Include/includes.h"

void Lexer::ParseString(const std::string &input, size_t &i)
{
    if (i >= input.size() || input[i] != '"')
    {
        std::cerr << "Lexer Failed: expected string literal\n";
        return;
    }

    ++i;
    std::string value;
    while (i < input.size() && input[i] != '"')
    {
        char character = input[i++];
        if (character == '\\')
        {
            if (i >= input.size())
            {
                std::cerr << "Lexer Failed: unterminated string escape\n";
                return;
            }
            switch (input[i++])
            {
            case 'n': character = '\n'; break;
            case 'r': character = '\r'; break;
            case 't': character = '\t'; break;
            case '0': character = '\0'; break;
            case '\\': character = '\\'; break;
            case '"': character = '"'; break;
            case '\'': character = '\''; break;
            default:
                std::cerr << "Lexer Failed: invalid string escape\n";
                return;
            }
        }
        value += character;
    }

    if (i >= input.size())
    {
        std::cerr << "Lexer Failed: unterminated string\n";
        return;
    }

    Lexer::AddToken(Lexer::STRING, value);
    ++i;
}

void Lexer::ParseInt(const std::string &input, size_t &i)
{
    if (i >= input.size() || !std::isdigit(static_cast<unsigned char>(input[i])))
    {
        std::cerr << "Lexer Failed: expected integer\n";
        return;
    }

    const size_t start = i;

    while (i < input.size() && std::isdigit(static_cast<unsigned char>(input[i])))
    {
        ++i;
    }

    Lexer::AddToken(Lexer::INT, input.substr(start, i - start));
}

void Lexer::ParseDouble(const std::string &input, size_t &i)
{
    if (i >= input.size() || !std::isdigit(static_cast<unsigned char>(input[i])))
    {
        std::cerr << "Lexer Failed: expected double\n";
        return;
    }

    size_t end = i;
    while (end < input.size() && std::isdigit(static_cast<unsigned char>(input[end])))
    {
        ++end;
    }

    if (end >= input.size() || input[end] != '.' ||
        end + 1 >= input.size() ||
        !std::isdigit(static_cast<unsigned char>(input[end + 1])))
    {
        return;
    }

    ++end;
    while (end < input.size() && std::isdigit(static_cast<unsigned char>(input[end])))
    {
        ++end;
    }

    Lexer::AddToken(Lexer::DOUBLE, input.substr(i, end - i));
    i = end;
}

void Lexer::ParseChar(const std::string &input, size_t &i)
{
    if (i >= input.size() || input[i] != '\'')
    {
        std::cerr << "Lexer Failed: expected char literal\n";
        return;
    }

    ++i;

    if (i >= input.size())
    {
        std::cerr << "Lexer Failed: unterminated char literal\n";
        return;
    }

    char ch = input[i++];
    if (ch == '\\')
    {
        if (i >= input.size())
        {
            std::cerr << "Lexer Failed: unterminated char escape\n";
            return;
        }
        switch (input[i++])
        {
        case 'n': ch = '\n'; break;
        case 'r': ch = '\r'; break;
        case 't': ch = '\t'; break;
        case '0': ch = '\0'; break;
        case '\\': ch = '\\'; break;
        case '\'': ch = '\''; break;
        case '"': ch = '"'; break;
        default:
            std::cerr << "Lexer Failed: invalid char escape\n";
            return;
        }
    }

    if (i < input.size() && input[i] == '\'')
    {
        Lexer::AddToken(Lexer::CHAR, std::string(1, ch));
        ++i;
    }
}

void Lexer::ParseBool(const std::string &input, size_t &i)
{
    if (i >= input.size())
    {
        std::cerr << "Lexer Failed: unterminated bool literal\n";
        return;
    }

    const size_t start = i;

    while (i < input.size() && std::isalpha(static_cast<unsigned char>(input[i])))
    {
        ++i;
    }

    const std::string currentWord = input.substr(start, i - start);
    if (currentWord == "true" || currentWord == "false")
    {
        Lexer::AddToken(Lexer::BOOL, currentWord);
    }
}