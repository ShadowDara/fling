// parser.cpp

#include "parser.hpp"
#include "errors.hpp"
#include "frontend/ast.hpp"
#include "lexer.hpp"
#include <memory>
#include <stdexcept>

using namespace std;
using namespace fling;

namespace fling
{
    namespace parser
    {
        // match the namespace in the header

        // Implementation of Parser member functions

        // Function to check if end of file is reached
        bool Parser::not_eof()
        {
            return tokenIndex < tokens.size() && tokens[tokenIndex].type != lexer::TokenType::Eof;
        }

        // Function to get the current token
        const fling::lexer::Token& Parser::at()
        {
            return this->tokens[this->tokenIndex];
        }

        // Function to get the current token and remove it from the List
        const fling::lexer::Token& Parser::eat()
        {
            return this->tokens[this->tokenIndex++];
        }

        // Function to expect a specific Token Type
        fling::lexer::Token Parser::expect(fling::lexer::TokenType type, const std::string& context)
        {
            const lexer::Token& tk = at();

            if (tk.type != type)
            {
                std::cerr << "\n=== PARSER ERROR ===\n";

                std::cerr << "Context: " << context << "\n";

                std::cerr << "Expected: " << tokenTypeToString(type) << " ASCII: "
                          << (tokenTypeToString(type).empty() ? 0 : int(tokenTypeToString(type)[0]))
                          << "\n";

                std::cerr << "Found: " << tokenTypeToString(tk.type) << " (\"" << tk.value
                          << "\") ASCII: ";
                for (char c : tk.value)
                {
                    std::cerr << int(c) << " ";
                }
                std::cerr << "\n";

                std::cerr << "Location: line " << tk.line << ", column " << tk.column << "\n";

                std::cerr << "====================\n";

                throw SyntaxError(context + " (erwartet: " + tokenTypeToString(type) +
                                      ", gefunden: \"" + tk.value + "\")",
                                  tk.line, tk.column);
            }

            return eat();
        }

        // Funktion to parse a Statement
        std::unique_ptr<fling::ast::Stmt> Parser::parse_stmt()
        {
            switch (this->at().type)
            {
                // Let
            case (lexer::TokenType::Let):
            {
                return parse_var_declaration();
            }

            // Const
            case (lexer::TokenType::Const):
            {
                return parse_var_declaration();
            }

            // If
            case (lexer::TokenType::If):
            {
                return parse_if_statement();
            }

            // While
            case (lexer::TokenType::While):
            {
                return parse_while_statement();
            }

            // For
            case (lexer::TokenType::For):
            {
                return parse_for_statement();
            }

            // Function
            case (lexer::TokenType::Fn):
            {
                return parse_fn_declaration();
            }

            // Skip semicolon;
            case fling::lexer::TokenType::Semicolon:
            {
                // remove semicolon
                this->eat();
                return nullptr;
            }

            // Default
            default:
            { // For now, we only parse expressions (identifiers / literals)
                // and wrap them as statements.
                return parse_expr();
            }
            }
        }

        // Parse a block of statements inside {...}
        std::unique_ptr<fling::ast::Stmt> Parser::parse_stmt_block()
        {
            auto block = std::make_unique<fling::ast::Program>();

            while (this->at().type != lexer::TokenType::CloseCurlyBrace &&
                   this->at().type != lexer::TokenType::Eof)
            {
                auto stmt = this->parse_stmt();
                if (stmt)
                {
                    block->body.push_back(std::move(stmt));
                }
            }

            this->expect(lexer::TokenType::CloseCurlyBrace,
                         "Block muss mit '}' geschlossen werden");

            return block;
        }

        // Parse if statement: if <expr> { ... } [else { ... }]
        std::unique_ptr<fling::ast::Stmt> Parser::parse_if_statement()
        {
            this->eat(); // eat 'if'
            // Parse condition (alles bis zur nächsten öffnenden Klammer)
            auto condition = this->parse_expr();
            this->expect(lexer::TokenType::OpenCurlyBrace, "Erwarte '{' nach if-Bedingung");
            auto thenBranch = this->parse_stmt_block();

            std::unique_ptr<fling::ast::Stmt> elseBranch = nullptr;
            if (this->at().type == lexer::TokenType::Else)
            {
                this->eat(); // eat 'else'
                this->expect(lexer::TokenType::OpenCurlyBrace, "Erwarte '{' nach else");
                elseBranch = this->parse_stmt_block();
            }

            auto node = std::make_unique<fling::ast::IfStatement>();
            node->condition = std::move(condition);
            node->thenBranch = std::move(thenBranch);
            node->elseBranch = std::move(elseBranch);
            return node;
        }

