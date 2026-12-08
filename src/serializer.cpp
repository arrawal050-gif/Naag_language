#include "serializer.hpp"

#include <cstring>
#include <fstream>
#include <stdexcept>

namespace naag {

namespace {
constexpr char kMagic[4] = {'N', 'A', 'A', 'G'};
constexpr uint8_t kVersion = 0x01;

constexpr uint64_t kMaxFileSize         = 64ULL * 1024ULL * 1024ULL;
constexpr uint32_t kMaxConstants        = 100000;
constexpr uint32_t kMaxInstructions     = 1000000;
constexpr uint32_t kMaxFunctions        = 10000;
constexpr uint32_t kMaxParams           = 255;
constexpr uint32_t kMaxStringLength     = 16U * 1024U * 1024U;
constexpr uint32_t kMaxIdentifierLength = 4096;

enum class ConstTag : uint8_t {
    NUMBER = 0x01,
    STRING = 0x02,
    BOOL   = 0x03,
    NULL_T = 0x04
};

bool isValidOpCode(uint8_t op) {
    return (op >= static_cast<uint8_t>(OpCode::OP_PUSH_CONST) &&
            op <= static_cast<uint8_t>(OpCode::OP_SORT_LIST)) ||
           op == static_cast<uint8_t>(OpCode::OP_HALT);
}

void validateCodeBlock(const std::vector<Instruction>& code,
                       const BytecodeChunk& chunk,
                       const std::string& scopeName) {
    for (size_t i = 0; i < code.size(); ++i) {
        const Instruction& instr = code[i];
        switch (instr.op) {
            case OpCode::OP_PUSH_CONST:
                if (instr.operand >= chunk.constants.size()) {
                    throw std::runtime_error("Corrupted .ngc file (" + scopeName + "): invalid constant index.");
                }
                break;
            case OpCode::OP_LOAD_VAR:
            case OpCode::OP_STORE_VAR:
            case OpCode::OP_IMPORT:
            case OpCode::OP_CALL_NATIVE:
                if (instr.operand >= chunk.constants.size() ||
                    !std::holds_alternative<std::string>(chunk.constants[instr.operand])) {
                    throw std::runtime_error("Corrupted .ngc file (" + scopeName + "): invalid string constant reference.");
                }
                break;
            case OpCode::OP_CALL:
                if (instr.operand >= chunk.functions.size()) {
                    throw std::runtime_error("Corrupted .ngc file (" + scopeName + "): invalid function index.");
                }
                break;
            case OpCode::OP_JUMP:
            case OpCode::OP_JUMP_IF_FALSE:
            case OpCode::OP_TRY_BEGIN:
                if (instr.operand >= code.size()) {
                    throw std::runtime_error("Corrupted .ngc file (" + scopeName + "): invalid jump destination.");
                }
                break;
            case OpCode::OP_BUILD_LIST:
            case OpCode::OP_BUILD_DICT:
                if (instr.operand > kMaxConstants) {
                    throw std::runtime_error("Corrupted .ngc file (" + scopeName + "): collection literal size limit exceeded.");
                }
                break;
            default:
                break;
        }
    }
}

template <typename T>
void writeRaw(std::ofstream& out, const T& val) {
    static_assert(std::is_trivially_copyable_v<T>, "writeRaw requires trivially copyable type");
    uint8_t bytes[sizeof(T)]{};
    if constexpr (sizeof(T) == 1) {
        std::memcpy(bytes, &val, 1);
    } else if constexpr (sizeof(T) == 4) {
        uint32_t u = 0;
        std::memcpy(&u, &val, 4);
        for (size_t i = 0; i < 4; ++i) bytes[i] = static_cast<uint8_t>((u >> (8 * i)) & 0xFFU);
    } else if constexpr (sizeof(T) == 8) {
        uint64_t u = 0;
        std::memcpy(&u, &val, 8);
        for (size_t i = 0; i < 8; ++i) bytes[i] = static_cast<uint8_t>((u >> (8 * i)) & 0xFFULL);
    } else {
        std::memcpy(bytes, &val, sizeof(T));
    }
    out.write(reinterpret_cast<const char*>(bytes), sizeof(T));
}

template <typename T>
void readRaw(std::ifstream& in, T& val) {
    static_assert(std::is_trivially_copyable_v<T>, "readRaw requires trivially copyable type");
    uint8_t bytes[sizeof(T)]{};
    if (!in.read(reinterpret_cast<char*>(bytes), sizeof(T))) {
        throw std::runtime_error("Corrupted .ngc file: file unexpectedly khatam ho gayi.");
    }
    if constexpr (sizeof(T) == 1) {
        std::memcpy(&val, bytes, 1);
    } else if constexpr (sizeof(T) == 4) {
        uint32_t u = 0;
        for (size_t i = 0; i < 4; ++i) u |= (static_cast<uint32_t>(bytes[i]) << (8 * i));
        std::memcpy(&val, &u, 4);
    } else if constexpr (sizeof(T) == 8) {
        uint64_t u = 0;
        for (size_t i = 0; i < 8; ++i) u |= (static_cast<uint64_t>(bytes[i]) << (8 * i));
        std::memcpy(&val, &u, 8);
    } else {
        std::memcpy(&val, bytes, sizeof(T));
    }
}
} // namespace

void Serializer::writeToFile(const BytecodeChunk& chunk, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("File likhne mein dikkat aayi: " + path);
    }

