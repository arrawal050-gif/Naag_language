#include "serializer.hpp"

#include <cstring>
#include <fstream>
#include <stdexcept>

namespace naag {

namespace {
constexpr char kMagic[4] = {'N', 'A', 'A', 'G'};
constexpr uint8_t kVersion = 0x01;

enum class ConstTag : uint8_t {
    NUMBER = 0x01,
    STRING = 0x02,
    BOOL   = 0x03,
    NULL_T = 0x04
};

template <typename T>
void writeRaw(std::ofstream& out, const T& val) {
    out.write(reinterpret_cast<const char*>(&val), sizeof(T));
}

template <typename T>
void readRaw(std::ifstream& in, T& val) {
    if (!in.read(reinterpret_cast<char*>(&val), sizeof(T))) {
        throw std::runtime_error("Corrupted .ngc file: file unexpectedly khatam ho gayi.");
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
    chunk.code.reserve(codeCount);

    for (uint32_t i = 0; i < codeCount; ++i) {
        uint8_t op = 0;
        uint32_t operand = 0;
        int32_t line = 0;
        readRaw(in, op);
        readRaw(in, operand);
        readRaw(in, line);
        chunk.code.push_back(Instruction{static_cast<OpCode>(op), operand, static_cast<int>(line)});
    }

    uint32_t funcCount = 0;
    readRaw(in, funcCount);
    chunk.functions.reserve(funcCount);

    for (uint32_t i = 0; i < funcCount; ++i) {
        FunctionInfo fn;
        uint32_t nameLen = 0;
        readRaw(in, nameLen);
        fn.name.resize(nameLen);
        if (nameLen > 0 && !in.read(&fn.name[0], nameLen)) {
            throw std::runtime_error("Corrupted .ngc file: function name adhoora hai.");
        }
        readRaw(in, fn.arity);

        uint32_t paramCount = 0;
        readRaw(in, paramCount);
        fn.params.reserve(paramCount);
        for (uint32_t p = 0; p < paramCount; ++p) {
            uint32_t pLen = 0;
            readRaw(in, pLen);
            std::string param(pLen, '\0');
            if (pLen > 0 && !in.read(&param[0], pLen)) {
                throw std::runtime_error("Corrupted .ngc file: parameter name adhoora hai.");
            }
            fn.params.push_back(std::move(param));
        }

        uint32_t fnCodeCount = 0;
        readRaw(in, fnCodeCount);
        fn.code.reserve(fnCodeCount);
        for (uint32_t c = 0; c < fnCodeCount; ++c) {
            uint8_t op = 0;
            uint32_t operand = 0;
            int32_t line = 0;
            readRaw(in, op);
            readRaw(in, operand);
            readRaw(in, line);
            fn.code.push_back(Instruction{static_cast<OpCode>(op), operand, static_cast<int>(line)});
        }

        chunk.functions.push_back(std::move(fn));
    }

    return chunk;
}

} // namespace naag
