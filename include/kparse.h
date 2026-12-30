//
// Created by pitiv on 11.11.2026.
//

#ifndef KORD_KPARSE_H
#define KORD_KPARSE_H

#include <ktoken.h>
#include <kerror.h>
#include <kast.h>
#include <kscope.h>

typedef struct {
    kToken *tokens;
    size_t tokenCount;
    size_t tokenSize;
    size_t cursor;

    kScope parentScope;
} kParser;

typedef struct {
    kValueType targetType;
    bool isUnsigned;
    bool allowImplicitCast;

    kScope *scope;
} kContext;

static void kInitParser(kParser *parser) {
    parser->tokenSize = 1;
    parser->tokenCount = 0;
    parser->cursor = 0;
    kToken *temp = (kToken*)malloc(sizeof(kToken));
    if (!temp) {
        const kString msg = kStrMakeFromC("Failed to allocate the parser");
        kHandleError(kAddError(&msg, 0, 0, true));
    }
    parser->tokens = temp;

    parser->parentScope.symbolTable = kInitSymbolTable();
    parser->parentScope.length = 0;
}

static void kAddToken(kParser *parser, const kToken *token) {
    if (parser->tokenSize <= parser->tokenCount+1) {
        parser->tokenSize = (size_t)((double)parser->tokenSize + 1 * 2);
        kToken *temp = (kToken*)realloc(parser->tokens, sizeof(kToken) * parser->tokenSize);
        if (!temp) {
            const kString msg = kStrMakeFromC("Failed to reallocate and add an element to the parser");
            kHandleError(kAddError(&msg, 0, 0, true));
        }
        parser->tokens = temp;
    }
    parser->tokens[parser->tokenCount++] = *token;
}

[[nodiscard]]
static bool kParserIsAtEnd(const kParser *parser) {
    return parser->cursor >= parser->tokenCount;
}

[[nodiscard]]
static kToken *kParserPeek(const kParser *parser) {
    return &parser->tokens[parser->cursor];
}

[[nodiscard]]
static kToken *kParserPrevious(const kParser *parser) {
    return &parser->tokens[parser->cursor - 1];
}

static kToken *kParserAdvance(kParser *parser) {
    if (!kParserIsAtEnd(parser)) {
        parser->cursor++;
    }
    return kParserPrevious(parser);
}

[[nodiscard]]
static bool kParserCheck(const kParser *parser, const kTokenType type) {
    if (kParserIsAtEnd(parser)) return false;
    return kParserPeek(parser)->type == type;
}

static kToken *kParserExpect(kParser *parser, const kTokenType type) {
    if (kParserIsAtEnd(parser)) {
        const kString msg = kStrMakeFromF(128, "Unexpected end of file while expecting token '%s'", kTokenToString(type));
        kAddError(&msg, parser->tokens[parser->tokenCount-1].offset, 1, true);
        return nullptr;
    }

    const kToken *token = kParserPeek(parser);

    if (token->type != type) {
        const kString str = kStrMakeFromF(128, "Expected token '%s' but instead got '%s'", kTokenToString(type), kTokenToString(token->type));
        kAddErrorT(&str, token->offset, token->length, true, ERR_PARSE_REQ_TOKEN);
        return nullptr;
    }

    return kParserAdvance(parser);
}

