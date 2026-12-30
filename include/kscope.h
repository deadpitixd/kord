//
// Created by pitiv on 30.12.2026.
//

#ifndef KORD_KSCOPE_H
#define KORD_KSCOPE_H

#include <kstring.h>
#include <kvariant.h>

typedef struct {
    kString key;
    kValueType type;
    bool isUnsigned;

    bool isConst;
} kSymbolTableField;

typedef struct {
    kSymbolTableField *fields;
    size_t length;
} kSymbolTable;

typedef struct kScope_s {
    kSymbolTable symbolTable;
    struct kScope_s **children;
    struct kScope_s *parent;

    size_t length;
    size_t size;
} kScope;

[[nodiscard]]
static kSymbolTable kInitSymbolTable() {
    kSymbolTable out;
    out.fields = nullptr;
    out.length = 0;
    return out;
}

static size_t kAddSymbolTableField(kSymbolTable *symTable, const char *key) {
    const size_t idx = symTable->length;
    kSymbolTableField *temp = (kSymbolTableField*)realloc(
        symTable->fields,
        sizeof(kSymbolTableField) * (idx + 1)
    );
    if (temp == nullptr) {
        const kString errMsg = kStrMakeFromC("Failed to add symbol table key");
        kAddError(&errMsg, 0, 0, true);
        kCheckErrors();
        return SIZE_MAX;
    }
    symTable->fields = temp;
    symTable->fields[idx] = (kSymbolTableField){
        .key = kStrMakeFromC(key),
        .type = TYPE_VOID,
        .isUnsigned = false,
        .isConst = false
    };
    symTable->length = idx + 1;
    return idx;
}

static size_t kAddSymbolTableValue(kSymbolTable *symTable, const char *key, const kValueType type) {
    const size_t idx = kAddSymbolTableField(symTable, key);
    symTable->fields[idx].type = type;

    fprintf(stderr, "Added %s of type %s at index %zu\n", key, kTypeToString(type), idx);

    return idx;
}

[[nodiscard]]
static size_t kFindSymbolTableKey(const kSymbolTable *symTable, const char *key) {
    for (size_t i = 0; i < symTable->length; i++) {
        if (!strcmp(symTable->fields[i].key.buffer, key)) {
            return i;
        }
    }
    return -1;
}

static void kSetSymbolTableValue(const kSymbolTable *symTable, const size_t index, const kValueType value) {
    symTable->fields[index].type = value;
}

[[nodiscard]]
static kSymbolTableField *kGetSymTableField(const kSymbolTable *symTable, const size_t index) {
    return &symTable->fields[index];
}

#endif //KORD_KSCOPE_H