    out.write(kMagic, 4);
    writeRaw(out, kVersion);

    uint32_t constCount = static_cast<uint32_t>(chunk.constants.size());
    writeRaw(out, constCount);

    for (const auto& val : chunk.constants) {
        if (std::holds_alternative<double>(val)) {
            uint8_t tag = static_cast<uint8_t>(ConstTag::NUMBER);
            writeRaw(out, tag);
            double d = std::get<double>(val);
            writeRaw(out, d);
        } else if (std::holds_alternative<std::string>(val)) {
            uint8_t tag = static_cast<uint8_t>(ConstTag::STRING);
            writeRaw(out, tag);
            const std::string& s = std::get<std::string>(val);
            uint32_t len = static_cast<uint32_t>(s.size());
            writeRaw(out, len);
            if (len > 0) {
                out.write(s.data(), len);
            }
        } else if (std::holds_alternative<bool>(val)) {
            uint8_t tag = static_cast<uint8_t>(ConstTag::BOOL);
            writeRaw(out, tag);
            uint8_t b = std::get<bool>(val) ? 1 : 0;
            writeRaw(out, b);
        } else {
            uint8_t tag = static_cast<uint8_t>(ConstTag::NULL_T);
            writeRaw(out, tag);
        }
    }

    uint32_t codeCount = static_cast<uint32_t>(chunk.code.size());
    writeRaw(out, codeCount);

    for (const auto& instr : chunk.code) {
        uint8_t op = static_cast<uint8_t>(instr.op);
        uint32_t operand = instr.operand;
        int32_t line = static_cast<int32_t>(instr.line);
        writeRaw(out, op);
        writeRaw(out, operand);
        writeRaw(out, line);
    }

    uint32_t funcCount = static_cast<uint32_t>(chunk.functions.size());
    writeRaw(out, funcCount);