        // Parse While Statement
        std::unique_ptr<fling::ast::Stmt> Parser::parse_while_statement()
        {
            this->eat(); // eat 'while'

            // condition
            auto condition = this->parse_expr();

            // body
            this->expect(lexer::TokenType::OpenCurlyBrace, "Expected '{' after while condition");

            auto body = this->parse_stmt_block();

            auto node = std::make_unique<fling::ast::WhileStatement>();
            node->condition = std::move(condition);
            node->body = std::move(body);

            return node;
        }

        // Parser for statement
        std::unique_ptr<fling::ast::Stmt> Parser::parse_for_statement()
        {
            this->eat(); // eat 'for'

            this->expect(lexer::TokenType::OpenParen, "Expected '(' after for statement");

            bool constant = false;
            if (this->at().type == lexer::TokenType::Const)
            {
                constant = true;
                this->eat();
            }

            auto variableName = this->expect(lexer::TokenType::Identifier,
                                             "Expected identifier for for-loop variable")
                                    .value;

            this->expect(lexer::TokenType::Colon,
                         "Expected ':' after for-loop variable");

            auto iterable = this->parse_expr();
            this->expect(lexer::TokenType::CloseParen,
                         "Expected ')' after for-loop header");

            this->expect(lexer::TokenType::OpenCurlyBrace,
                         "Expected '{' after for-loop header");
            auto body = this->parse_stmt_block();

            auto node = std::make_unique<fling::ast::ForStatement>();
            node->variable = std::make_unique<ast::Identifier>(variableName);
            node->iterable = std::move(iterable);
            node->body = std::move(body);
            node->constant = constant;

            return node;
        }

        // Function to parse a Function Declaration
        std::unique_ptr<fling::ast::Stmt> Parser::parse_fn_declaration()
        {
            this->eat(); // eat the fn keyword
            auto name = this->expect(lexer::TokenType::Identifier,
                                     "Expected Function name following fn keyword")
                            .value;

            auto args = this->parse_agrs();
            std::vector<std::string> params;
            for (const auto& arg : args)
            {
                if (arg->kind != ast::NodeType::Identifier)
                {
                    std::cout << arg->toString() << "\n";
                    std::cerr
                        << "Inside function declaration expected parameters to be of type string."
                        << std::endl;

                    throw SyntaxError(
                        "Inside function declaration expected parameters to be of type string.", 0,
                        0);
                }

                auto* ident = static_cast<ast::Identifier*>(arg.get());
                params.push_back(ident->symbol);
            }

            this->expect(lexer::TokenType::OpenCurlyBrace,
                         "Expected function body following declaration");

            std::vector<std::unique_ptr<ast::Stmt>> body =
                std::vector<std::unique_ptr<ast::Stmt>>();
            while (this->at().type != lexer::TokenType::Eof &&
                   this->at().type != lexer::TokenType::CloseCurlyBrace)
            {
                auto stmt = this->parse_stmt();
                if (stmt)
                {
                    body.push_back(std::move(stmt));
                }
            }

            // End of function Body
            this->expect(lexer::TokenType::CloseCurlyBrace,
                         "Cloaing Brace expected inside function declaration");

            auto fn = ast::FunctionDeclaration(name, std::move(body), params);
            std::unique_ptr<ast::FunctionDeclaration> fnr =
                std::make_unique<ast::FunctionDeclaration>(std::move(fn));

            return fnr;
        }

