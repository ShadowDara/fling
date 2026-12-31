// lexer.cpp

#include "lexer.hpp"

namespace fling
{
    namespace lexer
    {
        // Debug Printing
        std::string tokenTypeToString(TokenType type)
        {
            switch (type)
            {
            case TokenType::Number:
            {
                return "Number";
            }
            case TokenType::Integer:
            {
                return "Integer";
            }
            case TokenType::Float:
            {
                return "Float";
            }
                return "Identifier";
            case TokenType::Equals:
            {
                return "Equals";
            }
            case TokenType::OpenParen:
            {
                return "OpenParen";
            }
            case TokenType::CloseParen:
            {
                return "CloseParen";
            }
            case TokenType::BinaryOperator:
            {
                return "BinaryOperator";
            }
            case TokenType::Let:
            {
                return "Let";
            }
            case TokenType::If:
            {
                return "If";
            }
            case TokenType::Else:
            {
                return "Else";
            }
            case TokenType::While:
            {
                return "While";
            }
            case fling::lexer::TokenType::Eof:
            {
                return "EndOfFile";
            }
            default:
            {
                return "Unknown";
            }
            }
        }

        std::ostream& operator<<(std::ostream& os, const Token& token)
        {
            os << "Token(type=\"" << tokenTypeToString(token.type) << "\", value=\"" << token.value
               << "\") Line: " << token.line << " Column: " << token.column;
            return os;
        }

        // peek function
        bool match(const std::vector<char>& src, size_t i, char expected)
        {
            return i < src.size() && src[i] == expected;
        }

        bool isAlphaNumeric(char c)
        {
            return std::isalnum(static_cast<unsigned char>(c));
        }

        // Check if string is alphabetic
        bool isAlpha(const std::string& src)
        {
            for (char c : src)
            {
                if (!std::isalpha(static_cast<unsigned char>(c)))
                {
                    return false;
                }
            }
            return true;
        }

        // Overload: Check if single char is alpha
        bool isAlpha(char c)
        {
            return std::isalpha(static_cast<unsigned char>(c));
        }

        // Check if string is integer
        bool isInt(const std::string& str)
        {
            if (str.empty())
            {
                return false;
            }
            for (char c : str)
            {
                if (!std::isdigit(static_cast<unsigned char>(c)))
                {
                    return false;
                }
            }
            return true;
        }

        // Function to check if a character is an integer
        bool isInt(char c)
        {
            return std::isdigit(static_cast<unsigned char>(c));
        }

        // Check for Newline
        bool isNewline(char c)
        {
            return c == '\n' || c == '\r';
        }

        // Whitespace check
        bool isSkippable(char c)
        {
            return c == ' ' || c == '\t';
        }

        // Token-Erzeuger
        Token token(const std::string& value, TokenType type, int line, int column)
        {
            return Token{value, type, line, column};
        }

        /*
         * a list of Keywords and Identifiers for the Language
         */
        std::unordered_map<std::string, TokenType> KEYWORDS = {{"let", TokenType::Let},
                                                               {"const", TokenType::Const},
                                                               {"fn", TokenType::Fn},
                                                               {"if", TokenType::If},
                                                               {"else", TokenType::Else},
                                                               {"while", TokenType::While},
                                                               {"for", TokenType::For},
                                                               {"private", TokenType::Private},
                                                               {"protected", TokenType::Protected},
                                                               {"class", TokenType::Class}};

