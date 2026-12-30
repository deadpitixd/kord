//
// Created by piti on 11/3/26.
//

#ifndef KORD_KVARIANT_H
#define KORD_KVARIANT_H

#include <stdio.h>
#include <stdint.h>
#include <ktoken.h>
#include "kstring.h"

typedef enum {
    TYPE_I8,
    TYPE_I16,
    TYPE_I32,
    TYPE_I64,

    TYPE_DOUBLE,
    TYPE_STRING,
    TYPE_VOID
} kValueType;

typedef struct {
    kValueType type;
    bool isUnsigned;
    // this is more for representing values
    union {
        int8_t i8;
        int16_t i16;
        int32_t i32;
        int64_t i64;
        double d;
        bool b;
        kString str;
    } value;
} kVariant;

static int64_t kValGetI64(const kVariant *variant){
    switch (variant->type) {
        case TYPE_I8:
            return (int64_t)variant->value.i8;
        case TYPE_I16:
            return (int64_t)variant->value.i16;
        case TYPE_I32:
            return (int64_t)variant->value.i32;
        case TYPE_I64:
            return variant->value.i64;
        default:
            return 0;
    }
}
static int kValGetInt(const kVariant *variant) {
    return (int) kValGetI64(variant);
}
static double kValGetDouble(const kVariant *variant){
    return variant->type == TYPE_DOUBLE ? variant->value.d : 0.0f;
}
static kString* kValGetString(const kVariant *variant){
    return variant->type == TYPE_STRING ? (kString*) &variant->value.str : (kString*) nullptr;
}

static bool kValIsUnsigned(const kVariant *variant) {
    return variant->isUnsigned;
}

// set as i16
static void kValSetInt(kVariant *variant, const int value){
    variant->type = TYPE_I16;
    variant->value.i16 = (int16_t)value;
}
// recommended as it automatically casts to a required int
// THIS DOES NOT SET A TYPE
static void kValSetI64(kVariant *variant, const int64_t value){
    switch (variant->type) {
        case TYPE_I8:
            variant->value.i8 = (int8_t)value;
            break;
        case TYPE_I16:
            variant->value.i16 = (int16_t)value;
            break;
        case TYPE_I32:
            variant->value.i32 = (int32_t)value;
        case TYPE_I64:
            variant->value.i64 = value;
            break;
        default: break;
    }
}
static void kValSetDouble(kVariant *variant, const double value){
    variant->type = TYPE_DOUBLE;
    variant->value.d = value;
}
static void kValSetString(kVariant *val, const char *str) {
    if (val->type == TYPE_STRING) {
        kStrSet(&val->value.str, str);
    } else {
        val->type = TYPE_STRING;
        kStrMake(&val->value.str);
        kStrSet(&val->value.str, str);
    }
}

static void kValAsString(const kVariant *variant, char *buffer, const size_t size){
    switch (variant->type) {
        case TYPE_DOUBLE:
            snprintf(buffer, size, "%f", variant->value.d);
            break;
        case TYPE_STRING:
            snprintf(buffer, size, "%s", variant->value.str.buffer);
            break;
        case TYPE_I8:
            snprintf(buffer, size, "%d", variant->value.i8);
            break;
        case TYPE_I16:
            snprintf(buffer, size, "%d", variant->value.i16);
            break;
        case TYPE_I32:
            snprintf(buffer, size, "%d", variant->value.i32);
            break;
        case TYPE_I64:
            snprintf(buffer, size, "%d", variant->value.i8);
            break;
        default:
            snprintf(buffer, size, "null");
            break;
    }
}

static const char *kTypeToString(const kValueType type){
    switch (type)
    {
        case TYPE_I8:
            return "i8";
        case TYPE_I16:
            return "i16";
        case TYPE_I32:
            return "i32";
        case TYPE_I64:
            return "i64";
        case TYPE_DOUBLE:
            return "f";
        case TYPE_STRING:
            return "str";
        default:
            return "unknown";
    }
}

static char *kVariantTypeToString(const kVariant var) {
    char *temp = (char*)kTypeToString(var.type);
    if (!var.isUnsigned)
        return temp;

    // size of temp + space for u + space for \0
    const size_t safeLen = strlen(temp) * sizeof(char) + 2;
    char *out = malloc(safeLen);
    strcat_s(out, safeLen, "u");
    strcat_s(out, safeLen, temp);

    return out;
}

static kValueType kTypeofVariant(const kVariant *variant){
    return variant->type;
}

static kVariant kDefaultValueOfType(const kValueType type) {
    kVariant var;
    switch (type) {
        case TYPE_I8:
        case TYPE_I16:
        case TYPE_I32:
        case TYPE_I64:
            var.type = type;
            kValSetI64(&var, 0);
            break;
        case TYPE_DOUBLE:
            kValSetDouble(&var, 0);
            break;
        case TYPE_STRING:
            kValSetString(&var, "");
            break;
        default:
            var.type = TYPE_VOID;
            break;
    }
    return var;
}

static int kIsTokenIntDef(const kTokenType tok) {
    return tok >= TOKEN_I8 && tok <= TOKEN_I64;
}

static int kIsValueIntDef(const kValueType val) {
    return val >= TYPE_I8 && val <= TYPE_I64;
}

// returns 1 if casing between two types is possible, 0 if not
static int kCanCast(const kValueType source, const int isSourceUnsigned, const kValueType target, const int isTargetUnsigned) {
    if (source == target && isSourceUnsigned == isTargetUnsigned) {
        return true;
    }
    // casting between integers is always true
    if (kIsValueIntDef(source) && kIsValueIntDef(target)) return true;
    return false;
}

static kVariant kCastVariant(const kVariant val, const kValueType targetType, const int isUnsigned) {
    if (val.type == targetType && isUnsigned == val.isUnsigned) {
        return val;
    }

    if (!kCanCast(val.type, val.isUnsigned, targetType, isUnsigned)) {
        return val;
    }
    kVariant out = val;
    // casting between integers
    if (kIsValueIntDef(val.type) && kIsValueIntDef(targetType)) {
        int64_t i64val = 0;
        switch (val.type) {
            case TYPE_I8:
                i64val = (int64_t) val.value.i8;
                break;
            case TYPE_I16:
                i64val = (int64_t) val.value.i16;
                break;
            case TYPE_I32:
                i64val = (int64_t) val.value.i32;
                break;
            case TYPE_I64:
                i64val = val.value.i64;
                break;
            default:
                break;
        }
        switch (targetType) {
            case TYPE_I8:
                out.value.i8 = (int8_t) i64val;
                out.type = TYPE_I8;
                break;
            case TYPE_I16:
                out.value.i16 = (int16_t) i64val;
                out.type = TYPE_I16;
                break;
            case TYPE_I32:
                out.value.i32 = (int32_t) i64val;
                out.type = TYPE_I32;
                break;
            case TYPE_I64:
                out.value.i64 = i64val;
                out.type = TYPE_I64;
                break;
            default:
                break;
        }

    }
    return out;
}

#endif //KORD_KVARIANT_H