        // Function to declare a new Variable
        //
        // (CONST | LET) IDENTIFIER ;
        //
        // (CONST | LET) IDENTIFIER = EXPR ;
        //
        std::unique_ptr<fling::ast::Stmt> Parser::parse_var_declaration()
        {
            bool isConstant = (this->eat().type == lexer::TokenType::Const);

            std::string identifier =
                this->expect(lexer::TokenType::Identifier,
                             "Expected identifier name following let | const keywords")
                    .value;

            if (this->at().type == lexer::TokenType::Semicolon)
            {
                this->eat(); // Expect the Semicolon
                if (isConstant)
                {
                    std::cout << "Must assigne value to a Constant expression. No value provided."
                              << std::endl;

                    // Return Nullpointer
                    throw SyntaxError(
                        "Must assigne value to a Constant expression. No value provided.", 0, 0);
                }

                auto var = std::make_unique<ast::VarDeclaration>();

                var->constant = isConstant;
                var->identifier = identifier;
                var->value = nullptr;

                return var;
            }

            this->expect(lexer::TokenType::Equals,
                         "Expected equals Token following identifier in var declaration.");

            auto declaration = std::make_unique<ast::VarDeclaration>();

            declaration->value = this->parse_expr();
            declaration->constant = isConstant;
            declaration->identifier = identifier;

            this->expect(lexer::TokenType::Semicolon,
                         "Variable declaration statement must end with semicolon.");

            return declaration;
        }

        // Funktion to parse an expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_expr()
        {
            // Schutz gegen Stack-Overflow bei tief verschachtelten Ausdruecken
            // (z.B. 100000 oeffnende Klammern).
            static constexpr int kMaxDepth = 256;
            static thread_local int depth = 0;
            struct Guard
            {
                Guard()
                {
                    if (++depth > kMaxDepth)
                    {
                        depth = 0; // Zaehler fuer den naechsten Lauf zuruecksetzen
                        throw SyntaxError("Ausdruck zu tief verschachtelt", 0, 0);
                    }
                }
                ~Guard()
                {
                    if (depth > 0)
                    {
                        --depth;
                    }
                }
            } guard;

            return this->parse_assignment_expr();
        }

        // &&, ||
        std::unique_ptr<fling::ast::Expr> Parser::parse_logical_expr()
        {
            auto left = this->parse_comparison_expr();

            while ((this->at().type != lexer::TokenType::String && this->at().value == "&&") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "||"))
            {
                std::string op = this->eat().value;
                auto right = this->parse_comparison_expr();

                auto expr = std::make_unique<fling::ast::BinaryExpr>();
                expr->left = std::move(left);
                expr->right = std::move(right);
                expr->callculation_operator = op;

                left = std::move(expr);
            }

            return left;
        }

