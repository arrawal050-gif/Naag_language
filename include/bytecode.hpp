#pragma once

#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace naag {

enum class OpCode : uint8_t {
    OP_PUSH_CONST    = 0x01,
    OP_PUSH_TRUE     = 0x02,
    OP_PUSH_FALSE    = 0x03,
    OP_PUSH_NULL     = 0x04,
    OP_LOAD_VAR      = 0x05,
    OP_STORE_VAR     = 0x06,
    OP_ADD           = 0x07,
    OP_SUB           = 0x08,
    OP_MUL           = 0x09,
    OP_DIV           = 0x0A,
    OP_MOD           = 0x0B,
    OP_NEG           = 0x0C,
    OP_NOT           = 0x0D,
    OP_EQ            = 0x0E,
    OP_NEQ           = 0x0F,
    OP_GT            = 0x10,
    OP_LT            = 0x11,
    OP_GTE           = 0x12,
    OP_LTE           = 0x13,
    OP_AND           = 0x14,
    OP_OR            = 0x15,
    OP_PRINT         = 0x16,
    OP_INPUT         = 0x17,
    OP_TO_NUMBER     = 0x18,
    OP_TO_TEXT       = 0x19,
    OP_POP           = 0x1A,
    OP_JUMP          = 0x1B,
    OP_JUMP_IF_FALSE = 0x1C,
    OP_CALL          = 0x1D,
    OP_RETURN        = 0x1E,
    OP_BUILD_LIST    = 0x1F,
    OP_INDEX_GET     = 0x20,
    OP_INDEX_SET     = 0x21,
    OP_LEN           = 0x22,
    OP_APPEND        = 0x23,
    OP_IMPORT        = 0x24,
    OP_CALL_NATIVE   = 0x25,
    OP_POW           = 0x26,
    OP_RANDOM        = 0x27,
    OP_BUILD_DICT    = 0x28,
    OP_TRY_BEGIN     = 0x29,
    OP_TRY_END       = 0x2A,
    OP_SLEEP         = 0x2B,
    OP_CLEAR_SCREEN  = 0x2C,
    OP_SORT_LIST     = 0x2D,
    OP_HALT          = 0xFF
};

struct ValueList;
struct TableData;
struct ValueDict;
using ListPtr = std::shared_ptr<ValueList>;
using TablePtr = std::shared_ptr<TableData>;
using DictPtr = std::shared_ptr<ValueDict>;
using Value = std::variant<double, std::string, bool, std::nullptr_t, ListPtr, TablePtr, DictPtr>;

struct ValueList {
    std::vector<Value> items;
};

struct TableData {
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
};

struct ValueDict {
    std::unordered_map<std::string, Value> items;
};

struct Instruction {
    OpCode op;
    uint32_t operand = 0;
    int line = 0;
};

struct FunctionInfo {
    std::string name;
    uint32_t arity = 0;
    std::vector<std::string> params;
    std::vector<Instruction> code;
};

struct BytecodeChunk {
    std::vector<Value> constants;
    std::vector<Instruction> code;
    std::vector<FunctionInfo> functions;

    uint32_t addConstant(const Value& val) {
        for (size_t i = 0; i < constants.size(); ++i) {
            if (constants[i] == val) {
                return static_cast<uint32_t>(i);
            }
        }
        constants.push_back(val);
        return static_cast<uint32_t>(constants.size() - 1);
    }

    void emit(OpCode op, uint32_t operand = 0, int line = 0) {
        code.push_back(Instruction{op, operand, line});
    }
};

inline std::string valueToString(const Value& val) {
    if (std::holds_alternative<double>(val)) {
        double d = std::get<double>(val);
        if (d == 0.0) {
            return "0";
        }
        std::ostringstream oss;
        oss << std::setprecision(15) << d;
        return oss.str();
    }
    if (std::holds_alternative<std::string>(val)) {
        return std::get<std::string>(val);
    }
    if (std::holds_alternative<bool>(val)) {
        return std::get<bool>(val) ? "sahi" : "galat";
    }
    if (std::holds_alternative<ListPtr>(val)) {
        const auto& list = std::get<ListPtr>(val);
        if (!list) return "[]";
        std::string out = "[";
        for (size_t i = 0; i < list->items.size(); ++i) {
            if (i > 0) out += ", ";
            out += valueToString(list->items[i]);
        }
        out += "]";
        return out;
    }
    if (std::holds_alternative<TablePtr>(val)) {
        const auto& tbl = std::get<TablePtr>(val);
        if (!tbl) return "<Table (khali)>";
        return "<Table (" + std::to_string(tbl->rows.size()) + " rows, " +
               std::to_string(tbl->headers.size()) + " cols)>";
    }
    if (std::holds_alternative<DictPtr>(val)) {
        const auto& dict = std::get<DictPtr>(val);
        if (!dict) return "{}";
        std::string out = "{";
        bool first = true;
        for (const auto& kv : dict->items) {
            if (!first) out += ", ";
            first = false;
            out += "\"" + kv.first + "\": " + valueToString(kv.second);
        }
        out += "}";
        return out;
    }
    return "khali";
}

inline bool isTruthy(const Value& val) {
    if (std::holds_alternative<std::nullptr_t>(val)) {
        return false;
    }
    if (std::holds_alternative<bool>(val)) {
        return std::get<bool>(val);
    }
    if (std::holds_alternative<double>(val)) {
        return std::get<double>(val) != 0.0;
    }
    if (std::holds_alternative<std::string>(val)) {
        return !std::get<std::string>(val).empty();
    }
    if (std::holds_alternative<ListPtr>(val)) {
        const auto& list = std::get<ListPtr>(val);
        return list && !list->items.empty();
    }
    if (std::holds_alternative<TablePtr>(val)) {
        const auto& tbl = std::get<TablePtr>(val);
        return tbl && !tbl->rows.empty();
    }
    if (std::holds_alternative<DictPtr>(val)) {
        const auto& dict = std::get<DictPtr>(val);
        return dict && !dict->items.empty();
    }
    return false;
}

} // namespace naag