        // Tokenizer
        std::vector<Token> tokenize(const std::string& sourceCode)
        {
            std::vector<Token> tokens;
            std::vector<char> src(sourceCode.begin(), sourceCode.end());

            int line = 1;
            int column = 1;

            // int loopstart = 0;

            // Skip # for shebangs on linux, but skip it everywhere
            // if (src[0] == '#')
            //{
            //    loopstart++;
            //}

            // INFO
            // THIS IS NOT REQUIRED BECAUSE EVERY LINE WHICH STARTS
            // WITH A # IS A COMMENT IN FLING

            for (size_t i = 0; i < src.size();)
            {
                char current = src[i];

                column++;

                if (isNewline(current))
                {
                    column = 1;
                    line++;
                    i++;
                    continue;
                }

                if (isSkippable(current))
                {
                    i++;
                    continue;
                }

                switch (current)
                {

                // Opening Parenthesis
                case '(':
                    tokens.push_back(token("(", TokenType::OpenParen, line, column));
                    i++;
                    break;

                // Closing Parenthesis
                case ')':
                    tokens.push_back(token(")", TokenType::CloseParen, line, column));
                    i++;
                    break;

                // Opening Curly Brace
                case '{':
                    tokens.push_back(token("{", TokenType::OpenCurlyBrace, line, column));
                    i++;
                    break;

                // Closing Curly Brace
                case '}':
                    tokens.push_back(token("}", TokenType::CloseCurlyBrace, line, column));
                    i++;
                    break;

                // Opening Squared Brace
                case '[':
                    tokens.push_back(token("[", TokenType::OpenSquaredBrace, line, column));
                    i++;
                    break;

                    // Closing Squared Brace
                case ']':
                    tokens.push_back(token("]", TokenType::CloseSquaredBrace, line, column));
                    i++;
                    break;

                // Addition Operator
                case '+':
                    // += Operator
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        tokens.push_back(token("+=", TokenType::CompundEquals, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token(std::string(1, current), TokenType::BinaryOperator,
                                               line, column));
                        i++;
                    }
                    break;

                // Subtraction Operator
                case '-':
                    // -= Operator
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        tokens.push_back(token("-=", TokenType::CompundEquals, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token(std::string(1, current), TokenType::BinaryOperator,
                                               line, column));
                        i++;
                    }
                    break;

                // Multiplication Operator
                case '*':
                    // *= Operator
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        tokens.push_back(token("*=", TokenType::CompundEquals, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token(std::string(1, current), TokenType::BinaryOperator,
                                               line, column));
                        i++;
                    }
                    break;

                // # for Comments
                case '#':
                {
                    // Kommentar erkennen

                    // Skip "#"
                    i++;

                    // Alles bis Zeilenende überspringen
                    while (i < src.size() && !isNewline(src[i]))
                    {
                        i++;
                    }

                    break; // nichts tokenizen!
                }

                // Division Operator
                case '/':
                {
                    // Kommentar erkennen
                    if (i + 1 < src.size() && src[i + 1] == '/')
                    {
                        // Skip "//"
                        i += 2;

                        // Alles bis Zeilenende überspringen
                        while (i < src.size() && !isNewline(src[i]))
                        {
                            i++;
                        }

                        break; // nichts tokenizen!
                    }

                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        // /= Operator
                        tokens.push_back(token("/=", TokenType::CompundEquals, line, column));
                        i += 2;
                    }
                    else
                    {
                        // Normaler Division-Operator
                        tokens.push_back(token("/", TokenType::BinaryOperator, line, column));
                        i++;
                    }
                    break;
                }

                // Modulo Operator
                case '%':
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        // %= Operator
                        tokens.push_back(token("%=", TokenType::CompundEquals, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token(std::string(1, current), TokenType::BinaryOperator,
                                               line, column));
                        i++;
                    }
                    break;

                // Smaller
                case '<':
                {
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        tokens.push_back(token("<=", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token("<", TokenType::BinaryOperator, line, column));
                        i++;
                    }
                    break;
                }

                // Bigger
                case '>':
                {
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        tokens.push_back(token(">=", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token(">", TokenType::BinaryOperator, line, column));
                        i++;
                    }
                    break;
                }

                // Assignment Operator
                case '=':
                {
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        tokens.push_back(token("==", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else if (i + 1 < src.size() && src[i + 1] == '<')
                    {
                        tokens.push_back(token("=<", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else if (i + 1 < src.size() && src[i + 1] == '>')
                    {
                        tokens.push_back(token("=>", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token("=", TokenType::Equals, line, column));
                        i++;
                    }
                    break;
                }

                case '!':
                {
                    if (i + 1 < src.size() && src[i + 1] == '=')
                    {
                        tokens.push_back(token("!=", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else
                    {
                        tokens.push_back(token("!", TokenType::BinaryOperator, line, column));
                        i++;
                    }
                    break;
                }

                case '&':
                {
                    if (i + 1 < src.size() && src[i + 1] == '&')
                    {
                        tokens.push_back(token("&&", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else
                    {
                        std::cerr << "Unexpected '&'\n";
                        i++;
                    }
                    break;
                }

                case '|':
                {
                    if (i + 1 < src.size() && src[i + 1] == '|')
                    {
                        tokens.push_back(token("||", TokenType::BinaryOperator, line, column));
                        i += 2;
                    }
                    else
                    {
                        std::cerr << "Unexpected '|'\n";
                        i++;
                    }
                    break;
                }

                // Comma
                case ',':
                    tokens.push_back(token(",", TokenType::Comma, line, column));
                    i++;
                    break;

                // Dot
                case '.':
                    tokens.push_back(token(".", TokenType::Dot, line, column));
                    i++;
                    break;

                // Colon
                case ':':
                    tokens.push_back(token(":", TokenType::Colon, line, column));
                    i++;
                    break;

                // Semicolon
                case ';':
                    tokens.push_back(token(";", TokenType::Semicolon, line, column));
                    i++;
                    break;

                // String Literal
                case '"':
                {
                    std::string str = "";
                    i++; // Skip opening quote
                    while (i < src.size() && src[i] != '"')
                    {
                        if (src[i] == '\\' && i + 1 < src.size())
                        {
                            char escaped = src[i + 1];
                            i += 2;
                            column += 2;
                            switch (escaped)
                            {
                            case '"':
                                str += '"';
                                break;
                            case '\\':
                                str += '\\';
                                break;
                            case 'n':
                                str += '\n';
                                break;
                            case 'r':
                                str += '\r';
                                break;
                            case 't':
                                str += '\t';
                                break;
                            default:
                                str += escaped;
                                break;
                            }
                        }
                        else
                        {
                            str += src[i];
                            i++;
                            column++;
                        }
                    }
                    if (i < src.size())
                    {
                        i++; // Skip closing quote
                        column++;
                    }
                    tokens.push_back(token(str, TokenType::String, line, column));
                    break;
                }

                default:
                    // Zahl aufbauen
                    if (isInt(current))
                    {
                        std::string num;
                        while (i < src.size() && isInt(src[i]))
                        {
                            num += src[i];
                            i++;
                        }

                        bool isFloat = false;
                        if (i < src.size() && src[i] == '.')
                        {
                            isFloat = true;
                            num += src[i++];
                            while (i < src.size() && isInt(src[i]))
                            {
                                num += src[i++];
                            }
                        }

                        if (i < src.size() && (src[i] == 'e' || src[i] == 'E'))
                        {
                            isFloat = true;
                            num += src[i++];
                            if (i < src.size() && (src[i] == '+' || src[i] == '-'))
                            {
                                num += src[i++];
                            }

                            const size_t exponentStart = i;
                            while (i < src.size() && isInt(src[i]))
                            {
                                num += src[i++];
                            }
                            if (i == exponentStart)
                            {
                                throw SyntaxError("Exponent erwartet", line, column);
                            }
                        }

                        if (i < src.size() && (src[i] == 'f' || src[i] == 'F'))
                        {
                            isFloat = true;
                            num += src[i++];
                        }

                        if (i < src.size() && (isAlphaNumeric(src[i]) || src[i] == '_'))
                        {
                            throw SyntaxError("Ungültige Zahl", line, column);
                        }

                        tokens.push_back(token(num, isFloat ? TokenType::Float : TokenType::Integer,
                                               line, column));
                    }

                    // Identifier aufbauen
                    else if (isAlpha(current) || current == '_')
                    {
                        std::string ident;

                        // erstes Zeichen MUSS Buchstabe sein
                        ident += current;
                        i++;

                        // danach Buchstaben, Zahlen oder Unterstriche
                        while (i < src.size() && (isAlphaNumeric(src[i]) || src[i] == '_'))
                        {
                            ident += src[i];
                            i++;
                        }

                        // Keyword check bleibt gleich
                        if (KEYWORDS.find(ident) != KEYWORDS.end())
                        {
                            tokens.push_back(token(ident, KEYWORDS[ident], line, column));
                        }
                        else
                        {
                            tokens.push_back(token(ident, TokenType::Identifier, line, column));
                        }
                    }

                    else
                    {
                        std::cout << "Unrecognized character in source: " << current
                                  << " ASCII: " << (int)current << std::endl;

                        // Return empty Vector
                        throw SyntaxError(std::string("Unbekanntes Zeichen: ") + current, line,
                                          column);
                    }

                    break;
                }
            }

            tokens.push_back(token("EndOfFile", TokenType::Eof, line, column));

            // // Debug Output
            // std::cout << "Debug Tokens:" << std::endl;
            // for (const auto &tok : tokens)
            // {
            //     std::cout << tok << std::endl;
            // }

            return tokens;
        }

    } // namespace lexer
} // namespace fling
