#include "../../../Include/includes.h"
static Helper help;
static Struct st;

void Struct::ParseStructDeclaration(int& i) {
    StructNode = ASTnode::MakeNode(ASTnode::STRUCT_DECL, "");
    StructName = ASTnode::MakeNode(ASTnode::STRUCT_NAME, "");
    StructBody = ASTnode::MakeNode(ASTnode::STRUCT_BODY, "");

    if(!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input in struct declaration\n";
        return;
    } 
    if(!help.Universal(i, {false, false, true, "struct"})) {
        std::cerr << "Syntax Error: expected 'struct'\n";
        return;
    }
    ++i;

    if(!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input after 'struct'\n";
        return;
    }
    if(Lexer::tokens[static_cast<size_t> (i)].TokenType != Lexer::IDENTIFIER) {
        std::cerr << "Syntax Error: expected struct name\n";
        return;
    }
    StructName.Value = Lexer::tokens[static_cast<size_t> (i)].Value;
    ++i;

    if(!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input after struct name\n";
        return;
    }
    if(!help.Universal(i, {false, false, true, "["})) {
        std::cerr << "Syntax Error: missing '[' after struct name\n";
        return;
    }
    ++i;

    if(!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input in struct body\n";
        return;
    }
    st.StructBody = ASTnode::MakeNode(ASTnode::STRUCT_BODY, "");
    if (!st.ParseStructBody(i)) {
        std::cerr << "Syntax Error: invalid or unterminated struct body\n";
        return;
    }
    ++i;
    StructBody = st.StructBody;
    StructNode.Children.push_back(StructName);
    StructNode.Children.push_back(StructBody);
}

bool Struct::ParseStructBody(int& i) {
    while (i >= 0 && static_cast<size_t>(i) < Lexer::tokens.size() &&
           Lexer::tokens[static_cast<size_t>(i)].Value != "]") {
        const int previousIndex = i;
        const size_t previousChildCount = StructBody.Children.size();
        if(!help.Universal(i, {true, true, false, ""})) {
            std::cerr << "Syntax Error: unexpected end of input in struct body\n";
            return false;
        }
        st.ParseVariableDeclStruct(i);
        if (i <= previousIndex || StructBody.Children.size() == previousChildCount) {
            std::cerr << "Syntax Error: invalid struct member declaration\n";
            return false;
        }
    }
    return i >= 0 && static_cast<size_t>(i) < Lexer::tokens.size() &&
           Lexer::tokens[static_cast<size_t>(i)].Value == "]";
}
void Struct::ParseVariableDeclStruct(int& i) {
    VariableDeclStruct = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");

    if (!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input in struct member\n";
        return;
    }
    if(!help.Universal(i, {false, false, true, "var"})) {
        std::cerr << "Syntax Error: expected 'var' in struct member\n";
        return;
    }
    ++i;
    //END
    if (!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input after 'var' in struct member\n";
        return;
    }
    if (!help.Universal(i, {false, false, true, "auto"}) &&
        !help.Universal(i, {false, false, true, "int"}) &&
    !help.Universal(i, {false, false, true, "double"}) &&
        !help.Universal(i, {false, false, true, "bool"}) &&
        !help.Universal(i, {false, false, true, "string"}) &&
        !help.Universal(i, {false, false, true, "char"})) {
        std::cerr << "Syntax Error: expected member type in struct\n";
        return;
    }
    const std::string typeValue = Lexer::tokens[static_cast<size_t>(i)].Value;
    VariableDeclStruct.Type = ASTnode::DATA_TYPES;
    VariableDeclStruct.Children.push_back(
        ASTnode::MakeNode(ASTnode::DATA_TYPES, typeValue));
    ++i;
    // END
    if (!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input after struct member type\n";
        return;
    }
    if(Lexer::tokens[static_cast<size_t> (i)].TokenType != Lexer::IDENTIFIER) {
        std::cerr << "Syntax Error: expected struct member name\n";
        return;
    }
    VariableDeclStruct.Value = Lexer::tokens[static_cast<size_t> (i)].Value;
    ++i;
    //end
    if (!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input after struct member name\n";
        return;
    }

    if(!help.Universal(i, {true, true, true, ";"})) {
        std::cerr << "Syntax Error: missing ';' after struct member\n";
        return;
    }
    ++i;
    StructBody.Children.push_back(VariableDeclStruct);
    //END
}