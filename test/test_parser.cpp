#include "test.hpp"
#include "fling.hpp"

#include <cstdio>
#include <fstream>

using namespace fling::ast;
using namespace fling::lexer;
using namespace fling::parser;

TEST(test_tokenize_declaration) {
    const auto tokens = tokenize("let answer = 42 + 3.5");

    EXPECT(tokens.size() == 7);
    EXPECT(tokens[0].type == TokenType::Let);
    EXPECT(tokens[0].value == "let");
    EXPECT(tokens[1].type == TokenType::Identifier);
    EXPECT(tokens[1].value == "answer");
    EXPECT(tokens[3].type == TokenType::Integer);
    EXPECT(tokens[3].value == "42");
    EXPECT(tokens[5].type == TokenType::Float);
    EXPECT(tokens[5].value == "3.5");
    EXPECT(tokens[6].type == TokenType::Eof);
}

TEST(test_tokenize_comments_and_operators) {
    const auto tokens = tokenize("x >= 1 && y // ignored\n# ignored too");

    EXPECT(tokens.size() == 6);
    EXPECT(tokens[0].value == "x");
    EXPECT(tokens[1].value == ">=");
    EXPECT(tokens[2].value == "1");
    EXPECT(tokens[3].value == "&&");
    EXPECT(tokens[4].value == "y");
    EXPECT(tokens[5].type == TokenType::Eof);
}

TEST(test_parser_builds_variable_declaration) {
    Parser parser;
    auto program = parser.produceAST("let answer = 42 + 3.5;");

    EXPECT(program.body.size() == 1);
    EXPECT(program.body[0]->kind == NodeType::VarDeclaration);

    const auto& declaration =
        static_cast<const VarDeclaration&>(*program.body[0]);
    EXPECT(declaration.identifier == "answer");
    EXPECT(!declaration.constant);
    EXPECT(declaration.value->kind == NodeType::BinaryExpr);

    const auto& expression =
        static_cast<const BinaryExpr&>(*declaration.value);
    EXPECT(expression.callculation_operator == "+");
    EXPECT(expression.left->kind == NodeType::NumericLiteral);
    EXPECT(expression.right->kind == NodeType::NumericLiteral);

    const auto& left =
        static_cast<const NumericLiteral&>(*expression.left);
    const auto& right =
        static_cast<const NumericLiteral&>(*expression.right);
    EXPECT(!left.isFloat);
    EXPECT(left.integerValue == 42);
    EXPECT(right.isFloat);
    EXPECT(right.value == 3.5f);
}

TEST(test_parser_rejects_missing_semicolon) {
    Parser parser;
    bool threwSyntaxError = false;

    try
    {
        (void)parser.produceAST("let answer = 42");
    }
    catch (const fling::SyntaxError&)
    {
        threwSyntaxError = true;
    }

    EXPECT(threwSyntaxError);
}

TEST(test_array_and_object_equality) {
    auto env = fling::createEnvirment();
    fling::runCodeInEnvirment(
        "let emptyEqual = [] == [];"
        "let array = [1, {x: 2}];"
        "let arraySame = array == array;"
        "let arrayEqual = [1, {x: 2}] == [1, {x: 2}];"
        "let arrayDifferent = [1, {x: 2}] == [1, {x: 3}];"
        "let object = {x: 1};"
        "let objectSame = object == object;"
        "let objectEqual = {x: 1} == {x: 1};"
        "let objectDifferent = {x: 1} == {x: 2};"
        "let arrayNotEqual = [] != [];",
        env);

    EXPECT(env->lookupVar("emptyEqual").bvalue);
    EXPECT(env->lookupVar("arraySame").bvalue);
    EXPECT(env->lookupVar("arrayEqual").bvalue);
    EXPECT(!env->lookupVar("arrayDifferent").bvalue);
    EXPECT(env->lookupVar("objectSame").bvalue);
    EXPECT(env->lookupVar("objectEqual").bvalue);
    EXPECT(!env->lookupVar("objectDifferent").bvalue);
    EXPECT(!env->lookupVar("arrayNotEqual").bvalue);
}

TEST(test_object_and_array_assignment) {
    auto env = fling::createEnvirment();
    fling::runCodeInEnvirment(
        "let object = {x: 1};"
        "object.x = 2;"
        "object[\"y\"] = 3;"
        "let array = [1, 2];"
        "array[0] = 4;"
        "array[1] += 5;",
        env);

    const auto& object = env->lookupVar("object");
    EXPECT(object.properties.at("x")->integer == 2);
    EXPECT(object.properties.at("y")->integer == 3);

    const auto& array = env->lookupVar("array");
    EXPECT(array.elements[0].integer == 4);
    EXPECT(array.elements[1].number == 7);
}

TEST(test_invalid_assignment_target_throws) {
    auto env = fling::createEnvirment();
    bool threwRuntimeError = false;

    try
    {
        fling::runCodeInEnvirment("let value = 1; (value + 2) = 3;", env);
    }
    catch (const fling::RuntimeError&)
    {
        threwRuntimeError = true;
    }

    EXPECT(threwRuntimeError);
}

TEST(test_import_sets_module_name_and_restores_main_name) {
    const std::string modulePath = "main_guard_test_module.fling";
    {
        std::ofstream module(modulePath);
        module << "let imported = true;"
               << "let moduleName = __name__; "
               << "if (__name__ == \"__main__\") { let mainGuardExecuted = true; }";
    }

    auto env = fling::createEnvirment();
    fling::runCodeInEnvirment(
        "import(\"" + modulePath + "\");"
        "let rootName = __name__;",
        env);

    EXPECT(env->lookupVar("imported").bvalue);
    EXPECT(env->lookupVar("moduleName").str == modulePath);
    EXPECT(env->lookupVar("rootName").str == "__main__");
    EXPECT(!env->hasVar("mainGuardExecuted"));

    std::remove(modulePath.c_str());
}
