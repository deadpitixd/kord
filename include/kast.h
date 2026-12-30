//
// Created by piti on 11/10/26.
//

#ifndef KORD_KAST_H
#define KORD_KAST_H

#include <stdint.h>
#include <kvariant.h>
#include <ktoken.h>
#include <kmemory.h>

typedef enum : uint8_t{
    AST_NODE_LITERAL,
    AST_NODE_VAR_DECL,
    AST_NODE_BINOP,
    AST_NODE_ASSIGN_STMT,
    AST_NODE_PRINT_STMT,
    AST_NODE_RETURN_STMT,
    AST_NODE_CAST,
    AST_NODE_VAR_EXPR,
    AST_NODE_BLOCK
} kASTNodeType;

typedef enum : uint8_t{
    BINOP_ADD,
    BINOP_SUB,
    BINOP_MULT,
    BINOP_DIV
} kBinaryOperator;

typedef struct kASTNode_s {
    kASTNodeType nodeType;
    struct kASTNode_s *next;
    bool isExpr;
    // stuff for error handling
    size_t offset;
    size_t length;

    // what data type does this node give
    kValueType dataType;
    // is this node's data unsigned
    bool isDataUnsigned;
    union {
        struct {
            kVariant value;
        } kAST_LiteralExpr;
        struct {
            struct kASTNode_s *left;
            kBinaryOperator op;
            struct kASTNode_s *right;
        } kAST_BinaryExpr;
        struct {
            bool isConst;
            kString varName;
            kValueType valueType;
            struct kASTNode_s *defaultValue;
        } kAST_VarDeclStmt;
        struct {
            struct kASTNode_s *assignValue;
            kString varName;
        } kAST_AssignStmt;
        struct {
            struct kASTNode_s *castValue;
            int isTargetUnsigned;
            bool isImplicit;
            kValueType targetType;
        } kAST_CastExpr;
        struct {
            kString varName;
        } kAST_VarExpr;
    };
} kASTNode;

static kRuntimeMemory *evaluationMemory;
static kVariant kEvaluateNode(kASTNode *node) {
#if KORD_ERROR
    printf("Evaluated node of type %d\n", node->nodeType);
#endif
    switch (node->nodeType) {
        case AST_NODE_VAR_DECL:
            kASTNode *valueNode = node->kAST_VarDeclStmt.defaultValue;
            const kVariant varDeclValue = kEvaluateNode(valueNode);
#if KORD_ERROR == 1
            char printBuf[1024];
            kValAsString(&varDeclValue, printBuf, 1023);
            printf("Adding memory field of variable %s of value %s\n", node->kAST_VarDeclStmt.varName.buffer, printBuf);
#endif
            kAddMemoryField(evaluationMemory, &node->kAST_VarDeclStmt.varName, varDeclValue);
            break;
        case AST_NODE_LITERAL:
            return node->kAST_LiteralExpr.value;
        case AST_NODE_BINOP: {
            kBinaryOperator op = node->kAST_BinaryExpr.op;
            kVariant a = kEvaluateNode(node->kAST_BinaryExpr.left);
            kVariant b = kEvaluateNode(node->kAST_BinaryExpr.right);

            if (a.type != b.type) {
                kString errStr;
                kStrMake(&errStr);
                kStrSet(&errStr, "Cannot operate on mismatched types.");

                kAddErrorT(
                    &errStr,
                    node->offset,
                    node->length,
                    true,
                    ERR_SEMANTIC_TYPE_MISMATCH
                );

                printf("a\n");
                return kDefaultValueOfType(a.type);
            }

            kVariant outputValue = {0};
            outputValue.type = a.type;

#define APPLY_BINOP(int_op, double_op) \
        if (a.type <= TYPE_I64) { \
            kValSetI64(&outputValue, kValGetI64(&a) int_op kValGetI64(&b)); \
        } else if (a.type == TYPE_DOUBLE) { \
            kValSetDouble(&outputValue, kValGetDouble(&a) double_op kValGetDouble(&b)); \
        }

            switch (op) {
                case BINOP_ADD:
                    APPLY_BINOP(+, +);
                    break;
                case BINOP_SUB:
                    APPLY_BINOP(-, -);
                    break;
                case BINOP_MULT:
                    APPLY_BINOP(*, *);
                    break;
                case BINOP_DIV:
                    APPLY_BINOP(/, /);
                    break;
                default:
                    break;
            }

#undef APPLY_BINOP
            return outputValue;
        }

        case AST_NODE_ASSIGN_STMT: {
            const size_t idx = kFindMemoryField(evaluationMemory, &node->kAST_AssignStmt.varName);
            kVariant value = kEvaluateNode(node->kAST_AssignStmt.assignValue);
            if (value.type == evaluationMemory->types[idx]) {
                evaluationMemory->memory[idx].value = value;
            }
            else {
                const kString errMsg = kStrMakeFromC("Cannot assign a different type to this variable");
                kAddErrorT(&errMsg, node->offset, node->length, true, ERR_SEMANTIC_TYPE_MISMATCH);
            }

            break;
        }
        case AST_NODE_CAST: {
            kVariant value = kEvaluateNode(node->kAST_CastExpr.castValue);
            if (!kCanCast(value.type, value.isUnsigned, node->kAST_CastExpr.targetType, node->kAST_CastExpr.isTargetUnsigned)) {
                char errBuffer[128];
                snprintf(errBuffer, sizeof(errBuffer), "Cannot cast %s to %s", kVariantTypeToString(value),
                    kVariantTypeToString((kVariant) { .type = node->kAST_CastExpr.targetType, .isUnsigned = node->kAST_CastExpr.isTargetUnsigned }));
                const kString errMsg = kStrMakeFromC(errBuffer);
                kAddErrorT(&errMsg, node->offset, node->length, true, ERR_SEMANTIC_TYPE_MISMATCH);
            }
            return kCastVariant(value, node->kAST_CastExpr.targetType, node->kAST_CastExpr.isTargetUnsigned);
        }
        case AST_NODE_VAR_EXPR: {
            const size_t memField = kFindMemoryField(evaluationMemory, &node->kAST_VarExpr.varName);
            if (memField == (size_t) -1) {
                kString errMsg = kStrMakeFromF(35 + node->kAST_VarExpr.varName.length, "Variable '%s' not defined in scope", node->kAST_VarExpr.varName);
                kAddErrorT(&errMsg, node->offset, node->length, true, ERR_SEMANTIC_UNDEF_SYMBOL);
            }
            return evaluationMemory->memory[memField].value;
        }
        default:
            break;
    }
    if (node->next == nullptr) {
        return (kVariant){};
    }
    return kEvaluateNode(node->next);
}

#endif //KORD_KAST_H