[[nodiscard]]
static kASTNode *kParsePrimary(kParser *parser, kContext *context) {
    if (kParserIsAtEnd(parser) || kParserCheck(parser, TOKEN_SEMICOLON)) {
        return nullptr;
    }

    const kToken *tok = kParserPeek(parser);

    if (tok->type == TOKEN_STRING || tok->type == TOKEN_INT || tok->type == TOKEN_DOUBLE) {
        kASTNode *node = (kASTNode*)malloc(sizeof(kASTNode));
        if (node == nullptr) return nullptr;
        memset(node, 0, sizeof(kASTNode));

        node->nodeType = AST_NODE_LITERAL;
        node->offset = tok->offset;
        node->length = tok->length;
        kVariant value;

        if (tok->type == TOKEN_STRING) {
            kValSetString(&value, tok->lexeme.buffer);
        } else if (tok->type == TOKEN_INT) {
            char *end = nullptr;
            value.type = TYPE_I64;
            kValSetI64(&value, _strtoi64(tok->lexeme.buffer, &end, 0));
        } else if (tok->type == TOKEN_DOUBLE) {
            char *end = nullptr;
            kValSetDouble(&value, strtod(tok->lexeme.buffer, &end));
        } else {
            value.type = TYPE_VOID;
        }

        node->kAST_LiteralExpr.value = value;
        kParserAdvance(parser);
        return node;
    }
    if (tok->type == TOKEN_IDENTIFIER) {
        kASTNode *node = (kASTNode*)malloc(sizeof(kASTNode));
        if (!node) return nullptr;
        node->nodeType = AST_NODE_VAR_EXPR;
        node->offset = tok->offset;
        node->length = tok->length;

        node->kAST_VarExpr.varName = tok->lexeme;
        kParserAdvance(parser);
        return node;
    }

    return nullptr;
}

[[nodiscard]]
static kASTNode *kParseExpression(kParser *parser, kContext *context) {
    kASTNode *left = kParsePrimary(parser, context);
    if (left == nullptr) return nullptr;

    while (!kParserIsAtEnd(parser) && (kParserCheck(parser, TOKEN_ADD) || kParserCheck(parser, TOKEN_SUB) ||
            kParserCheck(parser, TOKEN_MULT) || kParserCheck(parser, TOKEN_DIV))) {
        kBinaryOperator operator;

        switch (kParserPeek(parser)->type) {
            case TOKEN_ADD:
                operator = BINOP_ADD;
                break;
            case TOKEN_SUB:
                operator = BINOP_SUB;
                break;
            case TOKEN_MULT:
                operator = BINOP_MULT;
                break;
            case TOKEN_DIV:
                operator = BINOP_DIV;
                break;
            default:
                operator = BINOP_ADD;
                break;
        }

        kParserAdvance(parser);

        kASTNode *right = kParsePrimary(parser, context);
        if (right == nullptr) {
            return left;
        }

        kASTNode *binOpNode = (kASTNode*)malloc(sizeof(kASTNode));
        if (binOpNode == nullptr) return left;
        memset(binOpNode, 0, sizeof(kASTNode));

        kASTNode *wrapped_left;
        kASTNode *wrapped_right;

        // rule when int + int which casts inside elements to owner
        if (left->nodeType == AST_NODE_LITERAL && kIsValueIntDef(left->kAST_LiteralExpr.value.type)
            && right->nodeType == AST_NODE_LITERAL && kIsValueIntDef(right->kAST_LiteralExpr.value.type)) {
            wrapped_left = (kASTNode*)malloc(sizeof(kASTNode));
            wrapped_right = (kASTNode*)malloc(sizeof(kASTNode));

            wrapped_left->nodeType = AST_NODE_CAST;
            wrapped_right->nodeType = AST_NODE_CAST;

            wrapped_left->kAST_CastExpr.castValue = left;
            wrapped_left->kAST_CastExpr.isTargetUnsigned = context->isUnsigned;
            wrapped_left->kAST_CastExpr.targetType = context->targetType;
            wrapped_left->kAST_CastExpr.isImplicit = true;

            wrapped_right->kAST_CastExpr.castValue = right;
            wrapped_right->kAST_CastExpr.isTargetUnsigned = context->isUnsigned;
            wrapped_right->kAST_CastExpr.targetType = context->targetType;
            wrapped_right->kAST_CastExpr.isImplicit = true;

            wrapped_left->isExpr = true;
            wrapped_right->isExpr = true;

            }
        // checks if there's only one literal, rule when int + unknown
        else if (MACRO_XOR(left->nodeType == AST_NODE_LITERAL, right->nodeType == AST_NODE_LITERAL)) {
            if (left->nodeType == AST_NODE_LITERAL) {
                wrapped_left = (kASTNode*)malloc(sizeof(kASTNode));
                wrapped_left->nodeType = AST_NODE_CAST;
                wrapped_left->kAST_CastExpr.castValue = left;
                wrapped_left->kAST_CastExpr.isTargetUnsigned = right->isDataUnsigned;
                wrapped_left->kAST_CastExpr.targetType = right->dataType;
                wrapped_left->kAST_CastExpr.isImplicit = true;

                wrapped_right = right;
            }
            else {
                wrapped_right = (kASTNode*)malloc(sizeof(kASTNode));
                wrapped_right->nodeType = AST_NODE_CAST;
                wrapped_right->kAST_CastExpr.castValue = right;
                wrapped_right->kAST_CastExpr.isTargetUnsigned = left->isDataUnsigned;
                wrapped_right->kAST_CastExpr.targetType = left->dataType;
                wrapped_right->kAST_CastExpr.isImplicit = true;

                wrapped_left = left;
            }
        } else
        {
            wrapped_left = left;
            wrapped_right = right;
        }

        binOpNode->nodeType = AST_NODE_BINOP;
        binOpNode->kAST_BinaryExpr.left = wrapped_left;
        binOpNode->kAST_BinaryExpr.op = operator;
        binOpNode->kAST_BinaryExpr.right = wrapped_right;

        binOpNode->offset = left->offset;
        binOpNode->length = kGetLengthBetweenOffsets(left->offset, right->offset + right->length);

        left = binOpNode;
    }

    return left;
}