        // <, > == etc
        std::unique_ptr<fling::ast::Expr> Parser::parse_comparison_expr()
        {
            auto left = this->parse_additive_expr();

            while ((this->at().type != lexer::TokenType::String && this->at().value == "==") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "!=") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "<") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == ">") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "<=") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == ">=") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "=<") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "=>"))
            {
                std::string op = this->eat().value;
                auto right = this->parse_additive_expr();

                auto expr = std::make_unique<fling::ast::BinaryExpr>();
                expr->left = std::move(left);
                expr->right = std::move(right);
                expr->callculation_operator = op;

                left = std::move(expr);
            }

            return left;
        }

        // Function to parse an assignment Expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_assignment_expr()
        {
            auto left = this->parse_logical_expr();

            // Normal Assignment: a = b
            if (this->at().type == lexer::TokenType::Equals)
            {
                this->eat(); // eat the equals token
                auto right = this->parse_assignment_expr();
                auto assignExpr = std::make_unique<ast::AssignmentExpr>();
                assignExpr->assignme = std::move(left); // copy left expression
                assignExpr->value = std::move(right);
                return assignExpr;
            }

            // Compound Assignment: a += b, a -= b, a *= b, a /= b, a %= b
            if (this->at().type == lexer::TokenType::CompundEquals)
            {
                auto token = this->eat();
                auto right = this->parse_assignment_expr();
                auto assignExpr = std::make_unique<ast::AssignmentExpr>();
                assignExpr->assignme = std::move(left); // copy left expression
                assignExpr->value = std::move(right);

                if (token.value == "+=")
                {
                    assignExpr->op = ast::AssignmentOperator::PlusEquals;
                }
                else if (token.value == "-=")
                {
                    assignExpr->op = ast::AssignmentOperator::MinusEquals;
                }
                else if (token.value == "*=")
                {
                    assignExpr->op = ast::AssignmentOperator::MultiplyEquals;
                }
                else if (token.value == "/=")
                {
                    assignExpr->op = ast::AssignmentOperator::DivideEquals;
                }
                else if (token.value == "%=")
                {
                    assignExpr->op = ast::AssignmentOperator::ModuloEquals;
                }
                else
                {
                    assert(false && "Unknown compound assignment operator");

                    throw SyntaxError("Unknown compound assignment operator", 0, 0);
                }

                return assignExpr;
            }

            return left;
        }

        // Function to parse an Object Expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_object_expr()
        {
            // Wird NUR aufgerufen wenn wir sicher '{' haben
            this->expect(lexer::TokenType::OpenCurlyBrace, "Expected '{' to start object literal");

            std::vector<std::unique_ptr<ast::Property>> properties;

            while (this->not_eof() && this->at().type != lexer::TokenType::CloseCurlyBrace)
            {
                // { key }

                // Wenn das nächste Token ein Komma ist, überspringen wir es (optional trailing
                // comma)
                if (this->at().type == lexer::TokenType::Comma)
                {
                    this->eat();
                    // Wenn nach dem Komma direkt CloseCurlyBrace kommt -> Ende
                    if (this->at().type == lexer::TokenType::CloseCurlyBrace)
                    {
                        break;
                    }
                }

                std::string key = this->expect(lexer::TokenType::Identifier,
                                               "Expected identifier as key in object literal")
                                      .value;

                if (this->at().type == lexer::TokenType::Colon)
                {
                    this->eat(); // eat the colon
                    auto value = this->parse_expr();
                    auto property = std::make_unique<ast::Property>();
                    property->key = key;
                    property->value = std::move(value);
                    properties.push_back(std::move(property));
                    continue;
                }
                else if (this->at().type == lexer::TokenType::Comma)
                {
                    this->eat(); // eat the comma
                    // Shorthand Property: { key }
                    auto property = std::make_unique<ast::Property>();
                    property->key = key;
                    property->value =
                        std::make_unique<ast::Identifier>(key); // value is the identifier itself
                    properties.push_back(std::move(property));
                    continue;
                }

                // { key: value }
                this->expect(lexer::TokenType::Colon,
                             "Missing colon ':' after key in object literal");
                auto value = this->parse_expr();

                auto property = std::make_unique<ast::Property>();
                property->key = key;
                property->value = std::move(value);
                properties.push_back(std::move(property));

                if (this->at().type != lexer::TokenType::CloseCurlyBrace)
                {
                    this->expect(lexer::TokenType::Comma,
                                 "Expected Comma or Closing Bracket following property");
                }
            }

            this->expect(lexer::TokenType::CloseCurlyBrace,
                         "Object Literal Closing Brace { missing!");

            auto objLiteral = std::make_unique<ast::ObjectLiteral>();
            objLiteral->properties = std::move(properties);

            return objLiteral;
        }

        // Function to parse an additive Expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_additive_expr()
        {
            auto left = parse_multiplicitave_expr();

            // Null Check
            assert(left != nullptr);

            // For Addition and Subtraction
            while ((this->at().type != lexer::TokenType::String && this->at().value == "+") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "-"))
            {
                std::string callculation_operator = this->eat().value;
                auto right = parse_multiplicitave_expr();

                // Null Check
                assert(right != nullptr);

                auto leftnew = std::make_unique<fling::ast::BinaryExpr>();
                leftnew->left = std::move(left);
                leftnew->right = std::move(right);
                leftnew->callculation_operator = callculation_operator;

                left = std::move(leftnew);
            }

            return left;
        }

        // Function to parse an multiplicitave Expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_multiplicitave_expr()
        {
            auto left = parse_unary_expr();

            // Null Check
            assert(left != nullptr);

            // For Division, Multiplication and Modulo
            while ((this->at().type != lexer::TokenType::String && this->at().value == "/") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "*") ||
                   (this->at().type != lexer::TokenType::String && this->at().value == "%"))
            {
                std::string callculation_operator = this->eat().value;
                auto right = this->parse_unary_expr();

                // Null Check
                assert(right != nullptr);

                auto leftnew = std::make_unique<fling::ast::BinaryExpr>();
                leftnew->left = std::move(left);
                leftnew->right = std::move(right);
                leftnew->callculation_operator = callculation_operator;

                left = std::move(leftnew);

                // Null Check
                assert(left != nullptr);
            }

            return left;
        }

        // Unary Expression !true, -x
        std::unique_ptr<fling::ast::Expr> Parser::parse_unary_expr()
        {
            if ((this->at().type != lexer::TokenType::String && this->at().value == "!") ||
                (this->at().type != lexer::TokenType::String && this->at().value == "-"))
            {
                std::string op = this->eat().value;

                auto expr = std::make_unique<ast::UnaryExpr>();

                // Null Check
                assert(expr != nullptr);

                expr->op = op;
                expr->operand = this->parse_unary_expr(); // RECURSIVE (wichtig!)

                return expr;
            }

            auto r = this->parse_call_member_expr();

            // Null Check
            assert(r != nullptr);

            return r;
        }

        // Function to parse a Call Member Expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_call_member_expr()
        {
            auto member = parse_member_expr();

            // Null Check
            assert(member != nullptr);

            if (this->at().type == lexer::TokenType::OpenParen)
            {
                return parse_call_expr(std::move(member));
            }

            return member;
        }

        // Function to parse a Call Expression
        std::unique_ptr<fling::ast::Expr>
        Parser::parse_call_expr(std::unique_ptr<fling::ast::Expr> caller)
        {
            auto callExpr = std::make_unique<ast::CallExpr>(std::move(caller), parse_agrs());

            if (at().type == lexer::TokenType::OpenParen)
            {
                auto callExpr2 = std::move(parse_call_expr(std::move(callExpr)));
                return callExpr2;
            }

            return callExpr;
        }

        // Function to parse arguments for a Call Expression
        std::vector<std::unique_ptr<fling::ast::Expr>> Parser::parse_agrs()
        {
            // This call is not required to tbh
            expect(lexer::TokenType::OpenParen,
                   "Expected opening parenthesis for function call arguments");

            auto agrs = std::vector<std::unique_ptr<ast::Expr>>();

            if (this->at().type != lexer::TokenType::CloseParen)
            {
                agrs = parse_argument_list();
            }

            expect(lexer::TokenType::CloseParen,
                   "Expected closing parenthesis after function call arguments");

            return agrs;
        }

        // Function to parse the Argument List
        std::vector<std::unique_ptr<fling::ast::Expr>> Parser::parse_argument_list()
        {
            std::vector<std::unique_ptr<ast::Expr>> agrs;
            agrs.push_back(std::move(parse_assignment_expr()));

            while (this->at().type == lexer::TokenType::Comma)
            {
                this->eat(); // eat the comma
                auto expr = parse_assignment_expr();
                agrs.push_back(std::move(expr));
            }

            return agrs;
        }

        // Function to parse a Member Expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_member_expr()
        {
            auto object = parse_primary_expr();

            // Null Check
            assert(object != nullptr);

            // Object literals are not member accesses.
            // Return them immediately, otherwise the member loop would
            // consume the '=' of assignments or '{' after an identifier.
            if (object->kind == ast::NodeType::ObjectLiteral)
            {
                return object;
            }

            while (at().type == lexer::TokenType::Dot ||
                   at().type == lexer::TokenType::OpenSquaredBrace)
            {
                auto theoperator = eat();
                std::unique_ptr<ast::Expr> property;
                bool computed = false;

                if (theoperator.type == lexer::TokenType::Dot)
                {
                    computed = false;
                    // get identifier after dot
                    property = parse_primary_expr();

                    // Null-Check ZUERST, dann erst dereferenzieren
                    if (!property || property->kind != ast::NodeType::Identifier)
                    {
                        throw SyntaxError("Nach '.' wird ein Identifier erwartet", theoperator.line,
                                          theoperator.column);
                    }
                }
                else
                {
                    // this allows obs[computedValue]
                    computed = true;
                    property = std::move(parse_expr());
                    expect(lexer::TokenType::CloseSquaredBrace,
                           "Missing closing Squared Brace in computed value");
                }

                object = std::make_unique<ast::MemberExpr>(std::move(object), std::move(property),
                                                           computed);
            }

            return object; // Rückgabe nicht vergessen!
        }

        // Function to parse a float Value
        float Parser::parse_float(const std::string& value)
        {
            return std::stof(value);
        }

        int Parser::parse_int(const std::string& value)
        {
            return std::stoi(value);
        }

        // Funktion to parse a primary Expression
        std::unique_ptr<fling::ast::Expr> Parser::parse_primary_expr()
        {
            auto tk = this->at();

            switch (tk.type)
            {

            // Identifier Type
            case fling::lexer::TokenType::Identifier:
            {
                // eat() returns the actual token and removes it
                auto token = this->eat();

                auto id = std::make_unique<fling::ast::Identifier>();
                id->symbol = token.value; // token.value is the identifier text
                return id;
            }

            // Number Type
            case fling::lexer::TokenType::Number:
            {
                auto id = std::make_unique<fling::ast::NumericLiteral>();
                id->value = parse_float(this->eat().value);
                return id;
            }

            case fling::lexer::TokenType::Integer:
            {
                const auto token = this->eat();
                try
                {
                    return std::make_unique<fling::ast::NumericLiteral>(
                        parse_int(token.value));
                }
                catch (const std::invalid_argument&)
                {
                    throw SyntaxError("Ganzzahl außerhalb des Bereichs",
                                      token.line, token.column);
                }
                catch (const std::out_of_range&)
                {
                    throw SyntaxError("Ganzzahl außerhalb des Bereichs",
                                      token.line, token.column);
                }
            }

            case fling::lexer::TokenType::Float:
            {
                return std::make_unique<fling::ast::NumericLiteral>(
                    parse_float(this->eat().value));
            }

            // String Type
            case fling::lexer::TokenType::String:
            {
                auto str = std::make_unique<fling::ast::StringLiteral>(this->eat().value);

                // Null Check
                assert(str != nullptr);

                return str;
            }

            // Array Literal
            case fling::lexer::TokenType::OpenSquaredBrace:
            {
                this->eat();
                auto arr = std::make_unique<fling::ast::ArrayLiteral>();

                while (this->at().type != lexer::TokenType::CloseSquaredBrace)
                {
                    arr->elements.push_back(std::move(parse_expr()));

                    if (this->at().type == lexer::TokenType::Comma)
                    {
                        this->eat();
                        continue;
                    }

                    break;
                }

                this->expect(fling::lexer::TokenType::CloseSquaredBrace,
                             "Expected closing square brace after array literal");

                return arr;
            }

            // Opening Parenthesis Type
            case fling::lexer::TokenType::OpenParen:
            {
                this->eat(); // Eat the opening Token
                auto expr = this->parse_expr();

                this->expect(fling::lexer::TokenType::CloseParen,
                             "Unexpected Token found inside parenthesised expression. Expected "
                             "closing parenthesis"); // Eat the closing Parenthesis

                // Null Check
                assert(expr != nullptr);

                return expr; // Return the inner Expression
            }

            // Open Curly Brace {
            case fling::lexer::TokenType::OpenCurlyBrace:
            {
                // parse_object_expr() returns non-null on success.
                // If the object literal is unterminated, fall through to the
                // default case (which reports the error and skips the token)
                // instead of returning a null pointer.
                auto obj = this->parse_object_expr();
                if (!obj)
                {
                    throw SyntaxError("Ungueltiges Objektliteral", tk.line, tk.column);
                }
                return obj;
            }

            // Equals Type
            case fling::lexer::TokenType::Equals:
            {
                std::cerr << "Equasl token lol " << this->at() << std::endl;
                this->eat(); // Remove the Error

                throw SyntaxError("Unerwartetes Token \"=\" (kein linker Operand)", tk.line,
                                  tk.column);
            }

            // Default Type for Unexpected Tokens
            default:
            {
                cout << "Unexpected Token found during Parsing: " << this->at() << endl;

                throw SyntaxError("Unerwartetes Token: \"" + tk.value + "\"", tk.line, tk.column);
            }
            }
        }

        //
        //
        // Orders of Prescidence
        // Assignment Expr
        // Member Expr
        // Function Call
        // Logical Expr
        // Comparssion Expr
        // Aditive Expr
        // Multiplicitave Expr
        // Unary Expr
        // Primary Expr
        //
        //

        // Function to produec AST
        fling::ast::Program Parser::produceAST(const std::string& sourceCode)
        {
            this->tokens = fling::lexer::tokenize(sourceCode);
            this->tokenIndex = 0;

            fling::ast::Program program;

            while (this->not_eof())
            {
                auto stmt = parse_stmt();

                // null check
                if (stmt)
                {
                    program.body.push_back(std::move(stmt));
                }
            }

            return program;
        }
    } // namespace parser
} // namespace fling
