#include "../../Include/includes.h"

namespace
{
void AdvanceLocation(const std::string& input, size_t start, size_t end)
{
    for (size_t index = start; index < end; ++index)
    {
        if (input[index] == '\n')
        {
            ++Lexer::CurrentLine;
            Lexer::CurrentColumn = 1;
        }
        else
        {
            ++Lexer::CurrentColumn;
        }
    }
}
}

static Lexer c;
void Lexer::lexer(const std::string &input, size_t &i)
{
    CurrentLine = 1;
    CurrentColumn = 1;
    char currentSchar;

    if (i > input.size())
    {
        std::cerr << "Lexer Failed: unexpected end of input\n";
        return;
    }

    while (i < input.size())
    {
        currentSchar = input[i];

        if (std::isspace(static_cast<unsigned char>(currentSchar)))
        {
            if (currentSchar == '\n')
            {
                ++CurrentLine;
                CurrentColumn = 1;
            }
            else
            {
                ++CurrentColumn;
            }
            ++i;
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(currentSchar)))
        {
            const size_t previousIndex = i;
            c.ParseDouble(input, i);
            if (i == previousIndex)
            {
                c.ParseInt(input, i);
            }
            AdvanceLocation(input, previousIndex, i);
            continue;
        }
        if (std::isalnum(static_cast<unsigned char>(currentSchar)) || currentSchar == '_')
        {
            const size_t previousIndex = i;
            c.keywords(input, i);
            AdvanceLocation(input, previousIndex, i);
            continue;
        }

        if (currentSchar == '"')
        {
            const size_t previousIndex = i;
            c.ParseString(input, i);
            AdvanceLocation(input, previousIndex, i);
            continue;
        }

        size_t previousIndex = i;
        c.Symbols(input, i);
        if (i != previousIndex)
        {
            AdvanceLocation(input, previousIndex, i);
            continue;
        }
        if (currentSchar == '\'')
        {
            c.ParseChar(input, i);
            AdvanceLocation(input, previousIndex, i);
        }
        else
        {
            std::cerr << "Lexer Error: unexpected character at "
                      << CurrentLine << ':' << CurrentColumn << '\n';
            ++i;
            AdvanceLocation(input, previousIndex, i);
        }
    }
}