#define kAttachTailHead(node)       \
    if (head == nullptr) {          \
        head = node;                \
        tail = head;                \
    } else {                        \
        tail->next = node;          \
        tail = node;                \
    }                               \

[[nodiscard]]
static kASTNode *kParseTokens(kParser *parser) {
    kASTNode *head = nullptr;
    kASTNode *tail = nullptr;
    bool isConst = false;

    kContext context = {
        .targetType = TYPE_VOID,
        .isUnsigned = false,
        .allowImplicitCast = true,
        .scope = &parser->parentScope,
    };
    *context.scope = parser->parentScope;

    while (!kParserIsAtEnd(parser)) {
        if (kParserCheck(parser, TOKEN_CONST)) {
            if (isConst) {
                kString errStr = kStrMakeFromC("Cannot use more than one const definition at once");
                kAddErrorT(&errStr, kParserPeek(parser)->offset, kParserPeek(parser)->length, true, ERR_FAIL);
            }
            if (parser->cursor + 1 >= parser->tokenCount || !kIsTokenIntDef(parser->tokens[parser->cursor + 1].type)) {
                kString errStr = kStrMakeFromC("const must be placed before variable or function definition");
                kAddErrorT(&errStr, kParserPeek(parser)->offset, kParserPeek(parser)->length, true, ERR_FAIL);
            }
            isConst = true;
            kParserAdvance(parser);
            continue;
        }
        else if (kParserCheck(parser, TOKEN_IDENTIFIER) && parser->tokens[parser->cursor+1].type == TOKEN_ASSIGN) {
            kASTNode *assignNode = (kASTNode*)malloc(sizeof(kASTNode));
            if (assignNode == nullptr) return nullptr;
            memset(assignNode, 0, sizeof(kASTNode));

            assignNode->nodeType = AST_NODE_ASSIGN_STMT;
            assignNode->offset = kParserPeek(parser)->offset;
            assignNode->length = kParserPeek(parser)->length;

            kString variableName = kParserPeek(parser)->lexeme;

            const kSymbolTableField *field = kGetSymTableField(&context.scope->symbolTable, kFindSymbolTableKey(&context.scope->symbolTable, variableName.buffer));

            if (field->isConst) {
                kString errMsg = kStrMakeFromF(128, "Cannot reassign variable '%s' as it's marked const", variableName.buffer);
                kAddError(&errMsg, assignNode->offset, assignNode->length, true);
            }

            kParserAdvance(parser);
            kParserAdvance(parser);

            kASTNode *wrapped_value;

            kASTNode *value = kParseExpression(parser, &(kContext) {.isUnsigned = false, .targetType = 0, .allowImplicitCast = true, .scope = context.scope });
            if (value->nodeType == AST_NODE_LITERAL && kIsValueIntDef(value->kAST_LiteralExpr.value.type)) {
                wrapped_value = (kASTNode*) malloc(sizeof(kASTNode));
                wrapped_value->nodeType = AST_NODE_CAST;
                wrapped_value->offset = value->offset;
                wrapped_value->length = value->length;

                wrapped_value->isExpr = true;

                wrapped_value->kAST_CastExpr.castValue = value;
                wrapped_value->kAST_CastExpr.isImplicit = true;

                wrapped_value->kAST_CastExpr.isTargetUnsigned = field->isUnsigned;
                wrapped_value->kAST_CastExpr.targetType = field->type;
            }
            else {
                wrapped_value = value;
            }

            assignNode->kAST_AssignStmt.varName = variableName;
            assignNode->kAST_AssignStmt.assignValue = wrapped_value;

            kParserExpect(parser, TOKEN_SEMICOLON);

            kAttachTailHead(assignNode);
        }
        else if (kIsTokenIntDef(kParserPeek(parser)->type) && (parser->cursor + 1 < parser->tokenCount) && parser->tokens[parser->cursor + 1].type == TOKEN_IDENTIFIER) {
            kASTNode *varDeclNode = (kASTNode*)malloc(sizeof(kASTNode));

            if (varDeclNode == nullptr) return nullptr;
            memset(varDeclNode, 0, sizeof(kASTNode));
            varDeclNode->nodeType = AST_NODE_VAR_DECL;
            varDeclNode->kAST_VarDeclStmt.isConst = isConst;

            varDeclNode->offset = kParserPeek(parser)->offset;
            varDeclNode->length = kParserPeek(parser)->length;

            isConst = false;

            const kTokenType tokType = kParserAdvance(parser)->type;
            switch (tokType) {
                case TOKEN_DOUBLE:
                    varDeclNode->kAST_VarDeclStmt.valueType = TYPE_DOUBLE;
                    break;
                case TOKEN_STRING:
                    varDeclNode->kAST_VarDeclStmt.valueType = TYPE_STRING;
                    break;
                default:
                    if (kIsTokenIntDef(tokType)) {
                        varDeclNode->kAST_VarDeclStmt.valueType = (kValueType)(tokType - TOKEN_I8);
                        fprintf(stderr, "Made node of value type %d\n", varDeclNode->kAST_VarDeclStmt.valueType);
                        break;
                    }
                    varDeclNode->kAST_VarDeclStmt.valueType = TYPE_VOID;
                    break;
            }

            varDeclNode->kAST_VarDeclStmt.varName = kParserAdvance(parser)->lexeme;

            const size_t index = kAddSymbolTableValue(&context.scope->symbolTable, varDeclNode->kAST_VarDeclStmt.varName.buffer, varDeclNode->kAST_VarDeclStmt.valueType);
            kSymbolTableField *field = kGetSymTableField(&context.scope->symbolTable, index);

            field->isConst = varDeclNode->kAST_VarDeclStmt.isConst;

            if (kParserPeek(parser)->type == TOKEN_ASSIGN) {
                kParserAdvance(parser);

                varDeclNode->kAST_VarDeclStmt.defaultValue = kParseExpression(parser,
                    &(kContext) {.isUnsigned = false, .targetType = varDeclNode->kAST_VarDeclStmt.valueType, .allowImplicitCast = true, .scope = context.scope});
            } else {
                varDeclNode->kAST_VarDeclStmt.defaultValue = nullptr;
            }

            kParserExpect(parser, TOKEN_SEMICOLON);

            kAttachTailHead(varDeclNode);

        } else {
            kParserAdvance(parser);
        }
    }
    return head;
}

#endif //KORD_KPARSE_H