    for (const auto& fn : chunk.functions) {
        uint32_t nameLen = static_cast<uint32_t>(fn.name.size());
        writeRaw(out, nameLen);
        if (nameLen > 0) {
            out.write(fn.name.data(), nameLen);
        }
        writeRaw(out, fn.arity);

        uint32_t paramCount = static_cast<uint32_t>(fn.params.size());
        writeRaw(out, paramCount);
        for (const auto& p : fn.params) {
            uint32_t pLen = static_cast<uint32_t>(p.size());
            writeRaw(out, pLen);
            if (pLen > 0) {
                out.write(p.data(), pLen);
            }
        }

        uint32_t fnCodeCount = static_cast<uint32_t>(fn.code.size());
        writeRaw(out, fnCodeCount);
        for (const auto& instr : fn.code) {
            uint8_t op = static_cast<uint8_t>(instr.op);
            uint32_t operand = instr.operand;
            int32_t line = static_cast<int32_t>(instr.line);
            writeRaw(out, op);
            writeRaw(out, operand);
            writeRaw(out, line);
        }
    }

    if (!out.good()) {
        throw std::runtime_error("Bytecode file save karne mein error aaya: " + path);
    }
}

BytecodeChunk Serializer::readFromFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("File khul nahi paayi: " + path);
    }

    in.seekg(0, std::ios::end);
    std::streamoff fileSizeOff = in.tellg();
    if (fileSizeOff < 17 || static_cast<uint64_t>(fileSizeOff) > kMaxFileSize) {
        throw std::runtime_error("Corrupted .ngc file: invalid or oversized file (" + path + ").");
    }
    uint64_t fileSize = static_cast<uint64_t>(fileSizeOff);
    in.seekg(0, std::ios::beg);

    auto remainingBytes = [&]() -> uint64_t {
        std::streamoff pos = in.tellg();
        if (pos < 0 || static_cast<uint64_t>(pos) > fileSize) return 0;
        return fileSize - static_cast<uint64_t>(pos);
    };

    char magic[4] = {};
    if (!in.read(magic, 4) || std::memcmp(magic, kMagic, 4) != 0) {
        throw std::runtime_error("Ye valid .ngc bytecode file nahi hai (NAAG header missing).");
    }

    uint8_t version = 0;
    readRaw(in, version);
    if (version != kVersion) {
        throw std::runtime_error("Unsupported .ngc bytecode version: " + std::to_string(version));
    }

    BytecodeChunk chunk;
    uint32_t constCount = 0;
    readRaw(in, constCount);
    if (constCount > kMaxConstants || static_cast<uint64_t>(constCount) > remainingBytes()) {
        throw std::runtime_error("Corrupted .ngc file: constant pool count exceeds limits.");
    }
    chunk.constants.reserve(constCount);

    for (uint32_t i = 0; i < constCount; ++i) {
        uint8_t tagByte = 0;
        readRaw(in, tagByte);
        auto tag = static_cast<ConstTag>(tagByte);
        switch (tag) {
            case ConstTag::NUMBER: {
                double d = 0.0;
                readRaw(in, d);
                chunk.constants.emplace_back(d);
                break;
            }
            case ConstTag::STRING: {
                uint32_t len = 0;
                readRaw(in, len);
                if (len > kMaxStringLength || static_cast<uint64_t>(len) > remainingBytes()) {
                    throw std::runtime_error("Corrupted .ngc file: string length exceeds limits.");
                }
                std::string s(len, '\0');
                if (len > 0 && !in.read(&s[0], len)) {
                    throw std::runtime_error("Corrupted .ngc file: string data adhoora hai.");
                }
                chunk.constants.emplace_back(std::move(s));
                break;
            }
            case ConstTag::BOOL: {
                uint8_t b = 0;
                readRaw(in, b);
                chunk.constants.emplace_back(b != 0);
                break;
            }
            case ConstTag::NULL_T: {
                chunk.constants.emplace_back(nullptr);
                break;
            }
            default:
                throw std::runtime_error("Corrupted .ngc file: anjaan constant tag.");
        }
    }

    uint32_t codeCount = 0;
    readRaw(in, codeCount);
    constexpr uint64_t kInstrBytes = 9; // uint8_t + uint32_t + int32_t
    if (codeCount > kMaxInstructions ||
        static_cast<uint64_t>(codeCount) > remainingBytes() / kInstrBytes) {
        throw std::runtime_error("Corrupted .ngc file: instruction count exceeds limits.");
    }
    chunk.code.reserve(codeCount);

    for (uint32_t i = 0; i < codeCount; ++i) {
        uint8_t op = 0;
        uint32_t operand = 0;
        int32_t line = 0;
        readRaw(in, op);
        readRaw(in, operand);
        readRaw(in, line);
        if (!isValidOpCode(op)) {
            throw std::runtime_error("Corrupted .ngc file: unknown opcode " + std::to_string(op));
        }
        chunk.code.push_back(Instruction{static_cast<OpCode>(op), operand, static_cast<int>(line)});
    }

    uint32_t funcCount = 0;
    readRaw(in, funcCount);
    if (funcCount > kMaxFunctions || static_cast<uint64_t>(funcCount) > remainingBytes() / 12) {
        throw std::runtime_error("Corrupted .ngc file: function count exceeds limits.");
    }
    chunk.functions.reserve(funcCount);

    for (uint32_t i = 0; i < funcCount; ++i) {
        FunctionInfo fn;
        uint32_t nameLen = 0;
        readRaw(in, nameLen);
        if (nameLen == 0 || nameLen > kMaxIdentifierLength ||
            static_cast<uint64_t>(nameLen) > remainingBytes()) {
            throw std::runtime_error("Corrupted .ngc file: invalid function name length.");
        }
        fn.name.resize(nameLen);
        if (!in.read(&fn.name[0], nameLen)) {
            throw std::runtime_error("Corrupted .ngc file: function name adhoora hai.");
        }
        readRaw(in, fn.arity);

        uint32_t paramCount = 0;
        readRaw(in, paramCount);
        if (paramCount > kMaxParams || fn.arity != paramCount ||
            static_cast<uint64_t>(paramCount) > remainingBytes() / 4) {
            throw std::runtime_error("Corrupted .ngc file: inconsistent function arity/parameter count.");
        }
        fn.params.reserve(paramCount);
        for (uint32_t p = 0; p < paramCount; ++p) {
            uint32_t pLen = 0;
            readRaw(in, pLen);
            if (pLen == 0 || pLen > kMaxIdentifierLength ||
                static_cast<uint64_t>(pLen) > remainingBytes()) {
                throw std::runtime_error("Corrupted .ngc file: invalid parameter name length.");
            }
            std::string param(pLen, '\0');
            if (!in.read(&param[0], pLen)) {
                throw std::runtime_error("Corrupted .ngc file: parameter name adhoora hai.");
            }
            fn.params.push_back(std::move(param));
        }

        uint32_t fnCodeCount = 0;
        readRaw(in, fnCodeCount);
        if (fnCodeCount > kMaxInstructions ||
            static_cast<uint64_t>(fnCodeCount) > remainingBytes() / kInstrBytes) {
            throw std::runtime_error("Corrupted .ngc file: function bytecode count exceeds limits.");
        }
        fn.code.reserve(fnCodeCount);
        for (uint32_t c = 0; c < fnCodeCount; ++c) {
            uint8_t op = 0;
            uint32_t operand = 0;
            int32_t line = 0;
            readRaw(in, op);
            readRaw(in, operand);
            readRaw(in, line);
            if (!isValidOpCode(op)) {
                throw std::runtime_error("Corrupted .ngc file: unknown opcode in function '" + fn.name + "'.");
            }
            fn.code.push_back(Instruction{static_cast<OpCode>(op), operand, static_cast<int>(line)});
        }

        chunk.functions.push_back(std::move(fn));
    }

    if (in.peek() != std::char_traits<char>::eof()) {
        throw std::runtime_error("Corrupted .ngc file: unexpected trailing data.");
    }

    validateCodeBlock(chunk.code, chunk, "<shuru>");
    for (const auto& fn : chunk.functions) {
        validateCodeBlock(fn.code, chunk, fn.name);
    }

    return chunk;
}

} // namespace naag
